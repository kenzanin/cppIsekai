#include "view_library.hpp"

#include "ui_style.hpp"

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

LibrarySummary LibraryView::summary() const {
    std::lock_guard lock(mutex_);
    return library_summary(items_);
}

void LibraryView::filter_plugin(std::string plugin) {
    filter_.plugin = std::move(plugin);
    page_ = 1;
}

void LibraryView::toggle_duplicates() {
    filter_.dup = filter_.dup == TriFilter::Show ? TriFilter::Off : TriFilter::Show;
    if (filter_.dup == TriFilter::Show) {
        filter_.sort = LibrarySort::Dup;
        filter_.desc = true;
    }
    page_ = 1;
}

void LibraryView::reset_filters() {
    filter_ = LibraryFilter{};
    page_ = 1;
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
        // Reachability, not success: an HTTP 500 still proves a daemon answered,
        // and report_request() turns offline into a probe-gated state.
        const bool online = resp.status > 0;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon at " + client.base_url()
                                   : "HTTP " + std::to_string(resp.status) + " from /api/library";
        } else {
            parse_library_payload(resp.body, parsed_items, err);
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
    // REQ-DGUI-37: the daemon came back; the failed load this page is stuck on
    // must be retried instead of leaving its error text up forever.
    if (state.take_resync(resync_seen_)) {
        initialized_ = false;
        state.library_dirty = false;
    }
    {
        std::lock_guard lock(mutex_);
        if (has_online_update_) {
            state.report_request(last_online_);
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

    // --- toolbar row 1: controls (Web grid parity) -------------------------
    ImGui::SetNextItemWidth(300.0f);
    if (ImGui::InputTextWithHint("##lib_filter", "Search title or plugin", filter_.query, sizeof(filter_.query))) {
        page_ = 1;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.0f);
    const std::string plugin_preview = filter_.plugin.empty() ? "All plugins" : state.plugin_label(filter_.plugin);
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
            if (ImGui::Selectable(state.plugin_label(plugin).c_str(), filter_.plugin == plugin)) {
                filter_.plugin = plugin;
                page_ = 1;
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::TextDisabled("Sort");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140.0f);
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
    if (ImGui::Button(filter_.desc ? "desc" : "asc")) {
        filter_.desc = !filter_.desc;
        page_ = 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        reset_filters();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(is_loading);
    if (ImGui::Button("Refresh")) {
        refresh(state.client);
    }
    ImGui::EndDisabled();

    // --- filter + sort (single ordering shared by the page, Web cmpFn) ------
    // Library renders every saved title in plain sort order (pins only mark the
    // card); Pinned narrows the same row set to pinned rows only.
    const bool pinned_page = state.active_view == View::Pinned;
    std::vector<const LibraryItem*> rows;
    for (const auto& item : items_snapshot) {
        if (!library_on_page(item, pinned_page) || !library_matches(item, filter_)) {
            continue;
        }
        rows.push_back(&item);
    }
    const auto cmp = [this](const LibraryItem* a, const LibraryItem* b) {
        return library_less(*a, *b, filter_.sort, filter_.desc);
    };
    std::stable_sort(rows.begin(), rows.end(), cmp);

    // Counts live on the right edge of row 2 so the toolbar does not reflow when
    // the numbers change width.
    char counts_buf[96];
    if (is_loading) {
        std::snprintf(counts_buf, sizeof(counts_buf), "Loading...");
    } else {
        std::snprintf(counts_buf, sizeof(counts_buf), "%zu shown / %zu total", rows.size(), items_snapshot.size());
    }
    const float counts_w = ImGui::CalcTextSize(counts_buf).x;

    // --- toolbar row 2: tri-state chips, counts right-aligned ---------------
    const auto badge = [this](const char* label, TriFilter& tri) {
        ImGui::SameLine();
        const bool on = tri != TriFilter::Off;
        char text[64];
        const char* suffix = tri == TriFilter::Show ? "+" : tri == TriFilter::Hide ? "-" : "";
        std::snprintf(text, sizeof(text), "%s%s", label, suffix);
        if (chip_button(text, on)) {
            tri = tri == TriFilter::Off ? TriFilter::Show : tri == TriFilter::Show ? TriFilter::Hide : TriFilter::Off;
            page_ = 1;
        }
    };
    ImGui::TextDisabled("Filters");
    badge("New", filter_.is_new);
    badge("Done", filter_.done);
    badge("Ongoing", filter_.ongoing);
    badge("Hiatus", filter_.hiatus);
    badge("Canceled", filter_.canceled);
    badge("Completed", filter_.completed);
    badge("Dup", filter_.dup);
    right_align(counts_w);
    ImGui::TextDisabled("%s", counts_buf);

    if (is_loading) {
        ImGui::TextDisabled("Loading...");
    }

    if (!error.empty()) {
        ImGui::TextColored(dgui::colors::kDanger, "%s", error.c_str());
    }

    ImGui::Separator();

    if (rows.empty()) {
        if (!is_loading && error.empty()) {
            ImGui::TextDisabled(items_snapshot.empty() ? "Your library is empty. Use Search to find and save manga."
                                                       : "No titles match the current filter.");
            if (!items_snapshot.empty()) {
                if (ImGui::Button("Reset filters")) {
                    reset_filters();
                }
            }
        }
        return;
    }

    ImGui::BeginChild("LibraryGridScroll", ImVec2(0.0f, 0.0f), false);

    const GridMetrics grid = compute_grid_metrics(ImGui::GetContentRegionAvail().x);

    const int per_page = rows_per_page(grid);
    const int pages = library_page_count(static_cast<int>(rows.size()), per_page);
    if (page_ > pages) {
        page_ = pages;
    }
    const std::size_t start = static_cast<std::size_t>((page_ - 1) * per_page);
    const std::size_t end = std::min(rows.size(), start + static_cast<std::size_t>(per_page));

    section_header(pinned_page ? "Pinned" : "Library", rows.size());
    for (std::size_t idx = start; idx < end; ++idx) {
        if ((idx - start) % static_cast<std::size_t>(grid.cols) != 0) {
            ImGui::SameLine();
        }
        render_card(state, *rows[idx], grid);
    }

    if (pages > 1) {
        ImGui::Separator();
        char page_buf[48];
        std::snprintf(page_buf, sizeof(page_buf), "%d / %d", page_, pages);
        // Pagination sits bottom-right, matching the Web grid's footer.
        const float nav_w = button_run_width({"< Prev", "Next >"}) + ImGui::CalcTextSize(page_buf).x +
                            ImGui::GetStyle().ItemSpacing.x * 2.0f;
        right_align(nav_w);
        ImGui::BeginDisabled(page_ <= 1);
        if (ImGui::Button("< Prev")) {
            --page_;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", page_buf);
        ImGui::SameLine();
        ImGui::BeginDisabled(page_ >= pages);
        if (ImGui::Button("Next >")) {
            ++page_;
        }
        ImGui::EndDisabled();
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
        // Emerald ring on hover matches the Web cover hover and reads as "actionable"
        // where the old blue ring looked like a selection state.
        ImGui::GetWindowDrawList()->AddRect(cover_min, cover_max,
                                           ImGui::ColorConvertFloat4ToU32(dgui::colors::kAccent), 4.0f, 0, 2.0f);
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

    // Meta line: plugin on the left, progress right-aligned and tinted when done.
    char prog_buf[64];
    if (item.total_ch > 0) {
        std::snprintf(prog_buf, sizeof(prog_buf), "%d / %d ch", item.read_ch, item.total_ch);
    } else {
        std::snprintf(prog_buf, sizeof(prog_buf), "%d ch", item.read_ch);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kTextDim);
    const float prog_w = ImGui::CalcTextSize(prog_buf).x;
    // Clip the plugin label so it never runs into the right-aligned progress.
    ImGui::TextUnformatted(dgui::clip_text(state.plugin_label(item.plugin),
                                           ImGui::GetContentRegionAvail().x - prog_w -
                                               ImGui::GetStyle().ItemSpacing.x)
                               .c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    right_align(prog_w);
    ImGui::TextColored(item.is_done() ? dgui::colors::kAccent : dgui::colors::kTextDim, "%s", prog_buf);

    // State chips: only the ones that are true, so a card carries at most a few.
    bool any_chip = false;
    const auto card_chip = [&any_chip](const char* label, ImVec4 tint) {
        if (any_chip) {
            ImGui::SameLine();
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(tint.x, tint.y, tint.z, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text, tint);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(tint.x, tint.y, tint.z, 0.45f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
        ImGui::TextUnformatted(label);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        any_chip = true;
    };
    if (item.pinned) {
        card_chip("PIN", dgui::colors::kWarn);
    }
    if (item.is_new()) {
        card_chip("NEW", dgui::colors::kAccent);
    }
    if (item.is_done()) {
        card_chip("DONE", dgui::colors::kTextFaint);
    }
    if (item.dup_group > 0) {
        card_chip("DUP", dgui::colors::kDanger);
    }

    ImGui::EndChild();
    ImGui::PopID();
}

} // namespace dgui
