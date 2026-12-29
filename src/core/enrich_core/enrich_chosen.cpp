#include "core/enrich_core/enrich.hpp"

namespace core::enrich {
namespace {

// Copy a member only when it is a string; lists must hold strings only.
const glz::generic* member(const glz::generic::object_t& o, const char* key) {
    const auto it = o.find(key);
    return it == o.end() ? nullptr : &it->second;
}

} // namespace

// Validate + normalize the POST chosen member into a compact JSON string.
// nullopt on any shape violation (caller returns 400). Exact key whitelist;
// artist/author accept String or List<String> and normalize to array.
std::optional<std::string> normalize_chosen(const glz::generic& ch) {
    if (!ch.is_object()) {
        return std::nullopt;
    }
    const auto& in = ch.get_object();
    static const char* allowed[] = {
        "title", "synopsis", "artist", "author", "cover", "tags_add", "tags_hidden", "related_add",
    };
    for (const auto& [k, v] : in) {
        bool ok = false;
        for (const char* a : allowed) {
            if (k == a) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            return std::nullopt;
        }
    }
    glz::generic out;
    auto& o = out.data.emplace<glz::generic::object_t>();
    for (const char* key : {"title", "synopsis", "cover"}) {
        if (const auto* m = member(in, key); m != nullptr && std::holds_alternative<std::string>(m->data)) {
            o[key] = *m;
        }
    }
    for (const char* key : {"artist", "author"}) {
        const auto* m = member(in, key);
        if (m == nullptr) {
            continue;
        }
        if (const auto* s = std::get_if<std::string>(&m->data)) {
            glz::generic one;
            auto& arr = one.data.emplace<glz::generic::array_t>();
            glz::generic v;
            v.data = *s;
            arr.push_back(std::move(v));
            o[key] = std::move(one);
        } else if (const auto* list = std::get_if<glz::generic::array_t>(&m->data)) {
            glz::generic arr_out;
            auto& arr = arr_out.data.emplace<glz::generic::array_t>();
            for (const auto& item : *list) {
                if (!std::holds_alternative<std::string>(item.data)) {
                    return std::nullopt;
                }
                arr.push_back(item);
            }
            o[key] = std::move(arr_out);
        } else {
            return std::nullopt;
        }
    }
    if (const auto* m = member(in, "related_add")) {
        const auto* arr = std::get_if<glz::generic::array_t>(&m->data);
        if (arr == nullptr) {
            return std::nullopt;
        }
        glz::generic out_arr;
        auto& rows = out_arr.data.emplace<glz::generic::array_t>();
        for (const auto& item : *arr) {
            if (!item.is_object()) {
                return std::nullopt;
            }
            const auto& row_in = item.get_object();
            // extra keys rejected; name/url required non-empty, id optional non-empty string
            for (const auto& [k, v] : row_in) {
                if (k != "name" && k != "url" && k != "id") {
                    return std::nullopt;
                }
            }
            if (row_in.find("name") == row_in.end() || row_in.find("url") == row_in.end()) {
                return std::nullopt;
            }
            glz::generic row;
            auto& row_out = row.data.emplace<glz::generic::object_t>();
            for (const char* key : {"name", "url", "id"}) {
                const auto* f = member(row_in, key);
                if (f == nullptr) {
                    continue;
                }
                const auto* s = std::get_if<std::string>(&f->data);
                if (s == nullptr || s->empty() || s->size() > 512) {
                    return std::nullopt;
                }
                row_out[key] = *f;
            }
            rows.push_back(std::move(row));
        }
        o["related_add"] = std::move(out_arr);
    }
    for (const char* key : {"tags_add", "tags_hidden"}) {
        const auto* m = member(in, key);
        if (m == nullptr) {
            continue;
        }
        const auto* list = std::get_if<glz::generic::array_t>(&m->data);
        if (list == nullptr) {
            return std::nullopt;
        }
        glz::generic arr_out;
        auto& arr = arr_out.data.emplace<glz::generic::array_t>();
        for (const auto& item : *list) {
            if (!std::holds_alternative<std::string>(item.data)) {
                return std::nullopt;
            }
            arr.push_back(item);
        }
        o[key] = std::move(arr_out);
    }
    auto written = glz::write_json(out);
    if (!written) {
        return std::nullopt;
    }
    return std::move(*written);
}

} // namespace core::enrich
