#pragma once

#include "app_state.hpp"

#include <string>
#include <vector>

namespace dgui {

/**
 * \brief One enrichment source from GET /api/enrichment.
 */
struct EnrichSource {
    std::string id;
    std::string name;
    std::string website;
};

/**
 * \brief One plugin choice from GET /api/plugins for the migrate target picker.
 */
struct MigratePlugin {
    int id = 0;
    std::string key;
    std::string name;
    bool enabled = false;
};

/**
 * \brief Parse GET /api/enrichment sources. Returns false and fills err on bad JSON.
 */
[[nodiscard]] inline bool parse_enrich_sources(const std::string& body, std::vector<EnrichSource>& out,
                                               std::string& err) {
    glz::generic root;
    if (glz::read_json(root, body) != glz::error_code::none || !root.is_object() ||
        !json_bool(root.get_object(), "ok", false)) {
        err = "Invalid enrichment source list";
        return false;
    }
    const auto& obj = root.get_object();
    const auto it = obj.find("sources");
    if (it == obj.end() || !it->second.is_array()) {
        err = "No sources in enrichment response";
        return false;
    }
    out.clear();
    for (const auto& item : it->second.get_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto& row = item.get_object();
        const std::string id = json_str(row, "id");
        if (!id.empty()) {
            out.push_back(EnrichSource{id, json_str(row, "name", id), json_str(row, "website")});
        }
    }
    err.clear();
    return true;
}

/**
 * \brief Parse GET /api/plugins into migrate target choices (only enabled plugins).
 */
[[nodiscard]] inline bool parse_migrate_plugins(const std::string& body, std::vector<MigratePlugin>& out,
                                                std::string& err) {
    glz::generic root;
    if (glz::read_json(root, body) != glz::error_code::none || !root.is_object()) {
        err = "Invalid plugin list";
        return false;
    }
    const auto& obj = root.get_object();
    const auto it = obj.find("plugins");
    if (it == obj.end() || !it->second.is_array()) {
        err = "No plugins in response";
        return false;
    }
    out.clear();
    for (const auto& item : it->second.get_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto& row = item.get_object();
        const std::string key = json_str(row, "key");
        if (!key.empty() && json_bool(row, "enabled", false)) {
            out.push_back(MigratePlugin{json_int(row, "id", 0), key, json_str(row, "name", key), true});
        }
    }
    err.clear();
    return true;
}

/**
 * \brief Build the POST /api/migrate request body with escaped strings via glaze.
 */
[[nodiscard]] inline std::string migrate_request_body(const std::string& from_plugin, const std::string& from_slug,
                                                      const std::string& to_plugin, const std::string& to_slug) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["from_plugin"].data = from_plugin;
    obj["from_slug"].data = from_slug;
    obj["to_plugin"].data = to_plugin;
    obj["to_slug"].data = to_slug;
    return glz::write_json(root).value_or(std::string{});
}

/**
 * \brief Build the POST /api/enrichment/reset request body.
 */
[[nodiscard]] inline std::string enrich_reset_body(const std::string& plugin, const std::string& slug,
                                                   const std::string& mode) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["plugin"].data = plugin;
    obj["slug"].data = slug;
    obj["mode"].data = mode;
    return glz::write_json(root).value_or(std::string{});
}

/**
 * \brief Enrichment wizard: load sources, fetch detail/covers for the selected title, apply or reset a choice.
 */
class EnrichmentView {
public:
    void render(AppState& state);

private:
    void fetch_sources(AppState& state);
    void fetch_candidates(AppState& state, const SelectedManga& manga);
    void reset(AppState& state, const SelectedManga& manga, const std::string& mode);

    std::vector<EnrichSource> sources_;
    std::vector<std::string> candidate_text_;
    int selected_source_ = 0;
    bool loaded_ = false;
    bool busy_ = false;
    std::string status_msg_;
};

/**
 * \brief Migrate form: pick an enabled target plugin, enter its slug, POST /api/migrate.
 */
class MigrateView {
public:
    void render(AppState& state);

private:
    void fetch_plugins(AppState& state);
    void submit(AppState& state, const SelectedManga& manga);

    std::vector<MigratePlugin> plugins_;
    int selected_plugin_ = 0;
    char slug_buf_[256] = {};
    bool loaded_ = false;
    bool busy_ = false;
    std::string status_msg_;
};

} // namespace dgui
