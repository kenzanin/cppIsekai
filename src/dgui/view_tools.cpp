#include "view_tools.hpp"
#include "ui_style.hpp"

#include <imgui.h>

#include <utility>

namespace dgui {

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
    const auto& manga = state.selected_manga;
    if (manga.plugin.empty() || manga.id.empty()) {
        ImGui::TextDisabled("Open a title from the Library first.");
        return;
    }
    ImGui::Text("From: %s / %s", manga.plugin.c_str(), manga.id.c_str());
    if (!status_msg_.empty()) {
        ImGui::TextColored(dgui::colors::kWarn, "%s", status_msg_.c_str());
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
