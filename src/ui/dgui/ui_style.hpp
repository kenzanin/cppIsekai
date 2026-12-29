#pragma once

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <system_error>

namespace dgui {

/**
 * \brief Zinc + emerald palette mirroring the Web UI's Tailwind classes.
 *
 * The Web UI is the reference (templates/, Tailwind classes): zinc-950 body, zinc-900
 * panels, zinc-800 frames, emerald for success/active, amber for warnings,
 * red for destructive. Keeping DGUI on the same tokens makes the two UIs feel
 * like one product instead of ImGui's default blue theme next to a dark Web UI.
 */
namespace colors {
inline constexpr ImVec4 kBg{0.035f, 0.035f, 0.043f, 1.0f};          // zinc-950 #09090b
inline constexpr ImVec4 kPanel{0.094f, 0.094f, 0.106f, 1.0f};       // zinc-900 #18181b
inline constexpr ImVec4 kFrame{0.153f, 0.153f, 0.165f, 1.0f};       // zinc-800 #27272a
inline constexpr ImVec4 kHover{0.247f, 0.247f, 0.275f, 1.0f};       // zinc-700 #3f3f46
inline constexpr ImVec4 kBorder{0.247f, 0.247f, 0.275f, 0.71f};     // zinc-700 a=180
inline constexpr ImVec4 kText{0.957f, 0.957f, 0.961f, 1.0f};        // zinc-100
inline constexpr ImVec4 kTextDim{0.631f, 0.631f, 0.667f, 1.0f};     // zinc-400
inline constexpr ImVec4 kTextFaint{0.443f, 0.443f, 0.494f, 1.0f};   // zinc-500
inline constexpr ImVec4 kAccent{0.204f, 0.827f, 0.600f, 1.0f};      // emerald-400
inline constexpr ImVec4 kWarn{0.988f, 0.827f, 0.302f, 1.0f};        // amber-300
inline constexpr ImVec4 kDanger{0.973f, 0.443f, 0.443f, 1.0f};      // red-400
} // namespace colors

/**
 * \brief Font Awesome glyphs (UTF-8) rendered from the Nerd Font patched face.
 *
 * Detail actions are icon-only like the Web detail, with the full text in a tooltip;
 * the glyphs live here so a copy-paste mistake shows up in one test instead of on screen.
 */
namespace icons {
inline constexpr const char* kRefresh = "\xef\x80\xa1";      // fa-refresh
inline constexpr const char* kDownload = "\xef\x80\x99";     // fa-download
inline constexpr const char* kEraser = "\xef\x84\xad";       // fa-eraser
inline constexpr const char* kTrash = "\xef\x87\xb8";        // fa-trash
inline constexpr const char* kPin = "\xef\x82\x8d";          // fa-thumbtack
inline constexpr const char* kEyeSlash = "\xef\x81\xb0";     // fa-eye-slash
inline constexpr const char* kPencil = "\xef\x81\x84";       // fa-pencil-square
inline constexpr const char* kPicture = "\xef\x80\xbe";      // fa-picture-o
inline constexpr const char* kExchange = "\xef\x83\xac";     // fa-exchange
inline constexpr const char* kArrowLeft = "\xef\x81\xa0";    // fa-arrow-left
inline constexpr const char* kCheckSquare = "\xef\x85\x8a";  // fa-check-square
inline constexpr const char* kMinusSquare = "\xef\x85\x86";  // fa-minus-square
inline constexpr const char* kPlay = "\xef\x81\x8b";          // fa-play
inline constexpr const char* kBook = "\xef\x80\xad";          // fa-book
inline constexpr const char* kSearch = "\xef\x80\x82";        // fa-search
inline constexpr const char* kPuzzle = "\xef\x84\xae";        // fa-puzzle-piece
inline constexpr const char* kGear = "\xef\x80\x93";          // fa-gear
inline constexpr const char* kTerminal = "\xef\x84\xa0";      // fa-terminal
inline constexpr const char* kList = "\xef\x83\x89";          // fa-reorder
inline constexpr const char* kFiles = "\xef\x83\x85";         // fa-files-o
} // namespace icons

/**
 * \brief Initialize ImGui zinc styling and load a readable TTF font.
 * \param scale UI and font scale multiplier (defaults to 1.0f).
 */
inline void init_style_and_fonts(float scale = 1.0f) {
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle{}; // start from defaults, then recolor every role below
    ImGui::StyleColorsDark();

    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(12.0f, 7.0f);
    style.CellPadding = ImVec2(8.0f, 5.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.WindowRounding = 8.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.ScrollbarSize = 12.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = colors::kText;
    c[ImGuiCol_TextDisabled] = colors::kTextFaint;
    c[ImGuiCol_WindowBg] = colors::kBg;
    c[ImGuiCol_ChildBg] = colors::kPanel;
    c[ImGuiCol_PopupBg] = colors::kFrame;
    c[ImGuiCol_Border] = colors::kBorder;
    c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_FrameBg] = colors::kFrame;
    c[ImGuiCol_FrameBgHovered] = colors::kHover;
    c[ImGuiCol_FrameBgActive] = colors::kBorder;
    c[ImGuiCol_TitleBg] = colors::kPanel;
    c[ImGuiCol_TitleBgActive] = colors::kPanel;
    c[ImGuiCol_MenuBarBg] = colors::kPanel;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = colors::kHover;
    c[ImGuiCol_ScrollbarGrabHovered] = colors::kBorder;
    c[ImGuiCol_ScrollbarGrabActive] = colors::kTextFaint;
    c[ImGuiCol_CheckMark] = colors::kAccent;
    c[ImGuiCol_SliderGrab] = colors::kAccent;
    c[ImGuiCol_SliderGrabActive] = colors::kAccent;
    c[ImGuiCol_Button] = colors::kFrame;
    c[ImGuiCol_ButtonHovered] = colors::kHover;
    c[ImGuiCol_ButtonActive] = colors::kBorder;
    c[ImGuiCol_Header] = colors::kFrame;
    c[ImGuiCol_HeaderHovered] = colors::kHover;
    c[ImGuiCol_HeaderActive] = colors::kBorder;
    c[ImGuiCol_Separator] = colors::kBorder;
    c[ImGuiCol_SeparatorHovered] = colors::kTextFaint;
    c[ImGuiCol_SeparatorActive] = colors::kAccent;
    c[ImGuiCol_TableHeaderBg] = colors::kPanel;
    c[ImGuiCol_TableBorderStrong] = colors::kBorder;
    c[ImGuiCol_TableBorderLight] = ImVec4(colors::kBorder.x, colors::kBorder.y, colors::kBorder.z, 0.35f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.02f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(colors::kAccent.x, colors::kAccent.y, colors::kAccent.z, 0.35f);
    c[ImGuiCol_NavHighlight] = colors::kAccent;
    c[ImGuiCol_NavWindowingHighlight] = colors::kAccent;

    if (scale != 1.0f) {
        style.ScaleAllSizes(scale);
    }

    ImGuiIO& io = ImGui::GetIO();
    const float font_size = 17.0f * scale;
    // The Nerd Font face is Noto Sans with the Font Awesome range merged in, so the
    // icon-only action buttons render next to plain text from one font.
    static constexpr const char* kFontCandidates[] = {
        "/usr/share/fonts/TTF/NotoSansNerdFont-Regular.ttf",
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
        return;
    }

    // The Nerd Font face is Latin + Font Awesome only, so a title with Japanese/Korean
    // or CJK punctuation (【】〜★) would draw fallback boxes. Merge a CJK face into the
    // same ImFont so one PushFont still covers text and icons; ImGui 1.92 rasterizes
    // glyphs lazily (RendererHasTextures), so the 44k-glyph face costs nothing until a
    // glyph is actually drawn. Face 0 of NotoSansCJK is the JP face, whose cmap already
    // covers JP/KR/SC/TC/HK.
    static constexpr const char* kFallbackCandidates[] = {
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/win10/ARIALUNI.TTF",
    };
    for (const char* path : kFallbackCandidates) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            continue;
        }
        ImFontConfig merge;
        merge.MergeMode = true; // keep the Latin/icons face for ASCII, fill only its gaps
        merge.FontNo = 0;
        if (io.Fonts->AddFontFromFileTTF(path, font_size, &merge) != nullptr) {
            break;
        }
    }

