#include "view_library.hpp"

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
        item.dup_group = json_int(obj, "dup_group");
        item.added_at = static_cast<std::int64_t>(json_double(obj, "added_at"));
        item.last_read_at = static_cast<std::int64_t>(json_double(obj, "last_read_at"));
        item.updated_at = static_cast<std::int64_t>(json_double(obj, "updated_at"));
        item.pinned = json_bool(obj, "pinned");
        items.push_back(std::move(item));
    }

    out = std::move(items);
    err.clear();
    return true;
}

// Web parity: one page = grid columns * 5 rows (grid_body updatePerPage).
int rows_per_page(const GridMetrics& grid) { return std::max(1, grid.cols) * 5; }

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

    // --- toolbar (Web grid parity: search, plugin, 3-state badges, sort, reset)
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::InputTextWithHint("##lib_filter", "Search library", filter_.query, sizeof(filter_.query))) {
        page_ = 1;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f);
    const std::string plugin_preview = filter_.plugin.empty() ? "All plugins" : filter_.plugin;
    if (ImGui::BeginCombo("##lib_plugin", plugin_preview.c_str())) {
        if (ImGui::Selectable("All plugins", filter_.plugin.empty())) {
            filter_.plugin.clear();
            page_ = 1;
        }
        std::vector<std::string> plugins;
        for (const auto& item : items_snapshot) {
            if (std::find(plugins.begin(), plugins.end(), item.plugin) == plugins.end()) {
                plugins.push_back(item.plugin);
            }
        }
        for (const auto& plugin : plugins) {
            if (ImGui::Selectable(plugin.c_str(), filter_.plugin == plugin)) {
                filter_.plugin = plugin;
                page_ = 1;
            }
        }
        ImGui::EndCombo();
    }

    const auto badge = [this](const char* label, TriFilter& tri) {
        ImGui::SameLine();
        const bool on = tri != TriFilter::Off;
        if (on) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::SmallButton(label)) {
            tri = tri == TriFilter::Off ? TriFilter::Show : tri == TriFilter::Show ? TriFilter::Hide : TriFilter::Off;
            page_ = 1;
        }
        if (on) {
            ImGui::PopStyleColor();
        }
    };
    badge("New##lib_new", filter_.is_new);
    badge("Done##lib_done", filter_.done);
    badge("Ongoing##lib_ongoing", filter_.ongoing);
    badge("Hiatus##lib_hiatus", filter_.hiatus);
    badge("Canceled##lib_canceled", filter_.canceled);
    badge("Completed##lib_completed", filter_.completed);
    badge("Dup##lib_dup", filter_.dup);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    const char* const kSortLabels[] = {"added", "title", "progress", "recent read", "recent update", "dup"};
    if (ImGui::BeginCombo("##lib_sort", kSortLabels[static_cast<int>(filter_.sort)])) {
        for (int i = 0; i < 6; ++i) {
            if (ImGui::Selectable(kSortLabels[i], static_cast<int>(filter_.sort) == i)) {
                filter_.sort = static_cast<LibrarySort>(i);
                page_ = 1;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(filter_.desc ? "desc" : "asc")) {
        filter_.desc = !filter_.desc;
        page_ = 1;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset")) {
        filter_ = LibraryFilter{};
        page_ = 1;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(is_loading);
    if (ImGui::SmallButton("Refresh")) {
        refresh(state.client);
    }
    ImGui::EndDisabled();

    // --- filter + sort (single ordering shared by both sections, Web cmpFn)
    std::vector<const LibraryItem*> pinned;
    std::vector<const LibraryItem*> library;
    for (const auto& item : items_snapshot) {
        if (!library_matches(item, filter_)) {
            continue;
        }
        (item.pinned ? pinned : library).push_back(&item);
    }
    const auto cmp = [this](const LibraryItem* a, const LibraryItem* b) {
        return library_less(*a, *b, filter_.sort, filter_.desc);
    };
    std::stable_sort(pinned.begin(), pinned.end(), cmp);
    std::stable_sort(library.begin(), library.end(), cmp);

    if (is_loading) {
        ImGui::SameLine();
        ImGui::TextDisabled("Loading...");
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("%zu / %zu shown", pinned.size() + library.size(), items_snapshot.size());
    }

    if (!error.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.42f, 0.42f, 1.0f), "%s", error.c_str());
    }

    ImGui::Separator();

    if (pinned.empty() && library.empty()) {
        if (!is_loading && error.empty()) {
            ImGui::TextDisabled(items_snapshot.empty() ? "Your library is empty. Use Search to find and save manga."
                                                       : "No titles match the current filter.");
        }
        return;
    }

    ImGui::BeginChild("LibraryGridScroll", ImVec2(0.0f, 0.0f), false);

    const GridMetrics grid = compute_grid_metrics(ImGui::GetContentRegionAvail().x);

    if (!pinned.empty()) {
        ImGui::TextDisabled("Pinned (%zu)", pinned.size());
        for (std::size_t idx = 0; idx < pinned.size(); ++idx) {
            if (idx % static_cast<std::size_t>(grid.cols) != 0) {
                ImGui::SameLine();
            }
            render_card(state, *pinned[idx], grid);
        }
    }

    // Web parity: only the Library section is paged; Pinned renders in full.
    const int per_page = rows_per_page(grid);
    const int pages = library_page_count(static_cast<int>(library.size()), per_page);
    if (page_ > pages) {
        page_ = pages;
    }
    const std::size_t start = static_cast<std::size_t>((page_ - 1) * per_page);
    const std::size_t end = std::min(library.size(), start + static_cast<std::size_t>(per_page));

    if (!library.empty()) {
        ImGui::TextDisabled("Library (%zu)", library.size());
        for (std::size_t idx = start; idx < end; ++idx) {
            if ((idx - start) % static_cast<std::size_t>(grid.cols) != 0) {
                ImGui::SameLine();
            }
            render_card(state, *library[idx], grid);
        }

        if (pages > 1) {
            ImGui::Separator();
            ImGui::BeginDisabled(page_ <= 1);
            if (ImGui::SmallButton("< Prev")) {
                --page_;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("Page %d / %d", page_, pages);
            ImGui::SameLine();
            ImGui::BeginDisabled(page_ >= pages);
            if (ImGui::SmallButton("Next >")) {
                ++page_;
            }
            ImGui::EndDisabled();
        }
    }

    ImGui::EndChild();
}

void LibraryView::render_card(AppState& state, const LibraryItem& item, const GridMetrics& grid) {
    ImGui::PushID((item.plugin + "/" + item.slug).c_str());
    ImGui::BeginChild("Card", ImVec2(grid.card_w, grid.card_h), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);

    const ImVec2 cover_min = ImGui::GetCursorScreenPos();
    // kDim (bit6): same persisted flag the detail view and web UI read
    render_cover_box(state.textures, item.cover_path, ImVec2(grid.cover_w, grid.cover_h), "No Cover",
                     (item.status_flags & 64) != 0);
    const ImVec2 cover_max(cover_min.x + grid.cover_w, cover_min.y + grid.cover_h);
    const bool cover_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                               ImGui::IsMouseHoveringRect(cover_min, cover_max);
    if (cover_hovered) {
        ImGui::GetWindowDrawList()->AddRect(cover_min, cover_max, IM_COL32(122, 170, 255, 220), 4.0f, 0, 2.0f);
        ImGui::SetTooltip("Open %s", item.name.c_str());
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            state.open_detail(item.plugin, item.slug, item.name);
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

} // namespace dgui
