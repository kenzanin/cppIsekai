#pragma once

#include "app_state.hpp"
#include "library_model.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Library grid view backed by GET /api/library: one paged grid whose row
 *  set follows the active page (Pinned vs Library), Web-parity filter/sort
 *  toolbar, and the sidebar summary the desktop sidebar renders.
 */
class LibraryView {
public:
    /**
     * \brief Schedule an asynchronous refresh from GET /api/library.
     */
    void refresh(const HttpClient& client);

    /**
     * \brief Render the toolbar and the paged grid for the active page.
     */
    void render(AppState& state);

    /**
     * \brief Sidebar snapshot of the last payload (zeroed before the first load).
     */
    [[nodiscard]] LibrarySummary summary() const;

    /**
     * \brief Active plugin filter ('' = every plugin).
     */
    [[nodiscard]] std::string plugin_filter() const { return filter_.plugin; }

    /**
     * \brief Sidebar handoffs, UI thread only: filter to one plugin, toggle the
     *  duplicate filter, or reset every control.
     */
    void filter_plugin(std::string plugin);
    void toggle_duplicates();
    void reset_filters();

private:
    void render_card(AppState& state, const LibraryItem& item, const GridMetrics& grid);

    BackgroundWorker worker_;
    mutable std::mutex mutex_;
    bool initialized_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool loading_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    std::string error_;
    std::vector<LibraryItem> items_;
    LibraryFilter filter_;
    int page_ = 1;
};

} // namespace dgui