    // Arabic script (Kurdish Sorani titles, Arabic scanlation names) is in neither face
    // above. ImGui does no shaping, so the glyphs come out isolated and in logical order,
    // but that still beats the fallback boxes.
    static constexpr const char* kArabicCandidates[] = {
        "/usr/share/fonts/noto/NotoSansArabic-Regular.ttf",
        "/usr/share/fonts/win10/NotoSansArabic-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
    };
    for (const char* path : kArabicCandidates) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            continue;
        }
        ImFontConfig merge;
        merge.MergeMode = true;
        merge.FontNo = 0;
        if (io.Fonts->AddFontFromFileTTF(path, font_size, &merge) != nullptr) {
            break;
        }
    }

    // Thai titles are in none of the faces above. Merge Noto Sans Thai into the same
    // font; ImGui does no shaping, so combining vowels/tone marks are sequential, but
    // at least the glyphs render instead of boxes.
    static constexpr const char* kThaiCandidates[] = {
        "/usr/share/fonts/noto/NotoSansThai-Regular.ttf",
        "/usr/share/fonts/win10/tahoma.ttf",
    };
    for (const char* path : kThaiCandidates) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            continue;
        }
        ImFontConfig merge;
        merge.MergeMode = true;
        merge.FontNo = 0;
        if (io.Fonts->AddFontFromFileTTF(path, font_size, &merge) != nullptr) {
            break;
        }
    }
}

