#pragma once

#include "http_client.hpp"
#include "image_loader.hpp"

#include <GLFW/glfw3.h>
#include <glaze/glaze.hpp>
#include <imgui.h>

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>

namespace dgui {

/**
 * \brief Top-level navigation views in the desktop GUI.
 */
enum class View {
    Library,
    Pinned,
    Search,
    Detail,
    Reader,
    Plugins,
    Settings,
    Logs,
};

/**
 * \brief Selected manga identifier used when navigating into Detail or Reader views.
 */
struct SelectedManga {
    std::string plugin;
    std::string id;
    std::string title;
};

/**
 * \brief Target chapter and manga passed to the Reader view.
 */
struct ReaderTarget {
    std::string plugin;
    std::string id;
    double chapter_num = 0.0;
    std::string chapter_id;
    std::string title;
};

/**
 * \brief Single-thread background task queue that wakes GLFW after each completed task.
 */
class BackgroundWorker {
public:
    BackgroundWorker() : worker_([this]() { loop(); }) {}

    BackgroundWorker(const BackgroundWorker&) = delete;
    BackgroundWorker& operator=(const BackgroundWorker&) = delete;
    BackgroundWorker(BackgroundWorker&&) = delete;
    BackgroundWorker& operator=(BackgroundWorker&&) = delete;

    ~BackgroundWorker() { shutdown(); }

    /**
     * \brief Enqueue a task to execute on the background worker thread.
     */
    void post(std::function<void()> fn) {
        {
            std::lock_guard lock(mutex_);
            if (stopping_) {
                return;
            }
            tasks_.push_back(std::move(fn));
        }
        cv_.notify_one();
    }

    /**
     * \brief Stop accepting tasks and join the worker thread.
     */
    void shutdown() {
        {
            std::lock_guard lock(mutex_);
            if (stopping_) {
                return;
            }
            stopping_ = true;
            tasks_.clear();
        }
        cv_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
    }

private:
    void loop() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock lock(mutex_);
                cv_.wait(lock, [this]() { return stopping_ || !tasks_.empty(); });
                if (stopping_) {
                    return;
                }
                task = std::move(tasks_.front());
                tasks_.pop_front();
            }
            if (task) {
                task();
                glfwPostEmptyEvent();
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_ = false;
    std::deque<std::function<void()>> tasks_;
    std::thread worker_;
};

/**
 * \brief True when a GET /health reply says the daemon is alive.
 *
 * The route answers {"ok":true}; a proxy page, a half-written body or a non-2xx
 * status is not a live daemon, so the envelope is checked rather than the status.
 */
[[nodiscard]] inline bool health_ok(const HttpResponse& res) {
    if (!res.ok()) {
        return false;
    }
    glz::generic root;
    if (glz::read_json(root, res.body) != glz::error_code::none || !root.is_object()) {
        return false;
    }
    const auto& obj = root.get_object();
    const auto it = obj.find("ok");
    if (it == obj.end()) {
        return false;
    }
    if (const auto* b = std::get_if<bool>(&it->second.data); b != nullptr) {
        return *b;
    }
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return *n != 0.0;
    }
    return false;
}

/**
 * \brief Probe cadence: fast while offline (so a restart is noticed quickly),
 *        slow while online (the probe only exists to catch a dead daemon).
 */
[[nodiscard]] inline std::chrono::milliseconds probe_interval(bool online) {
    return online ? std::chrono::milliseconds(15000) : std::chrono::milliseconds(2000);
}

/**
 * \brief True when the main loop should issue another /health probe now.
 */
[[nodiscard]] inline bool probe_due(bool in_flight, bool online,
                                    std::chrono::steady_clock::duration since_last) {
    return !in_flight && since_last >= probe_interval(online);
}

/**
 * \brief Shared application state passed to all desktop GUI views.
 */
