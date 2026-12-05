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
 * \brief Highest chapter number in a GET /api/chapters envelope (0 when none).
 */
[[nodiscard]] inline double latest_chapter_number(const std::string& chapters_json) {
    glz::generic parsed;
    if (glz::read_json(parsed, chapters_json) != glz::error_code::none || !parsed.is_object()) {
        return 0.0;
    }
    const auto& root = parsed.get_object();
    const auto data_it = root.find("data");
    if (!json_bool(root, "ok", false) || data_it == root.end() || !data_it->second.is_array()) {
        return 0.0;
    }
    double latest = 0.0;
    for (const auto& el : data_it->second.get_array()) {
        if (!el.is_object()) {
            continue;
        }
        const double number = json_double(el.get_object(), "number", 0.0);
        if (number > latest) {
            latest = number;
        }
    }
    return latest;
}

/**
 * \brief Library grid view backed by GET /api/library.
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
    // The card click resolves its chapter on the worker; render() performs the
    // actual view switch on the main thread (AppState is not thread-safe).
    struct PendingRead {
        std::string plugin;
        std::string slug;
        std::string title;
        double chapter = 0.0;
        bool ready = false;
    };

    void open_read(const AppState& state, const LibraryItem& item);
    bool take_pending_read(AppState& state);

    BackgroundWorker worker_;
    PendingRead pending_read_;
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
