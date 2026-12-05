#pragma once

#include "app_state.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Normalized manga metadata loaded from GET /api/detail/<plugin>/<id>.
 */
struct DetailMetadata {
    std::string name;
    std::string cover;
    std::string cover_path;
    std::string status;
    std::string authors;
    std::string artists;
    std::string tags;
    std::string synopsis;
    std::string release_at;
    int status_flags = 0;
    bool cached = false;
    bool is_novel = false;
    bool has_position = false;
    double pos_ch = 0.0;
    int pos_page = 0;
};

/**
 * \brief One chapter row loaded from GET /api/chapters/<plugin>/<id> and POST /chapter/state.
 */
struct ChapterItem {
    std::string id;
    double number = 0.0;
    std::string number_text;
    std::string title;
    std::string release_at;
    std::string date_text;
    bool is_read = false;
    bool is_skipped = false;
    int read_pages = 0;
    int total_pages = 0;
    int cached_pages = 0;
    bool action_pending = false;
};

/**
 * \brief Manga detail and chapter list view backed by /api/detail, /api/chapters, /api/refresh, /export/cbz,
 *        /api/library/pin, /api/library/remove, and /chapter/{flags,<id>/skip}.
 */
class DetailView {
public:
    /**
     * \brief Render the detail header, metadata card, chapter filter bar, and chapter table.
     */
    void render(AppState& state);

private:
    void load_manga(const HttpClient& client, const SelectedManga& target, std::uint64_t gen);
    void refresh_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void export_cbz(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void remove_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void toggle_skip(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_skipped, std::uint64_t gen);
    void toggle_read(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_read, std::uint64_t gen);
    void set_all_read(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_read,
                      std::uint64_t gen);
    void set_pinned(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_pinned,
                    std::uint64_t gen);

    mutable std::mutex mutex_;
    std::uint64_t request_gen_ = 0;
    std::string loaded_plugin_;
    std::string loaded_id_;
    bool loading_ = false;
    bool refreshing_ = false;
    bool exporting_ = false;
    bool removing_ = false;
    bool bulk_flag_pending_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    bool mark_library_dirty_ = false;
    bool navigate_to_library_ = false;
    bool in_library_ = false;
    bool pinned_ = false;
    bool pin_pending_ = false;
    bool sort_desc_ = true;
    bool hide_read_ = false;
    std::string error_;
    std::string status_msg_;
    DetailMetadata detail_;
    std::vector<ChapterItem> chapters_;
    char filter_buf_[256] = {};
    BackgroundWorker worker_;
};

} // namespace dgui
