#pragma once

// The library screen's sidebar: navigation rows, the saved-library summary, the
// plugin navigator and the daemon footer -- the FLTK port of dgui's
// render_sidebar (src/dgui/main.cpp).

#include "data.hpp"
#include "model.hpp"
#include "theme.hpp"
#include "widgets.hpp"

#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Scroll.H>

#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace dgui2 {

/// \brief Sidebar width, matching dgui (BeginChild("Sidebar", ImVec2(220, 0))).
inline constexpr int kSidebarWidth = 220;

/// \brief Row height of every sidebar entry.
inline constexpr int kRowHeight = 32;

/// \brief The whole 220px sidebar column.
class Sidebar : public Fl_Group {
public:
    Sidebar(int x, int y, int h, Library& library, LibraryFilter& filter)
        : Fl_Group(x, y, kSidebarWidth, h), library_(library), filter_(filter) {
        box(FL_FLAT_BOX);
        color(theme::color(theme::kPanel));

        box_label(x + 14, y + 10, 15, theme::kText, "cppIsekai");
        box_label(x + 74, y + 12, 11, theme::kTextFaint, "v0.2.0");
        box_label(x + 14, y + 36, 11, theme::kTextFaint, "NAVIGATION");

        // Same six entries as dgui's kNavItems; only Library is wired in this change.
        static constexpr const char* kLabels[] = {"Library", "Pinned", "Search", "Plugins", "Settings", "Logs"};
        static constexpr const char* kGlyphs[] = {theme::icons::kBook,   theme::icons::kPin,  theme::icons::kSearch,
                                                 theme::icons::kPuzzle, theme::icons::kGear, theme::icons::kTerminal};
        for (int i = 0; i < 6; ++i) {
            auto* row = new SidebarRow(x + 8, y + 64 + i * kRowHeight, kSidebarWidth - 16, kGlyphs[i], kLabels[i],
                                       [] {});
            row->active(i == 0);
        }

        box_label(x + 14, y + 270, 11, theme::kTextFaint, "LIBRARY");
        total_row_ = new SidebarRow(x + 8, y + 292, kSidebarWidth - 16, theme::icons::kList, "titles", [this] {
            filter_ = LibraryFilter{};
            notify();
        });
        dup_row_ = new SidebarRow(x + 8, y + 292 + kRowHeight, kSidebarWidth - 16, theme::icons::kFiles, "duplicates",
                                  [this] {
                                      filter_.dup =
                                          filter_.dup == TriFilter::Show ? TriFilter::Off : TriFilter::Show;
                                      if (filter_.dup == TriFilter::Show) {
                                          filter_.sort = LibrarySort::Dup;
                                          filter_.desc = true;
                                      }
                                      notify();
                                  });
        counts_ = box_label(x + 14, y + 356, 12, theme::kTextFaint, "");
        box_label(x + 14, y + 380, 11, theme::kTextFaint, "PLUGINS");

        // The navigator scrolls inside the leftover height; the footer stays below it.
        nav_scroll_ = new Fl_Scroll(x, y + 402, kSidebarWidth, h - 402 - 64);
        nav_scroll_->type(Fl_Scroll::VERTICAL);
        nav_scroll_->box(FL_NO_BOX);
        nav_scroll_->color(theme::color(theme::kPanel));
        nav_scroll_->end();

        footer_ = box_label(x + 14, y + h - 56, 12, theme::kTextDim, "Daemon: ...");
        reconnect_ = new Fl_Button(x + 106, y + h - 58, 84, 20, "Reconnect");
        reconnect_->box(FL_FLAT_BOX);
        reconnect_->color(theme::color(theme::kFrame));
        reconnect_->labelcolor(theme::color(theme::kTextDim));
        reconnect_->labelfont(FL_HELVETICA);
        reconnect_->labelsize(11);
        reconnect_->callback([](Fl_Widget*, void* d) { static_cast<Sidebar*>(d)->library_.reload(); }, this);
        url_ = box_label(x + 14, y + h - 36, 11, theme::kTextFaint, "");

        end();
    }

    /// \brief Called whenever a sidebar click changed the filter.
    void on_change(std::function<void()> cb) { on_change_ = std::move(cb); }

    /// \brief Reset every filter (the "titles" summary row) and rebuild.
    void reset_filters() {
        filter_ = LibraryFilter{};
        notify();
    }

    /// \brief Rebuild the summary and plugin rows from the last library load.
    void sync(const std::vector<Title>& titles) {
        std::vector<LibraryItem> items;
        items.reserve(titles.size());
        for (const auto& t : titles) {
            items.push_back(t.item);
        }
        const LibrarySummary s = summary(items);

        total_row_->right_text(std::to_string(s.total).c_str());
        dup_row_->right_text(s.duplicates > 0 ? std::to_string(s.duplicates).c_str() : nullptr);
        dup_row_->active(filter_.dup != TriFilter::Off);
        char buf[96];
        std::snprintf(buf, sizeof buf, "%d pinned  %d done  %d unread", s.pinned, s.done, s.unread);
        counts_->copy_label(buf);

        // FLTK is retained-mode with no diffing: the plugin rows are rebuilt on
        // every library load, which is rare enough to pay for.
        nav_scroll_->clear();
        nav_scroll_->begin();
        int y = nav_scroll_->y();
        add_plugin_row(nav_scroll_->x(), y, "All plugins", s.total, {}, filter_.plugin.empty());
        y += kRowHeight;
        for (const auto& p : s.plugins) {
            add_plugin_row(nav_scroll_->x(), y, p.plugin, p.titles, p.plugin, filter_.plugin == p.plugin);
            y += kRowHeight;
        }
        nav_scroll_->end();
        nav_scroll_->init_sizes();
        nav_scroll_->redraw();

        footer_->label(library_.online() ? "Daemon: Online" : "Daemon: Offline");
        footer_->labelcolor(theme::color(library_.online() ? theme::kAccent : theme::kWarn));
        url_->copy_label(library_.base_url().c_str());
    }

private:
    Fl_Box* box_label(int x, int y, int size, const theme::Rgba& col, const char* text) {
        auto* b = new Fl_Box(x, y, kSidebarWidth - 28, 18, text);
        b->box(FL_NO_BOX);
        b->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        b->labelfont(FL_HELVETICA);
        b->labelsize(size);
        b->labelcolor(theme::color(col));
        return b;
    }

    void add_plugin_row(int x, int y, const std::string& label, int count, const std::string& plugin, bool active) {
        auto* row = new SidebarRow(x, y, kSidebarWidth - 16, theme::icons::kPuzzle, label, [this, plugin] {
            filter_.plugin = plugin;
            notify();
        });
        row->right_text(std::to_string(count).c_str());
        row->active(active);
    }

    void notify() {
        if (on_change_) {
            on_change_();
        }
    }

    Library& library_;
    LibraryFilter& filter_; // owned by the shell: one filter for sidebar, toolbar and grid
    std::function<void()> on_change_;
    SidebarRow* total_row_ = nullptr;
    SidebarRow* dup_row_ = nullptr;
    Fl_Box* counts_ = nullptr;
    Fl_Scroll* nav_scroll_ = nullptr;
    Fl_Box* footer_ = nullptr;
    Fl_Button* reconnect_ = nullptr;
    Fl_Box* url_ = nullptr;
};

} // namespace dgui2
