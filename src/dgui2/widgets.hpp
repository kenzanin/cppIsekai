#pragma once

// Hand-drawn FLTK widgets for the library screen. FLTK's stock widgets cannot
// reproduce dgui's look (flat zinc chrome, pill chips, hover rings), so the
// sidebar rows and grid cards are custom Fl_Widget subclasses that paint
// themselves, the FLTK equivalent of dgui's DrawList helpers.

#include "data.hpp"
#include "theme.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace dgui2 {

/// \brief Shorten \p text with ".." until it fits \p width pixels, cutting on
///  UTF-8 boundaries only (dgui's clip_text).
[[nodiscard]] inline std::string clip_text(const std::string& text, int width) {
    if (fl_width(text.c_str()) <= width) {
        return text;
    }
    for (std::size_t cps = text.size(); cps > 0; --cps) {
        std::string shown = text.substr(0, dgui::utf8_prefix_bytes(text, cps)) + "..";
        if (fl_width(shown.c_str()) <= width) {
            return shown;
        }
    }
    return "..";
}

/// \brief Paint a rounded-ish flat rect: FLTK's box types only know square
///  corners, so the rounded look is a fill plus a 1px inset border.
inline void fill_rect(int x, int y, int w, int h, Fl_Color c) {
    fl_color(c);
    fl_rectf(x, y, w, h);
}

/// \brief Draw one sidebar row: optional 3px active bar, hover fill, icon,
///  left-aligned label and a right-aligned count (dgui::sidebar_row).
class SidebarRow : public Fl_Widget {
public:
    SidebarRow(int x, int y, int w, const char* glyph, std::string label, std::function<void()> on_click)
        : Fl_Widget(x, y, w, 30), glyph_(glyph), label_(std::move(label)), on_click_(std::move(on_click)) {
        box(FL_NO_BOX);
        align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    }

    /// \brief Right-aligned count text, nullptr hides it.
    void right_text(const char* text) {
        right_ = text != nullptr ? text : "";
        redraw();
    }

    /// \brief Highlight the row (the active filter).
    void active(bool on) {
        if (active_ != on) {
            active_ = on;
            redraw();
        }
    }

    void draw() override {
        const int mid = y() + h() / 2;
        if (active_ || hovered_) {
            fill_rect(x() + 1, y(), w() - 2, h(), theme::color(active_ ? theme::kFrame : theme::kHover));
        }
        if (active_) {
            fill_rect(x() + 1, y(), 3, h(), theme::color(theme::kAccent));
        }
        const Fl_Color text_col = theme::color(active_ ? theme::kText : theme::kTextDim);
        fl_font(FL_HELVETICA, 14);
        int tx = x() + 14;
        fl_color(text_col);
        fl_draw(glyph_, tx, mid - fl_height() / 2 + fl_descent() - 1);
        tx += static_cast<int>(fl_width(glyph_)) + 8;
        const int right_w = right_.empty() ? 0 : static_cast<int>(fl_width(right_.c_str())) + 14;
        fl_draw(clip_text(label_, w() - (tx - x()) - right_w).c_str(), tx, mid - fl_height() / 2 + fl_descent() - 1);
        if (!right_.empty()) {
            fl_color(theme::color(theme::kTextFaint));
            fl_draw(right_.c_str(), x() + w() - static_cast<int>(fl_width(right_.c_str())) - 14,
                    mid - fl_height() / 2 + fl_descent() - 1);
        }
    }

    int handle(int event) override {
        switch (event) {
        case FL_ENTER:
            hovered_ = true;
            redraw();
            return 1;
        case FL_LEAVE:
            hovered_ = false;
            redraw();
            return 1;
        case FL_PUSH:
            pushed_ = true;
            redraw();
            return 1;
        case FL_RELEASE:
            if (pushed_ && Fl::event_inside(this)) {
                pushed_ = false;
                if (on_click_) {
                    on_click_();
                }
                return 1;
            }
            pushed_ = false;
            redraw();
            return 1;
        default:
            return Fl_Widget::handle(event);
        }
    }

private:
    const char* glyph_;
    std::string label_;
    std::string right_;
    std::function<void()> on_click_;
    bool active_ = false;
    bool hovered_ = false;
    bool pushed_ = false;
};

/// \brief Section header with a muted count and a hairline to the right
///  (dgui's section_header).
class SectionHeader : public Fl_Widget {
public:
    SectionHeader(int x, int y, int w, std::string label, std::size_t count)
        : Fl_Widget(x, y, w, 22), label_(std::move(label)), count_(count) {
        box(FL_NO_BOX);
    }

    void draw() override {
        char head[96];
        std::snprintf(head, sizeof head, "%s   %zu", label_.c_str(), count_);
        fl_font(FL_HELVETICA, 13);
        fl_color(theme::color(theme::kTextDim));
        fl_draw(head, x() + 4, y() + 15);
        const int line_x = x() + 4 + static_cast<int>(fl_width(head)) + 10;
        if (line_x < x() + w() - 30) {
            fl_color(theme::color(theme::kBorder));
            fl_line(line_x, y() + 9, x() + w() - 30, y() + 9);
        }
    }

private:
    std::string label_;
    std::size_t count_ = 0;
};