/**
 * \brief Draw a pill-shaped toggle chip: tinted emerald when on, muted frame when off.
 * \return true on click (caller advances its tri-state).
 */
inline bool chip_button(const char* label, bool on) {
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(colors::kAccent.x, colors::kAccent.y, colors::kAccent.z, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_Text, colors::kAccent);
        ImGui::PushStyleColor(ImGuiCol_Border,
                              ImVec4(colors::kAccent.x, colors::kAccent.y, colors::kAccent.z, 0.55f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, colors::kFrame);
        ImGui::PushStyleColor(ImGuiCol_Text, colors::kTextDim);
        ImGui::PushStyleColor(ImGuiCol_Border, colors::kBorder);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
    const bool clicked = ImGui::SmallButton(label);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    return clicked;
}

/**
 * \brief Icon-only action button: one glyph, full text in the hover tooltip.
 *
 * Uses the shared FramePadding so button_run_width() keeps measuring a run of
 * icons correctly for right alignment. \p on lights a toggle that is currently
 * engaged (pin, dim, the open enrichment picker) with the same emerald tint
 * chip_button uses, so on/off reads without a hover tooltip.
 */
inline bool icon_button(const char* glyph, const char* tooltip, bool on = false) {
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(colors::kAccent.x, colors::kAccent.y, colors::kAccent.z, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_Text, colors::kAccent);
        ImGui::PushStyleColor(ImGuiCol_Border,
                              ImVec4(colors::kAccent.x, colors::kAccent.y, colors::kAccent.z, 0.55f));
    }
    const bool clicked = ImGui::Button(glyph);
    if (on) {
        ImGui::PopStyleColor(3);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", tooltip);
    }
    return clicked;
}

/**
 * \brief Total width a run of buttons occupies, including inter-item spacing.
 */
