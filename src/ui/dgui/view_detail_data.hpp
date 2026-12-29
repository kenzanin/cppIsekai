#pragma once

#include "app_state.hpp"

#include <cstdint>
#include <string>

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

} // namespace dgui
