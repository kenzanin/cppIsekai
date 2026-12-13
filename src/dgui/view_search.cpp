#include "view_search.hpp"
#include "ui_style.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace dgui {

namespace detail {

struct SaveLibraryRequest {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;
};

} // namespace detail

namespace {

bool parse_plugins_payload(const std::string& body, std::vector<PluginInfo>& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/plugins";
        return false;
    }
    const auto& root = parsed.get_object();
    const auto plugins_it = root.find("plugins");
    if (plugins_it == root.end() || !plugins_it->second.is_array()) {
        err = "Missing plugins array in /api/plugins response";
        return false;
    }

    std::vector<PluginInfo> list;
    for (const auto& el : plugins_it->second.get_array()) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        if (!json_bool(obj, "enabled", false)) {
            continue;
        }
        PluginInfo info;
        info.key = json_str(obj, "key");
        if (info.key.empty()) {
            continue;
        }
        info.name = json_str(obj, "name", info.key);
        info.state = json_str(obj, "state");
        info.saved = json_int(obj, "saved");
        list.push_back(std::move(info));
    }

    std::sort(list.begin(), list.end(), [](const PluginInfo& a, const PluginInfo& b) {
        if (a.saved != b.saved) {
            return a.saved > b.saved;
        }
        return a.name < b.name;
    });

    out = std::move(list);
    err.clear();
    return true;
}

bool parse_search_payload(const std::string& body, const std::string& plugin_key, std::vector<SearchItem>& out,
                          int& total_out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from plugin search";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Plugin search failed");
        return false;
    }
    const auto data_it = root.find("data");
    if (data_it == root.end() || !data_it->second.is_object()) {
        err = "Missing data object in search response";
        return false;
    }
    const auto& data_obj = data_it->second.get_object();
    const auto items_it = data_obj.find("items");
    if (items_it == data_obj.end() || !items_it->second.is_array()) {
        err = "Missing items array in search response";
        return false;
    }

    std::vector<SearchItem> list;
    const auto& arr = items_it->second.get_array();
    list.reserve(arr.size());
    for (const auto& el : arr) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        SearchItem item;
        item.id = json_str(obj, "id");
        if (item.id.empty()) {
            item.id = json_str(obj, "slug");
        }
        if (item.id.empty()) {
            continue;
        }
        item.title = json_str(obj, "title");
        if (item.title.empty()) {
            item.title = json_str(obj, "name", item.id);
        }
        item.cover = json_str(obj, "cover");
        item.cover_path = cover_cache_path(item.cover, plugin_key);
        item.status = json_str(obj, "status");
        list.push_back(std::move(item));
    }

    total_out = json_int(data_obj, "total", static_cast<int>(list.size()));
    out = std::move(list);
    err.clear();
    return true;
}

} // namespace

void SearchView::select_plugin(const std::string& plugin_key) {
    std::lock_guard lock(mutex_);
    selected_plugin_ = plugin_key;
}

void SearchView::refresh_plugins(const HttpClient& client) {
    {
        std::lock_guard lock(mutex_);
        if (loading_plugins_) {
            return;
        }
        plugins_initialized_ = true;
        loading_plugins_ = true;
        error_.clear();
    }

    worker_.post([this, client]() {
        const HttpResponse resp = client.get("/api/plugins");
        std::vector<PluginInfo> parsed;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon at " + client.base_url()
                                   : "HTTP " + std::to_string(resp.status) + " from /api/plugins";
        } else {
            parse_plugins_payload(resp.body, parsed, err);
        }

        std::lock_guard lock(mutex_);
        loading_plugins_ = false;
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (err.empty()) {
            plugins_ = std::move(parsed);
            const bool still_exists = std::any_of(plugins_.begin(), plugins_.end(),
                                                  [this](const PluginInfo& p) { return p.key == selected_plugin_; });
            if (!still_exists) {
                selected_plugin_ = pick_plugin(plugins_, selected_plugin_);
            }
            error_.clear();
        } else {
            error_ = std::move(err);
        }
    });
}

void SearchView::search(const HttpClient& client, const std::string& plugin_key, const std::string& query) {
    fetch(client, plugin_key, query, 1, false);
}

void SearchView::load_more(const HttpClient& client) {
    std::string plugin_key;
    std::string query;
    int page = 1;
    {
        std::lock_guard lock(mutex_);
        plugin_key = active_result_plugin_;
        query = active_query_;
        page = page_;
    }
    fetch(client, plugin_key, query, page + 1, true);
}

