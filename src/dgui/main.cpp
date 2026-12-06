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
    {dgui::View::Search, "Search"},
    {dgui::View::Plugins, "Plugins"},
    {dgui::View::Settings, "Settings"},
    {dgui::View::Logs, "Logs"},
    {dgui::View::Enrichment, "Enrichment"},
    {dgui::View::Migrate, "Migrate"},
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
    if (v == dgui::View::Enrichment) {
        return "Enrichment";
    }
    if (v == dgui::View::Migrate) {
        return "Migrate";
    }
    for (const auto& item : kNavItems) {
        if (item.view == v) {
            return item.label;
        }
    }
    return "";
}

void render_sidebar(dgui::AppState& state) {
    ImGui::BeginChild("Sidebar", ImVec2(200, 0), true);

    ImGui::TextUnformatted("cppIsekai");
    ImGui::SameLine();
    ImGui::TextDisabled("v0.2.0");
    ImGui::Separator();

    ImGui::TextDisabled("Navigation");
    const ImVec4 active_btn_col = ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
    for (const auto& item : kNavItems) {
        const bool is_active = (state.active_view == item.view);
        if (is_active) {
            ImGui::PushStyleColor(ImGuiCol_Button, active_btn_col);
        }
        if (ImGui::Button(item.label, ImVec2(-1.0f, 36.0f))) {
            state.active_view = item.view;
        }
        if (is_active) {
            ImGui::PopStyleColor();
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Display");
    ImGui::Checkbox("Hide Done", &state.hide_done);

    const float footer_height = ImGui::GetFrameHeightWithSpacing() * 2.2f;
    const float avail_y = ImGui::GetContentRegionAvail().y;
    if (avail_y > footer_height) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail_y - footer_height);
    }

    ImGui::Separator();
    if (state.daemon_online) {
        ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.50f, 1.0f), "Daemon: Online");
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.25f, 1.0f), "Daemon: Offline");
    }
    ImGui::TextDisabled("%s", state.client.base_url().c_str());

    ImGui::EndChild();
}

void render_content(dgui::AppState& state, dgui::LibraryView& library_view, dgui::SearchView& search_view,
                    dgui::DetailView& detail_view, dgui::ReaderView& reader_view, dgui::PluginsView& plugins_view,
                    dgui::SettingsView& settings_view, dgui::LogsView& logs_view,
                    dgui::EnrichmentView& enrich_view, dgui::MigrateView& migrate_view) {
    ImGui::BeginChild("Content", ImVec2(0, 0), false);

    ImGui::Text("%s", view_label(state.active_view));
    ImGui::Separator();

    switch (state.active_view) {
    case dgui::View::Library:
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
    case dgui::View::Enrichment:
        enrich_view.render(state);
        break;
    case dgui::View::Migrate:
        migrate_view.render(state);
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
        dgui::EnrichmentView enrich_view;
        dgui::MigrateView migrate_view;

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
            render_sidebar(state);
            ImGui::SameLine();
            render_content(state, library_view, search_view, detail_view, reader_view, plugins_view, settings_view,
                           logs_view, enrich_view, migrate_view);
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
            // after drawing around it (e.g. the cover toggle) asks the same way.
            if (state.active_view != view_before || state.request_redraw) {
                state.request_redraw = false;
                glfwPostEmptyEvent();
            }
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
