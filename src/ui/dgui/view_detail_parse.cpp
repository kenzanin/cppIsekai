#include "view_detail_internal.hpp"

namespace dgui {
namespace detail {

std::string format_chapter_number(double num) {
    char buf[32];
    const double rounded = std::round(num);
    if (std::fabs(num - rounded) < 1e-6) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rounded));
    } else {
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
    return std::string(buf);
}

std::string format_release_date(const std::string& raw) {
    if (raw.empty() || raw == "0") {
        return {};
    }
    const bool all_digits = std::all_of(raw.begin(), raw.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    if (all_digits) {
        try {
            const auto epoch = static_cast<std::time_t>(std::stoll(raw));
            if (epoch <= 0) {
                return {};
            }
            std::tm tm_utc{};
            if (gmtime_r(&epoch, &tm_utc) != nullptr) {
                char buf[16];
                if (std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm_utc) > 0) {
                    return std::string(buf);
                }
            }
        } catch (...) {
            return raw;
        }
    }
    if (raw.size() >= 10 && raw[4] == '-' && raw[7] == '-') {
        return raw.substr(0, 10);
    }
    return raw;
}

bool parse_detail_payload(const std::string& body, const std::string& plugin, const std::string& slug,
                          const std::string& fallback_title, DetailMetadata& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/detail";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Failed to load manga detail");
        return false;
    }
    const auto data_it = root.find("data");
    if (data_it == root.end() || !data_it->second.is_object()) {
        err = "Missing data object in /api/detail response";
        return false;
    }
    const auto& obj = data_it->second.get_object();

    DetailMetadata meta;
    meta.name = json_str(obj, "name");
    if (meta.name.empty()) {
        meta.name = json_str(obj, "title");
    }
    if (meta.name.empty()) {
        meta.name = fallback_title.empty() ? slug : fallback_title;
    }
    meta.cover = json_str(root, "chosen_cover");
    if (meta.cover.empty()) {
        meta.cover = json_str(obj, "cover");
    }
    meta.cover_path = cover_cache_path(meta.cover, plugin, slug);
    meta.status = json_str(obj, "status");
    meta.authors = json_join_strings(obj, "authors");
    if (meta.authors.empty()) {
        meta.authors = json_str(obj, "author");
    }
    meta.artists = json_join_strings(obj, "artists");
    meta.tags = json_join_strings(obj, "tags");
    meta.synopsis = json_str(obj, "description");
    if (meta.synopsis.empty()) {
        meta.synopsis = json_str(obj, "synopsis");
    }
    if (const auto rel_it = obj.find("release_at"); rel_it != obj.end()) {
        if (const auto* s = std::get_if<std::string>(&rel_it->second.data); s != nullptr) {
            meta.release_at = format_release_date(*s);
        } else if (const auto* n = std::get_if<double>(&rel_it->second.data); n != nullptr) {
            meta.release_at = format_release_date(std::to_string(static_cast<long long>(*n)));
        }
    }
    meta.status_flags = json_int(obj, "status_flags");
    meta.cached = json_bool(root, "cached", false);
    meta.is_novel = json_bool(obj, "is_novel", false);

    out = std::move(meta);
    err.clear();
    return true;
}

bool parse_chapters_payload(const std::string& body, std::vector<ChapterItem>& out, bool& cached_out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/chapters";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Failed to load chapters");
        return false;
    }
    cached_out = json_bool(root, "cached", false);
    const auto data_it = root.find("data");
    if (data_it == root.end()) {
        out.clear();
        err.clear();
        return true;
    }
    if (!data_it->second.is_array()) {
        // Empty Lua tables serialize as `{}` when no chapters exist.
        if (data_it->second.is_object() && data_it->second.get_object().empty()) {
            out.clear();
            err.clear();
            return true;
        }
        err = "Invalid data field in /api/chapters response";
        return false;
    }

    std::vector<ChapterItem> chapters;
    const auto& arr = data_it->second.get_array();
    chapters.reserve(arr.size());
    for (const auto& el : arr) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        ChapterItem ch;
        ch.id = json_str(obj, "id");
        if (ch.id.empty()) {
            continue;
        }
        ch.number = json_double(obj, "number", 0.0);
        ch.number_text = format_chapter_number(ch.number);
        ch.title = json_str(obj, "title");
        if (ch.title.empty()) {
            ch.title = "Chapter " + ch.number_text;
        }
        if (const auto rel_it = obj.find("release_at"); rel_it != obj.end()) {
            if (const auto* s = std::get_if<std::string>(&rel_it->second.data); s != nullptr) {
                ch.release_at = *s;
            } else if (const auto* n = std::get_if<double>(&rel_it->second.data); n != nullptr) {
                ch.release_at = std::to_string(static_cast<long long>(*n));
            }
        }
        ch.date_text = format_release_date(ch.release_at);
        const int flags = json_int(obj, "flags", 0);
        ch.is_read = (flags & kChapterFlagRead) != 0;
        ch.is_skipped = (flags & kChapterFlagSkip) != 0;
        chapters.push_back(std::move(ch));
    }

    out = std::move(chapters);
    err.clear();
    return true;
}

void apply_chapter_state_payload(const std::string& body, std::vector<ChapterItem>& chapters) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return;
    }
    const auto& root = parsed.get_object();
    std::unordered_map<std::string, std::size_t> index_by_id;
    index_by_id.reserve(chapters.size());
    for (std::size_t i = 0; i < chapters.size(); ++i) {
        index_by_id.emplace(chapters[i].id, i);
    }
    for (const auto& [cid, val] : root) {
        if (!val.is_object()) {
            continue;
        }
        const auto idx_it = index_by_id.find(cid);
        if (idx_it == index_by_id.end()) {
            continue;
        }
        ChapterItem& ch = chapters[idx_it->second];
        const auto& st = val.get_object();
        merge_chapter_state(ch, json_bool(st, "skip", ch.is_skipped), json_bool(st, "done", ch.is_read),
                            json_int(st, "read", 0), json_int(st, "total", 0), json_int(st, "cached", 0));
    }
}

} // namespace detail
} // namespace dgui