struct AppState {
    HttpClient client;
    TextureCache textures;
    View active_view = View::Library;
    // Written from the probe thread and every view worker, read by the render
    // thread: a plain bool was a data race and, worse, only ever written as a
    // side effect of a request -- a daemon that died while the user sat idle
    // kept reading Online forever.
    std::atomic<bool> daemon_online{false};
    // Bumped on every offline -> online edge. Views compare it against their own
    // copy and drop their "already loaded" latch, so a page that failed while the
    // daemon was down reloads by itself instead of staying on its error text.
    std::atomic<std::uint64_t> resync_gen{0};
    bool library_dirty = false;
    bool position_dirty = false;
    // Set by a view when it changed state the current frame already drew around
    // (the loop is event driven, so an unrequested frame would wait for input).
    // Atomic: the admin views and the resync fetch set it from the worker thread
    // while the loop reads and clears it on the render thread.
    std::atomic<bool> request_redraw{false};
    SelectedManga selected_manga;
    // View Detail was opened from, so its back control returns there instead of
    // always assuming Library. Survives Detail -> Reader -> Detail (the reader
    // reuses selected_manga and never rewrites this).
    View detail_origin = View::Library;
    ReaderTarget reader_target;
    // dgui-migrate-via-search: the saved entry a migration replaces. Set by the
    // Detail migrate action, consumed by the Search page (prefilled query) and by
    // Detail (Migrate here instead of Add to Library). Empty = no migration.
    SelectedManga migrate_from;
    // Why the last migrate attempt failed. The pending source stays on failure,
    // so without this the Search banner would keep claiming a migration is in
    // progress with no cause shown (the failure text lived only in Detail).
    std::string migrate_error;
    /** \brief Manifest name of a plugin id, or the id itself when it has none. */
    [[nodiscard]] std::string plugin_label(const std::string& id) const {
        std::lock_guard lock(plugin_names_mutex_);
        const auto it = plugin_names_.find(id);
        return it == plugin_names_.end() ? id : it->second;
    }

    /**
     * \brief Merge plugin id -> manifest name into the label map.
     *
     * Called on the BackgroundWorker thread by the resync fetch, so the map is
     * guarded: an insert racing the render thread's find() is undefined behaviour.
     * Empty names are skipped (the id stays the fallback).
     */
    void set_plugin_names(const std::map<std::string, std::string>& names) {
        std::lock_guard lock(plugin_names_mutex_);
        for (const auto& [id, name] : names) {
            if (!name.empty()) {
                plugin_names_[id] = name;
            }
        }
    }

    /**
     * \brief True on the first call after a resync bump; the caller drops its
     *        "already loaded" latch so the page reloads once the daemon is back.
     *
     * Every view latches its loaded flag (initialized_, loaded_, loaded_key_), so a
     * load that failed while the daemon was down was never retried: the error text
     * stayed on screen even after the daemon returned.
     */
    [[nodiscard]] bool take_resync(std::uint64_t& seen) const {
        const std::uint64_t gen = resync_gen.load(std::memory_order_relaxed);
        if (gen == seen) {
            return false;
        }
        seen = gen;
        return true;
    }

    /**
     * \brief Report a view request's outcome: a failure is immediate evidence, a
     *        success is not (a stale reply must not mask a daemon that just died --
     *        only the probe clears offline).
     */
    void report_request(bool ok) {
        if (!ok) {
            daemon_online.store(false, std::memory_order_relaxed);
        }
    }

    /**
     * \brief True while a /health probe is in flight (the loop keeps waking).
     */
    [[nodiscard]] bool probe_in_flight() const { return probe_in_flight_.load(std::memory_order_relaxed); }

