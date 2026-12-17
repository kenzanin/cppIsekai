// cppIsekai FLTK desktop shell (dgui2): the library screen of the ImGui dgui,
// rebuilt on FLTK. It talks to the same daemon HTTP API, so nothing in
// src/dgui changes -- both shells share src/dgui/library_model.hpp instead of
// re-implementing filter/sort/paging.
//
// Opt-in target: xmake build cppIsekai-dgui2   (or ./run script with the binary)
// Usage: cppIsekai-dgui2 [daemon-base-url]   (default http://127.0.0.1:8090)
#include "data.hpp"
#include "library_panel.hpp"
#include "model.hpp"
#include "sidebar.hpp"
#include "theme.hpp"
#include "widgets.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using dgui2::Library;
using dgui2::LibraryFilter;
using dgui2::LibrarySort;
using dgui2::Title;
using dgui2::TriFilter;

/// \brief The root window: sidebar + toolbar + grid, rebuilt on filter changes.
class Shell : public Fl_Double_Window {
public:
    explicit Shell(Library& library) : Fl_Double_Window(1280, 800, "cppIsekai Desktop (FLTK)"), library_(library) {
        box(FL_FLAT_BOX);
        color(dgui2::theme::color(dgui2::theme::kBg));

        sidebar_ = new dgui2::Sidebar(0, 0, h(), library_, filter_);
        sidebar_->on_change([this] {
            page_ = 1;
            rebuild_panel();
        });

        build_toolbar();
        panel_ = new dgui2::LibraryPanel(sidebar_->w(), 100, w() - sidebar_->w(), h() - 100, library_, filter_, page_);

        end();
        resizable(this);
    }

    /// \brief Pull fresh library data and rebuild the views.
    void reload() {
        library_.refresh();
        library_.load_plugin_names();
    }

    /// \brief Called on every FLTK idle; refresh the views when data landed.
    void poll() {
        if (library_.loading()) {
            return;
        }
        const std::vector<Title> titles = library_.titles();
        if (titles.size() != last_count_ || library_.error() != last_error_) {
            last_count_ = titles.size();
            last_error_ = library_.error();
            sidebar_->sync(titles);
            rebuild_panel();
        } else if (panel_ != nullptr && panel_->covers_pending()) {
            // A cover finished on the worker: repaint the window. Damaging a
            // single child from outside the event that owns it is not enough --
            // the group has no damage of its own and never draws the child.
            redraw();
        }
    }

