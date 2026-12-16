#include "view_admin.hpp"
#include "ui_style.hpp"
#include "view_library.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace dgui {

void PluginsView::fetch_plugins(AppState& state) {
    if (loading_) {
        return;
    }
    loading_ = true;
    state.worker.post([this, &state] {
        auto res = state.client.get("/api/plugins");
        if (!res.ok()) {
            status_msg_ = "Failed to fetch plugins (HTTP " + std::to_string(res.status) + ")";
            loading_ = false;
            return;
        }
        std::vector<PluginEntry> parsed;
        std::string err;
        if (!parse_plugin_entries(res.body, parsed, err)) {
            status_msg_ = err;
            loading_ = false;
            return;
        }
        plugins_ = std::move(parsed);
        loaded_ = true;
        loading_ = false;
        status_msg_.clear();
    });
}

void PluginsView::render(AppState& state, LibraryView& library, SearchView& search) {
    if (state.take_resync(resync_seen_)) {
        loaded_ = false; // REQ-DGUI-37: the table failed to load while the daemon was down
    }
    if (!loaded_ && !loading_) {
        fetch_plugins(state);
    }

    // One best-fit toolbar row (mirrors the Web plugins page): filter first, then the
    // daemon actions. Shell already prints the view title, so no header here.
    // REQ-DGUI-39: fuzzy filter on name/key, ranked by match tightness.
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint("##plugin_filter", "Fuzzy filter name / key", filter_, sizeof(filter_));
    if (filter_[0] != '\0') {
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            filter_[0] = '\0';
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload All")) {
        state.worker.post([this, &state] {
            auto res = state.client.post_json("/plugins/reload", "{}");
            status_msg_ = res.ok() ? "Plugins reloaded" : "Reload failed";
            loading_ = false;
            loaded_ = false;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Cache")) {
        state.worker.post([this, &state] {
            auto res = state.client.post_json("/plugins/cache-clear", "{}");
            status_msg_ = res.ok() ? "Plugin cache cleared" : "Clear cache failed";
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
        fetch_plugins(state);
    }
    std::vector<std::pair<const PluginEntry*, int>> visible;
    const std::string_view q = filter_;
    for (const auto& p : plugins_) {
        const int a = fuzzy_rank(p.name, q);
        const int b = fuzzy_rank(p.key, q);
        const int score = a < 0 ? b : (b < 0 ? a : std::min(a, b)); // OR: best of the two that match
        if (score >= 0) {
            visible.emplace_back(&p, score);
        }
    }
    std::stable_sort(visible.begin(), visible.end(),
                     [](const auto& l, const auto& r) { return l.second < r.second; });

    if (!status_msg_.empty()) {
        ImGui::TextColored(dgui::colors::kWarn, "%s", status_msg_.c_str());
    }
    if (loaded_ && visible.empty()) {
        ImGui::TextDisabled("%s", plugins_.empty() ? "No plugins installed." : "No plugin matches the filter.");
    }
    ImGui::Separator();

    // ponytail: layout-only change, no unit test for the table geometry -- ImGui
    // column sizing is not assertable headlessly; verified live on Xvfb (two
    // tables, resizable drag, row numbers, cap/tooltip, name/logo clicks).
    // Root cause of the old half-width page: SizingFixedFit + a trailing stretch
    // spacer made the single table hug its content and abandon the right half.
    // Now two side-by-side Resizable tables split the ranked rows column-major
    // (first half left), the Plugin column absorbs the leftover width, and each
    // table leads with a # column numbered in filtered order (REQ-DGUI-43).
    const int half = static_cast<int>((visible.size() + 1) / 2);
    // Half the content row each, minus the SameLine spacing: a stretch column alone
    // would let the left table claim the whole width and push the right one off-screen.
    const float table_w = std::max(200.0f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
    auto draw_table = [&](const char* id, int begin, int end) {
        if (!ImGui::BeginTable(id, 6,
                               ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit |
                                   ImGuiTableFlags_Resizable,
                               ImVec2(table_w, 0.0f))) {
            return;
        }
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 26.0f); // logo
        ImGui::TableSetupColumn("Plugin", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Runtime");
        ImGui::TableSetupColumn("Status");
        ImGui::TableSetupColumn("Action");
        ImGui::TableHeadersRow();

        for (int i = begin; i < end; ++i) {
            const PluginEntry* p = visible[static_cast<std::size_t>(i)].first;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            // REQ-DGUI-45: the filtered-order number is a shortcut into Search with
            // that plugin preselected. Selecting is all it does -- a search needs a
            // query, and this row has none to offer.
            // A Selectable spans the whole # cell: a bare Text item only reacts on its
            // own glyphs, so a click right of a single digit missed. Height is pinned
            // to the text line so rows stay as tall as the other text columns.
            ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kTextFaint);
            const std::string num = std::to_string(i + 1); // 1..n in filtered order, across the split
            if (ImGui::Selectable(num.c_str(), false, ImGuiSelectableFlags_None,
                                  ImVec2(0.0f, ImGui::GetTextLineHeight()))) {
                search.select_plugin(p->key);
                state.active_view = View::Search;
            }
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("Search %s", p->name.c_str());
            }
            ImGui::TableSetColumnIndex(1);
            // Missing/failed logos draw nothing: /plugin/<key>/logo is optional
            // and SVG ones (3 of them) never decode, so an empty cell beats a
            // broken-image placeholder. The Web UI does the same (@error hides it).
            if (!p->key.empty()) {
                const std::string logo_path = "/plugin/" + url_encode(p->key) + "/logo";
                const Texture logo = state.textures.get(logo_path);
                if (logo.valid()) {
                    constexpr float kSize = 18.0f;
                    const float scale = kSize / static_cast<float>(std::max(logo.width, logo.height));
                    ImGui::Image(static_cast<ImTextureID>(logo.id),
                                 ImVec2(static_cast<float>(logo.width) * scale,
                                        static_cast<float>(logo.height) * scale));
                    // REQ-DGUI-44: the logo is the website launch control.
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                        if (ImGui::IsItemClicked()) {
                            open_url(p->website);
                        }
                    }
                }
            }
            ImGui::TableSetColumnIndex(2);
            // Disabled rows dim like the Web page (opacity-50). Over-wide names
            // cap with clip_text (REQ-DGUI-40 style); the tooltip carries the
            // full name. The name doubles as the library-filter link.
            ImGui::PushStyleColor(ImGuiCol_Text, p->enabled ? dgui::colors::kText : dgui::colors::kTextFaint);
            const std::string shown = clip_text(p->name, ImGui::GetContentRegionAvail().x);
            ImGui::TextUnformatted(shown.c_str());
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                ImGui::SetTooltip("%s", p->name.c_str());
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            if (ImGui::IsItemClicked()) {
                library.filter_plugin(p->key);
                state.active_view = View::Library;
            }
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(p->runtime.empty() ? "lua" : p->runtime.c_str());
            ImGui::TableSetColumnIndex(4);
            ImGui::TextColored(p->enabled ? dgui::colors::kAccent : dgui::colors::kTextFaint, "%s",
                               p->enabled ? "Enabled" : "Disabled");
            ImGui::TableSetColumnIndex(5);
            ImGui::PushID(p->id);
            if (ImGui::Button(p->enabled ? "Disable" : "Enable")) {
                int pid = p->id;
                bool next = !p->enabled;
                state.worker.post([this, &state, pid, next] {
                    const std::string body = std::string("{\"enabled\":") + (next ? "true" : "false") + "}";
                    const auto res = state.client.post_json("/plugin/" + std::to_string(pid) + "/enabled", body);
                    if (!res.ok()) {
                        status_msg_ = "Toggle failed (HTTP " + std::to_string(res.status) + ")";
                    }
                    loaded_ = false;
                });
            }
            // Per-plugin API cache clean (parity with Web "Clean"): drop this
            // plugin's cached envelopes so the next call refetches instead of
            // stale-serving a bug the plugin already fixed.
            ImGui::SameLine();
            if (ImGui::Button("Clean")) {
                const std::string key = p->key;
                state.worker.post([this, &state, key] {
                    const auto res = state.client.post_json("/plugins/cache-clear", cache_clear_body(key));
                    status_msg_ = res.ok() ? "Cache cleared: " + key
                                           : "Clear failed (HTTP " + std::to_string(res.status) + ")";
                    state.request_redraw = true;
                });
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Drop %s's cached API responses; next call refetches", p->key.c_str());
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    };
    draw_table("PluginsL", 0, half);
    ImGui::SameLine();
    draw_table("PluginsR", half, static_cast<int>(visible.size()));
}

void SettingsView::reload(AppState& state) {
    if (loading_) {
        return;
    }
    loading_ = true;
    error_msg_.clear();
    state.worker.post([this, &state] {
        const auto res = state.client.get("/config");
        std::string err;
        ConfigPage parsed;
        if (!res.ok()) {
            error_msg_ = "Failed to fetch /config (HTTP " + std::to_string(res.status) + ")";
        } else if (!parse_config(res.body, parsed, err)) {
            error_msg_ = err;
        } else {
            page_ = std::move(parsed);
            loaded_ = true;
        }
        loading_ = false;
        state.request_redraw = true;
    });
}

void SettingsView::render(AppState& state) {
    if (!url_init_) {
        std::snprintf(url_buf_, sizeof(url_buf_), "%s", state.client.base_url().c_str());
        url_init_ = true;
    }
    if (state.take_resync(resync_seen_)) {
        loaded_ = false; // REQ-DGUI-37: /config failed while the daemon was down
    }
    if (!loaded_ && !loading_) {
        reload(state);
    }

    // Connection row: retarget left, daemon maintenance right (save/restart/clear).
    // Keeping the two cache clears up here with Restart groups all daemon-level
    // maintenance in one place instead of a separate CACHE section at the bottom.
    ImGui::TextColored(dgui::colors::kTextDim, "DAEMON");
    ImGui::SetNextItemWidth(320.0f);
    ImGui::InputText("##daemon_url", url_buf_, sizeof(url_buf_));
    ImGui::SameLine();
    if (ImGui::Button("Apply URL")) {
        state.client.set_base_url(url_buf_);
        status_msg_ = "Updated daemon URL";
        loaded_ = false; // the knob values belong to the old daemon
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload config")) {
        loaded_ = false;
        reload(state);
    }

    // Maintenance on its own line: the connection row plus five buttons does not fit
    // at 1568px and the overlap reads as a broken row, so it wraps left-aligned instead
    // of being right-aligned into the leftover width.
    const std::size_t dirty = config_dirty_count(page_, edits_);
    ImGui::BeginDisabled(dirty == 0 || saving_);
    if (ImGui::Button("Save changes")) {
        const std::string body = config_save_body(page_, edits_);
        saving_ = true;
        state.worker.post([this, &state, body] {
            const auto res = state.client.post_json("/config", body);
            if (!res.ok()) {
                error_msg_ = "Save failed (HTTP " + std::to_string(res.status) + ")";
            } else {
                status_msg_ = "Settings saved";
                error_msg_.clear();
                edits_.clear();
                loaded_ = false; // re-read: the server reports the new provenance
            }
            saving_ = false;
            state.request_redraw = true;
        });
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Discard edits")) {
        edits_.clear();
        status_msg_ = "Edits discarded";
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::BeginDisabled(clearing_);
    if (ImGui::Button("Clear API cache")) {
        clearing_ = true;
        state.worker.post([this, &state] {
            const auto res = state.client.post_json("/plugins/cache-clear", "{}");
            status_msg_ = res.ok() ? "API cache cleared" : "API cache clear failed";
            clearing_ = false;
            state.request_redraw = true;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear image cache (all)")) {
        clearing_ = true;
        state.worker.post([this, &state] {
            const auto res = state.client.post_json("/api/cache/clear-images", "{}");
            status_msg_ = res.ok() ? "Image cache cleared" : "Image cache clear failed";
            clearing_ = false;
            state.request_redraw = true;
        });
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kDanger);
    if (ImGui::Button("Restart daemon")) {
        state.worker.post([this, &state] {
            const auto res = state.client.post_json("/admin/restart", "{}");
            status_msg_ = res.ok() ? "Daemon restarting..." : "Restart failed";
            state.request_redraw = true;
        });
    }
    ImGui::PopStyleColor();

    if (!error_msg_.empty()) {
        ImGui::TextColored(dgui::colors::kDanger, "%s", error_msg_.c_str());
    } else if (!status_msg_.empty()) {
        ImGui::TextColored(dgui::colors::kAccent, "%s", status_msg_.c_str());
    }
    if (loading_) {
        ImGui::TextDisabled("Loading config...");
    }

    ImGui::Separator();

    // Knob form: grouped per ini section like the Web page, one row per knob with the
    // layer that owns the value. Read-only / env / flag rows show why they cannot be edited
    // here instead of a dead input.
    if (!page_.knobs.empty()) {
        // Fill the content area: nothing was ever drawn under the form, so the reserved
        // 2.2 frame heights only left a blank band at the bottom (REQ-DGUI-35).
        ImGui::BeginChild("ConfigForm", ImVec2(0, 0), false);
        std::string section;
        for (const auto& k : page_.knobs) {
            if (k.section != section) {
                section = k.section;
                ImGui::Spacing();
                ImGui::TextColored(dgui::colors::kTextDim, "%s", section.c_str());
            }
            ImGui::PushID(k.full_key.c_str());
            if (ImGui::BeginTable("##knob", 3, ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthFixed, 240.0f);
                ImGui::TableSetupColumn("##src", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(k.full_key.c_str());
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", k.doc.c_str());
                }
                if (k.restart) {
                    ImGui::SameLine();
                    ImGui::TextColored(colors::kWarn, "restart to apply");
                }

                ImGui::TableSetColumnIndex(1);
                const auto choices = config_enum(page_, k);
                auto it = edits_.find(k.full_key);
                const std::string current = (it != edits_.end()) ? it->second : k.value;
                ImGui::SetNextItemWidth(-1.0f);
                if (!config_editable(k)) {
                    // Text, not a disabled InputText: the value cannot be typed into, and a
                    // disabled frame reads like a bug instead of a deliberate lock.
                    ImGui::TextDisabled("%s", current.c_str());
                } else if (!choices.empty()) {
                    int sel = 0;
                    for (std::size_t i = 0; i < choices.size(); ++i) {
                        if (choices[i] == current) {
                            sel = static_cast<int>(i);
                        }
                    }
                    std::vector<const char*> labels;
                    labels.reserve(choices.size());
                    for (const auto& c : choices) {
                        labels.push_back(c.c_str());
                    }
                    if (ImGui::Combo("##enum", &sel, labels.data(), static_cast<int>(labels.size()))) {
                        edits_[k.full_key] = choices[static_cast<std::size_t>(sel)];
                    }
                } else {
                    char buf[512];
                    std::snprintf(buf, sizeof(buf), "%s", current.c_str());
                    if (ImGui::InputText("##edit", buf, sizeof(buf),
                                         k.numeric ? ImGuiInputTextFlags_CharsDecimal : 0)) {
                        edits_[k.full_key] = buf;
                    }
                }

                ImGui::TableSetColumnIndex(2);
                const bool owned = !config_editable(k);
                ImGui::TextColored(owned ? colors::kWarn : colors::kTextFaint, "%s", k.source.c_str());
                ImGui::EndTable();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
}


void LogsView::fetch_logs(AppState& state) {
    if (loading_) {
        return;
    }
    loading_ = true;
    state.worker.post([this, &state] {
        auto res = state.client.get("/api/logs");
        if (!res.ok()) {
            logs_text_ = "Failed to fetch /api/logs (HTTP " + std::to_string(res.status) + ")";
            loaded_ = true;
            loading_ = false;
            return;
        }
        glz::generic root;
        if (glz::read_json(root, res.body) || !root.is_object()) {
            logs_text_ = "Invalid JSON from /api/logs";
            loaded_ = true;
            loading_ = false;
            return;
        }
        const auto& obj = root.get_object();
        const auto it = obj.find("lines");
        std::string text;
        if (it != obj.end() && it->second.is_array()) {
            for (const auto& line : it->second.get_array()) {
                if (const auto* s = std::get_if<std::string>(&line.data); s != nullptr) {
                    text += *s;
                    text.push_back('\n');
                }
            }
        }
        logs_text_ = std::move(text);
        loaded_ = true;
        loading_ = false;
    });
}

void LogsView::render(AppState& state) {
    if (state.take_resync(resync_seen_)) {
        loaded_ = false; // REQ-DGUI-37: /api/logs failed while the daemon was down
    }
    if (!loaded_ && !loading_) {
        fetch_logs(state);
    }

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