    /**
     * \brief Force a GET /health probe now, ignoring the cadence (Reconnect button).
     */
    void probe_now() {
        if (probe_in_flight_.exchange(true, std::memory_order_relaxed)) {
            return;
        }
        last_probe_ = std::chrono::steady_clock::now();
        worker.post([this] {
            const HttpResponse res = client.get("/health");
            const bool online = health_ok(res);
            const bool was = daemon_online.exchange(online, std::memory_order_relaxed);
            probe_in_flight_.store(false, std::memory_order_relaxed);
            if (online && !was) {
                resync_gen.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    /**
     * \brief Issue a probe when the cadence says one is due.
     *
     * The daemon status used to be a side effect of a view request, so a daemon
     * that died while the user sat on a loaded page stayed "Online" forever and
     * nothing ever retried the failed load. This is the loop's own liveness check.
     */
    void maybe_probe() {
        const bool online = daemon_online.load(std::memory_order_relaxed);
        if (!probe_due(probe_in_flight_.load(std::memory_order_relaxed), online,
                       std::chrono::steady_clock::now() - last_probe_)) {
            return;
        }
        probe_now();
    }

    /**
     * \brief Construct shared state targeting the given daemon base URL.
     */
    explicit AppState(std::string base_url = "http://127.0.0.1:8090")
        : client(std::move(base_url)), textures(client) {}

    /**
     * \brief Select a manga and switch the active view to Detail.
     * \param origin view Detail's back control returns to.
     */
    void open_detail(std::string plugin, std::string id, std::string title, View origin = View::Library) {
        selected_manga = SelectedManga{std::move(plugin), std::move(id), std::move(title)};
        detail_origin = origin;
        active_view = View::Detail;
    }

    /**
     * \brief True while a migration is pending (a saved entry waits for a target).
     */
    [[nodiscard]] bool migrating() const { return !migrate_from.id.empty(); }

    /**
     * \brief Start replacing the saved entry with a title found by searching the
     *        plugins: the Search view opens with the old title prefilled.
     */
    void start_migrate(std::string plugin, std::string id, std::string title) {
        migrate_from = SelectedManga{std::move(plugin), std::move(id), std::move(title)};
        migrate_error.clear();
        active_view = View::Search;
    }

    /**
     * \brief Drop a pending migration.
     */
    void cancel_migrate() {
        migrate_from = SelectedManga{};
        migrate_error.clear();
    }

    /**
     * \brief Apply a finished migration: the replacement replaced the pending
     *        source, so the pending source is dropped with it (REQ-DGUI-32).
     *        A failure keeps it so the user can retry another candidate.
     */
    void apply_migration_result(bool ok, std::string error = {}) {
        if (ok) {
            migrate_from = SelectedManga{};
            migrate_error.clear();
        } else {
            migrate_error = std::move(error);
        }
    }

    /**
     * \brief Select a manga chapter and switch the active view to Reader.
     */
    void open_reader(std::string plugin, std::string id, double chapter_num, std::string chapter_id,
                     std::string title) {
        reader_target = ReaderTarget{std::move(plugin), std::move(id), chapter_num, std::move(chapter_id),
                                     std::move(title)};
        active_view = View::Reader;
    }

private:
    // Plugin id -> display name, filled from GET /api/plugins on the resync path:
    // ids are slugs ("asmotoon"), the sidebar and card meta want the manifest name
    // ("Asmodeus Scans"). Empty when the daemon was offline at launch.
    // ponytail: no refresh after a plugin reload; restart the GUI to pick up a
    // renamed plugin.
    mutable std::mutex plugin_names_mutex_;
    std::map<std::string, std::string> plugin_names_;
    std::atomic<bool> probe_in_flight_{false};
    std::chrono::steady_clock::time_point last_probe_{};

public:
    // Declared last on purpose: members are destroyed in reverse order, so the
    // worker joins its thread while every member its tasks touch (client, the
    // liveness atomics) is still alive.
    BackgroundWorker worker; // shared by the admin views (plugins/settings/logs)
};

/**
 * \brief Detail back-control label for the view Detail was opened from.
 */
[[nodiscard]] inline const char* detail_back_label(View origin) {
    return origin == View::Search ? "< Search" : "< Library";
}

/**
 * \brief True when the open Detail page is the replacement candidate of a
 *        pending migration: reached from the migrate search page and not the
 *        entry being replaced. Only then does Detail offer Migrate here.
 */
[[nodiscard]] inline bool is_migrate_target(const AppState& state) {
    return state.migrating() && state.detail_origin == View::Search &&
           !(state.migrate_from.plugin == state.selected_manga.plugin &&
             state.migrate_from.id == state.selected_manga.id);
}

/**
 * \brief True when Detail draws the Migrate here control beside its Back button:
 *        a migration candidate that is not already a saved row (REQ-DGUI-31).
 */
[[nodiscard]] inline bool shows_migrate_here(const AppState& state, bool in_library) {
    return is_migrate_target(state) && !in_library;
}

/**
 * \brief Percent-encode a string for use in URL query parameters.
 */
[[nodiscard]] inline std::string url_encode(std::string_view input) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 3 / 2 + 4);
    for (const unsigned char c : input) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4U) & 0x0FU]);
            out.push_back(kHex[c & 0x0FU]);
        }
    }
    return out;
}

