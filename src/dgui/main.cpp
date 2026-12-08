#include "app_state.hpp"
#include "ui_style.hpp"
#include "view_admin.hpp"
#include "view_detail.hpp"
#include "view_library.hpp"
#include "view_reader.hpp"
#include "view_search.hpp"
#include "view_tools.hpp"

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
};

constexpr NavItem kNavItems[] = {
    {dgui::View::Library, "Library"},
    {dgui::View::Pinned, "Pinned"},
    {dgui::View::Search, "Search"},
    {dgui::View::Plugins, "Plugins"},
    {dgui::View::Settings, "Settings"},
    {dgui::View::Logs, "Logs"},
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

    // Nav rows are flat text with an emerald left bar on the active one -- the Web header
    // uses a tinted background instead of a bordered button, and buttons here read as
    // clickable cards competing with the grid.
    for (const auto& item : kNavItems) {
        const bool is_active = (state.active_view == item.view);
        const ImVec2 row_min = ImGui::GetCursorScreenPos();
        if (is_active) {
            ImGui::GetWindowDrawList()->AddRectFilled(
                row_min, ImVec2(row_min.x + 3.0f, row_min.y + 32.0f), ImGui::ColorConvertFloat4ToU32(dgui::colors::kAccent),
                2.0f);
        }
        ImGui::PushStyleColor(ImGuiCol_Button, is_active ? dgui::colors::kFrame : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, dgui::colors::kHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, dgui::colors::kBorder);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, is_active ? dgui::colors::kText : dgui::colors::kTextDim);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        if (ImGui::Button(item.label, ImVec2(-1.0f, 32.0f))) {
            state.active_view = item.view;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(5);
    }
    ImGui::PopStyleVar();

    // Library summary + plugin navigator (Web home.mustache aside). Cards drive the
    // Library filter, so they stay useful while Pinned is the active page.
    const dgui::LibrarySummary summary = library_view.summary();
    if (summary.total > 0) {
        ImGui::Spacing();
        ImGui::TextDisabled("LIBRARY");
        ImGui::Spacing();
        const auto card = [&](const char* id, const char* label, int value) {
            ImGui::PushID(id);
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%d", value);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
            if (ImGui::Button(buf, ImVec2(-1.0f, 0.0f))) {
                state.active_view = dgui::View::Library;
                library_view.reset_filters();
            }
            ImGui::PopStyleVar();
            ImGui::TextDisabled("%s", label);
            ImGui::PopID();
        };
        card("total", "titles", summary.total);
        // Web hides the chip when nothing is duplicated (x-show="hasDup"); a card that
        // can only ever show an empty grid is worse than no card.
        if (summary.duplicates > 0) {
            ImGui::PushID("dup");
            char dup_buf[48];
            std::snprintf(dup_buf, sizeof(dup_buf), "%d", summary.duplicates);
            if (ImGui::Button(dup_buf, ImVec2(-1.0f, 0.0f))) {
                state.active_view = dgui::View::Library;
                library_view.toggle_duplicates();
            }
            ImGui::TextDisabled("duplicates");
            ImGui::PopID();
        }
        ImGui::TextDisabled("%d pinned  %d done  %d unread", summary.pinned, summary.done, summary.unread);

        ImGui::Spacing();
        ImGui::TextDisabled("PLUGINS");
        ImGui::Spacing();
        const std::string active = library_view.plugin_filter();
        const auto plugin_row = [&](const std::string& plugin, int titles) {
            const bool on = active == plugin;
            ImGui::PushID(plugin.c_str());
            ImGui::PushStyleColor(ImGuiCol_Button, on ? dgui::colors::kFrame : ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, dgui::colors::kHover);
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Text, on ? dgui::colors::kText : dgui::colors::kTextDim);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
            char label[160];
            if (plugin.empty()) {
                std::snprintf(label, sizeof(label), "All plugins  (%d)", titles);
            } else {
                std::snprintf(label, sizeof(label), "%s  (%d)", plugin.c_str(), titles);
            }
            if (ImGui::Button(label, ImVec2(-1.0f, 0.0f))) {
                state.active_view = dgui::View::Library;
                library_view.filter_plugin(plugin);
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(4);
            ImGui::PopID();
        };
        plugin_row({}, summary.total); // "All plugins"
        // 48 plugins do not fit 220px, so the navigator scrolls inside the leftover
        // height and the daemon status footer stays pinned below it.
        const float footer_h = ImGui::GetTextLineHeightWithSpacing() * 2.6f + ImGui::GetStyle().ItemSpacing.y * 2.0f;
        ImGui::BeginChild("PluginNav", ImVec2(0.0f, -footer_h), false);
        for (const auto& p : summary.plugins) {
            plugin_row(p.plugin, p.titles);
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
    if (state.daemon_online) {
        ImGui::TextColored(dgui::colors::kAccent, "Daemon: Online");
    } else {
        ImGui::TextColored(dgui::colors::kWarn, "Daemon: Offline");
    }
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
        plugins_view.render(state);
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

int main(int /*argc*/, char** /*argv*/) {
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
        dgui::AppState state;
        dgui::LibraryView library_view;
        dgui::SearchView search_view;
        dgui::DetailView detail_view;
        dgui::ReaderView reader_view;
        dgui::PluginsView plugins_view;
        dgui::SettingsView settings_view;
        dgui::LogsView logs_view;

        bool popup_last = false;
        while (!glfwWindowShouldClose(window)) {
            // Smooth scroll/zoom keeps asking for frames until the canvas settles; a timeout (not
            // glfwPostEmptyEvent) bounds the animation to ~120 fps instead of spinning flat out.
            if (reader_view.animating()) {
                glfwWaitEventsTimeout(1.0 / 120.0);
            } else {
                glfwWaitEvents();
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