    void resize(int x, int y, int w, int h) override {
        Fl_Double_Window::resize(x, y, w, h);
        if (sidebar_ != nullptr) {
            sidebar_->resize(0, 0, dgui2::kSidebarWidth, h);
        }
        if (toolbar_ != nullptr) {
            toolbar_->resize(dgui2::kSidebarWidth, 0, w - dgui2::kSidebarWidth, 100);
        }
        rebuild_panel();
    }

private:
    void build_toolbar() {
        toolbar_ = new Fl_Group(dgui2::kSidebarWidth, 0, w() - dgui2::kSidebarWidth, 100);
        toolbar_->box(FL_FLAT_BOX);
        toolbar_->color(dgui2::theme::color(dgui2::theme::kBg));
        const int x0 = dgui2::kSidebarWidth + 14;

        // View title, like dgui's render_content header.
        auto* view_title = new Fl_Box(x0, 4, 200, 22, "Library");
        view_title->box(FL_NO_BOX);
        view_title->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        view_title->labelfont(FL_HELVETICA);
        view_title->labelsize(17);
        view_title->labelcolor(dgui2::theme::color(dgui2::theme::kText));

        search_ = new Fl_Input(x0, 34, 300, 26);
        search_->when(FL_WHEN_CHANGED);
        search_->textsize(13);
        search_->callback(
            [](Fl_Widget* w, void* d) {
                auto* self = static_cast<Shell*>(d);
                std::snprintf(self->filter_.query, sizeof self->filter_.query, "%s",
                              static_cast<Fl_Input*>(w)->value());
                self->page_ = 1;
                self->rebuild_panel();
            },
            this);

        plugin_choice_ = new Fl_Choice(x0 + 308, 34, 170, 26);
        plugin_choice_->textsize(13);
        plugin_choice_->callback(
            [](Fl_Widget* w, void* d) {
                auto* self = static_cast<Shell*>(d);
                auto* choice = static_cast<Fl_Choice*>(w);
                const int i = choice->value();
                self->filter_.plugin = i <= 0 ? std::string{} : std::string(choice->text(i));
                self->page_ = 1;
                self->rebuild_panel();
            },
            this);

        sort_choice_ = new Fl_Choice(x0 + 508, 34, 130, 26);
        sort_choice_->textsize(13);
        for (const char* label : dgui2::kSortLabels) {
            sort_choice_->add(label);
        }
        sort_choice_->value(static_cast<int>(filter_.sort));
        sort_choice_->callback(
            [](Fl_Widget* w, void* d) {
                auto* self = static_cast<Shell*>(d);
                self->filter_.sort = static_cast<LibrarySort>(static_cast<Fl_Choice*>(w)->value());
                self->page_ = 1;
                self->rebuild_panel();
            },
            this);

        dir_ = new dgui2::ToolButton(x0 + 646, 34, 60, "desc", [this] {
            filter_.desc = !filter_.desc;
            dir_->label(filter_.desc ? "desc" : "asc");
            page_ = 1;
            rebuild_panel();
        });
        reset_ = new dgui2::ToolButton(x0 + 712, 34, 60, "Reset", [this] {
            search_->value("");
            sort_choice_->value(static_cast<int>(filter_.sort));
            dir_->label(filter_.desc ? "desc" : "asc");
            for (std::size_t i = 0; i < chips_.size(); ++i) {
                chips_[i]->update(tri_at(i));
            }
            page_ = 1;
            sidebar_->reset_filters(); // resets the shared filter and rebuilds
        });
        refresh_ = new dgui2::ToolButton(x0 + 778, 34, 76, "Refresh", [this] { reload(); });

        // Row 2: badge chips (Web grid parity, off -> show -> hide), with the
        // counts right-aligned like dgui's right_align(counts_w).
        auto* filters_label = new Fl_Box(x0, 68, 50, 24, "Filters");
        filters_label->box(FL_NO_BOX);
        filters_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
        filters_label->labelfont(FL_HELVETICA);
        filters_label->labelsize(12);
        filters_label->labelcolor(dgui2::theme::color(dgui2::theme::kTextFaint));
        int cx = x0 + 56;
        add_chip(cx, "New", filter_.is_new);
        add_chip(cx, "Done", filter_.done);
        add_chip(cx, "Ongoing", filter_.ongoing);
        add_chip(cx, "Hiatus", filter_.hiatus);
        add_chip(cx, "Canceled", filter_.canceled);
        add_chip(cx, "Completed", filter_.completed);
        add_chip(cx, "Dup", filter_.dup);

        // Shown/total counts, right-aligned on the chip row (dgui right_align).
        counts_ = new Fl_Box(x0, 68, w() - dgui2::kSidebarWidth - 28, 24);
        counts_->box(FL_NO_BOX);
        counts_->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
        counts_->labelfont(FL_HELVETICA);
        counts_->labelsize(12);
        counts_->labelcolor(dgui2::theme::color(dgui2::theme::kTextFaint));

        toolbar_->end();
    }
    void add_chip(int& x, const char* label, TriFilter& tri) {
        TriFilter* target = &tri;
        const int w = static_cast<int>(std::string(label).size()) * 8 + 26;
        dgui2::Chip* chip = nullptr;
        chip = new dgui2::Chip(x, 68, w, label, [this, target, chip] {
            *target = *target == TriFilter::Off ? TriFilter::Show
                    : *target == TriFilter::Show ? TriFilter::Hide
                                                 : TriFilter::Off;
            chip->update(*target);
            page_ = 1;
            rebuild_panel();
        });
        chips_.push_back(chip);
        x += w + 6;
    }