/**
 * \brief Build the daemon /cache/img request path for a cover URL.
 */
[[nodiscard]] inline std::string cover_cache_path(std::string_view cover_url, std::string_view plugin,
                                                  std::string_view slug = {}) {
    if (cover_url.empty()) {
        return {};
    }
    if (cover_url.starts_with("/cache/img")) {
        return std::string(cover_url);
    }
    std::string path = "/cache/img?url=" + url_encode(cover_url) + "&cover=1&plugin=" + url_encode(plugin);
    if (!slug.empty()) {
        path += "&slug=" + url_encode(slug);
    }
    return path;
}

/**
 * \brief Return true if haystack contains needle using ASCII case-insensitive matching.
 */
[[nodiscard]] inline bool contains_icase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                          [](char a, char b) {
                              return std::tolower(static_cast<unsigned char>(a)) ==
                                     std::tolower(static_cast<unsigned char>(b));
                          });
    return it != haystack.end();
}

/**
 * \brief Extract a string field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline std::string json_str(const glz::generic::object_t& obj, const char* key,
                                          std::string fallback = {}) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* s = std::get_if<std::string>(&it->second.data); s != nullptr) {
        return *s;
    }
    return fallback;
}

/**
 * \brief Extract an integer field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline int json_int(const glz::generic::object_t& obj, const char* key, int fallback = 0) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return static_cast<int>(*n);
    }
    return fallback;
}

/**
 * \brief Extract a floating-point field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline double json_double(const glz::generic::object_t& obj, const char* key, double fallback = 0.0) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return *n;
    }
    return fallback;
}

/**
 * \brief Extract a boolean field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline bool json_bool(const glz::generic::object_t& obj, const char* key, bool fallback = false) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* b = std::get_if<bool>(&it->second.data); b != nullptr) {
        return *b;
    }
    // crow's json serializes some bool columns as 0/1 (e.g. /api/library pinned),
    // so a numeric flag is the same boolean, not a type error.
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return *n != 0.0;
    }
    return fallback;
}

/**
 * \brief Clear a one-shot request latch on its reply, then say whether the reply is still live.
 *
 * Every view keeps a bool latch ("a request is in flight") beside a generation counter. The latch
 * MUST clear for a superseded reply too: when a chapter/title switch bumps the generation while a
 * request is in flight, clearing only on a live reply left the latch set for good and the view
 * never issued another request -- the reader stopped saving positions, so no chapter ever flipped
 * to read. Routing every reply through this helper makes that order non-negotiable.
 * \param in_flight The view's latch; always cleared.
 * \param reply_gen Generation the reply belongs to.
 * \param live_gen The view's current generation.
 * \return true when the caller may apply the reply's payload.
 */
[[nodiscard]] inline bool take_reply(bool& in_flight, std::uint64_t reply_gen, std::uint64_t live_gen) {
    in_flight = false;
    return reply_gen == live_gen;
}

/**
 * \brief Locate one saved title in a GET /api/library envelope.
 */
/// library-pin: `/api/library` is the only endpoint that carries the saved-row
/// `pinned` bit, so both the grid and the detail pin toggle read it from there.
inline void find_library_row(const std::string& library_json, const std::string& plugin, const std::string& slug,
                             bool& in_library, bool& pinned) {
    in_library = false;
    pinned = false;
    glz::generic env;
    if (glz::read_json(env, library_json) != glz::error_code::none || !env.is_object()) {
        return;
    }
    const auto& root = env.get_object();
    const auto data_it = root.find("data");
    if (!json_bool(root, "ok", false) || data_it == root.end() || !data_it->second.is_array()) {
        return;
    }
    for (const auto& el : data_it->second.get_array()) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        if (json_str(obj, "plugin") == plugin && json_str(obj, "slug") == slug) {
            in_library = true;
            pinned = json_bool(obj, "pinned");
            return;
        }
    }
}

