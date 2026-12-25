#include "view_tools.hpp"
#include "app_state.hpp"
#include "ui_style.hpp"
#include "view_admin.hpp"
#include "view_detail.hpp"
#include "view_library.hpp"
#include "view_reader.hpp"
#include "view_search.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GL/gl.h>
#include <GLFW/glfw3.h>

#include <cstdio>

namespace {

struct NavItem {
    dgui::View view;
    const char* label;
    const char* glyph;
};

constexpr NavItem kNavItems[] = {
    {dgui::View::Library, "Library", dgui::icons::kBook},
    {dgui::View::Pinned, "Pinned", dgui::icons::kPin},
    {dgui::View::Search, "Search", dgui::icons::kSearch},
    {dgui::View::Plugins, "Plugins", dgui::icons::kPuzzle},
    {dgui::View::Settings, "Settings", dgui::icons::kGear},
    {dgui::View::Logs, "Logs", dgui::icons::kTerminal},
};

void glfw_error_callback(int error, const char* description) {
    std::fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

const char* view_label(dgui::View v) {
    if (v == dgui::View::Detail) {
        return "Detail";
    }
    if (v == dgui::View::Reader) {
        return "Reader";
    }
    for (const auto& item : kNavItems) {
        if (item.view == v) {
            return item.label;
        }
    }
    return "";
}

void render_sidebar(dgui::AppState& state, dgui::LibraryView& library_view) {
    ImGui::BeginChild("Sidebar", ImVec2(220, 0), ImGuiChildFlags_Borders);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
    ImGui::TextColored(dgui::colors::kText, "cppIsekai");
    ImGui::SameLine();
    ImGui::TextDisabled("v0.2.0");
    ImGui::Spacing();
    ImGui::TextDisabled("NAVIGATION");
    ImGui::Spacing();

    // Nav rows are icon + left-aligned label (Web aside), drawn by sidebar_row because
    // ImGui::Button centers its label and the sidebar read as stacked centered chips.
    for (const auto& item : kNavItems) {
        if (dgui::sidebar_row(item.label, item.glyph, item.label, state.active_view == item.view)) {
            state.active_view = item.view;
        }
    }
    ImGui::PopStyleVar();

    // Library summary + plugin navigator (Web home.mustache aside). Cards drive the
    // Library filter, so they stay useful while Pinned is the active page.
    const dgui::LibrarySummary summary = library_view.summary();
    if (summary.total > 0) {
        ImGui::Spacing();
        ImGui::TextDisabled("LIBRARY");
        ImGui::Spacing();
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", summary.total);
        if (dgui::sidebar_row("total", dgui::icons::kList, "titles", false, buf)) {
            state.active_view = dgui::View::Library;
            library_view.reset_filters();
        }
        // Web hides the chip when nothing is duplicated (x-show="hasDup"); a card that
        // can only ever show an empty grid is worse than no card.
        if (summary.duplicates > 0) {
            std::snprintf(buf, sizeof(buf), "%d", summary.duplicates);
            if (dgui::sidebar_row("dup", dgui::icons::kFiles, "duplicates", false, buf)) {
                state.active_view = dgui::View::Library;
                library_view.toggle_duplicates();
            }
        }
        ImGui::TextDisabled("%d pinned  %d done  %d unread", summary.pinned, summary.done, summary.unread);

        ImGui::Spacing();
        ImGui::TextDisabled("PLUGINS");
        ImGui::Spacing();
        const std::string active = library_view.plugin_filter();
        // 48 plugins do not fit 220px, so the navigator scrolls inside the leftover
        // height and the daemon status footer stays pinned below it.
        const float footer_h = ImGui::GetTextLineHeightWithSpacing() * 2.6f + ImGui::GetStyle().ItemSpacing.y * 2.0f;
        ImGui::BeginChild("PluginNav", ImVec2(0.0f, -footer_h), false);
        std::snprintf(buf, sizeof(buf), "%d", summary.total);
        if (dgui::sidebar_row("all", dgui::icons::kPuzzle, "All plugins", active.empty(), buf)) {
            state.active_view = dgui::View::Library;
            library_view.filter_plugin({});
        }
        for (const auto& p : summary.plugins) {
            // Plugin logo when the daemon has a decodable one (SVG and absent logos fall
            // back to the puzzle glyph). Fetching is gated on visibility: 48 logos queued
            // at once would saturate the texture workers on first paint.
            ImTextureID tex = 0;
            if (ImGui::IsRectVisible(ImVec2(ImGui::GetContentRegionAvail().x, 30.0f))) {
                const dgui::Texture logo = state.textures.get("/plugin/" + dgui::url_encode(p.plugin) + "/logo");
                if (logo.valid()) {
                    tex = static_cast<ImTextureID>(logo.id);
                }
            }
            std::snprintf(buf, sizeof(buf), "%d", p.titles);
            const std::string label = state.plugin_label(p.plugin);
            if (dgui::sidebar_row(p.plugin.c_str(), dgui::icons::kPuzzle, label.c_str(), active == p.plugin, buf, tex)) {
                state.active_view = dgui::View::Library;
                library_view.filter_plugin(p.plugin);
            }
        }
        ImGui::EndChild();
    }

    const float footer_height = ImGui::GetTextLineHeightWithSpacing() * 2.6f;
    // Footer sits at the bottom of whatever height the summary left over: with a
    // large library the navigator already consumed it (its child was sized to -footer_h).
    const float avail_y = ImGui::GetContentRegionAvail().y;
    if (summary.total == 0 && avail_y > footer_height) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail_y - footer_height);
    }