    // Chip order matches add_chip calls; Reset redraws each from the shared filter.
    [[nodiscard]] TriFilter tri_at(std::size_t i) const {
        const TriFilter all[] = {filter_.is_new, filter_.done,  filter_.ongoing, filter_.hiatus,
                                 filter_.canceled, filter_.completed, filter_.dup};
        return i < std::size(all) ? all[i] : TriFilter::Off;
    }

    void rebuild_panel() {
        if (panel_ != nullptr) {
            panel_->hide();
            remove(panel_);
            delete panel_;
            panel_ = nullptr;
        }
        // Counts sit on the chip row and follow the same filter as the grid.
        if (counts_ != nullptr) {
            std::size_t shown = 0;
            const std::vector<Title> titles = library_.titles();
            for (const auto& t : titles) {
                shown += dgui2::matches(t.item, filter_) ? 1 : 0;
            }
            char buf[64];
            std::snprintf(buf, sizeof buf, "%zu shown / %zu total", shown, titles.size());
            counts_->copy_label(buf);
        }
        // Plugin choice follows the loaded plugins, cheapest to refresh here.
        plugin_choice_->clear();
        plugin_choice_->add("All plugins");
        std::vector<std::string> plugins;
        for (const auto& t : library_.titles()) {
            if (std::find(plugins.begin(), plugins.end(), t.item.plugin) == plugins.end()) {
                plugins.push_back(t.item.plugin);
            }
        }
        for (const auto& p : plugins) {
            plugin_choice_->add(p.c_str());
        }
        int active = 0;
        for (std::size_t i = 0; i < plugins.size(); ++i) {
            if (plugins[i] == filter_.plugin) {
                active = static_cast<int>(i) + 1;
            }
        }
        plugin_choice_->value(active);

        panel_ = new dgui2::LibraryPanel(dgui2::kSidebarWidth, 100, w() - dgui2::kSidebarWidth, h() - 100, library_,
                                        filter_, page_, [this](int p) {
                                            page_ = p;
                                            rebuild_panel();
                                        });
        redraw();
    }

    Library& library_;
    dgui2::Sidebar* sidebar_ = nullptr;
    Fl_Group* toolbar_ = nullptr;
    Fl_Input* search_ = nullptr;
    Fl_Choice* plugin_choice_ = nullptr;
    Fl_Choice* sort_choice_ = nullptr;
    dgui2::ToolButton* dir_ = nullptr;
    dgui2::ToolButton* reset_ = nullptr;
    dgui2::ToolButton* refresh_ = nullptr;
    Fl_Box* counts_ = nullptr;
    std::vector<dgui2::Chip*> chips_;
    dgui2::LibraryPanel* panel_ = nullptr;
    LibraryFilter filter_;
    int page_ = 1;
    std::size_t last_count_ = static_cast<std::size_t>(-1);
    std::string last_error_;
};

} // namespace

namespace {

// FLTK has no built-in timer wake for worker replies: a 250ms poll redraws
// when the library or a cover landed. Cheap and always correct; a pipe +
// Fl::add_fd would be the upgrade path if this ever shows in a profile.
void poll_tick(void* data) {
    static_cast<Shell*>(data)->poll();
    Fl::repeat_timeout(0.25, poll_tick, data);
}

} // namespace

int main(int argc, char** argv) {
    dgui2::theme::init_fonts(14);

    Library library{argc > 1 ? argv[1] : "http://127.0.0.1:8090"};
    Shell shell(library);
    shell.show(argc, argv);
    shell.reload();

    Fl::add_timeout(0.25, poll_tick, &shell);

    return Fl::run();
}
