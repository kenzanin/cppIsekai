#pragma once

// Zinc + emerald palette mirroring the Web UI's Tailwind classes (same tokens as
// src/dgui/ui_style.hpp), as FLTK colors.

#include <FL/Enumerations.H>
#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <initializer_list>

namespace dgui2::theme {

/// \brief One RGBA color as the bytes FLTK draws with.
struct Rgba {
    unsigned char r, g, b, a;
};

// zinc-950 body, zinc-900 panels, zinc-800 frames, emerald for success/active,
// amber for warnings, red for destructive -- the Web UI's tokens.
inline constexpr Rgba kBg{9, 9, 11, 255};         // zinc-950
inline constexpr Rgba kPanel{24, 24, 27, 255};    // zinc-900
inline constexpr Rgba kFrame{39, 39, 42, 255};    // zinc-800
inline constexpr Rgba kHover{63, 63, 70, 255};    // zinc-700
inline constexpr Rgba kBorder{63, 63, 70, 180};   // zinc-700 a=180
inline constexpr Rgba kText{244, 244, 245, 255};  // zinc-100
inline constexpr Rgba kTextDim{161, 161, 170, 255};   // zinc-400
inline constexpr Rgba kTextFaint{113, 113, 122, 255}; // zinc-500
inline constexpr Rgba kAccent{52, 211, 153, 255};     // emerald-400
inline constexpr Rgba kWarn{252, 211, 77, 255};       // amber-300
inline constexpr Rgba kDanger{248, 113, 113, 255};    // red-400

/// \brief FLTK color for an RGBA token (alpha is dropped: FLTK has no alpha).
[[nodiscard]] inline Fl_Color color(const Rgba& c) { return fl_rgb_color(c.r, c.g, c.b); }

/// \brief A tint with the token color at the given alpha over the panel, the way
///  ImGui draws a translucent chip fill. FLTK cannot blend, so the mix is done here.
[[nodiscard]] inline Fl_Color mix(const Rgba& fg, float alpha, const Rgba& bg = kPanel) {
    const auto ch = [alpha](unsigned char f, unsigned char b) {
        return static_cast<unsigned char>(static_cast<float>(f) * alpha + static_cast<float>(b) * (1.0f - alpha));
    };
    return fl_rgb_color(ch(fg.r, bg.r), ch(fg.g, bg.g), ch(fg.b, bg.b));
}

// Font Awesome glyphs (UTF-8) from the Nerd Font patched face, copied from
// src/dgui/ui_style.hpp: icon-only controls carry the text in a tooltip.
namespace icons {
inline constexpr const char* kRefresh = "\xef\x80\xa1";     // fa-refresh
inline constexpr const char* kPin = "\xef\x82\x8d";         // fa-thumbtack
inline constexpr const char* kArrowLeft = "\xef\x81\xa0";   // fa-arrow-left
inline constexpr const char* kPlay = "\xef\x81\x8b";        // fa-play
inline constexpr const char* kBook = "\xef\x80\xad";        // fa-book
inline constexpr const char* kSearch = "\xef\x80\x82";      // fa-search
inline constexpr const char* kPuzzle = "\xef\x84\xae";      // fa-puzzle-piece
inline constexpr const char* kGear = "\xef\x80\x93";        // fa-gear
inline constexpr const char* kTerminal = "\xef\x84\xa0";    // fa-terminal
inline constexpr const char* kList = "\xef\x83\x89";        // fa-reorder
inline constexpr const char* kFiles = "\xef\x83\x85";       // fa-files-o
} // namespace icons

/// \brief Load the UI face (Nerd Font + CJK merge) at \p size pixels.
inline void init_fonts(int size = 15) {
    static constexpr const char* kFontCandidates[] = {
        "/usr/share/fonts/TTF/NotoSansNerdFont-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
    };
    for (const char* path : kFontCandidates) {
        if (FILE* f = std::fopen(path, "rb")) {
            std::fclose(f);
            fl_font(FL_HELVETICA, size);
            Fl::set_font(FL_HELVETICA, path);
            return;
        }
    }
}

} // namespace dgui2::theme