    ImGui::Separator();
    if (state.daemon_online.load()) {
        ImGui::TextColored(dgui::colors::kAccent, "Daemon: Online");
    } else {
        ImGui::TextColored(dgui::colors::kWarn, "Daemon: Offline");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(state.probe_in_flight());
    if (ImGui::SmallButton("Reconnect")) {
        state.probe_now();
        state.request_redraw = true; // the status line was already drawn this frame
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", state.client.base_url().c_str());

    ImGui::EndChild();
}

void render_content(dgui::AppState& state, dgui::LibraryView& library_view, dgui::SearchView& search_view,
                    dgui::DetailView& detail_view, dgui::ReaderView& reader_view, dgui::PluginsView& plugins_view,
                    dgui::SettingsView& settings_view, dgui::LogsView& logs_view) {
    ImGui::BeginChild("Content", ImVec2(0, 0), false);

    // View title: larger, no separator under it -- each view draws its own action row
    // directly below, so a separator there would read as two stacked dividers.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 6.0f));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextColored(dgui::colors::kText, "%s", view_label(state.active_view));
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::Spacing();

    switch (state.active_view) {
    case dgui::View::Library:
    case dgui::View::Pinned:
        library_view.render(state);
        break;
    case dgui::View::Search:
        search_view.render(state);
        break;
    case dgui::View::Detail:
        detail_view.render(state);
        break;
    case dgui::View::Reader:
        reader_view.render(state);
        break;
    case dgui::View::Plugins:
        plugins_view.render(state, library_view, search_view);
        break;
    case dgui::View::Settings:
        settings_view.render(state);
        break;
    case dgui::View::Logs:
        logs_view.render(state);
        break;
    }

    ImGui::EndChild();
}

} // namespace

int main(int argc, char** argv) {
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        return 1;
    }

    const char* glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