void SearchView::fetch(const HttpClient& client, const std::string& plugin_key, const std::string& query, int page,
                       bool append) {
    if (plugin_key.empty()) {
        return;
    }
    std::uint64_t gen = 0;
    {
        std::lock_guard lock(mutex_);
        // REQ-DGUI-46: a new query supersedes the one in flight instead of
        // being dropped. Dropping left the older result set on screen and
        // read as "every query returns the same rows" (a fast Enter burst
        // only ever let the first request through).
        gen = ++fetch_gen_;
        searching_ = true;
        error_.clear();
    }

    worker_.post([this, client, plugin_key, query, page, append, gen]() {
        const std::string path = "/plugin/" + url_encode(plugin_key) + "/search?title=" + url_encode(query) +
                                 "&page=" + std::to_string(page) + "&limit=24";
        const HttpResponse resp = client.get(path);
        std::vector<SearchItem> items;
        int total = -1;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon at " + client.base_url()
                                   : "HTTP " + std::to_string(resp.status) + " from plugin search";
        } else {
            parse_search_payload(resp.body, plugin_key, items, total, err);
        }

        std::lock_guard lock(mutex_);
        // REQ-DGUI-46: a superseded fetch never publishes -- its answer is for
        // a query the user already replaced, and it must not clear searching_
        // for the newer one still in flight.
        if (gen != fetch_gen_) {
            return;
        }
        searching_ = false;
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (err.empty()) {
            // REQ-DGUI-33 / D2: append only onto the set the page was requested
            // for; anything else lands as a fresh page-1 result set.
            const bool onto_same_set = append && plugin_key == active_result_plugin_ && query == active_query_;
            active_result_plugin_ = plugin_key;
            if (onto_same_set) {
                results_.insert(results_.end(), items.begin(), items.end());
            } else {
                results_ = std::move(items);
            }
            active_query_ = query;
            page_ = page;
            total_results_ = total;
            error_.clear();
        } else {
            error_ = std::move(err);
        }
    });
}