inline float button_run_width(std::initializer_list<const char*> labels) {
    const ImGuiStyle& style = ImGui::GetStyle();
    float w = 0.0f;
    for (const char* label : labels) {
        w += ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f + style.ItemSpacing.x;
    }
    return w - style.ItemSpacing.x;
}

/**
 * \brief One left-aligned sidebar row: icon, label, optional right-aligned count.
 *
 * ImGui::Button centers its label, which is why the sidebar read as a stack of
 * centered chips. This draws the row itself (InvisibleButton for hit-testing +
 * DrawList for the pixels) so icon and label start at the same x on every row and
 * the whole width stays clickable. \p tex is a plugin logo texture; 0 falls back
 * to the Font Awesome glyph (SVG/missing logos never decode).
 * \return true on click.
 */
inline bool sidebar_row(const char* id, const char* glyph, const char* label, bool active,
                        const char* right_text = nullptr, ImTextureID tex = 0) {
    constexpr float kHeight = 30.0f;
    constexpr float kIcon = 16.0f;
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);

    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##row", ImVec2(width, kHeight));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + width, pos.y + kHeight);
    if (active || hovered) {
        draw->AddRectFilled(pos, max, ImGui::ColorConvertFloat4ToU32(active ? colors::kFrame : colors::kHover),
                            style.FrameRounding);
    }
    if (active) {
        draw->AddRectFilled(pos, ImVec2(pos.x + 3.0f, max.y), ImGui::ColorConvertFloat4ToU32(colors::kAccent), 2.0f);
    }

    const ImU32 text_col = ImGui::ColorConvertFloat4ToU32(active ? colors::kText : colors::kTextDim);
    const float mid_y = pos.y + kHeight * 0.5f;
    float x = pos.x + style.FramePadding.x;
    if (tex != 0) {
        draw->AddImage(tex, ImVec2(x, mid_y - kIcon * 0.5f), ImVec2(x + kIcon, mid_y + kIcon * 0.5f));
        x += kIcon + style.ItemInnerSpacing.x;
    } else {
        const ImVec2 glyph_size = ImGui::CalcTextSize(glyph);
        draw->AddText(ImVec2(x, mid_y - glyph_size.y * 0.5f), text_col, glyph);
        x += glyph_size.x + style.ItemInnerSpacing.x;
    }
    draw->AddText(ImVec2(x, mid_y - ImGui::GetTextLineHeight() * 0.5f), text_col, label);

    if (right_text != nullptr) {
        const ImVec2 right_size = ImGui::CalcTextSize(right_text);
        draw->AddText(ImVec2(max.x - right_size.x - style.FramePadding.x, mid_y - right_size.y * 0.5f),
                      ImGui::ColorConvertFloat4ToU32(colors::kTextFaint), right_text);
    }
    return clicked;
}

/**
 * \brief Move the cursor so an item of \p run_width ends at the right content edge.
 */
inline void right_align(float run_width) {
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - run_width);
}

/**
 * \brief Section header with a muted count, e.g. "PINNED   41", plus a hairline to the right.
 */
inline void section_header(const char* label, std::size_t count) {
    char count_buf[32];
    std::snprintf(count_buf, sizeof(count_buf), "%zu", count);
    ImGui::TextColored(colors::kTextDim, "%s", label);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", count_buf);
    // Hairline after the count instead of SeparatorText: SeparatorText draws its label
    // over the line, which clipped the section name at the left edge.
    ImGui::SameLine();
    const ImVec2 line_start = ImGui::GetCursorScreenPos();
    const float line_y = line_start.y + ImGui::GetTextLineHeight() * 0.5f;
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(line_start.x + ImGui::GetStyle().ItemSpacing.x, line_y),
        ImVec2(line_start.x + ImGui::GetContentRegionAvail().x, line_y),
        ImGui::ColorConvertFloat4ToU32(colors::kBorder), 1.0f);
    ImGui::Dummy(ImVec2(0.0f, ImGui::GetTextLineHeight()));
}

} // namespace dgui