    GLFWwindow* window = glfwCreateWindow(1280, 800, "cppIsekai Desktop", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    // This loop renders on events (glfwWaitEvents), so every event that arrives in one wake must be
    // applied in one frame: with trickling, a press+release landing together is split across frames
    // and the release sits queued until some later motion event, which looks like a dead click.
    io.ConfigInputTrickleEventQueue = false;
    dgui::init_style_and_fonts();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    {
        // argv[1] is the daemon base URL (the tray passes its own listen port);
        // otherwise the default 8090 daemon.
        dgui::AppState state{argc > 1 ? argv[1] : "http://127.0.0.1:8090"};
        // Plugin labels are filled by the loop's resync path (REQ-DGUI-37), so an
        // offline launch needs no blocking call here.
        dgui::LibraryView library_view;
        dgui::SearchView search_view;
        dgui::DetailView detail_view;
        dgui::ReaderView reader_view;
        dgui::PluginsView plugins_view;
        dgui::SettingsView settings_view;
        dgui::LogsView logs_view;

        bool popup_last = false;
        // REQ-DGUI-37: liveness is the loop's own job. While a probe is in flight or
        // the daemon is offline the loop must keep waking (2s), and while online the
        // slow probe (15s) is the only thing that notices a daemon that died under a
        // loaded page.
        bool resync_done = false;
        std::uint64_t resync_applied = 0;
        while (!glfwWindowShouldClose(window)) {
            state.maybe_probe();
            const bool probing = state.probe_in_flight();
            const bool offline = !state.daemon_online.load();
            // Smooth scroll/zoom keeps asking for frames until the canvas settles; a timeout (not
            // glfwPostEmptyEvent) bounds the animation to ~120 fps instead of spinning flat out.
            // REQ-DGUI-36: the counters poll follows a prefetch worker that keeps writing
            // after the reader saved its position, so Detail asks for a slow wake-up (the poll
            // runs every 2s) while it is armed.
            if (reader_view.animating()) {
                glfwWaitEventsTimeout(1.0 / 120.0);
            } else if (state.active_view == dgui::View::Detail && detail_view.counters_polling()) {
                glfwWaitEventsTimeout(0.25);
            } else if (probing || offline) {
                glfwWaitEventsTimeout(2.0);
            } else {
                glfwWaitEventsTimeout(15.0);
            }

            // REQ-DGUI-37: an offline -> online edge invalidates every cached failure
            // (covers and pages fetched while the daemon was down stay Failed forever
            // -- retry_failed() had no caller) and re-reads the plugin labels, which
            // were empty when the daemon was unreachable at launch.
            const std::uint64_t resync = state.resync_gen.load();
            if (resync != resync_applied) {
                resync_applied = resync;
                state.textures.retry_failed();
                resync_done = false;
            }
            if (!resync_done && state.daemon_online.load()) {
                resync_done = true;
                state.worker.post([&state] {
                    std::vector<dgui::PluginEntry> rows;
                    std::string err;
                    const auto res = state.client.get("/api/plugins");
                    if (res.ok() && dgui::parse_plugin_entries(res.body, rows, err)) {
                        std::map<std::string, std::string> names;
                        for (auto& row : rows) {
                            if (!row.name.empty()) {
                                names[row.key] = row.name;
                            }
                        }
                        state.set_plugin_names(names);
                        state.request_redraw = true;
                    }
                });
            }

            state.textures.process_uploads();

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();

            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->WorkPos);
            ImGui::SetNextWindowSize(viewport->WorkSize);
            const ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                                ImGuiWindowFlags_NoBringToFrontOnFocus;

            ImGui::Begin("cppIsekaiRoot", nullptr, root_flags);
            const dgui::View view_before = state.active_view;
            // REQ-DGUI-33: drain finished Detail work on every frame. Detail is
            // often not the active view when a migration POST lands (the user
            // moved to Search while the store recomputed dup groups), and a
            // render-only drain would leave the migrate banner pending forever.
            if (detail_view.sync(state)) {
                state.request_redraw = true;
            }
            render_sidebar(state, library_view);
            ImGui::SameLine();
            render_content(state, library_view, search_view, detail_view, reader_view, plugins_view, settings_view,
                           logs_view);
            ImGui::End();

            ImGui::Render();
            int display_w = 0;
            int display_h = 0;
            glfwGetFramebufferSize(window, &display_w, &display_h);
            glViewport(0, 0, display_w, display_h);
            glClearColor(0.10f, 0.10f, 0.12f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            glfwSwapBuffers(window);

            // A view switch mid-frame leaves the rest of that frame drawing the old view;
            // glfwWaitEvents would then sit idle on a half-painted window until the next
            // mouse move, so ask for one more frame immediately. A view that changed state
            // after drawing around it (e.g. the cover toggle) asks the same way. The same trap
            // hits every popup: a combo click only *opens* the popup, and ImGui draws it on the
            // next frame -- which never arrives while the loop sleeps, so the click looks dead
            // until any unrelated event nudges the loop. `state.request_redraw` covers view
            // switches; this covers popups and tooltips that ImGui itself scheduled.
            if (state.active_view != view_before || state.request_redraw) {
                state.request_redraw = false;
                glfwPostEmptyEvent();
            }
            // Every popup (combo, menu, picker) opens on the click frame but is *drawn* on the
            // next one, so with glfwWaitEvents the click looks dead until some unrelated event
            // nudges the loop. Post exactly one extra frame on the closed->open edge: posting
            // while a popup stays open would spin the loop at full CPU.
            const bool popup_now =
                ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
            if (popup_now && !popup_last) {
                glfwPostEmptyEvent();
            }
            popup_last = popup_now;
        }

        state.textures.destroy_gl_resources();
        state.textures.shutdown();
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
