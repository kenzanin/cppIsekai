#pragma once

#include "app_state.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Enabled plugin entry returned by GET /api/plugins.
 */
struct PluginInfo {
    std::string key;
    std::string name;
    std::string state;
    int saved = 0;
};

/**
 * \brief One search result entry returned by GET /plugin/<site>/search.
 */
struct SearchItem {
    std::string id;
    std::string title;
    std::string cover;
    std::string cover_path;
    std::string status;
    bool saving = false;
    bool saved = false;
};

/**
 * \brief Plugin search view backed by /api/plugins, /plugin/<site>/search, and POST /api/library.
 */
class SearchView {
public:
    /**
     * \brief Schedule an asynchronous fetch of enabled plugins from GET /api/plugins.
     */
    void refresh_plugins(const HttpClient& client);

    /**
     * \brief Schedule an asynchronous search query against the selected plugin.
     */
    void search(const HttpClient& client, const std::string& plugin_key, const std::string& query);

    /**
     * \brief Render the plugin picker, search bar, and search results grid.
     */
    void render(AppState& state);

private:
    void save_manga(const HttpClient& client, const std::string& plugin_key, const SearchItem& item);

    BackgroundWorker worker_;
    mutable std::mutex mutex_;
    bool plugins_initialized_ = false;
    bool loading_plugins_ = false;
    bool searching_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    bool mark_library_dirty_ = false;
    // dgui-migrate-via-search: the migrate query is written into query_buf_ once
    // per migration, so the user's own edits survive later frames.
    bool migrate_prefilled_ = false;
    std::string error_;
    std::vector<PluginInfo> plugins_;
    std::string selected_plugin_;
    std::string active_result_plugin_;
    std::vector<SearchItem> results_;
    int total_results_ = -1;
    char query_buf_[256] = {};
};

} // namespace dgui
