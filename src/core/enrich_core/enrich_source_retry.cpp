#include "core/enrich_core/enrich_source.hpp"
#include "core/stale.hpp"

#include "core/title/title_state.hpp"

#include <algorithm>

namespace core::enrich {

// GET /api/enrichment/<id>/<detail|covers>?plugin=&slug=&force=0|1
/** \brief Titles to retry with when the library name finds nothing upstream:
 *  the scraper detail envelope's own title/name, then every title a previous
 *  enrichment match recorded (with its alt titles). Order is best-first and
 *  deduped against \p first; bounded so one bad name costs a few calls, not a
 *  crawl. (library-ownership follow-up: the 5-cover report was a stale stored
 *  candidate whose refetch could never match the library's spelling.) */
std::vector<std::string> retry_titles(Store& store, const std::optional<Store::TitleMetaRow>& title_meta,
                                     const std::string& plugin, const std::string& slug, const std::string& first) {
    std::vector<std::string> out;
    const auto push = [&](const std::string& t) {
        if (!t.empty() && t != first && std::ranges::find(out, t) == out.end() && out.size() < 4) {
            out.push_back(t);
        }
    };
    if (title_meta.has_value()) {
        glz::generic fetched;
        if (!glz::read_json(fetched, title_meta->fetched) && fetched.is_array()) {
            for (const auto& entry : fetched.get_array()) {
                if (!entry.is_object()) {
                    continue;
                }
                const auto& d = entry.get_object().find("data");
                if (d == entry.get_object().end() || !d->second.is_object()) {
                    continue;
                }
                const auto& data = d->second.get_object();
                if (const auto* t = data.find("title"); t != data.end()) {
                    if (const auto* s = std::get_if<std::string>(&t->second.data)) {
                        push(*s);
                    }
                }
                if (const auto* t = data.find("name"); t != data.end()) {
                    if (const auto* s = std::get_if<std::string>(&t->second.data)) {
                        push(*s);
                    }
                }
                if (const auto* a = data.find("alt_titles"); a != data.end() && a->second.is_array()) {
                    for (const auto& el : a->second.get_array()) {
                        if (const auto* s = std::get_if<std::string>(&el.data)) {
                            push(*s);
                        } else if (el.is_object()) {
                            if (const auto* t = el.get_object().find("title"); t != el.get_object().end()) {
                                if (const auto* s = std::get_if<std::string>(&t->second.data)) {
                                    push(*s);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // Scraper's own detail envelope last: it is what the source site calls the
    // work, which is usually the spelling the aggregators index too.
    glz::generic p;
    auto& pobj = p.data.emplace<glz::generic::object_t>();
    pobj["id"].data = slug;
    if (const auto row = store.api_cache_get(plugin, stale_key(plugin, "detail", glz::write_json(p).value_or(std::string{})));
        row.has_value()) {
        if (const auto obj = core::title::detail::envelope_object(row->payload)) {
            push(core::title::detail::envelope_str(*obj, "title"));
            push(core::title::detail::envelope_str(*obj, "name"));
        }
    }
    return out;
}

} // namespace core::enrich
