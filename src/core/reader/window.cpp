#include "core/reader/window.hpp"

#include <algorithm>
#include <optional>

namespace reader {

std::vector<WindowPart> window_parts(const std::vector<Chapter>& chapters, const PagesOf& pages_of, const Position& pos,
                                     const Skipped& skipped, const std::size_t limit) {
    std::vector<WindowPart> parts;
    if (!pages_of) {
        return parts;
    }

    std::vector<Chapter> ordered = chapters; // never trust the caller's order
    // tie-break equal numbers by id: same canonical order as pages_api, so the
    // prefetch window walks `_24a` then `_24b` like the reader does.
    std::ranges::stable_sort(ordered, [](const Chapter& a, const Chapter& b) {
        if (a.number != b.number) {
            return a.number < b.number;
        }
        return a.id < b.id;
    });

    std::size_t at = ordered.size(); // past-the-end: position chapter unknown -> empty window
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        if (ordered[i].id == pos.chapter_id) {
            at = i;
            break;
        }
    }

    // One chapter NUMBER is one chapter, however many releases carry it. A title
    // that publishes ch5 twice (multi-language, re-upload) must not spend the
    // window on the sibling release: reading release A's last page would fill the
    // budget with release B of ch5 and never reach ch6. Seed with the anchor's
    // number, then skip any later chapter repeating it.
    std::optional<double> taken;
    if (at < ordered.size()) {
        taken = ordered[at].number;
    }

    std::size_t total = 0;
    for (std::size_t i = at; i < ordered.size() && total < limit; ++i) {
        const Chapter& ch = ordered[i];
        if (taken && ch.number == *taken && i != at) {
            continue; // a later release of a number already consumed
        }
        const auto flag = skipped.find(ch.id);
        if (flag != skipped.end() && flag->second) {
            continue; // skipped: no pages, keep walking
        }
        if (!taken) {
            taken = ch.number;
        }

        const std::vector<std::string> pages = pages_of(ch.id);
        // No page list at all (upstream down / plugin timeout): stop instead of
        // walking every later chapter, each with its own slow plugin call.
        if (pages.empty()) {
            break;
        }
        // the position chapter contributes only pages after the current one
        const std::size_t begin = (i == at && pos.page > 0) ? std::min<std::size_t>(pos.page, pages.size()) : 0;
        if (begin >= pages.size()) {
            continue;
        }
        WindowPart part{.chapter_id = ch.id, .number = ch.number, .first_page = static_cast<int>(begin) + 1, .urls = {}};
        for (std::size_t p = begin; p < pages.size() && total < limit; ++p) {
            part.urls.push_back(pages[p]);
            ++total;
        }
        parts.push_back(std::move(part));
    }
    return parts;
}

std::vector<std::string> next_window(const std::vector<Chapter>& chapters, const PagesOf& pages_of, const Position& pos,
                                     const Skipped& skipped, const std::size_t limit) {
    std::vector<std::string> out;
    for (const auto& part : window_parts(chapters, pages_of, pos, skipped, limit)) {
        out.insert(out.end(), part.urls.begin(), part.urls.end());
    }
    return out;
}

} // namespace reader
