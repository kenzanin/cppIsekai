#pragma once

// The library screen's content area: toolbar, paged card grid, pagination --
// the FLTK port of dgui's LibraryView::render (src/dgui/view_library.cpp).

#include "data.hpp"
#include "model.hpp"
#include "theme.hpp"
#include "widgets.hpp"

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Scroll.H>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace dgui2 {

/// \brief Sort labels in LibrarySort order (Web grid toolbar parity).
inline constexpr const char* kSortLabels[] = {"added", "title", "progress", "recent read", "recent update", "dup"};

/// \brief A flat toolbar button painted with the zinc tokens.
class ToolButton : public Fl_Button {
public:
    ToolButton(int x, int y, int w, const char* label, std::function<void()> on_click)
        : Fl_Button(x, y, w, 26, label), on_click_(std::move(on_click)) {
        box(FL_FLAT_BOX);
        color(theme::color(theme::kFrame));
        labelcolor(theme::color(theme::kTextDim));
        labelfont(FL_HELVETICA);
        labelsize(13);
    }

    void draw() override {
        fl_color(theme::color(value() && Fl::belowmouse() == this ? theme::kHover : theme::kFrame));
        fl_rectf(x(), y(), w(), h());
        fl_font(FL_HELVETICA, 13);
        fl_color(labelcolor());
        fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
    }

    int handle(int event) override {
        const int r = Fl_Button::handle(event);
        if (event == FL_PUSH || event == FL_RELEASE) {
            redraw();
        }
        if (event == FL_RELEASE && r && on_click_) {
            on_click_();
        }
        return r;
    }

private:
    std::function<void()> on_click_;
};

/// \brief A tri-state badge chip: muted when off, emerald-tinted when on, with
///  the "+"/"-" suffix showing which state it is in (dgui's chip_button).
class Chip : public Fl_Button {
public:
    Chip(int x, int y, int w, std::string label, std::function<void()> on_click)
        : Fl_Button(x, y, w, 24), base_(std::move(label)), on_click_(std::move(on_click)) {
        box(FL_FLAT_BOX);
        labelfont(FL_HELVETICA);
        labelsize(12);
        update(TriFilter::Off);
    }

    /// \brief Follow the filter state this chip drives.
    void update(TriFilter tri) {
        tri_ = tri;
        const char* suffix = tri == TriFilter::Show ? "+" : tri == TriFilter::Hide ? "-" : "";
        copy_label((base_ + suffix).c_str());
        color(tri == TriFilter::Off ? theme::color(theme::kFrame) : theme::mix(theme::kAccent, 0.22f));
        labelcolor(tri == TriFilter::Off ? theme::color(theme::kTextDim) : theme::color(theme::kAccent));
        redraw();
    }

    void draw() override {
        fl_color(color());
        fl_rectf(x(), y(), w(), h());
        if (tri_ != TriFilter::Off) {
            fl_color(theme::mix(theme::kAccent, 0.55f));
            fl_rect(x(), y(), w(), h());
        }
        fl_font(FL_HELVETICA, 12);
        fl_color(labelcolor());
        fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
    }

    int handle(int event) override {
        const int r = Fl_Button::handle(event);
        if (event == FL_RELEASE && r && on_click_) {
            on_click_();
        }
        return r;
    }

private:
    std::string base_;
    std::function<void()> on_click_;
    TriFilter tri_ = TriFilter::Off;
};

/// \brief The library page: toolbar, grid of cards and the pagination footer.
class LibraryPanel : public Fl_Group {
public:
    LibraryPanel(int x, int y, int w, int h, Library& library, const LibraryFilter& filter, int page,
                 std::function<void(int)> on_page = {})
        : Fl_Group(x, y, w, h), library_(library), metrics_(grid_metrics(w)) {
        box(FL_FLAT_BOX);
        color(theme::color(theme::kBg));

        scroll_ = new Fl_Scroll(x, y + 4, w, h - 4 - 34);
        scroll_->type(Fl_Scroll::VERTICAL);
        scroll_->box(FL_NO_BOX);
        scroll_->color(theme::color(theme::kBg));

        std::vector<const Title*> rows;
        const std::vector<Title> titles = library_.titles();
        for (const auto& t : titles) {
            if (matches(t.item, filter)) {
                rows.push_back(&t);
            }
        }
        std::stable_sort(rows.begin(), rows.end(), [&](const Title* a, const Title* b) {
            return less(a->item, b->item, filter.sort, filter.desc);
        });
        // Pointers above alias the snapshot copy; copy the rows we keep instead.
        std::vector<Title> shown;
        shown.reserve(rows.size());
        for (const Title* r : rows) {
            shown.push_back(*r);
        }

        const int per_page = rows_per_page(metrics_);
        const int pages = dgui::library_page_count(static_cast<int>(shown.size()), per_page);
        const int page_now = std::clamp(page, 1, pages);
        const std::size_t start = static_cast<std::size_t>((page_now - 1) * per_page);
        const std::size_t end = std::min(shown.size(), start + static_cast<std::size_t>(per_page));


        // begin() makes the cards children of the scroll (FLTK adds widgets to
        // Fl_Group::current()), so they move and clip with it.
        scroll_->begin();
        new SectionHeader(scroll_->x(), scroll_->y(), w - 30, "Library", shown.size());
        int cy = scroll_->y() + 28;
        for (std::size_t idx = start; idx < end; ++idx) {
            const int col = static_cast<int>((idx - start) % static_cast<std::size_t>(metrics_.cols));
            const int cx = scroll_->x() + col * (metrics_.card_w + metrics_.spacing);
            if (col == 0 && idx > start) {
                cy += metrics_.card_h + metrics_.spacing;
            }
            auto* card = new Card(cx, cy, metrics_, shown[idx], library_);
            card->card_index = static_cast<int>(idx);
            cards_.push_back(card);
        }
        const int rows_used = static_cast<int>((end - start + static_cast<std::size_t>(metrics_.cols) - 1) /
                                               static_cast<std::size_t>(metrics_.cols));
        (void)rows_used;
        scroll_->end();
        // Keep the scrollable inner area as tall as the content.
        scroll_->init_sizes();

        if (shown.empty()) {
            empty_ = new Fl_Box(x + 14, y + 180, w - 28, 24,
                                titles.empty() ? "Your library is empty. Use Search to find and save manga."
                                               : "No titles match the current filter.");
            empty_->box(FL_NO_BOX);
            empty_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
            empty_->labelfont(FL_HELVETICA);
            empty_->labelsize(13);
            empty_->labelcolor(theme::color(theme::kTextDim));
        }

        // Footer row: counts right-aligned, pagination buttons take the far right
        // when there is more than one page (Web grid footer parity).
        const bool paged = pages > 1 && static_cast<bool>(on_page);
        footer_ = new Fl_Box(x, y + h - 30, w - 28 - (paged ? 140 : 0), 20);
        footer_->box(FL_NO_BOX);
        footer_->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
        footer_->labelfont(FL_HELVETICA);
        footer_->labelsize(12);
        footer_->labelcolor(theme::color(theme::kTextFaint));
        char buf[64];
        std::snprintf(buf, sizeof buf, "%zu shown / %zu total    %d / %d", shown.size(), titles.size(), page_now,
                      pages);
        footer_->copy_label(buf);

        if (paged) {
            auto* prev = new ToolButton(x + w - 140, y + h - 30, 56, "< Prev", [on_page, page_now] {
                on_page(page_now - 1);
            });
            auto* next = new ToolButton(x + w - 78, y + h - 30, 56, "Next >", [on_page, page_now] {
                on_page(page_now + 1);
            });
            if (page_now <= 1) {
                prev->deactivate();
            }
            if (page_now >= pages) {
                next->deactivate();
            }
        }

        Fl_Group::end();
    }

    /// \brief True while some card cover is still loading (the shell retries).
    [[nodiscard]] bool covers_pending() const {
        bool pending = false;
        for (auto* c : cards_) {
            if (!c->sync_cover()) {
                pending = true;
            }
        }
        return pending;
    }

private:
    Library& library_;
    GridMetrics metrics_;
    Fl_Scroll* scroll_ = nullptr;
    Fl_Box* empty_ = nullptr;
    Fl_Box* footer_ = nullptr;
    std::vector<Card*> cards_;
};

} // namespace dgui2
