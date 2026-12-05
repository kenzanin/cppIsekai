#include "view_admin.hpp"

#include <imgui.h>

#include <cstdio>
#include <cstring>

namespace dgui {

void PluginsView::fetch_plugins(AppState& state) {
    if (loading_) {
        return;
    }
    loading_ = true;
    state.worker.run([this, &state] {
        auto res = state.client.get("/api/plugins");
        if (!res.ok()) {
            status_msg_ = "Failed to fetch plugins (HTTP " + std::to_string(res.status) + ")";
            loading_ = false;
            return;
        }
        glz::generic root;
        if (glz::read_json(root, res.body)) {
            status_msg_ = "Invalid JSON from /api/plugins";
            loading_ = false;
            return;
        }
        std::vector<PluginEntry> parsed;
        if (root.is_array()) {
            for (const auto& item : root.get_array()) {
                PluginEntry e;
                e.id = static_cast<int>(json_double(item, "id", 0));
                e.name = json_str(item, "name");
                e.runtime = json_str(item, "runtime");
                e.enabled = json_bool(item, "enabled", false);
                parsed.push_back(std::move(e));
            }
        }
        plugins_ = std::move(parsed);
        loaded_ = true;
        loading_ = false;
        status_msg_.clear();
    });
}

void PluginsView::render(AppState& state) {
    if (!loaded_ && !loading_) {
        fetch_plugins(state);
    }

    ImGui::Text("Plugins");
    ImGui::SameLine();
    if (ImGui::Button("Reload All")) {
        state.worker.run([this, &state] {
            auto res = state.client.post_json("/plugins/reload", "{}");
            status_msg_ = res.ok() ? "Plugins reloaded" : "Reload failed";
            loading_ = false;
            loaded_ = false;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Cache")) {
        state.worker.run([this, &state] {
            auto res = state.client.post_json("/plugins/cache-clear", "{}");
            status_msg_ = res.ok() ? "Plugin cache cleared" : "Clear cache failed";
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
        fetch_plugins(state);
    }

    if (!status_msg_.empty()) {
        ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.3f, 1.0f), "%s", status_msg_.c_str());
    }
    ImGui::Separator();

    if (ImGui::BeginTable("PluginsTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Plugin");
        ImGui::TableSetupColumn("Runtime");
        ImGui::TableSetupColumn("Status");
        ImGui::TableSetupColumn("Action");
        ImGui::TableHeadersRow();

        for (const auto& p : plugins_) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(p.name.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(p.runtime.empty() ? "lua" : p.runtime.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(p.enabled ? "Enabled" : "Disabled");
            ImGui::TableSetColumnIndex(3);
            ImGui::PushID(p.id);
            if (ImGui::Button(p.enabled ? "Disable" : "Enable")) {
                int pid = p.id;
                bool next = !p.enabled;
                state.worker.run([this, &state, pid, next] {
                    std::string body = std::string("{\"enabled\":") + (next ? "true" : "false") + "}";
                    state.client.post_json("/plugin/" + std::to_string(pid) + "/enabled", body);
                    loaded_ = false;
                });
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void SettingsView::render(AppState& state) {
    if (!url_init_) {
        std::snprintf(url_buf_, sizeof(url_buf_), "%s", state.client.base_url().c_str());
        url_init_ = true;
    }
    if (!loaded_) {
        loaded_ = true;
        state.worker.run([this, &state] {
            auto res = state.client.get("/config");
            if (res.ok()) {
                config_json_ = res.body;
            }
        });
    }

    ImGui::Text("Settings");
    ImGui::Separator();
    ImGui::InputText("Daemon URL", url_buf_, sizeof(url_buf_));
    ImGui::SameLine();
    if (ImGui::Button("Apply URL")) {
        state.client.set_base_url(url_buf_);
        status_msg_ = "Updated daemon URL";
    }

    if (ImGui::Button("Restart Daemon")) {
        state.worker.run([this, &state] {
            auto res = state.client.post_json("/admin/restart", "{}");
            status_msg_ = res.ok() ? "Daemon restarting..." : "Restart failed";
        });
    }

    if (!status_msg_.empty()) {
        ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.3f, 1.0f), "%s", status_msg_.c_str());
    }

    if (!config_json_.empty()) {
        ImGui::Separator();
        ImGui::TextDisabled("Daemon /config:");
        ImGui::BeginChild("ConfigPreview", ImVec2(0, 0), true);
        ImGui::TextWrapped("%s", config_json_.c_str());
        ImGui::EndChild();
    }
}

void LogsView::fetch_logs(AppState& state) {
    if (loading_) {
        return;
    }
    loading_ = true;
    state.worker.run([this, &state] {
        auto res = state.client.get("/api/logs");
        if (res.ok()) {
            logs_text_ = res.body;
        } else {
            logs_text_ = "Failed to fetch /api/logs (HTTP " + std::to_string(res.status) + ")";
        }
        loaded_ = true;
        loading_ = false;
    });
}

void LogsView::render(AppState& state) {
    if (!loaded_ && !loading_) {
        fetch_logs(state);
    }

    ImGui::Text("Logs");
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
        fetch_logs(state);
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &auto_scroll_);
    ImGui::Separator();

    ImGui::BeginChild("LogsScroll", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(logs_text_.c_str());
    if (auto_scroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

} // namespace dgui
