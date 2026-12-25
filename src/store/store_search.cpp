#include "store_busy.hpp"
#include "store.hpp"
#include "store_internal.hpp"

#include <string>
#include <vector>

using namespace sqlite_orm;

std::vector<Plugin> Store::plugins() {
    const store_detail::OpTrace _op{"plugins"};
    // library-ownership 4.2: the legacy title join is gone; the count is this
    // plugin's saved_manga rows (the sidebar shows library sizes, not cache).
    auto rows = impl_->storage.select(
        columns(&store_detail::PluginEntity::id, &store_detail::PluginEntity::name,
                sqlite_orm::count(&store_detail::SavedMangaEntity::slug), &store_detail::PluginEntity::plugin_id,
                &store_detail::PluginEntity::version, &store_detail::PluginEntity::enabled,
                &store_detail::PluginEntity::runtime, &store_detail::PluginEntity::capabilities),
        left_join<store_detail::SavedMangaEntity>(
            on(c(&store_detail::SavedMangaEntity::plugin) == &store_detail::PluginEntity::plugin_id)),
        group_by(&store_detail::PluginEntity::id), order_by(&store_detail::PluginEntity::name));
    std::vector<Plugin> out;
    out.reserve(rows.size());
    for (const auto& row : rows) {
        Plugin p;
        p.id = std::get<0>(row);
        p.name = std::get<1>(row);
        p.saved = std::get<2>(row);
        p.plugin_id = std::get<3>(row);
        p.version = std::get<4>(row);
        p.enabled = std::get<5>(row) != 0;
        p.runtime = std::get<6>(row);
        p.caps = std::get<7>(row);
        out.push_back(std::move(p));
    }
    return out;
}

void Store::upsert_plugin(const std::string& id, const std::string& name, const std::string& version,
                          const std::string& capabilities, const std::string& runtime) {
    const store_detail::OpTrace _op{"upsert_plugin"};
    auto rows =
        impl_->storage.get_all<store_detail::PluginEntity>(where(c(&store_detail::PluginEntity::plugin_id) == id));
    if (!rows.empty()) {
        rows[0].name = name;
        rows[0].version = version;
        rows[0].capabilities = capabilities;
        rows[0].runtime = runtime;
        impl_->storage.update(rows[0]);
        return;
    }
    impl_->storage.insert(store_detail::PluginEntity{.id = 0,
                                                     .name = name,
                                                     .plugin_id = id,
                                                     .version = version,
                                                     .capabilities = capabilities,
                                                     .enabled = 1,
                                                     .runtime = runtime,
                                                     });
}

void Store::set_plugin_enabled(std::int64_t id, bool on) {
    const store_detail::OpTrace _op{"set_plugin_enabled"};
    impl_->storage.update_all(set(c(&store_detail::PluginEntity::enabled) = on ? 1 : 0),
                              where(c(&store_detail::PluginEntity::id) == id));
}

bool Store::plugin_enabled(const std::string& plugin_id) {
    const store_detail::OpTrace _op{"plugin_enabled"};
    auto rows = impl_->storage.get_all<store_detail::PluginEntity>(
        where(c(&store_detail::PluginEntity::plugin_id) == plugin_id));
    if (rows.empty()) {
        return true; // unregistered id: nothing to gate
    }
    return rows[0].enabled != 0;
}

std::optional<std::string> Store::state_get(const std::string& plugin_id, const std::string& key) {
    const store_detail::OpTrace _op{"state_get"};
    auto rows = impl_->storage.get_all<store_detail::StateEntity>(
        where(c(&store_detail::StateEntity::plugin_id) == plugin_id && c(&store_detail::StateEntity::key) == key));
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows[0].value;
}

void Store::state_set(const std::string& plugin_id, const std::string& key, const std::string& value) {
    const store_detail::OpTrace _op{"state_set"};
    impl_->storage.replace(store_detail::StateEntity{
        .plugin_id = plugin_id, .key = key, .value = value,}); // INSERT OR REPLACE on the composite pk: upsert
}

