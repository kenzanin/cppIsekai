#include "view_library.hpp"

#include <algorithm>
#include <cstdio>

namespace dgui {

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

void LibraryView::open_read(const AppState& state, const LibraryItem& item) {
    const HttpClient client = state.client;
    std::string plugin = item.plugin;
    std::string slug = item.slug;
    std::string title = item.name;
    worker_.post([this, client, plugin, slug, title] {
        const std::string pair = url_encode(plugin) + "/" + url_encode(slug);
        double chapter = 0.0;
        const HttpResponse pos = client.get("/api/position/" + pair);
        glz::generic parsed;
        if (pos.ok() && glz::read_json(parsed, pos.body) == glz::error_code::none && parsed.is_object()) {
            chapter = json_double(parsed.get_object(), "ch", 0.0);
        }
        if (chapter <= 0.0) {
            chapter = latest_chapter_number(client.get("/api/chapters/" + pair).body);
        }

        std::lock_guard lock(mutex_);
        if (chapter <= 0.0) {
            error_ = "No readable chapter found for \"" + title + "\"";
            return;
        }
        pending_read_ = PendingRead{plugin, slug, title, chapter, true};
    });
}

bool LibraryView::take_pending_read(AppState& state) {
    PendingRead ready;
    {
        std::lock_guard lock(mutex_);
        if (!pending_read_.ready) {
            return false;
        }
        ready = pending_read_;
        pending_read_ = {};
    }
    state.open_reader(ready.plugin, ready.slug, ready.chapter, {}, ready.title);
    return true;
}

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

void LibraryView::render(AppState& state) {
    if (take_pending_read(state)) {
        return; // the view switched; a stale library frame would linger otherwise
    }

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

        const ImVec2 cover_min = ImGui::GetCursorScreenPos();
        // kDim (bit6): same persisted flag the detail view and web UI read
        render_cover_box(state.textures, item.cover_path, ImVec2(grid.cover_w, grid.cover_h), "No Cover",
                         (item.status_flags & 64) != 0);
        const ImVec2 cover_max(cover_min.x + grid.cover_w, cover_min.y + grid.cover_h);
        const bool cover_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                                   ImGui::IsMouseHoveringRect(cover_min, cover_max);
        if (cover_hovered) {
            ImGui::GetWindowDrawList()->AddRect(cover_min, cover_max, IM_COL32(122, 170, 255, 220), 4.0f, 0, 2.0f);
            ImGui::SetTooltip("Read %s", item.name.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                open_read(state, item);
            }
        }

        render_card_title(item.name);
        const ImVec2 title_min = ImGui::GetItemRectMin();
        const ImVec2 title_max = ImGui::GetItemRectMax();
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseHoveringRect(title_min, title_max) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            state.open_detail(item.plugin, item.slug, item.name);
        }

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

        ImGui::EndChild();
        ImGui::PopID();
    }

    ImGui::EndChild();
}

} // namespace dgui
