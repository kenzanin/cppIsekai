#pragma once

#include "view_reader_layout.hpp"
#include "view_reader_math.hpp"
#include "view_reader_parse.hpp"

#include "app_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Manga reader view backed by GET /api/pages, GET /api/position, and POST /reader/position.
 *
 * Pages arrive as host-rendered /cache/img paths and are fetched through TextureCache; the
 * page list already carries the prev/next chapter ids, so chapter switching needs no extra call.
 */
class ReaderView {
public:
    /**
     * \brief Render the reader toolbar, page canvas, and page bar; load/save position as needed.
     */
    void render(AppState& state);

    /**
     * \brief True while the smooth scroll/zoom animation still has ground to cover.
     *
     * The event-driven loop uses this to keep asking for frames (`glfwWaitEventsTimeout`) until the
     * canvas settles, then goes back to sleeping on `glfwWaitEvents`.
     */
    [[nodiscard]] bool animating() const;

private:
    void load(AppState& state, ReaderTarget target, bool resume, std::uint64_t gen);
    void save_position(const HttpClient& client, const ReaderTarget& target, const std::string& ch_id, int page,
                       std::uint64_t gen);
    void go_to_chapter(AppState& state, double number, const std::string& chapter_id);
    void ensure_chapters(AppState& state, const ReaderTarget& target);

    static void back_to_detail(ReaderView& self, AppState& state, const ReaderTarget& target);
    static void render_chrome(ReaderView& self, AppState& state, const ReaderTarget& target,
                              const std::string& title, const std::string& chapter_label,
                              const std::vector<ChapterOption>& chapters, const std::string& ch_id,
                              const std::string& prev_ch_id, const std::string& next_ch_id, double prev_ch,
                              double next_ch, const ViewRange& view, int page, int page_count,
                              int& pair_anchor, int& pending_page);
    static void render_canvas(ReaderView& self, AppState& state, const ReaderTarget& target,
                              bool is_loading, const std::string& error, int page_count, bool done,
                              const std::vector<std::string>& pages, const std::vector<ViewRange>& views,
                              const ViewRange& view, int strip_first, int strip_last,
                              const std::string& next_ch_id, double next_ch,
                              const std::string& prev_ch_id, double prev_ch,
                              int& page, bool& page_changed, bool& strip_scrolled,
                              float& pan_max, float& wheel_dy, int pair_anchor, int pending_page,
                              int saved_page);
    static void draw_centered_text(ImDrawList* draw, ImVec2 origin, ImVec2 avail, const char* text);
    static void render_canvas_pages(ReaderView& self, AppState& state, ImGuiIO& io, ImDrawList* draw,
                                     ImVec2 origin, ImVec2 avail, bool is_loading,
                                     const std::string& error, int page_count, bool done,
                                     const std::vector<std::string>& pages, const ViewRange& view,
                                     int strip_first, int strip_last, int& page, bool& page_changed,
                                     bool& strip_scrolled, float& pan_max, float& wheel_dy,
                                     const std::vector<Texture>& strip, const std::vector<Texture>& visible,
                                     bool all_ready, float k, bool hovered,
                                     bool show_exit, const ImVec2& exit_min, const ImVec2& exit_max,
                                     const ReaderTarget& target,
                                     const std::function<void(int)>& turn);    static void render_canvas_keys(ReaderView& self, AppState& state, ImGuiIO& io, ImDrawList* draw,
                                   ImVec2 origin, ImVec2 avail, bool is_loading,
                                   const std::string& error, int page_count, bool done,
                                   int& page, bool& page_changed, float pan_max,
                                   bool show_exit, const ImVec2& exit_min, const ImVec2& exit_max,
                                   const ReaderTarget& target,
                                   const std::function<void(int)>& turn);

    static void turn_page(ReaderView& self, AppState& state, const std::vector<ViewRange>& views,
                          const ViewRange& view, int page_count, int step, int& page, bool& page_changed,
                          const std::string& next_ch_id, double next_ch,
                          const std::string& prev_ch_id, double prev_ch);
    static void render_canvas_begin(ReaderView& self, ImVec2& avail, ImVec2& origin, ImDrawList*& draw,
                                    bool done, bool& show_exit, ImVec2& exit_min, ImVec2& exit_max);
    static void render_canvas_tap(ReaderView& self, AppState& state, ImGuiIO& io, ImVec2 origin,
                                  ImVec2 avail, bool is_loading, const std::string& error, int page_count,
                                  bool show_exit, ImVec2 exit_min, ImVec2 exit_max,
                                  const std::vector<ViewRange>& views, const ViewRange& view,
                                  int& page, bool& page_changed, const std::string& next_ch_id,
                                  double next_ch, const std::string& prev_ch_id, double prev_ch);

    static void render_page_bar(ReaderView& self, AppState& state, const std::vector<ViewRange>& views,
                                const ViewRange& view, int page_count, bool at_end,
                                const std::string& next_ch_id, double next_ch,
                                int& page, bool& page_changed, int saved_page, bool done);

    mutable std::mutex mutex_;
    std::uint64_t gen_ = 0;
    std::string loaded_key_;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool has_online_update_ = false;
    bool last_online_ = false;
    bool resume_next_ = true;
    bool loading_ = false;
    bool saving_ = false;
    bool mark_library_dirty_ = false;
    std::string error_;
    std::vector<std::string> pages_;
    std::string ch_id_;
    std::string prev_ch_id_;
    std::string next_ch_id_;
    double prev_ch_ = 0.0;
    std::vector<ChapterOption> chapters_;
    std::string chapters_key_;
    double next_ch_ = 0.0;
    int page_ = 1;
    int pair_anchor_ = 1;
    // Webtoon strip window: first page drawn and its row heights, so sliding the window can
    // compensate the pan by the rows that left or entered (no jump under the cursor).
    int webtoon_first_ = 0;
    bool webtoon_jump_ = true;
    std::vector<float> webtoon_rows_;
    bool done_ = false;
    int saved_page_ = 0;
    int pending_page_ = 0;
    FitMode fit_ = FitMode::Width;
    Direction direction_ = Direction::Ltr;
    ReadMode mode_ = ReadMode::Paged;
    float zoom_ = 1.0f;
    ImVec2 pan_{};
    // Animated values chase these targets: input moves the target so a wheel notch, a zoom step, and
    // a ctrl+wheel anchor are all interpolated instead of jumping.
    float zoom_target_ = 1.0f;
    ImVec2 pan_target_{};
    bool chrome_ = true;
    // Last failed page whose failure already forced the chrome open, so the reveal runs once.
    std::string failed_shown_;
    BackgroundWorker worker_;
};

} // namespace dgui