void SearchView::save_manga(const HttpClient& client, const std::string& plugin_key, const SearchItem& item) {
    {
        std::lock_guard lock(mutex_);
        for (auto& entry : results_) {
            if (entry.id == item.id) {
                entry.saving = true;
                break;
            }
        }
    }

    const std::string item_id = item.id;
    const std::string item_title = item.title;
    const std::string item_cover = item.cover;

    worker_.post([this, client, plugin_key, item_id, item_title, item_cover]() {
        const detail::SaveLibraryRequest req{plugin_key, item_id, item_title, item_cover};
        std::string payload;
        if (const auto ec = glz::write_json(req, payload); ec != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            error_ = "Failed to serialize save request";
            return;
        }
        const HttpResponse resp = client.post_json("/api/library", payload);

        bool saved_ok = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to save manga"
                                   : "HTTP " + std::to_string(resp.status) + " from POST /api/library";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    saved_ok = true;
                } else {
                    err = json_str(root, "error", "Failed to save manga");
                }
            } else {
                err = "Invalid JSON response from POST /api/library";
            }
        }

        std::lock_guard lock(mutex_);
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        for (auto& entry : results_) {
            if (entry.id == item_id) {
                entry.saving = false;
                if (saved_ok) {
                    entry.saved = true;
                }
                break;
            }
        }
        if (saved_ok) {
            mark_library_dirty_ = true;
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

void SearchView::render(AppState& state) {
    bool should_init = false;
    bool loading_plugins = false;
    bool searching = false;
    std::string error;
    std::vector<PluginInfo> plugins;
    std::string selected_plugin;
    std::string result_plugin;
    std::vector<SearchItem> results;
    int total_results = -1;

    {
        std::lock_guard lock(mutex_);
        if (has_online_update_) {
            state.report_request(last_online_);
            has_online_update_ = false;
        }
        if (mark_library_dirty_) {
            state.library_dirty = true;
            mark_library_dirty_ = false;
        }
        should_init = !plugins_initialized_;
        loading_plugins = loading_plugins_;
        searching = searching_;
        error = error_;
        plugins = plugins_;
        selected_plugin = selected_plugin_;
        result_plugin = active_result_plugin_;
        results = results_;
        total_results = total_results_;
    }

    // REQ-DGUI-37: the plugin list and the last query both failed while the daemon
    // was down; the latch would keep the empty grid up forever.
    const bool resync = state.take_resync(resync_seen_);
    if (resync) {
        plugins_initialized_ = false;
        should_init = true;
        if (!result_plugin.empty() && !searching) {
            std::string retry_query;
            {
                std::lock_guard lock(mutex_);
                retry_query = active_query_;
            }
            if (!retry_query.empty() && !error.empty()) {
                fetch(state.client, result_plugin, retry_query, 1, false);
            }
        }
    }

    if (should_init) {
        refresh_plugins(state.client);
    }

    // REQ-DGUI-05: migrate mode prefills the old title once per migration; the
    // user then searches each plugin for the replacement.
    if (state.migrating() != migrate_prefilled_) {
        migrate_prefilled_ = state.migrating();
        if (migrate_prefilled_) {
            std::snprintf(query_buf_, sizeof(query_buf_), "%s", state.migrate_from.title.c_str());
            state.request_redraw = true;
        }
    }

    std::string preview = "No enabled plugins";
    for (const auto& p : plugins) {
        if (p.key == selected_plugin) {
            preview = p.name;
            break;
        }
    }

    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::BeginCombo("##search_plugin", preview.c_str())) {
        for (const auto& p : plugins) {
            const bool is_selected = (p.key == selected_plugin);
            // Logo inside the open dropdown only: the closed combo draws its preview
            // text itself and cannot host an image. Missing/SVG logos render nothing.
            const Texture logo = state.textures.get("/plugin/" + url_encode(p.key) + "/logo");
            if (logo.valid()) {
                constexpr float kSize = 18.0f;
                const float scale = kSize / static_cast<float>(std::max(logo.width, logo.height));
                ImGui::Image(static_cast<ImTextureID>(logo.id),
                             ImVec2(static_cast<float>(logo.width) * scale,
                                    static_cast<float>(logo.height) * scale));
                ImGui::SameLine();
            }
            const std::string label = p.name + " (" + p.key + ")";
            if (ImGui::Selectable(label.c_str(), is_selected)) {
                std::lock_guard lock(mutex_);
                selected_plugin_ = p.key;
                selected_plugin = p.key;
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(280.0f);
    const bool enter_pressed = ImGui::InputTextWithHint("##search_query", "Search manga...", query_buf_,
                                                        sizeof(query_buf_), ImGuiInputTextFlags_EnterReturnsTrue);

    ImGui::SameLine();
    ImGui::BeginDisabled(selected_plugin.empty());
    const bool search_clicked = ImGui::Button("Search");
    ImGui::EndDisabled();

    // REQ-DGUI-46: a new query supersedes one in flight, so the button and Enter
    // stay live while searching -- gating them on `searching` silently dropped
    // the user's newer query and left the older result set on screen.
    if ((enter_pressed || search_clicked) && !selected_plugin.empty()) {
        search(state.client, selected_plugin, query_buf_);
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(loading_plugins);
    if (ImGui::Button("Reload Plugins")) {
        refresh_plugins(state.client);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (searching) {
        ImGui::TextDisabled("Searching...");
    } else if (loading_plugins) {
        ImGui::TextDisabled("Loading plugins...");
    } else if (total_results >= 0) {
        ImGui::TextDisabled("%d results", total_results);
    }

    if (!error.empty()) {
        ImGui::TextColored(dgui::colors::kDanger, "%s", error.c_str());
    }

    // REQ-DGUI-31: the migrate banner names the entry being replaced and offers
    // the only way out (the Search page has no other cancel affordance).
    if (state.migrating()) {
        ImGui::TextColored(dgui::colors::kWarn, "Migrating: %s", state.migrate_from.title.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("(%s / %s) -- open a result, then Migrate here",
                            state.migrate_from.plugin.c_str(), state.migrate_from.id.c_str());
        ImGui::SameLine();
        if (ImGui::Button("Cancel migration")) {
            state.cancel_migrate();
            state.request_redraw = true;
        }
        // A failed attempt keeps the pending source, so the banner above still
        // reads as "in progress". Show the cause here instead of leaving the
        // user staring at a migration that will never finish.
        if (!state.migrate_error.empty()) {
            ImGui::TextColored(dgui::colors::kDanger, "Migrate failed: %s", state.migrate_error.c_str());
        }
    }

    ImGui::Separator();

    if (plugins.empty() && !loading_plugins && error.empty()) {
        ImGui::TextDisabled("No enabled plugins available.");
        if (ImGui::Button("Reload Plugins")) {
            refresh_plugins(state.client);
        }
        return;
    }

    if (results.empty()) {
        if (!searching && total_results == 0) {
            ImGui::TextDisabled("No results for this search.");
        } else if (!searching && total_results < 0) {
            ImGui::TextDisabled("Select a plugin and enter a query to search.");
        }
        return;
    }

    ImGui::BeginChild("SearchGridScroll", ImVec2(0.0f, 0.0f), false);

    const GridMetrics grid = compute_grid_metrics(ImGui::GetContentRegionAvail().x);
    const std::string& item_plugin = result_plugin.empty() ? selected_plugin : result_plugin;

    for (std::size_t idx = 0; idx < results.size(); ++idx) {
        const SearchItem& item = results[idx];
        if (idx % static_cast<std::size_t>(grid.cols) != 0) {
            ImGui::SameLine();
        }

        ImGui::PushID(static_cast<int>(idx));
        ImGui::BeginChild("SearchCard", ImVec2(grid.card_w, grid.card_h), ImGuiChildFlags_Borders,
                          kCardChildFlags);

        // REQ-DGUI-28: a result card behaves like a library card -- cover and
        // title open Detail -- and Detail remembers it came from Search.
        const ImVec2 cover_min = ImGui::GetCursorScreenPos();
        render_cover_box(state.textures, item.cover_path, ImVec2(grid.cover_w, grid.cover_h));
        const ImVec2 cover_max(cover_min.x + grid.cover_w, cover_min.y + grid.cover_h);
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseHoveringRect(cover_min, cover_max)) {
            ImGui::GetWindowDrawList()->AddRect(cover_min, cover_max,
                                               ImGui::ColorConvertFloat4ToU32(dgui::colors::kAccent), 4.0f, 0, 2.0f);
            ImGui::SetTooltip("Open %s", item.title.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                state.open_detail(item_plugin, item.id, item.title, View::Search);
            }
        }

        render_card_title(item.title);
        const ImVec2 title_min = ImGui::GetItemRectMin();
        const ImVec2 title_max = ImGui::GetItemRectMax();
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseHoveringRect(title_min, title_max) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            state.open_detail(item_plugin, item.id, item.title, View::Search);
        }

        if (!item.status.empty()) {
            ImGui::TextDisabled("%s", item.status.c_str());
        } else {
            ImGui::TextDisabled("%s", state.plugin_label(item_plugin).c_str());
        }

        const float btn_avail = ImGui::GetContentRegionAvail().x;
        if (state.migrating()) {
            // REQ-DGUI-31: a candidate is never saved as a second entry; the
            // migration replaces the old one, so Save would only duplicate it.
            if (ImGui::Button("Open", ImVec2(btn_avail, 0.0f))) {
                state.open_detail(item_plugin, item.id, item.title, View::Search);
            }
        } else {
            const float half_w = std::max(40.0f, (btn_avail - grid.spacing_x) * 0.5f);
            if (ImGui::Button("Open", ImVec2(half_w, 0.0f))) {
                state.open_detail(item_plugin, item.id, item.title, View::Search);
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(item.saving || item.saved);
            // "In Library" when already saved: a Save click that silently no-ops reads as broken.
            const char* save_label = item.saved ? "In Library" : (item.saving ? "Saving..." : "Save");
            if (ImGui::Button(save_label, ImVec2(half_w, 0.0f))) {
                save_manga(state.client, item_plugin, item);
            }
            ImGui::EndDisabled();
        }

        ImGui::EndChild();
        ImGui::PopID();
    }

    // REQ-DGUI-33: the site lazy-loads the next page on scroll; a button at the
    // end of the grid is the same affordance without a scroll-end hook.
    if (search_has_more(results.size(), total_results) && !searching) {
        const std::string label =
            "Load more (" + std::to_string(results.size()) + " of " + std::to_string(total_results) + ")";
        if (ImGui::Button(label.c_str())) {
            load_more(state.client);
            state.request_redraw = true;
        }
    }

    ImGui::EndChild();
}

} // namespace dgui
