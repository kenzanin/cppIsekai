#pragma once

#include "app_state.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief One saved manga entry returned by GET /api/library.
 */
struct LibraryItem {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;
    std::string cover_path;
    std::string status;
    std::string state;
    int total_ch = 0;
    int read_ch = 0;
    int status_flags = 0;
    bool pinned = false;
    bool pin_pending = false;

    /**
     * \brief Return true if this manga is marked done via status_flags or chapter progress.
     */
    [[nodiscard]] bool is_done() const noexcept {
        return (status_flags & 2) != 0 || (total_ch > 0 && read_ch >= total_ch);
    }

    /**
     * \brief Return true if this manga has an unread update flag.
     */
    [[nodiscard]] bool is_new() const noexcept { return (status_flags & 1) != 0; }
};

/**
 * \brief Library grid view backed by GET /api/library and POST /api/library/pin.
 */
class LibraryView {
public:
    /**
     * \brief Schedule an asynchronous refresh from GET /api/library.
     */
    void refresh(const HttpClient& client);

    /**
     * \brief Render the filter bar and responsive manga cover grid.
     */
    void render(AppState& state);

private:
    void toggle_pin(const HttpClient& client, const std::string& plugin, const std::string& slug, bool next_pinned);

    BackgroundWorker worker_;
    mutable std::mutex mutex_;
    bool initialized_ = false;
    bool loading_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    std::string error_;
    std::vector<LibraryItem> items_;
    char filter_buf_[256] = {};
};

} // namespace dgui
