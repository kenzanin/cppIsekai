#pragma once

#include "view_detail_chapters.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dgui {

/**
 * \brief One alt-title candidate from a source (`alt_titles` entry, or the source's main title).
 */
struct AltTitle {
    std::string title;
    std::string lang;
    bool main = false;
};

/**
 * \brief One enrichment source's candidate payload: detail fields or candidate cover URLs.
 */
struct EnrichCandidate {
    std::string source; // enrichment plugin id (also the image referer the covers need)
    std::string name;   // display name
    bool ok = false;
    bool cached = false;
    std::string error;
    std::string title;
    std::string synopsis;
    std::string cover;
    std::vector<std::string> authors;
    std::vector<std::string> artists;
    std::vector<std::string> tags;
    std::vector<AltTitle> alt_titles;
    std::vector<std::string> covers;
};

/**
 * \brief Fields merged into the stored `chosen` enrichment overlay (POST /api/enrichment/chosen).
 */
struct ChosenPatch {
    std::vector<std::pair<std::string, std::string>> fields;             // title, synopsis, cover
    std::vector<std::pair<std::string, std::vector<std::string>>> lists; // author, artist, tags_add
    std::vector<std::string> remove;                                     // keys to drop (empty toggle -> undefined)
};

/**
 * \brief The stored `chosen` overlay, parsed for chip highlighting in the picker.
 */
struct ChosenNow {
    std::string title;
    std::string synopsis;
    std::vector<std::string> author;
    std::vector<std::string> artist;
    std::vector<std::string> tags_add;
};

/**
 * \brief Read the stored overlay's scalar/list fields ("{}" and junk yield an empty ChosenNow).
 */
[[nodiscard]] inline ChosenNow parse_chosen(const std::string& json) {
    ChosenNow out;
    glz::generic parsed;
    if (json.empty() || glz::read_json(parsed, json) != glz::error_code::none || !parsed.is_object()) {
        return out;
    }
    const auto& obj = parsed.get_object();
    out.title = json_str(obj, "title");
    out.synopsis = json_str(obj, "synopsis");
    out.author = json_string_list(obj, "author");
    out.artist = json_string_list(obj, "artist");
    out.tags_add = json_string_list(obj, "tags_add");
    return out;
}

/**
 * \brief The overlay list behind a chip key ("author", "artist", "tags_add"); null for unknown keys.
 */
[[nodiscard]] inline const std::vector<std::string>* chosen_list(const ChosenNow& now, const std::string& key) {
    if (key == "author") {
        return &now.author;
    }
    if (key == "artist") {
        return &now.artist;
    }
    if (key == "tags_add") {
        return &now.tags_add;
    }
    return nullptr;
}

/**
 * \brief Dedupe key for merged wizard rows (ASCII lowercase alnum words).
 *        ponytail: no Unicode folding -- the Web uses \\p{L}; plugin names are ASCII enough.
 */
[[nodiscard]] inline std::string wizard_key(std::string_view text) {
    std::string out;
    bool pending_space = false;
    for (const unsigned char c : text) {
        if (std::isalnum(c) != 0) {
            if (pending_space && !out.empty()) {
                out.push_back(' ');
            }
            pending_space = false;
            out.push_back(static_cast<char>(std::tolower(c)));
        } else {
            pending_space = true;
        }
    }
    return out;
}

/**
 * \brief One merged wizard row: the value plus the source it came from ("source" = website default).
 */
struct WizardItem {
    std::string text;
    std::string source;
};

/**
 * \brief One merged alt-title row (main titles sort first, as in the Web wizard).
 */
struct WizardTitle {
    std::string title;
    std::string lang;
    std::string source;
    bool main = false;
};

} // namespace dgui
