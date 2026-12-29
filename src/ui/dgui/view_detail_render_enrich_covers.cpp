#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::render_cover_candidates(AppState& state, const std::string& manga_id,
                                         const std::vector<EnrichCandidate>& enrich_snap,
                                         const std::function<void(ChosenPatch, const char*)>& run_patch,
                                         bool enrich_busy) {
            // Covers stay grouped per source (each source's grid is its own
                // referer); picking one POSTs the url exactly as before.
                for (std::size_t ci = 0; ci < enrich_snap.size(); ++ci) {
                    const EnrichCandidate& cand = enrich_snap[ci];
                    ImGui::PushID(static_cast<int>(ci));
                    ImGui::Separator();
                    ImGui::Text("%s%s", cand.name.c_str(), cand.cached ? "  (cached)" : "");
                    if (!cand.ok) {
                        ImGui::TextColored(dgui::colors::kDanger, "%s", cand.error.c_str());
                        ImGui::PopID();
                        continue;
                    }
                    ImGui::BeginDisabled(enrich_busy);
                    constexpr float kThumbW = 96.0f;
                    constexpr float kThumbH = 140.0f;
                    for (std::size_t k = 0; k < cand.covers.size(); ++k) {
                        if (k % 6 != 0) {
                            ImGui::SameLine();
                        }
                        ImGui::PushID(static_cast<int>(k));
                        const std::string path = cover_cache_path(cand.covers[k], cand.source, manga_id);
                        const Texture tex = state.textures.get(path);
                        const ImVec2 top_left = ImGui::GetCursorScreenPos();
                        const bool clicked = ImGui::InvisibleButton("##cover", ImVec2(kThumbW, kThumbH));
                        ImDrawList* draw = ImGui::GetWindowDrawList();
                        const ImVec2 bottom_right(top_left.x + kThumbW, top_left.y + kThumbH);
                        if (tex.valid()) {
                            const float sx = kThumbW / static_cast<float>(tex.width);
                            const float sy = kThumbH / static_cast<float>(tex.height);
                            const float scale = std::min(sx, sy);
                            const float draw_w = static_cast<float>(tex.width) * scale;
                            const float draw_h = static_cast<float>(tex.height) * scale;
                            const ImVec2 img_min(top_left.x + (kThumbW - draw_w) * 0.5f,
                                                 top_left.y + (kThumbH - draw_h) * 0.5f);
                            draw->AddImage(static_cast<ImTextureID>(tex.id), img_min,
                                           ImVec2(img_min.x + draw_w, img_min.y + draw_h));
                        } else {
                            draw->AddRectFilled(top_left, bottom_right, IM_COL32(28, 28, 34, 255), 4.0f);
                            const char* status = state.textures.is_failed(path) ? "broken" : "loading";
                            const ImVec2 ts = ImGui::CalcTextSize(status);
                            draw->AddText(ImVec2(top_left.x + (kThumbW - ts.x) * 0.5f,
                                                 top_left.y + (kThumbH - ts.y) * 0.5f),
                                          IM_COL32(140, 140, 155, 255), status);
                        }
                        if (ImGui::IsItemHovered()) {
                            draw->AddRect(top_left, bottom_right, IM_COL32(96, 184, 128, 255), 4.0f, 0, 2.0f);
                        }
                        if (clicked) {
                            ChosenPatch patch;
                            patch.fields.emplace_back("cover", cand.covers[k]);
                            run_patch(std::move(patch), "cover");
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
}

} // namespace dgui
