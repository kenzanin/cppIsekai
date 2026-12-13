#pragma once

#include "app_state.hpp"

#include <cstddef>
#include <cstdint>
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
 * \brief REQ-DGUI-45: the plugin key the Search page should show -- \p want when it
 *        is still an enabled plugin, else the first enabled one (empty list -> empty key).
 *
 * A Plugins row number can name a disabled plugin, and the enabled list is refetched
 * independently, so the selected key has to be resolved against the list, not trusted.
 */
[[nodiscard]] inline std::string pick_plugin(const std::vector<PluginInfo>& plugins, const std::string& want) {
    for (const auto& p : plugins) {
        if (p.key == want) {
            return want;
        }
    }
    return plugins.empty() ? std::string{} : plugins.front().key;
}

/**
 * \brief REQ-DGUI-33: true while the plugin reports more hits than the cards shown.
 *        An unreported total (-1) never offers a page the plugin cannot confirm.
 */
inline bool search_has_more(std::size_t shown, int total) {
    return total > 0 && shown < static_cast<std::size_t>(total);
}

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
     * \brief REQ-DGUI-45: preselect a plugin for the next search without firing one
     *        (the Plugins view row number is the caller).
     */
    void select_plugin(const std::string& plugin_key);

    /**
     * \brief Schedule an asynchronous search query against the selected plugin.
     */
    void search(const HttpClient& client, const std::string& plugin_key, const std::string& query);

    /**
     * \brief REQ-DGUI-33: append the next page of the accepted result set.
     */
    void load_more(const HttpClient& client);

    /**
     * \brief REQ-DGUI-46: true while the newest fetch has not settled.
     */
    [[nodiscard]] bool searching() const {
        std::lock_guard lock(mutex_);
        return searching_;
    }

    /**
     * \brief Render the plugin picker, search bar, and search results grid.
     */
    void render(AppState& state);

private:
    void fetch(const HttpClient& client, const std::string& plugin_key, const std::string& query, int page,
               bool append);
    void save_manga(const HttpClient& client, const std::string& plugin_key, const SearchItem& item);

    BackgroundWorker worker_;
    mutable std::mutex mutex_;
    bool plugins_initialized_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool loading_plugins_ = false;
    bool searching_ = false;
    // REQ-DGUI-46: monotonic id of the newest fetch. A reply whose id is not
    // current is a superseded query and never publishes.
    std::uint64_t fetch_gen_ = 0;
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
    // Paging state of the accepted result set: a late page from an abandoned
    // query cannot move the cursor because both are written under the mutex.
    std::string active_query_;
    int page_ = 1;
    std::vector<SearchItem> results_;
    int total_results_ = -1;
    char query_buf_[256] = {};
};

} // namespace dgui