/// \brief One library card: cover (or placeholder), clipped title, plugin
///  label, progress and the chips that are true (dgui's render_card).
class Card : public Fl_Widget {
public:
    Card(int x, int y, const GridMetrics& g, Title row, Library& library)
        : Fl_Widget(x, y, g.card_w, g.card_h), title_(std::move(row)), library_(library), metrics_(g) {
        box(FL_NO_BOX);
    }

    /// \brief Re-read the cover from the library; true once it settled. Covers
    ///  finish on a worker, so the card cannot cache them at construction;
    ///  a state change repaints the card (FLTK has no data binding).
    bool sync_cover() {
        const Library::Cover cover = library_.cover(title_.cover_key);
        if (cover.state != cover_state_) {
            cover_state_ = cover.state;
            image_ = cover.image;
            fprintf(stderr, "card %d: state -> %d img=%p\n", card_index, (int)cover_state_, (void*)image_.get());
            redraw();
        }
        return cover_state_ != CoverState::Pending;
    }

    /// \brief True once the cover finished loading (the shell redraws then).
    [[nodiscard]] bool cover_settled() const { return cover_state_ != CoverState::Pending; }

    /// \brief Index of this card in the filtered row list.
    int card_index = 0;

    void draw() override {
        const int cx = x() + 8;
        const int cy = y() + 8;
        fl_color(theme::color(theme::kFrame)); // card border
        fl_rect(x(), y(), w(), h());
        fill_rect(x() + 1, y() + 1, w() - 2, h() - 2, theme::color(theme::kPanel));

        // Cover box: placeholder fill + centered status text, image letterboxed.
        fill_rect(cx, cy, metrics_.cover_w, metrics_.cover_h, fl_rgb_color(28, 28, 34));
        fl_color(fl_rgb_color(55, 55, 65));
        fl_rect(cx, cy, metrics_.cover_w, metrics_.cover_h);
        if (image_) {
            const int iw = image_->w();
            const int ih = image_->h();
            if (iw > 0 && ih > 0) {
                const float scale = std::min(static_cast<float>(metrics_.cover_w) / static_cast<float>(iw),
                                             static_cast<float>(metrics_.cover_h) / static_cast<float>(ih));
                const int dw = static_cast<int>(static_cast<float>(iw) * scale);
                const int dh = static_cast<int>(static_cast<float>(ih) * scale);
                image_->draw(cx + (metrics_.cover_w - dw) / 2, cy + (metrics_.cover_h - dh) / 2, dw, dh);
            }
        } else {
            const char* status = title_.cover_key.empty() ? "No Cover"
                                 : cover_state_ == CoverState::Failed ? "No Image"
                                                                      : "Loading...";
            fl_font(FL_HELVETICA, 13);
            fl_color(fl_rgb_color(140, 140, 155));
            fl_draw(status, cx + (metrics_.cover_w - static_cast<int>(fl_width(status))) / 2,
                    cy + metrics_.cover_h / 2);
        }

        int ty = cy + metrics_.cover_h + 8;
        const int line_h = 16;
        fl_font(FL_HELVETICA, 14);
        fl_color(theme::color(theme::kText));
        fl_draw(clip_text(title_.item.name, metrics_.cover_w).c_str(), cx, ty + 12);
        ty += line_h + 2;

        // Meta line: plugin left, progress right-aligned and tinted when done.
        char prog[64];
        if (title_.item.total_ch > 0) {
            std::snprintf(prog, sizeof prog, "%d / %d ch", title_.item.read_ch, title_.item.total_ch);
        } else {
            std::snprintf(prog, sizeof prog, "%d ch", title_.item.read_ch);
        }
        fl_font(FL_HELVETICA, 12);
        const int prog_w = static_cast<int>(fl_width(prog));
        fl_color(theme::color(theme::kTextDim));
        fl_draw(clip_text(title_.label, metrics_.cover_w - prog_w - 4).c_str(), cx, ty + 10);
        fl_color(theme::color(title_.item.is_done() ? theme::kAccent : theme::kTextDim));
        fl_draw(prog, cx + metrics_.cover_w - prog_w, ty + 10);
        ty += line_h;

        // Chips: only the true ones, pill-tinted like dgui's card_chip.
        int chip_x = cx;
        chip(ty, chip_x, "PIN", theme::kWarn);
        chip(ty, chip_x, title_.item.is_new() ? "NEW" : nullptr, theme::kAccent);
        chip(ty, chip_x, title_.item.is_done() ? "DONE" : nullptr, theme::kAccent);
        chip(ty, chip_x, title_.item.dup_group > 0 ? "DUP" : nullptr, theme::kDanger);
    }

    int handle(int event) override {
        if (event == FL_ENTER || event == FL_LEAVE) {
            hovered_ = event == FL_ENTER;
            redraw();
            return 1;
        }
        return Fl_Widget::handle(event);
    }

private:
    void chip(int y, int& x, const char* label, const theme::Rgba& tint) {
        if (label == nullptr) {
            return;
        }
        fl_font(FL_HELVETICA, 11);
        const int w = static_cast<int>(fl_width(label)) + 12;
        fill_rect(x, y, w, 18, theme::mix(tint, 0.18f));
        fl_color(theme::color(tint));
        fl_draw(label, x + 6, y + 13);
        x += w + 4;
    }

    Title title_;
    Library& library_;
    GridMetrics metrics_;
    std::shared_ptr<Fl_Image> image_;
    CoverState cover_state_ = CoverState::Pending;
    bool hovered_ = false;
};

} // namespace dgui2
