#include "view_tools.hpp"

#include "view_detail.hpp"

#include <imgui.h>

#include <utility>

namespace dgui {

namespace {

std::string candidate_label(const EnrichCandidate& c) {
    if (!c.ok) {
        return c.source + ": " + (c.error.empty() ? "failed" : c.error);
    }
    if (!c.covers.empty()) {
        return c.source + ": " + std::to_string(c.covers.size()) + " covers";
    }
    return c.source + ": " + (c.title.empty() ? "metadata" : c.title);
}

} // namespace

void EnrichmentView::fetch_sources(AppState& state) {
    if (busy_) {
        return;
    }
    busy_ = true;
    state.worker.post([this, &state] {
        const auto res = state.client.get("/api/enrichment");
        std::string err;
        std::vector<EnrichSource> parsed;
        if (!res.ok() || !parse_enrich_sources(res.body, parsed, err)) {
            status_msg_ = err.empty() ? "Failed to load enrichment sources" : err;
        } else {
            sources_ = std::move(parsed);
            loaded_ = true;
            status_msg_.clear();
        }
        busy_ = false;
        state.request_redraw = true;
    });
}

void EnrichmentView::fetch_candidates(AppState& state, const SelectedManga& manga) {
    if (busy_ || sources_.empty() || manga.plugin.empty() || manga.id.empty()) {
        return;
    }
    const int index = selected_source_;
    if (index < 0 || index >= static_cast<int>(sources_.size())) {
        return;
    }
    const std::string source = sources_[static_cast<std::size_t>(index)].id;
    busy_ = true;
    state.worker.post([this, &state, source, manga] {
        std::vector<std::string> labels;
        const std::string query = "?plugin=" + url_encode(manga.plugin) + "&slug=" + url_encode(manga.id);
        for (const char* kind : {"detail", "covers"}) {
            const auto res = state.client.get("/api/enrichment/" + source + "/" + kind + query);
            EnrichCandidate c;
            std::string err;
            if (!parse_enrichment_candidate(res.body, source, source, std::string(kind) == "covers", c, err)) {
                labels.push_back(std::string(kind) + ": " + (err.empty() ? "failed" : err));
                continue;
            }
            labels.push_back(std::string(kind) + " " + candidate_label(c));
        }
        candidate_text_ = std::move(labels);
        status_msg_.clear();
        busy_ = false;
        state.request_redraw = true;
    });
}

void EnrichmentView::reset(AppState& state, const SelectedManga& manga, const std::string& mode) {
    if (busy_) {
        return;
    }
    busy_ = true;
    state.worker.post([this, &state, manga, mode] {
        const auto res = state.client.post_json("/api/enrichment/reset", enrich_reset_body(manga.plugin, manga.id, mode));
        status_msg_ = res.ok() ? "Enrichment reset" : "Reset failed";
        busy_ = false;
        state.request_redraw = true;
    });
}

void EnrichmentView::render(AppState& state) {
    if (!loaded_ && !busy_) {
        fetch_sources(state);
    }
    ImGui::Text("Enrichment");
    const auto& manga = state.selected_manga;
    if (manga.plugin.empty() || manga.id.empty()) {
        ImGui::TextDisabled("Open a title from the Library first.");
        return;
    }
    ImGui::Text("%s - %s", manga.plugin.c_str(), manga.title.c_str());
    if (!status_msg_.empty()) {
        ImGui::TextColored(ImVec4(0.85f, 0.8f, 0.35f, 1.0f), "%s", status_msg_.c_str());
    }
    if (busy_) {
        ImGui::TextDisabled("Working...");
    }
    if (sources_.empty()) {
        return;
    }
    std::vector<const char*> names;
    names.reserve(sources_.size());
    for (const auto& s : sources_) {
        names.push_back(s.name.c_str());
    }
    ImGui::Combo("Source", &selected_source_, names.data(), static_cast<int>(names.size()));
    if (ImGui::Button("Fetch candidates")) {
        fetch_candidates(state, manga);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset detail")) {
        reset(state, manga, "detail");
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset cover")) {
        reset(state, manga, "cover");
    }
    ImGui::Separator();
    for (const auto& label : candidate_text_) {
        ImGui::BulletText("%s", label.c_str());
    }
    ImGui::TextDisabled("Apply a specific field from the Detail view's Alt Detail / Alt Cover buttons.");
}

void MigrateView::fetch_plugins(AppState& state) {
    if (busy_) {
        return;
    }
    busy_ = true;
    state.worker.post([this, &state] {
        const auto res = state.client.get("/api/plugins");
        std::string err;
        std::vector<MigratePlugin> parsed;
        if (!res.ok() || !parse_migrate_plugins(res.body, parsed, err)) {
            status_msg_ = err.empty() ? "Failed to load plugins" : err;
        } else {
            plugins_ = std::move(parsed);
            loaded_ = true;
            status_msg_.clear();
        }
        busy_ = false;
        state.request_redraw = true;
    });
}

void MigrateView::submit(AppState& state, const SelectedManga& manga) {
    if (busy_ || selected_plugin_ < 0 || selected_plugin_ >= static_cast<int>(plugins_.size())) {
        return;
    }
    const std::string target = plugins_[static_cast<std::size_t>(selected_plugin_)].key;
    const std::string slug(slug_buf_);
    if (target.empty() || slug.empty()) {
        status_msg_ = "Choose a target plugin and enter its slug";
        return;
    }
    busy_ = true;
    state.worker.post([this, &state, manga, target, slug] {
        const auto body = migrate_request_body(manga.plugin, manga.id, target, slug);
        const auto res = state.client.post_json("/api/migrate", body);
        status_msg_ = res.ok() ? "Migrated; library refreshed" : "Migration failed";
        if (res.ok()) {
            state.library_dirty = true;
            state.request_redraw = true;
        }
        busy_ = false;
        state.request_redraw = true;
    });
}

void MigrateView::render(AppState& state) {
    if (!loaded_ && !busy_) {
        fetch_plugins(state);
    }
    ImGui::Text("Migrate");
    const auto& manga = state.selected_manga;
    if (manga.plugin.empty() || manga.id.empty()) {
        ImGui::TextDisabled("Open a title from the Library first.");
        return;
    }
    ImGui::Text("From: %s / %s", manga.plugin.c_str(), manga.id.c_str());
    if (!status_msg_.empty()) {
        ImGui::TextColored(ImVec4(0.85f, 0.8f, 0.35f, 1.0f), "%s", status_msg_.c_str());
    }
    if (busy_) {
        ImGui::TextDisabled("Working...");
    }
    if (plugins_.empty()) {
        return;
    }
    std::vector<const char*> names;
    names.reserve(plugins_.size());
    for (const auto& p : plugins_) {
        names.push_back(p.name.c_str());
    }
    ImGui::Combo("Target plugin", &selected_plugin_, names.data(), static_cast<int>(names.size()));
    ImGui::InputText("Target slug", slug_buf_, sizeof(slug_buf_));
    if (ImGui::Button("Migrate")) {
        submit(state, manga);
    }
}

} // namespace dgui
