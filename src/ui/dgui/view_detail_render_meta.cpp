#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::render_metadata_card(AppState& state, const std::string& plugin, const std::string& manga_id,
                                      const std::string& display_title, const DetailMetadata& detail_snap,
                                      const std::vector<ChapterItem>& chapters_snap, std::uint64_t active_gen,
                                      bool is_loading, bool is_bulk_pending, bool is_pin_pending, bool pinned,
                                      bool in_library, bool dimmed, int enrich_kind, bool enrich_busy) {
    const ChapterItem* first_ch = dgui::first_chapter(chapters_snap);

    // Cover + Metadata card
    constexpr float kCoverW = 200.0f;
    constexpr float kCoverH = 284.0f;
    ImGui::BeginChild("DetailHeader", ImVec2(0.0f, kCoverH + 16.0f), false);

    render_cover_box(state.textures, detail_snap.cover_path, ImVec2(kCoverW, kCoverH), "No Cover", dimmed);
    ImGui::SameLine();

    ImGui::BeginChild("DetailMeta", ImVec2(0.0f, kCoverH), false);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
    ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kText);
    // Wrap: a 108-char title used to run off the card's right edge mid-word.
    ImGui::TextWrapped("%s", display_title.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();

    // Meta as chips: plugin / status / cached -- the Web detail shows these as
    // separate tinted pills, not one "Plugin: x | Status: y" sentence.
    const auto meta_chip = [](const char* label, ImVec4 tint) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(tint.x, tint.y, tint.z, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text, tint);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(tint.x, tint.y, tint.z, 0.45f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f));
        ImGui::TextUnformatted(label);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
    };
    meta_chip(plugin.c_str(), dgui::colors::kTextDim);
    ImGui::SameLine();
    meta_chip(detail_snap.status.empty() ? "unknown" : detail_snap.status.c_str(), dgui::colors::kAccent);
    if (detail_snap.cached) {
        ImGui::SameLine();
        meta_chip("cached", dgui::colors::kTextFaint);
    }
    // ImGui renders text as vertices, so nothing on this page is selectable; the
    // title gets an explicit button instead of a read-only field that would draw
    // an input frame over a heading.
    // ponytail: whole title only. Add drag-selection (ImGui's selectable-text
    // demo) when a view actually needs to copy part of a string.
    // +one ItemSpacing: button_run_width drops the trailing gap that right_align
    // re-adds via SameLine, which pushed the frame past the child's right edge.
    right_align(button_run_width({"Copy title"}) + ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button("Copy title")) {
        ImGui::SetClipboardText(display_title.c_str());
        status_msg_ = "Title copied to clipboard";
        state.request_redraw = true; // the message paints above the header, already drawn this frame
    }

    if (!detail_snap.authors.empty()) {
        ImGui::TextDisabled("Author: %s", detail_snap.authors.c_str());
    }
    if (!detail_snap.artists.empty() && detail_snap.artists != detail_snap.authors) {
        ImGui::TextDisabled("Artist: %s", detail_snap.artists.c_str());
    }
    if (!detail_snap.release_at.empty()) {
        ImGui::TextDisabled("Updated: %s", detail_snap.release_at.c_str());
    }
    if (!detail_snap.tags.empty()) {
        ImGui::TextDisabled("Tags: %s", detail_snap.tags.c_str());
    }

    ImGui::Separator();
    const float action_bar_h = ImGui::GetFrameHeightWithSpacing() + 8.0f;
    const float syn_avail_h = std::max(48.0f, ImGui::GetContentRegionAvail().y - action_bar_h);
    ImGui::BeginChild("DetailSynopsis", ImVec2(0.0f, syn_avail_h), false);
    if (!detail_snap.synopsis.empty()) {
        ImGui::TextWrapped("%s", detail_snap.synopsis.c_str());
    } else if (!is_loading) {
        ImGui::TextDisabled("No synopsis available.");
    }
    ImGui::EndChild();

    // Primary read action: resume the stored position when it maps to a loaded
    // chapter, otherwise start at the first chapter (Web parity).
    const ChapterItem* resume_ch = nullptr;
    if (detail_snap.has_position) {
        for (const auto& ch : chapters_snap) {
            if (std::fabs(ch.number - detail_snap.pos_ch) < 1e-4) {
                resume_ch = &ch;
                break;
            }
        }
    }
    const ChapterItem* primary_ch = resume_ch != nullptr ? resume_ch : first_ch;
    std::string primary_label = resume_ch != nullptr ? "Continue Read" : "Start Read";
    if (primary_ch != nullptr) {
        primary_label += " (Ch. " + primary_ch->number_text + ")";
        // The page is the part the reader actually resumes at; without it the
        // tooltip claims a chapter but not where inside it.
        if (resume_ch != nullptr && detail_snap.pos_page > 0) {
            primary_label += " p." + std::to_string(detail_snap.pos_page);
        }
    }
    // Primary action row: icon-only like the Web detail, full text in the tooltip.
    // A separator keeps "Mark All Read / Clear Read" visually apart from the read
    // action so the destructive Clear Read is not adjacent to Start Read.
    ImGui::BeginDisabled(primary_ch == nullptr || detail_snap.is_novel);
    if (icon_button(icons::kPlay, primary_label.c_str())) {
        state.open_reader(plugin, manga_id, primary_ch->number, primary_ch->id, display_title);
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::EndChild();
        return;
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    ImGui::BeginDisabled(chapters_snap.empty() || is_bulk_pending);
    if (icon_button(icons::kCheckSquare, "Mark all chapters read")) {
        set_all_read(state.client, plugin, manga_id, true, active_gen);
    }
    ImGui::SameLine();
    if (icon_button(icons::kMinusSquare, "Clear read flags on every chapter")) {
        set_all_read(state.client, plugin, manga_id, false, active_gen);
    }
    ImGui::EndDisabled();

    // library-pin: pin lives here, not on the library cards (a card is a read
    // shortcut); only a saved title can be pinned.
    ImGui::SameLine();
    const bool pin_busy = is_pin_pending;
    ImGui::BeginDisabled(!in_library || pin_busy);
    if (icon_button(icons::kPin, !in_library ? "save to library to pin" : (pinned ? "Unpin this title" : "Pin this title"), pinned)) {
        set_pinned(state.client, plugin, manga_id, !pinned, active_gen);
    }
    ImGui::EndDisabled();

    // Alt detail / alt cover: candidates come from the enrichment plugins
    // (same endpoints the Web detail wizards call); only saved titles enrich.
    ImGui::SameLine();
    ImGui::BeginDisabled(!in_library || enrich_busy);
    if (icon_button(icons::kPencil, !in_library ? "save to library to enrich"
                                               : "Alt detail: enrich title, synopsis, authors, artists, tags",
                    enrich_kind == 1)) {
        open_enrich(state.client, plugin, manga_id, 1, active_gen);
    }
    ImGui::SameLine();
    if (icon_button(icons::kPicture, !in_library ? "save to library to enrich" : "Alt cover: candidate covers",
                    enrich_kind == 2)) {
        open_enrich(state.client, plugin, manga_id, 2, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::EndChild();
    ImGui::EndChild();
}

} // namespace dgui
