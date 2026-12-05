#include "view_library.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace dgui {

namespace detail {

struct PinRequest {
    std::string plugin;
    std::string slug;
    bool pinned = false;
};

} // namespace detail

namespace {

bool parse_library_payload(const std::string& body, std::vector<LibraryItem>& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/library";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Failed to load library");
        return false;
    }
    const auto data_it = root.find("data");
    if (data_it == root.end() || !data_it->second.is_array()) {
        err = "Missing library data array";
        return false;
    }

    std::vector<LibraryItem> items;
    const auto& arr = data_it->second.get_array();
    items.reserve(arr.size());
    for (const auto& el : arr) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        LibraryItem item;
        item.plugin = json_str(obj, "plugin");
        item.slug = json_str(obj, "slug");
        item.name = json_str(obj, "name", item.slug);
        item.cover = json_str(obj, "cover");
        item.cover_path = cover_cache_path(item.cover, item.plugin, item.slug);
        item.status = json_str(obj, "status");
        item.state = json_str(obj, "state", "live");
        item.total_ch = json_int(obj, "total_ch");
        item.read_ch = json_int(obj, "read_ch");
        item.status_flags = json_int(obj, "status_flags");
        item.pinned = json_bool(obj, "pinned");
        items.push_back(std::move(item));
    }

    std::stable_partition(items.begin(), items.end(), [](const LibraryItem& it) { return it.pinned; });
    out = std::move(items);
    err.clear();
    return true;
}

} // namespace

void LibraryView::refresh(const HttpClient& client) {
    {
        std::lock_guard lock(mutex_);
        if (loading_) {
            return;
        }
        initialized_ = true;
        loading_ = true;
        error_.clear();
    }

    worker_.post([this, client]() {
        const HttpResponse resp = client.get("/api/library");
        std::vector<LibraryItem> parsed_items;
        std::string err;
        bool online = resp.ok();
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon at " + client.base_url()
                                   : "HTTP " + std::to_string(resp.status) + " from /api/library";
        } else if (!parse_library_payload(resp.body, parsed_items, err)) {
            online = true;
        }

        std::lock_guard lock(mutex_);
        loading_ = false;
        has_online_update_ = true;
        last_online_ = online;
        if (err.empty()) {
            items_ = std::move(parsed_items);
            error_.clear();
        } else {
            error_ = std::move(err);
        }
    });
}