/**
 * \brief Render a uniform aspect-preserving cover box backed by TextureCache.
 * \param placeholder text drawn when there is no image ("No Cover" by default).
 * \param dim overlay a translucent black block + fake blur (matches the Web `cover-dim` look).
 */
inline void render_cover_box(TextureCache& textures, const std::string& cache_path, ImVec2 box_size,
                             const char* placeholder = "No Cover", bool dim = false) {
    const ImVec2 top_left = ImGui::GetCursorScreenPos();
    const ImVec2 bottom_right(top_left.x + box_size.x, top_left.y + box_size.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(top_left, bottom_right, IM_COL32(28, 28, 34, 255), 4.0f);
    draw->AddRect(top_left, bottom_right, IM_COL32(55, 55, 65, 255), 4.0f);

    if (!cache_path.empty()) {
        const Texture tex = textures.get(cache_path);
        if (tex.valid()) {
            const float sx = box_size.x / static_cast<float>(tex.width);
            const float sy = box_size.y / static_cast<float>(tex.height);
            const float scale = std::min(sx, sy);
            const float draw_w = static_cast<float>(tex.width) * scale;
            const float draw_h = static_cast<float>(tex.height) * scale;
            const float pad_x = (box_size.x - draw_w) * 0.5f;
            const float pad_y = (box_size.y - draw_h) * 0.5f;
            const ImVec2 img_min(top_left.x + pad_x, top_left.y + pad_y);
            const ImVec2 img_max(img_min.x + draw_w, img_min.y + draw_h);
            if (!dim) {
                draw->AddImage(static_cast<ImTextureID>(tex.id), img_min, img_max);
            } else {
                // ponytail: 25 offset redraws arranged in a disk fake a gaussian blur -- ImGui
                // has no backdrop blur; a shader pass over the frame buffer is the upgrade path.
                // Every tap is a ghost so the stack averages to a full-opacity blurred image
                // instead of tinting a sharp base draw. Rings (not a square grid) avoid the
                // axis-aligned plaid a grid kernel leaves behind.
                const ImTextureID id = static_cast<ImTextureID>(tex.id);
                const float radius = std::max(2.0f, draw_w * 0.035f);
                constexpr float kTau = 6.28318530718f;
                constexpr ImU32 kTap = IM_COL32(255, 255, 255, 36);
                draw->PushClipRect(img_min, img_max, true);
                for (int ring = 0; ring < 3; ++ring) {
                    const int count = ring == 0 ? 1 : (ring == 1 ? 8 : 16);
                    const float r = radius * static_cast<float>(ring) * 0.5f;
                    for (int i = 0; i < count; ++i) {
                        const float a = kTau * static_cast<float>(i) / static_cast<float>(count) +
                                        static_cast<float>(ring) * 0.21f;
                        const float dx = r * std::cos(a);
                        const float dy = r * std::sin(a);
                        draw->AddImage(id, ImVec2(img_min.x + dx, img_min.y + dy),
                                       ImVec2(img_max.x + dx, img_max.y + dy),
                                       ImVec2(0, 0), ImVec2(1, 1), kTap);
                    }
                }
                draw->AddRectFilled(img_min, img_max, IM_COL32(0, 0, 0, 120));
                draw->PopClipRect();
            }
            ImGui::Dummy(box_size);
            return;
        }
    }

    const char* status_text = placeholder;
    if (!cache_path.empty()) {
        if (textures.is_pending(cache_path)) {
            status_text = "Loading...";
        } else if (textures.is_failed(cache_path)) {
            status_text = "No Image";
        }
    }
    const ImVec2 text_size = ImGui::CalcTextSize(status_text);
    const ImVec2 text_pos(top_left.x + (box_size.x - text_size.x) * 0.5f,
                          top_left.y + (box_size.y - text_size.y) * 0.5f);
    draw->AddText(text_pos, IM_COL32(140, 140, 155, 255), status_text);
    ImGui::Dummy(box_size);
}

/**
 * \brief Child-window flags for a grid card: a layout box, never a scroll surface.
 *
 * NoScrollbar alone still leaves the window wheel-scrollable: a card's content is a
 * few pixels taller than card_h, so ImGui computes ScrollMax.y > 0 and
 * FindBestWheelingWindow locks the wheel onto the card, freezing the enclosing grid
 * (imgui.cpp UpdateMouseWheel bubbling loop). NoScrollWithMouse is the flag that makes
 * the wheel walk past the card to LibraryGridScroll / SearchGridScroll.
 */
inline constexpr ImGuiWindowFlags kCardChildFlags =
    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

/**
 * \brief Responsive card grid dimensions computed from available panel width.
 */
struct GridMetrics {
    int cols = 1;
    float spacing_x = 8.0f;
    float card_w = 176.0f;
    float cover_w = 160.0f;
    float cover_h = 227.0f;
    float card_h = 335.0f;
};

/**
 * \brief Compute responsive grid column count and uniform card/cover sizes.
 */
[[nodiscard]] inline GridMetrics compute_grid_metrics(float avail_w, float min_card_w = 176.0f,
                                                      float footer_h = 96.0f) {
    GridMetrics m;
    m.spacing_x = ImGui::GetStyle().ItemSpacing.x;
    m.cols = std::max(1, static_cast<int>((avail_w + m.spacing_x) / (min_card_w + m.spacing_x)));
    m.card_w =
        std::max(140.0f, (avail_w - m.spacing_x * static_cast<float>(m.cols - 1)) / static_cast<float>(m.cols));
    constexpr float kCardPad = 8.0f;
    m.cover_w = std::max(80.0f, m.card_w - kCardPad * 2.0f);
    m.cover_h = m.cover_w * 1.42f;
    m.card_h = m.cover_h + footer_h;
    return m;
}

/**
 * \brief Byte offset of the UTF-8 codepoint boundary after n codepoints (never splits a char).
 */
[[nodiscard]] inline std::size_t utf8_prefix_bytes(std::string_view s, std::size_t n) {
    std::size_t i = 0;
    while (i < s.size() && n > 0) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        i += len;
        --n;
    }
    return std::min(i, s.size());
}

