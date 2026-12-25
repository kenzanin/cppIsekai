#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::render_header_actions(AppState& state, const std::string& plugin, const std::string& manga_id,
                                       const std::string& display_title, const DetailMetadata& detail_snap,
                                       std::uint64_t active_gen, bool in_library, bool pinned, bool dimmed,
                                       bool is_loading, bool is_refreshing, bool is_exporting, bool is_removing,
                                       bool is_adding, bool is_migrating, bool is_pin_pending, bool is_dim_pending,
                                       const std::string& error, const std::string& status_msg) {
    (void)pinned;
    (void)is_pin_pending;
    // Top bar: back navigation left, icon-only actions right. The title is NOT repeated
    // here -- it already heads the metadata card below, and a long title pushed the
    // right-aligned action cluster into the buttons.
    // REQ-DGUI-29: back returns to whatever view opened Detail (Search keeps its
    // results, Library keeps its filters) instead of always assuming the grid.
    if (ImGui::Button(detail_back_label(state.detail_origin))) {
        state.active_view = state.detail_origin;
        return;
    }

    // REQ-DGUI-05: the replace control sits next to Back -- that is where the eye
    // already is after opening a candidate from the migrate search, and it keeps
    // the right cluster for the saved/unsaved row actions only.
    // REQ-DGUI-31: an already-saved candidate keeps its normal saved controls, so
    // the replace control is only for a candidate that is not in the library yet.
    const bool show_migrate_here = shows_migrate_here(state, in_library);
    if (show_migrate_here) {
        ImGui::SameLine();
        ImGui::BeginDisabled(is_migrating || is_loading);
        if (ImGui::Button(is_migrating ? "Migrating..." : "Migrate here")) {
            migrate_here(state);
            state.request_redraw = true; // the status line was already painted above
        }
        ImGui::EndDisabled();
    }

    // Right-aligned action cluster, computed from label widths so it stays on the
    // right edge regardless of the title length. The "|" separator before Remove
    // costs its own text width plus one item spacing -- miss that and Remove clips.
    // Migrate/Remove only exist for a saved row; an unsaved title gets one Add
    // control in their place rather than two icons whose tooltips say "save first".
    const float unsaved_w = (!in_library && !show_migrate_here)
                                ? ImGui::CalcTextSize("Add to Library").x +
                                      ImGui::GetStyle().ItemSpacing.x * 2.0f
                                : 0.0f;
    const float actions_w =
        in_library ? button_run_width({icons::kRefresh, icons::kDownload, icons::kEraser, icons::kEyeSlash,
                                       icons::kExchange, icons::kTrash}) +
                         ImGui::CalcTextSize("|").x + ImGui::GetStyle().ItemSpacing.x
                   : button_run_width({icons::kRefresh, icons::kDownload, icons::kEraser, icons::kEyeSlash}) +
                         unsaved_w;
    right_align(actions_w);

    ImGui::BeginDisabled(is_loading || is_refreshing || is_removing);
    if (icon_button(icons::kRefresh, is_refreshing ? "Refreshing..." : "Refresh from the source")) {
        refresh_manga(state.client, plugin, manga_id, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(is_exporting || is_removing);
    if (icon_button(icons::kDownload, is_exporting ? "Exporting..." : "Export the cached pages as CBZ")) {
        export_cbz(state.client, plugin, manga_id, {}, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!in_library || is_dim_pending);
    // Dim Cover: hides the cover image and paints the translucent black +
    // blur overlay. Persisted per-title (saved row kDim = status_flags bit6),
    // the same flag the web UI reads. Unsaved titles have no row -> no-op.
    if (icon_button(icons::kEyeSlash, !in_library ? "save to library to dim"
                                                   : (dimmed ? "Remove the dim cover overlay" : "Dim the cover"),
                    dimmed)) {
        set_dim(state.client, plugin, manga_id, !dimmed, active_gen);
        state.request_redraw = true; // off-screen POST lands later, flip the label now
    }
    ImGui::EndDisabled();

    if (in_library) {
        ImGui::SameLine();
        ImGui::BeginDisabled(is_removing || state.migrating());
        if (icon_button(icons::kExchange,
                        state.migrating() ? "A migration is already pending" : "Migrate: search the plugins for a replacement")) {
            state.start_migrate(plugin, manga_id, display_title);
            state.request_redraw = true;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kDanger);
        ImGui::BeginDisabled(is_removing);
        if (icon_button(icons::kTrash, is_removing ? "Removing..." : "Remove this title from the library")) {
            remove_manga(state.client, plugin, manga_id, active_gen);
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
    } else if (!show_migrate_here) { // a candidate's Migrate here lives beside Back
        ImGui::SameLine();
        ImGui::BeginDisabled(is_adding || is_loading);
        if (ImGui::Button(is_adding ? "Adding..." : "Add to Library")) {
            add_to_library(state.client, plugin, manga_id, display_title, detail_snap.cover, active_gen);
            state.request_redraw = true; // the status line was already painted above
        }
        ImGui::EndDisabled();
    }

    if (is_loading) {
        ImGui::SameLine();
        ImGui::TextDisabled("Loading...");
    }

    if (!error.empty()) {
        ImGui::TextColored(dgui::colors::kDanger, "%s", error.c_str());
    } else if (!status_msg.empty()) {
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "%s", status_msg.c_str());
    }

    ImGui::Separator();
}

} // namespace dgui
