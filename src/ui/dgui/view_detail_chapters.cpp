#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::toggle_skip(const HttpClient& client, const std::string& plugin, const std::string& id,
                             const std::string& chapter_id, bool next_skipped, std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        for (auto& ch : chapters_) {
            if (ch.id == chapter_id) {
                ch.action_pending = true;
                break;
            }
        }
    }

    worker_.post([this, client, plugin, id, chapter_id, next_skipped, gen]() {
        const detail::ChapterSkipRequest req{next_skipped, plugin, id};
        std::string payload;
        if (glz::write_json(req, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                for (auto& ch : chapters_) {
                    if (ch.id == chapter_id) {
                        ch.action_pending = false;
                        break;
                    }
                }
                error_ = "Failed to serialize skip request";
            }
            return;
        }

        const HttpResponse resp = client.post_json("/chapter/" + url_encode(chapter_id) + "/skip", payload);
        bool applied = false;
        bool resulting_skip = next_skipped;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to update skip state"
                                   : "HTTP " + std::to_string(resp.status) + " from /chapter/skip";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                applied = true;
                resulting_skip = json_bool(parsed.get_object(), "skipped", next_skipped);
            } else {
                err = "Invalid JSON response from /chapter/skip";
            }
        }

        std::lock_guard lock(mutex_);
        if (gen != request_gen_) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        for (auto& ch : chapters_) {
            if (ch.id == chapter_id) {
                ch.action_pending = false;
                if (applied) {
                    ch.is_skipped = resulting_skip;
                }
                break;
            }
        }
        if (applied) {
            status_msg_ = resulting_skip ? "Chapter skipped" : "Chapter unskipped";
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

void DetailView::toggle_read(const HttpClient& client, const std::string& plugin, const std::string& id,
                             const std::string& chapter_id, bool next_read, std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        for (auto& ch : chapters_) {
            if (ch.id == chapter_id) {
                ch.action_pending = true;
                break;
            }
        }
    }

    worker_.post([this, client, plugin, id, chapter_id, next_read, gen]() {
        std::string payload;
        const auto ec =
            next_read ? glz::write_json(detail::ChapterFlagsSetRequest{plugin, id, {chapter_id}, detail::kChapterFlagRead},
                                        payload)
                      : glz::write_json(detail::ChapterFlagsClearRequest{plugin, id, {chapter_id}, detail::kChapterFlagRead},
                                        payload);
        if (ec != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                for (auto& ch : chapters_) {
                    if (ch.id == chapter_id) {
                        ch.action_pending = false;
                        break;
                    }
                }
                error_ = "Failed to serialize read state request";
            }
            return;
        }

        const HttpResponse resp = client.post_json("/chapter/flags", payload);
        bool applied = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to update read state"
                                   : "HTTP " + std::to_string(resp.status) + " from /chapter/flags";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    applied = true;
                } else {
                    err = json_str(root, "error", "Failed to update read state");
                }
            } else {
                err = "Invalid JSON response from /chapter/flags";
            }
        }

        std::lock_guard lock(mutex_);
        if (gen != request_gen_) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        for (auto& ch : chapters_) {
            if (ch.id == chapter_id) {
                ch.action_pending = false;
                if (applied) {
                    ch.is_read = next_read;
                }
                break;
            }
        }
        if (applied) {
            mark_library_dirty_ = true;
            status_msg_ = next_read ? "Marked chapter read" : "Marked chapter unread";
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

} // namespace dgui
