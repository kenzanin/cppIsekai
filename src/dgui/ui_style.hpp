#pragma once

#include <imgui.h>

#include <filesystem>
#include <system_error>

namespace dgui {

/**
 * \brief Initialize ImGui dark theme styling and load a readable TTF font.
 * \param scale UI and font scale multiplier (defaults to 1.0f).
 */
inline void init_style_and_fonts(float scale = 1.0f) {
    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    if (scale != 1.0f) {
        style.ScaleAllSizes(scale);
    }

    ImGuiIO& io = ImGui::GetIO();
    const float font_size = 17.0f * scale;
    static constexpr const char* kFontCandidates[] = {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
    };

    ImFont* loaded_font = nullptr;
    for (const char* path : kFontCandidates) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            loaded_font = io.Fonts->AddFontFromFileTTF(path, font_size);
            if (loaded_font != nullptr) {
                break;
            }
        }
    }

    if (loaded_font == nullptr) {
        ImFontConfig cfg;
        cfg.SizePixels = font_size;
        io.Fonts->AddFontDefault(&cfg);
    }
}

} // namespace dgui
