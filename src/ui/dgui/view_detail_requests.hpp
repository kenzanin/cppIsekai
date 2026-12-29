#pragma once

#include <string>
#include <vector>

namespace dgui {
namespace detail {

struct RemoveLibraryRequest {
    std::string plugin;
    std::string slug;
};

struct PinRequest {
    std::string plugin;
    std::string slug;
    bool pinned = false;
};

struct DimRequest {
    std::string plugin;
    std::string slug;
    bool on = false;
};

struct ChapterStateRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
};

struct ChapterSkipRequest {
    bool skipped = false;
    std::string plugin;
    std::string slug;
};

struct ChapterFlagsSetRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
    int set = 0;
};

struct ChapterFlagsClearRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
    int clear = 0;
};

struct ChapterFlagsAllSetRequest {
    std::string plugin;
    std::string slug;
    bool all = true;
    int set = 1;
};

struct ChapterFlagsAllClearRequest {
    std::string plugin;
    std::string slug;
    bool all = true;
    int clear = 1;
};

struct ResetEnrichRequest {
    std::string plugin;
    std::string slug;
    std::string mode;
};

// Same envelope SearchView::save_manga posts: POST /api/library keys the row on
// plugin+slug and uses name/cover as the pre-materialization display fields.
struct AddLibraryRequest {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;
};

} // namespace detail
} // namespace dgui