/**
 * \brief Shorten text with ".." until it fits avail_w, cutting on UTF-8 boundaries only.
 */
[[nodiscard]] inline std::string clip_text(const std::string& text, float avail_w) {
    if (ImGui::CalcTextSize(text.c_str()).x <= avail_w) {
        return text;
    }
    std::string shown;
    // Codepoint count <= byte count, so walking down from there converges without
    // a second pass; the hover tooltip already carries the full text.
    for (std::size_t cps = text.size(); cps > 0; --cps) {
        shown.assign(text, 0, utf8_prefix_bytes(text, cps));
        shown += "..";
        if (ImGui::CalcTextSize(shown.c_str()).x <= avail_w) {
            break;
        }
    }
    return shown;
}

/**
 * \brief Render a one-line card title, capped with ".." when it overflows; full text on hover.
 */
inline void render_card_title(const std::string& title) {
    ImGui::TextUnformatted(clip_text(title, ImGui::GetContentRegionAvail().x).c_str());
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::SetTooltip("%s", title.c_str());
    }
}

/**
 * \brief True for the http(s) URLs the plugins view may hand to the browser.
 */
[[nodiscard]] inline bool is_http_url(const std::string& url) {
    return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
}

/**
 * \brief Open a URL in the system browser: fork + execlp xdg-open (the tray.hpp
 * pattern); non-http(s) URLs are ignored -- the values come from plugin manifests.
 */
inline void open_url(const std::string& url) {
    if (!is_http_url(url)) {
        return;
    }
    if (pid_t pid = fork(); pid == 0) {
        setsid();
        execlp("xdg-open", "xdg-open", url.c_str(), static_cast<char*>(nullptr));
        _exit(127); // exec failed
    }
}

} // namespace dgui
