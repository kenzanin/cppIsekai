#pragma once

#include "view_detail_enrich_data.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace dgui {

/**
 * \brief Merge every source's alt titles (main title included) in source order, normalized dedupe.
 */
[[nodiscard]] inline std::vector<WizardTitle> merged_titles(const std::vector<EnrichCandidate>& cands) {
    std::vector<WizardTitle> out;
    std::vector<std::string> seen;
    const auto push = [&out, &seen](const std::string& raw, const std::string& lang, bool main,
                                    const std::string& source) {
        const std::string key = wizard_key(raw);
        if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) {
            return;
        }
        seen.push_back(key);
        out.push_back(WizardTitle{raw, lang, source, main});
    };
    for (const auto& cand : cands) {
        if (!cand.ok) {
            continue;
        }
        if (!cand.title.empty()) {
            push(cand.title, {}, true, cand.source);
        }
        for (const auto& alt : cand.alt_titles) {
            push(alt.title, alt.lang, alt.main, cand.source);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const WizardTitle& a, const WizardTitle& b) {
        return a.main && !b.main;
    });
    return out;
}

/**
 * \brief Merge one name list field across sources, normalized dedupe, source order kept.
 */
[[nodiscard]] inline std::vector<WizardItem> merged_names(const std::vector<EnrichCandidate>& cands, bool artists,
                                                          bool tags) {
    std::vector<WizardItem> out;
    std::vector<std::string> seen;
    for (const auto& cand : cands) {
        if (!cand.ok) {
            continue;
        }
        const auto& list = tags ? cand.tags : (artists ? cand.artists : cand.authors);
        for (const auto& name : list) {
            const std::string key = wizard_key(name);
            if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) {
                continue;
            }
            seen.push_back(key);
            out.push_back(WizardItem{name, cand.source});
        }
    }
    return out;
}

/**
 * \brief Every distinct synopsis text across sources, source order kept.
 */
[[nodiscard]] inline std::vector<WizardItem> merged_synopses(const std::vector<EnrichCandidate>& cands) {
    std::vector<WizardItem> out;
    std::vector<std::string> seen;
    for (const auto& cand : cands) {
        if (!cand.ok || cand.synopsis.empty()) {
            continue;
        }
        const std::string key = wizard_key(cand.synopsis);
        if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
            continue;
        }
        seen.push_back(key);
        out.push_back(WizardItem{cand.synopsis, cand.source});
    }
    return out;
}

} // namespace dgui
