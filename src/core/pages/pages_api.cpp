#include "core/pages/pages_api.hpp"

#include "core/stale.hpp"

#include <glaze/glaze.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {

// Percent-encode a query-string value: keep RFC 3986 unreserved chars, encode
// everything else (a page url can carry ?&= itself).
std::string url_encode(const std::string& s) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for (const unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

} // namespace

namespace {

// {"ok":true,"data":<data>} through glaze (was crow::json::wvalue).
glz::generic ok_envelope(glz::generic data) {
    glz::generic env;
    auto& o = env.data.emplace<glz::generic::object_t>();
    o["ok"].data = true;
    o["data"] = std::move(data);
    return env;
}

template <class T> std::string dump(const T& v) { return glz::write_json(v).value_or(std::string{}); }

} // namespace

std::string chapters_envelope_from_rows(const std::vector<std::pair<double, std::string>>& rows) {
    glz::generic::array_t list;
    list.reserve(rows.size());
    for (const auto& [number, id] : rows) {
        glz::generic entry;
        auto& o = entry.data.emplace<glz::generic::object_t>();
        o["id"].data = id;
        o["number"].data = number;
        list.push_back(std::move(entry));
    }
    glz::generic data;
    data.data = std::move(list);
    return dump(ok_envelope(std::move(data)));
}

std::string pages_envelope_from_urls(const std::vector<std::string>& urls) {
    glz::generic::array_t list;
    list.reserve(urls.size());
    for (const auto& u : urls) {
        glz::generic el;
        el.data = u;
        list.push_back(std::move(el));
    }
    glz::generic data;
    data.data = std::move(list);
    return dump(ok_envelope(std::move(data)));
}

std::optional<std::string> build_pages_response(const std::string& chs_env, const std::string& pages_env,
                                                const PagesCtx& ctx) {
    // Plugin order is not trusted (mangafreak emits newest-first), so the
    // list is stable-sorted by number once and prev/next are the entries
    // sitting next to the target (design D3). Same-number entries become
    // consecutive stops, which is what makes duplicate releases individually
    // reachable. The target is `ctx.ch_id` when set, else the first entry
    // whose number is `ctx.ch` (legacy, design D1).
    std::vector<std::pair<double, std::string>> order;
    if (const auto chs = envelope_data(chs_env)) {
        for (const auto& item : *chs) {
            if (!item.is_object()) {
                continue;
            }
            const auto& entry = item.get_object();
            const auto* const num = entry.find("number");
            if (num == entry.end()) {
                continue;
            }
            const auto* d = std::get_if<double>(&num->second.data);
            if (d == nullptr) {
                continue;
            }
            std::string id;
            const auto* const idf = entry.find("id");
            if (idf != entry.end()) {
                if (const auto* s = std::get_if<std::string>(&idf->second.data)) {
                    id = *s;
                }
            }
            order.emplace_back(*d, std::move(id));
        }
    }
    // ties by id: equal-number releases (mangafreak `_24a`/`_24b`) read in
    // suffix order no matter which direction the plugin array ran.
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) {
            return a.first < b.first;
        }
        return a.second < b.second;
    });
    size_t target_idx = order.size();
    if (!ctx.ch_id.empty()) {
        for (size_t i = 0; i < order.size(); ++i) {
            if (order[i].second == ctx.ch_id) {
                target_idx = i;
                break;
            }
        }
    }
    if (target_idx == order.size()) {
        for (size_t i = 0; i < order.size(); ++i) {
            if (order[i].first == ctx.ch) {
                target_idx = i;
                break;
            }
        }
    }
    if (target_idx == order.size()) {
        return std::nullopt;
    }
    const std::string target_id = order[target_idx].second;
    if (target_id.empty()) {
        return std::nullopt; // the plugin's pages call needs the entry's id
    }
    const auto fmt_ch = [](double v) {
        const auto t = static_cast<long long>(v);
        if (v == static_cast<double>(t)) {
            return std::to_string(t); // integral: "2"
        }
        std::string s = std::to_string(v); // "1.500000"
        s.erase(s.find_last_not_of('0') + 1);
        if (s.back() == '.') {
            s.pop_back();
        }
        return s;
    };
    // Hidden (skip-flagged) chapters are stepped over in both directions, so
    // a chapter the list hides is never the reader's prev/next; an entry with
    // no id can never match the set and stays reachable.
    size_t prev_idx = order.size();
    for (size_t i = target_idx; i-- > 0;) {
        if (ctx.hidden.count(order[i].second) == 0) {
            prev_idx = i;
            break;
        }
    }
    size_t next_idx = order.size();
    for (size_t i = target_idx + 1; i < order.size(); ++i) {
        if (ctx.hidden.count(order[i].second) == 0) {
            next_idx = i;
            break;
        }
    }
    const bool have_prev = prev_idx < order.size();
    const bool have_next = next_idx < order.size();

    const auto pages = envelope_data(pages_env);
    if (!pages || pages->empty()) {
        return std::nullopt;
    }

    glz::generic out;
    auto& o = out.data.emplace<glz::generic::object_t>();
    o["plugin"].data = ctx.plugin;
    o["slug"].data = ctx.slug;
    o["chapter"].data = ctx.ch;
    glz::generic::array_t page_urls;
    int page = 0;
    for (const auto& el : *pages) {
        if (const auto* s = std::get_if<std::string>(&el.data)) {
            ++page; // 1-based page number, index stays 0-based
            glz::generic u;
            u.data = "/cache/img?url=" + url_encode(*s) + "&plugin=" + url_encode(ctx.plugin) +
                     "&slug=" + url_encode(ctx.slug) + "&ch=" + fmt_ch(ctx.ch) + "&page=" + std::to_string(page) +
                     "&ch_id=" + url_encode(target_id);
            page_urls.push_back(std::move(u));
        }
    }
    glz::generic pages_out;
    pages_out.data = std::move(page_urls);
    o["pages"] = std::move(pages_out);
    o["ch_id"].data = target_id; // lets the reader keep the exact release without re-deriving it
    if (have_prev) {
        o["prev_ch"].data = order[prev_idx].first;
        if (!order[prev_idx].second.empty()) {
            o["prev_ch_id"].data = order[prev_idx].second;
        }
    }
    if (have_next) {
        o["next_ch"].data = order[next_idx].first;
        if (!order[next_idx].second.empty()) {
            o["next_ch_id"].data = order[next_idx].second;
        }
    }
    return dump(out);
}
