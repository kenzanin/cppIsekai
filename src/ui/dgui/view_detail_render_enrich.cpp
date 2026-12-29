#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::render_enrich_picker(AppState& state, const std::string& plugin, const std::string& manga_id,
                                      std::uint64_t active_gen, int enrich_kind, bool enrich_busy,
                                      const std::string& enrich_error, const std::vector<EnrichCandidate>& enrich_snap,
                                      const std::string& chosen_json_snap) {
    if (enrich_kind != 0) {
        bool open = true;
        if (focus_picker_) {
            ImGui::SetNextWindowFocus(); // a click on the Detail icon focuses Detail, not the picker
            focus_picker_ = false;
        }
        ImGui::SetNextWindowSize(ImVec2(900.0f, 640.0f), ImGuiCond_Appearing);
        if (ImGui::Begin(enrich_kind == 2 ? "Alt cover candidates" : "Alt detail candidates", &open,
                         ImGuiWindowFlags_NoCollapse)) {
            if (enrich_busy) {
                ImGui::TextDisabled("Fetching candidates from the enrichment sources...");
            }
            if (!enrich_error.empty()) {
                ImGui::TextColored(dgui::colors::kDanger, "%s", enrich_error.c_str());
            }
            const auto run_patch = [&](ChosenPatch patch, const char* what) {
                if (patch.fields.empty() && patch.lists.empty() && patch.remove.empty()) {
                    return;
                }
                apply_chosen(state.client, plugin, manga_id, std::move(patch), what, active_gen);
            };
            const ChosenNow now = parse_chosen(chosen_json_snap);
            const auto badge = [](const std::string& src) -> const char* {
                return src == "source" ? "SRC" : (src == "mangadex-enrichment" ? "MD" : "MU");
            };
            // Chip row wrapping: SameLine only when the chip still fits after the
            // previous item (the cursor already sits on the next row when queried).
            const auto same_line_if_fits = [](const std::string& label) {
                const ImGuiStyle& st = ImGui::GetStyle();
                const float w = ImGui::CalcTextSize(label.c_str()).x + st.FramePadding.x * 2.0f;
                if (ImGui::GetItemRectMax().x + st.ItemSpacing.x + w <= ImGui::GetWindowContentRegionMax().x +
                                                                       ImGui::GetWindowPos().x) {
                    ImGui::SameLine();
                }
            };

            if (enrich_kind == 2) {
                render_cover_candidates(state, manga_id, enrich_snap, run_patch, enrich_busy);
            } else {
                // Merged picker, same shape as the Web wizard: every source's
                // candidate is one chip; picking replaces the field, toggling a
                // name/tag unions it, clicking a selected chip drops the key.
                ImGui::BeginDisabled(enrich_busy);
                const auto titles = merged_titles(enrich_snap);
                if (!titles.empty()) {
                    ImGui::TextDisabled("TITLE");
                    for (std::size_t i = 0; i < titles.size(); ++i) {
                        const WizardTitle& t = titles[i];
                        ImGui::PushID(static_cast<int>(i));
                        const std::string label = (t.lang.empty() ? std::string{} : t.lang + " ") + t.title + " " +
                                                  badge(t.source);
                        if (i > 0) {
                            same_line_if_fits(label);
                        }
                        if (chip_button(label.c_str(), now.title == t.title)) {
                            ChosenPatch patch;
                            if (now.title == t.title) {
                                patch.remove.emplace_back("title");
                            } else {
                                patch.fields.emplace_back("title", t.title);
                            }
                            run_patch(std::move(patch), "title");
                        }
                        ImGui::PopID();
                    }
                }
                const auto synopses = merged_synopses(enrich_snap);
                for (std::size_t i = 0; i < synopses.size(); ++i) {
                    const WizardItem& s = synopses[i];
                    ImGui::PushID(static_cast<int>(1000 + i));
                    std::string label = "use synopsis ";
                    label += badge(s.source);
                    if (chip_button(label.c_str(), now.synopsis == s.text)) {
                        ChosenPatch patch;
                        if (now.synopsis == s.text) {
                            patch.remove.emplace_back("synopsis");
                        } else {
                            patch.fields.emplace_back("synopsis", s.text);
                        }
                        run_patch(std::move(patch), "synopsis");
                    }
                    ImGui::SameLine();
                    // One row per candidate like the Web wizard: long synopses are
                    // previewed, the full text is what gets stored on pick.
                    constexpr std::size_t kPreview = 160;
                    const std::string preview = s.text.size() > kPreview ? s.text.substr(0, kPreview) + "..." : s.text;
                    ImGui::TextWrapped("%s", preview.c_str());
                    ImGui::PopID();
                }
                const auto name_row = [&](const char* header, std::vector<WizardItem> items, const char* key,
                                          const std::vector<std::string>& selected) {
                    if (items.empty()) {
                        return;
                    }
                    ImGui::TextDisabled("%s", header);
                    ImGui::PushID(key); // rows restart at i=0: without this the author/artist/tag
                                        // chips share IDs with the title chips and clicks get eaten
                    for (std::size_t i = 0; i < items.size(); ++i) {
                        ImGui::PushID(static_cast<int>(i));
                        const bool on = std::find(selected.begin(), selected.end(), items[i].text) != selected.end();
                        const std::string label = items[i].text + " " + badge(items[i].source);
                        if (i > 0) {
                            same_line_if_fits(label);
                        }
                        if (chip_button(label.c_str(), on)) {
                            std::vector<std::string> next = selected;
                            if (on) {
                                next.erase(std::remove(next.begin(), next.end(), items[i].text), next.end());
                            } else {
                                next.push_back(items[i].text);
                            }
                            ChosenPatch patch;
                            if (next.empty()) {
                                patch.remove.emplace_back(key);
                            } else {
                                patch.lists.emplace_back(key, std::move(next));
                            }
                            run_patch(std::move(patch), key);
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                };
                name_row("AUTHORS", merged_names(enrich_snap, false, false), "author", now.author);
                name_row("ARTISTS", merged_names(enrich_snap, true, false), "artist", now.artist);
                name_row("TAGS", merged_names(enrich_snap, false, true), "tags_add", now.tags_add);
                ImGui::EndDisabled();
                // per-source errors only: covers keep their own grid above
                for (const auto& cand : enrich_snap) {
                    if (!cand.ok && cand.source != "source") {
                        ImGui::TextColored(dgui::colors::kDanger, "%s: %s", cand.name.c_str(), cand.error.c_str());
                    }
                }
            }
            ImGui::Separator();
            ImGui::BeginDisabled(enrich_busy);
            if (enrich_kind == 2 && ImGui::Button("Reset cover (back to the site's own)")) {
                reset_cover(state.client, plugin, manga_id, active_gen);
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
        if (!open) {
            enrich_kind_ = 0;
        }
    }
}

} // namespace dgui
