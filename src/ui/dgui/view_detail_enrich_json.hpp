#pragma once

#include "view_detail_enrich_data.hpp"

#include <string>
#include <utility>

namespace dgui {

/**
 * \brief Parse one GET /api/enrichment/<id>/<kind> envelope into a candidate; false fills err.
 */
[[nodiscard]] inline bool parse_enrichment_candidate(const std::string& body, std::string source_id,
                                                     std::string display_name, bool covers_kind,
                                                     EnrichCandidate& out, std::string& err) {
    out = EnrichCandidate{};
    out.source = std::move(source_id);
    out.name = std::move(display_name);
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from enrichment source";
        out.error = err;
        return false;
    }
    const auto& root = parsed.get_object();
    out.cached = json_bool(root, "cached", false);
    const auto data_it = root.find("data");
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Enrichment source failed");
        out.error = err;
        return false;
    }
    if (data_it == root.end() || !data_it->second.is_object()) {
        err = "Enrichment source returned no data";
        out.error = err;
        return false;
    }
    const auto& d = data_it->second.get_object();
    out.cover = json_str(d, "cover");
    if (covers_kind) {
        const auto covers_it = d.find("covers");
        if (covers_it != d.end() && covers_it->second.is_array()) {
            for (const auto& el : covers_it->second.get_array()) {
                if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr && !s->empty()) {
                    out.covers.push_back(*s);
                }
            }
        }
        if (out.covers.empty()) {
            err = "No cover candidates";
            out.error = err;
            return false;
        }
    } else {
        out.title = json_str(d, "title");
        if (out.title.empty()) {
            out.title = json_str(d, "name"); // scraper envelope spelling
        }
        out.synopsis = json_str(d, "synopsis");
        if (out.synopsis.empty()) {
            out.synopsis = json_str(d, "description"); // site envelope spelling
        }
        out.authors = json_string_list(d, "authors");
        out.artists = json_string_list(d, "artists");
        out.tags = json_string_list(d, "tags");
        // alt_titles: plain strings or {title, lang, main} entries (both plugin shapes)
        if (const auto alts = d.find("alt_titles"); alts != d.end() && alts->second.is_array()) {
            for (const auto& el : alts->second.get_array()) {
                AltTitle t;
                if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr) {
                    t.title = *s;
                } else if (el.is_object()) {
                    const auto& eo = el.get_object();
                    t.title = json_str(eo, "title");
                    t.lang = json_str(eo, "lang");
                    t.main = json_bool(eo, "main", false);
                }
                if (!t.title.empty()) {
                    out.alt_titles.push_back(std::move(t));
                }
            }
        }
        if (out.title.empty() && out.synopsis.empty() && out.tags.empty() && out.cover.empty()) {
            err = "Empty detail candidate";
            out.error = err;
            return false;
        }
    }
    out.ok = true;
    err.clear();
    return true;
}

/**
 * \brief Extract the stored `chosen` overlay from a GET /api/detail envelope ("{}" when absent).
 */
[[nodiscard]] inline std::string enrichment_chosen_json(const std::string& detail_body) {
    glz::generic parsed;
    if (glz::read_json(parsed, detail_body) != glz::error_code::none || !parsed.is_object()) {
        return "{}";
    }
    const auto& root = parsed.get_object();
    const auto e = root.find("enrichment");
    if (e == root.end() || !e->second.is_object()) {
        return "{}";
    }
    const auto& eo = e->second.get_object();
    const auto c = eo.find("chosen");
    if (c == eo.end() || !c->second.is_object()) {
        return "{}";
    }
    return glz::write_json(c->second).value_or("{}");
}

/**
 * \brief Merge a patch over the existing chosen overlay (full-overwrite POST keeps the other keys).
 */
[[nodiscard]] inline std::string chosen_json_merged(const std::string& existing_json, const ChosenPatch& patch) {
    glz::generic::object_t obj;
    glz::generic existing;
    if (!existing_json.empty() && glz::read_json(existing, existing_json) == glz::error_code::none &&
        existing.is_object()) {
        obj = existing.get_object();
    }
    for (const auto& [key, value] : patch.fields) {
        obj[key].data = value;
    }
    for (const auto& [key, values] : patch.lists) {
        glz::generic::array_t arr;
        arr.reserve(values.size());
        for (const auto& v : values) {
            glz::generic el;
            el.data = v;
            arr.push_back(std::move(el));
        }
        obj[key].data = std::move(arr);
    }
    for (const auto& key : patch.remove) {
        obj.erase(key); // full-overwrite POST: an empty toggle drops the key like the Web wizard
    }
    glz::generic out;
    out.data = std::move(obj);
    return glz::write_json(out).value_or("{}");
}

/**
 * \brief Build the POST /api/enrichment/chosen body around an already merged chosen object.
 */
[[nodiscard]] inline std::string chosen_request_body(const std::string& plugin, const std::string& slug,
                                                     const std::string& chosen_json) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["plugin"].data = plugin;
    obj["slug"].data = slug;
    glz::generic chosen;
    if (glz::read_json(chosen, chosen_json) != glz::error_code::none || !chosen.is_object()) {
        chosen.data = glz::generic::object_t{};
    }
    obj["chosen"] = std::move(chosen);
    return glz::write_json(root).value_or(std::string{});
}

} // namespace dgui
