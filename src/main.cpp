#include "main.hpp"
#include "core/assets/assets.hpp"
#include "core/fetch/fetch_engine.hpp"
#include "tray.hpp"

int main(int argc, char** argv) {
    // Default logger wrapped so spdlog::info call ends up in queue sink,
    // not just our own line: one crumb added smoke main earlier stays useful.
    auto queue_sink = std::make_shared<QueueSink>();
    auto base = spdlog::stdout_color_mt("base");
    base->sinks().push_back(queue_sink);
    spdlog::set_default_logger(base);
    spdlog::set_level(spdlog::level::info);
    spdlog::set_pattern("[%H:%M:%S] [%l] %v");

    // Crash traces (backward-cpp): a fatal signal dumps a symbolized stack on
    // stderr, which every launch path captures (nohup/herdr redirect). Armed
    // before anything heavy so early-boot crashes trace too; SIGINT/SIGTERM
    // stay default so shutdown handling is untouched. ponytail: the v1.6
    // handler prints to stderr only -- a dedicated crash.log needs a tee
    // process or an upstream sink option.
    static backward::SignalHandling crash_signals({SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE});

    // Every knob comes from the one registry (src/config/); layered here by
    // config::resolve: default < ini < CPPISEKAI_* env < explicit flag (D7).
    config::Overrides overrides;
    CLI::App cli{"cppIsekai - local manga viewer daemon"};
    std::string ini_path = "data/cppisekai.ini"; // help-text default; boot itself requires --config (D3)
    auto* cfg_opt = cli.add_option("--config", ini_path, "INI config; comments survive rewrites (SimpleIni)")
                        ->capture_default_str();
    auto* dump_opt = cli.add_flag("--dump-config", "print ini template (doc comment + default per knob), then exit");
    std::string dump_path; // positional next to --dump-config: target file, created/truncated
    cli.add_option("path", dump_path, "with --dump-config: write the template here instead of stdout");
    config::build_cli(cli, overrides);
    CLI11_PARSE(cli, argc, argv); // --help / bad flags print and exit here

    if (dump_opt->count() > 0) { // D3/D4: exempt from required --config, never boots
        const std::string text = config::dump();
        if (dump_path.empty()) {
            std::cout << text;
        } else {
            std::ofstream out{dump_path, std::ios::trunc}; // existing configs untouched
            if (!out) {
                std::cerr << "cppisekai: cannot write " << dump_path << '\n';
                return 1;
            }
            out << text;
        }
        return 0;
    }

    if (cfg_opt->count() == 0) { // D3: manual required-check, not CLI11 required()
        std::cout << "usage: cppisekai --config <file.ini> [options]\n"
                     "try 'cppisekai --help' for every option.\n";
        return 2; // no boot: DB untouched, no data/ created
    }
    const config::Config cfg = config::resolve(overrides, ini_path);
    // Boot-time level from the registry (log.level); bad values keep info.
    // One knob owns both stream owners: spdlog's gate + crow's own, and crow
    // records are re-emitted through the default spdlog logger (CrowSpdlogHandler).
    {
        const auto parsed = spdlog::level::from_str(cfg.log_level);
        const auto eff = parsed == spdlog::level::off && cfg.log_level != "off" ? spdlog::level::info : parsed;
        spdlog::set_level(eff);
        static CrowSpdlogHandler crow_handler;
        crow::logger::setHandler(&crow_handler);
        crow::logger::setLogLevel(crow_log_level(eff));
    }

    std::filesystem::create_directories(cfg.data_dir); // [paths] data_dir, boot-created (D6)
    browser::Config bcfg;
    bcfg.backend = cfg.browser_backend;
    bcfg.chrome_command = cfg.chrome_command;
    bcfg.chrome_args = cfg.chrome_args;
    bcfg.chrome_headless = cfg.chrome_headless;
    bcfg.browse_endpoint = cfg.browser_endpoint;
    bcfg.browse_token_file = cfg.browser_token_file;
    browser::configure(std::move(bcfg));
    constexpr int kBrowserIdleSeconds = 300; // idle chrome reap; 0 = never
    // Chrome is NOT started here: browser::call() boots it on first use, so an
    // idle daemon costs nothing (reaped again by browser::shutdown_if_idle).
    Store store(cfg.db);
    LogBuffer logs(cfg.log_file, cfg.log_max_mb * 1024 * 1024, cfg.log_max_files);

    // db pool stays 1:1, Store holds one connection; crow runs its own pool.
    // ponytail: db_pool exists for the storage.* layout target, nothing queued yet.
    BS::thread_pool<> db_pool(1);
    BS::thread_pool<> plugin_pool(10); // blocking http.fetch plugin calls live here
    BS::thread_pool<> log_pool(1);

    std::atomic<bool> running{true};
    log_pool.detach_task([&] {
        while (running.load()) {
            logs.drain();
            browser::shutdown_if_idle(kBrowserIdleSeconds); // try_lock: never stalls on a live harvest
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        logs.drain();
    });

    // [plugin]: discovery dir and http.fetch limits; resolved values logged for ops.
    plugin::Config plugin_conf;
    plugin_conf.dir = cfg.plugins_dir;
    plugin_conf.fetch_timeout_ms = cfg.fetch_timeout_ms;
    fetch::configure_engine(cfg.fetch_lib, cfg.fetch_engine);
    spdlog::info("fetch engine={} lib={}", fetch::engine_id(), cfg.fetch_lib);
    plugin_conf.fetch_profile = cfg.fetch_profile;
    plugin_conf.instruction_budget = cfg.plugin_timeout_ops;
    plugin_conf.proxy = cfg.proxy;
    plugin_conf.lua_debug = cfg.lua_debug != 0;
    plugin_conf.enrichment_dir = cfg.enrichment_dir;
    spdlog::info("plugins dir={} fetch_timeout_ms={} fetch_profile={} ops={}", //
                 plugin_conf.dir, plugin_conf.fetch_timeout_ms, plugin_conf.fetch_profile,
                 plugin_conf.instruction_budget);

    plugin::Host plugins{plugin_conf};
    plugins.use_db(&db_pool); // storage.* gate: plugin threads never touch sqlite directly
    plugins.load_all(store);

    // [cache]: one shared disk-LRU (img now, api in 3.3); cap resolved in MiB.
    const std::int64_t cache_max_bytes = cfg.cache_max_mb << 20;
    cache::Config ccfg{"data/cache", cache_max_bytes};
    ccfg.image_format = cfg.image_format; // ponytail: must ride Config, else ini knob silently ignored
    ccfg.cover_max_px = cfg.cover_max_px;
    // Cache namespace: <root>/img/<dir> is keyed by the plugin display name
    // (cache_ns), not its id, so swapping a plugin's id or folder keeps the
    // cached files. Snapshot at boot: a reload that renames a display name is
    // picked up on the next restart.
    std::map<std::string, std::string> cache_ns_by_id;
    for (const auto& p : store.plugins())
        cache_ns_by_id[p.plugin_id] = cache::cache_ns(p.plugin_id, p.name);
    cache::Cache images{ccfg, makeRichCurlFetcher(cfg.proxy, plugins),
                        [ns = std::move(cache_ns_by_id)](const std::string& id) {
                            const auto it = ns.find(id);
                            return it == ns.end() ? id : it->second;
                        }};
    images.set_img_limit([&plugins](const std::string& id) {
        return plugins.image_fetch(id).concurrency;
    });
    // Disabled = read-only: cached images keep serving, misses open no connection.
    images.set_img_enabled([&store](const std::string& id) { return store.plugin_enabled(id); });

    // auto-update scheduler: started after pools/store are up, joined before drain
    update::Scheduler scheduler{store, db_pool, plugin_pool, plugins, ini_path, overrides};
    scheduler.start();

    assets::init(cfg.assets_path); // in-memory asset root when [assets] path is set
    spdlog::info("cppIsekai listening on :{} (config: {})", cfg.port, ini_path);
    tray::start(cfg); // detached UI thread; no-op headless or [tray] enabled=0
    serve(store, db_pool, plugin_pool, plugins, logs, images, cfg.bind, cfg.port, ini_path, overrides, cfg.templates_dir);
    scheduler.stop();
    browser::shutdown(); // app-owned child only; adopted externals survive (D12)
    assets::shutdown();  // drop in-memory assets + temp tray icon
    if (tray::restart_requested) // tray-initiated: respawn once teardown is done
        tray::detail::spawn("exec ./run-cppIsekai.sh --restart >>/tmp/cppisekai-restart.log 2>&1");
    running.store(false);
}
