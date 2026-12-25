#pragma once

#include "app_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/** One chapter option for the reader's chapter dropdown (GET /api/chapters). */
struct ChapterOption {
    std::string id;
    double number = 0.0;
    std::string title;
};

/**
 * \brief One chapter payload from GET /api/pages: ordered page paths plus chapter navigation.
 */
struct ReaderViewPages {
    std::vector<std::string> pages;
    std::string ch_id;
    std::string prev_ch_id;
    std::string next_ch_id;
    double prev_ch = 0.0;
    double next_ch = 0.0;
};

/**
 * \brief Parse a GET /api/pages body into ordered page paths and chapter navigation.
 */
[[nodiscard]] inline bool parse_reader_pages(const std::string& body, ReaderViewPages& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/pages";
        return false;
    }
    const auto& root = parsed.get_object();
    const auto it = root.find("pages");
    if (it == root.end() || !it->second.is_array() || it->second.get_array().empty()) {
        err = json_str(root, "error", "No pages for this chapter");
        return false;
    }
    for (const auto& el : it->second.get_array()) {
        if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr) {
            out.pages.emplace_back(*s);
        }
    }
    out.ch_id = json_str(root, "ch_id");
    out.prev_ch = json_double(root, "prev_ch", 0.0);
    out.prev_ch_id = json_str(root, "prev_ch_id");
    out.next_ch = json_double(root, "next_ch", 0.0);
    out.next_ch_id = json_str(root, "next_ch_id");
    return !out.pages.empty();
}

/**
 * \brief Resume page from a GET /api/position body, or 0 when it points at another chapter.
 */
[[nodiscard]] inline int reader_resume_page(const std::string& body, double chapter_num) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return 0;
    }
    const auto& root = parsed.get_object();
    if (std::fabs(json_double(root, "ch", -1.0) - chapter_num) > 1e-6) {
        return 0;
    }
    return std::max(0, json_int(root, "page", 0));
}
/**
 * \brief Reader-remembered prefs parsed from a GET /api/position body; defaults when absent.
 */
struct ReaderPrefs {
    Direction direction = Direction::Ltr;
    ReadMode mode = ReadMode::Paged;
    FitMode fit = FitMode::Width;
    float zoom = 1.0f;
};

[[nodiscard]] inline ReaderPrefs reader_resume_prefs(const std::string& body, double chapter_num) {
    ReaderPrefs prefs;
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return prefs;
    }
    const auto& root = parsed.get_object();
    if (std::fabs(json_double(root, "ch", -1.0) - chapter_num) > 1e-6) {
        return prefs;
    }
    if (json_str(root, "direction") == "rtl") {
        prefs.direction = Direction::Rtl;
    }
    prefs.mode = parse_mode(json_str(root, "mode")); 
    const std::string z = json_str(root, "zoom");
    if (z == "fit-h") {
        prefs.fit = FitMode::Height;
    } else if (z.rfind("custom:", 0) == 0) {
        prefs.fit = FitMode::Original;
        try {
            prefs.zoom = std::max(0.25f, std::min(4.0f, std::stof(z.substr(7)) / 100.0f));
        } catch (const std::exception&) {
            prefs.zoom = 1.0f;
        }
    } else if (z == "1" || z == "original") {
        prefs.fit = FitMode::Original;
        prefs.zoom = 1.0f;
    }
    return prefs;
}

/** Path segment for the `<double>` route slot: 1.0 -> "1", 1.5 -> "1.5". */
inline std::string chapter_path_number(double num) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.10g", num);
    return std::string(buf);
}

inline std::string chapter_text(double num) {
    char buf[32];
    const double rounded = std::round(num);
    if (std::fabs(num - rounded) < 1e-6) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rounded));
        return std::string(buf);
    }
    std::snprintf(buf, sizeof(buf), "%.2f", num);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') {
        s.pop_back();
    }
    if (!s.empty() && s.back() == '.') {
        s.pop_back();
    }
    return s;
}

} // namespace dgui