void LibraryView::toggle_pin(const HttpClient& client, const std::string& plugin, const std::string& slug,
                             bool next_pinned) {
    {
        std::lock_guard lock(mutex_);
        for (auto& item : items_) {
            if (item.plugin == plugin && item.slug == slug) {
                item.pin_pending = true;
                break;
            }
        }
    }

    worker_.post([this, client, plugin, slug, next_pinned]() {
        const detail::PinRequest req{plugin, slug, next_pinned};
        std::string payload;
        if (const auto ec = glz::write_json(req, payload); ec != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            error_ = "Failed to serialize pin request";
            return;
        }
        const HttpResponse resp = client.post_json("/api/library/pin", payload);

        bool applied = false;
        bool resulting_pin = next_pinned;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon for pin update"
                                   : "HTTP " + std::to_string(resp.status) + " from /api/library/pin";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    applied = true;
                    resulting_pin = json_bool(root, "pinned", next_pinned);
                } else {
                    err = json_str(root, "error", "Pin update failed");
                }
            } else {
                err = "Invalid JSON response from /api/library/pin";
            }
        }

        std::lock_guard lock(mutex_);
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        for (auto& item : items_) {
            if (item.plugin == plugin && item.slug == slug) {
                item.pin_pending = false;
                if (applied) {
                    item.pinned = resulting_pin;
                }
                break;
            }
        }
        if (applied) {
            std::stable_partition(items_.begin(), items_.end(), [](const LibraryItem& it) { return it.pinned; });
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

void LibraryView::render(AppState& state) {
    bool should_init = false;
    bool is_loading = false;
    std::string error;
    std::vector<LibraryItem> items_snapshot;
    {
        std::lock_guard lock(mutex_);
        if (has_online_update_) {
            state.daemon_online = last_online_;
            has_online_update_ = false;
        }
        should_init = !initialized_;
        is_loading = loading_;
        error = error_;
        items_snapshot = items_;
    }

    if (should_init || state.library_dirty) {
        state.library_dirty = false;
        refresh(state.client);
    }

    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##lib_filter", "Filter title or plugin...", filter_buf_, sizeof(filter_buf_));
    ImGui::SameLine();
    ImGui::Checkbox("Hide Done##lib_hide_done", &state.hide_done);
    ImGui::SameLine();
    ImGui::BeginDisabled(is_loading);
    if (ImGui::Button("Refresh")) {
        refresh(state.client);
    }
    ImGui::EndDisabled();

    std::vector<const LibraryItem*> visible;
    visible.reserve(items_snapshot.size());
    const std::string_view filter(filter_buf_);
    for (const auto& item : items_snapshot) {
        if (state.hide_done && item.is_done()) {
            continue;
        }
        if (!contains_icase(item.name, filter) && !contains_icase(item.plugin, filter)) {
            continue;
        }
        visible.push_back(&item);
    }

    ImGui::SameLine();
    if (is_loading) {
        ImGui::TextDisabled("Loading...");
    } else {
        ImGui::TextDisabled("%zu / %zu titles", visible.size(), items_snapshot.size());
    }

    if (!error.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.42f, 0.42f, 1.0f), "%s", error.c_str());
    }

    ImGui::Separator();

    if (visible.empty()) {
        if (!is_loading && error.empty()) {
            ImGui::TextDisabled(items_snapshot.empty()
                                    ? "Your library is empty. Use Search to find and save manga."
                                    : "No titles match the current filter.");
        }
        return;
    }

    ImGui::BeginChild("LibraryGridScroll", ImVec2(0.0f, 0.0f), false);

    const GridMetrics grid = compute_grid_metrics(ImGui::GetContentRegionAvail().x);

    for (std::size_t idx = 0; idx < visible.size(); ++idx) {
        const LibraryItem& item = *visible[idx];
        if (idx % static_cast<std::size_t>(grid.cols) != 0) {
            ImGui::SameLine();
        }

        ImGui::PushID(static_cast<int>(idx));
        ImGui::BeginChild("Card", ImVec2(grid.card_w, grid.card_h), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar);

        render_cover_box(state.textures, item.cover_path, ImVec2(grid.cover_w, grid.cover_h));
        render_card_title(item.name);

        char prog_buf[64];
        if (item.total_ch > 0) {
            std::snprintf(prog_buf, sizeof(prog_buf), "%d/%d ch", item.read_ch, item.total_ch);
        } else {
            std::snprintf(prog_buf, sizeof(prog_buf), "%d ch", item.read_ch);
        }
        ImGui::TextDisabled("%s | %s", item.plugin.c_str(), prog_buf);

        if (item.pinned) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.30f, 1.0f), "[PIN]");
        } else if (item.is_new()) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.42f, 0.85f, 0.55f, 1.0f), "[NEW]");
        }

        const float btn_avail = ImGui::GetContentRegionAvail().x;
        const float half_w = std::max(40.0f, (btn_avail - grid.spacing_x) * 0.5f);
        if (ImGui::Button("Open", ImVec2(half_w, 0.0f))) {
            state.open_detail(item.plugin, item.slug, item.name);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(item.pin_pending);
        const char* pin_label = item.pinned ? "Unpin" : "Pin";
        if (ImGui::Button(pin_label, ImVec2(half_w, 0.0f))) {
            toggle_pin(state.client, item.plugin, item.slug, !item.pinned);
        }
        ImGui::EndDisabled();

        ImGui::EndChild();
        ImGui::PopID();
    }

    ImGui::EndChild();
}

} // namespace dgui
