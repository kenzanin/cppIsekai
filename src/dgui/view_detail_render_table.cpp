#include "view_detail_internal.hpp"

namespace dgui {

bool DetailView::render_chapter_filter(const std::vector<ChapterItem>& chapters_snap, bool is_loading,
                                       const std::string& error, std::vector<const ChapterItem*>& visible) {
    // Chapter filter bar
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##ch_filter", "Filter chapters...", filter_buf_, sizeof(filter_buf_));
    ImGui::SameLine();
    ImGui::Checkbox("Hide Read", &hide_read_);
    ImGui::SameLine();
    if (ImGui::Button(sort_desc_ ? "Sort: Descending" : "Sort: Ascending")) {
        sort_desc_ = !sort_desc_;
    }

    visible.reserve(chapters_snap.size());
    const std::string_view filter(filter_buf_);
    for (const auto& ch : chapters_snap) {
        if (hide_read_ && ch.is_read) {
            continue;
        }
        if (!contains_icase(ch.title, filter) && !contains_icase(ch.number_text, filter)) {
            continue;
        }
        visible.push_back(&ch);
    }

    std::stable_sort(visible.begin(), visible.end(), [this](const ChapterItem* a, const ChapterItem* b) {
        return sort_desc_ ? (a->number > b->number) : (a->number < b->number);
    });

    ImGui::SameLine();
    ImGui::TextDisabled("%zu / %zu chapters", visible.size(), chapters_snap.size());

    if (visible.empty()) {
        if (!is_loading && error.empty()) {
            ImGui::TextDisabled(chapters_snap.empty() ? "No chapters found." : "No chapters match the current filter.");
        }
        return true;
    }
    return false;
}

void DetailView::render_chapter_table(AppState& state, const std::string& plugin, const std::string& manga_id,
                                      const std::string& display_title, const DetailMetadata& detail_snap,
                                      const std::vector<const ChapterItem*>& visible, std::uint64_t active_gen,
                                      bool is_bulk_pending, bool is_exporting, const std::string& exporting_chapter) {
    // Chapter table: number + title are the read shortcuts; read/skip are
    // toggle icons; CBZ exports the single chapter once fully cached.
    const ChapterItem* open_chapter = nullptr;
    constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    if (ImGui::BeginTable("ChaptersTable", static_cast<int>(detail::kChapterColumns.size()), kTableFlags,
                          ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const auto& col : detail::kChapterColumns) {
            ImGui::TableSetupColumn(col.label, col.width > 0.0f ? ImGuiTableColumnFlags_WidthFixed
                                                               : ImGuiTableColumnFlags_WidthStretch,
                                    col.width);
        }
        ImGui::TableHeadersRow();

        for (std::size_t idx = 0; idx < visible.size(); ++idx) {
            const ChapterItem& ch = *visible[idx];
            ImGui::TableNextRow();
            ImGui::PushID(ch.id.c_str());
            const bool row_busy = ch.action_pending || is_bulk_pending;

            // Skip rides beside the number: it describes the chapter, so it belongs
            // where the eye lands first, not at the far right of the row.
            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kSkip));
            ImGui::BeginDisabled(row_busy || detail_snap.is_novel);
            bool skip_checked = ch.is_skipped;
            if (ImGui::Checkbox("##skip", &skip_checked)) {
                toggle_skip(state.client, plugin, manga_id, ch.id, skip_checked, active_gen);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(ch.is_skipped ? "Unskip chapter" : "Skip chapter");
            }
            ImGui::EndDisabled();

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kNumber));
            if (ImGui::Selectable(ch.number_text.c_str(), false, ImGuiSelectableFlags_DontClosePopups,
                                  ImVec2(0.0f, 0.0f)) &&
                !detail_snap.is_novel) {
                open_chapter = &ch;
            }
            if (ImGui::IsItemHovered() && !detail_snap.is_novel) {
                ImGui::SetTooltip("Read chapter %s", ch.number_text.c_str());
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kTitle));
            if (ImGui::Selectable(ch.title.c_str(), false, ImGuiSelectableFlags_DontClosePopups,
                                  ImVec2(0.0f, 0.0f)) &&
                !detail_snap.is_novel) {
                open_chapter = &ch;
            }
            if (ImGui::IsItemHovered() && !detail_snap.is_novel) {
                ImGui::SetTooltip("Read chapter %s", ch.number_text.c_str());
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kDate));
            ImGui::TextDisabled("%s", ch.date_text.empty() ? "-" : ch.date_text.c_str());

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kPages));
            if (ch.total_pages > 0) {
                ImGui::Text("%d/%d", ch.read_pages, ch.total_pages);
            } else if (ch.read_pages > 0) {
                ImGui::Text("p.%d", ch.read_pages);
            } else {
                ImGui::TextDisabled("-");
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kCached));
            if (ch.cached_pages > 0) {
                ImGui::Text("%d", ch.cached_pages);
            } else {
                ImGui::TextDisabled("-");
            }

            // Toggle icons: checkbox is the whole control (no label text).
            ImGui::BeginDisabled(row_busy || detail_snap.is_novel);
            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kRead));
            bool read_checked = ch.is_read;
            if (ImGui::Checkbox("##done", &read_checked)) {
                toggle_read(state.client, plugin, manga_id, ch.id, read_checked, active_gen);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(ch.is_read ? "Mark unread" : "Mark read");
            }
            ImGui::EndDisabled();

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kCbz));
            const std::string ch_slug = chapter_dir_slug(ch.number, ch.id);
            const bool ready = chapter_cbz_ready(ch);
            ImGui::BeginDisabled(!ready || is_exporting);
            const bool this_exporting = is_exporting && exporting_chapter == ch_slug;
            if (ImGui::SmallButton(this_exporting ? "..." : "cbz")) {
                export_cbz(state.client, plugin, manga_id, ch_slug, active_gen);
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (!ready) {
                    ImGui::SetTooltip("Chapter not fully cached yet");
                } else {
                    ImGui::SetTooltip("Export cached chapter as %s.cbz", ch_slug.c_str());
                }
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    if (open_chapter != nullptr) {
        state.open_reader(plugin, manga_id, open_chapter->number, open_chapter->id, display_title);
    }
}

} // namespace dgui
