#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::clear_image_cache(const HttpClient& client, const std::string& plugin, const std::string& id,
                                   std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (refreshing_ || loading_) {
            return;
        }
        refreshing_ = true;
        error_.clear();
        status_msg_ = "Clearing image cache...";
    }

    worker_.post([this, client, plugin, id, gen]() {
        std::string payload;
        if (glz::write_json(detail::RemoveLibraryRequest{plugin, id}, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) { refreshing_ = false; error_ = "Failed to serialize request"; status_msg_.clear(); }
            return;
        }
        const HttpResponse resp = client.post_json("/api/cache/clear-images", payload);
        const bool ok = resp.ok();
        std::lock_guard lock(mutex_);
        if (!take_reply(refreshing_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (!ok) {
            error_ = resp.status == 0 ? "Cannot reach daemon" : "HTTP " + std::to_string(resp.status);
            status_msg_.clear();
            return;
        }
        status_msg_ = "Image cache cleared";
        error_.clear();
        load_manga(client, SelectedManga{plugin, id, detail_.name}, gen);
    });
}

void DetailView::reset_cover(const HttpClient& client, const std::string& plugin, const std::string& id,
                             std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (enrich_busy_) {
            return;
        }
        enrich_busy_ = true;
        enrich_error_.clear();
    }

    worker_.post([this, client, plugin, id, gen]() {
        std::string payload;
        const auto ec = glz::write_json(detail::ResetEnrichRequest{plugin, id, "cover"}, payload);
        bool ok = false;
        std::string err;
        if (ec != glz::error_code::none) {
            err = "Failed to serialize the cover reset request";
        } else {
            const HttpResponse resp = client.post_json("/api/enrichment/reset", payload);
            if (!resp.ok()) {
                err = resp.status == 0 ? "Cannot reach daemon to reset the cover"
                                       : "HTTP " + std::to_string(resp.status) + " from /api/enrichment/reset";
            } else {
                glz::generic parsed;
                if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object() &&
                    json_bool(parsed.get_object(), "ok", false)) {
                    ok = true;
                } else {
                    err = "Invalid JSON response from /api/enrichment/reset";
                }
            }
        }

        bool reload = false;
        {
            std::lock_guard lock(mutex_);
            if (!take_reply(enrich_busy_, gen, request_gen_)) {
                return;
            }
            enrich_kind_ = 0;
            if (ok) {
                chosen_json_ = "{}";
                status_msg_ = "Cover reset to the site's own";
                error_.clear();
                reload = true;
            } else {
                error_ = std::move(err);
                status_msg_.clear();
            }
        }
        if (reload) {
            load_manga(client, SelectedManga{plugin, id, {}}, gen);
        }
    });
}

void DetailView::set_all_read(const HttpClient& client, const std::string& plugin, const std::string& id,
                              bool next_read, std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (bulk_flag_pending_ || chapters_.empty()) {
            return;
        }
        bulk_flag_pending_ = true;
    }

    worker_.post([this, client, plugin, id, next_read, gen]() {
        std::string payload;
        const auto ec =
            next_read ? glz::write_json(detail::ChapterFlagsAllSetRequest{plugin, id, true, detail::kChapterFlagRead}, payload)
                      : glz::write_json(detail::ChapterFlagsAllClearRequest{plugin, id, true, detail::kChapterFlagRead}, payload);
        if (ec != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                bulk_flag_pending_ = false;
                error_ = "Failed to serialize bulk read request";
            }
            return;
        }

        const HttpResponse resp = client.post_json("/chapter/flags", payload);
        bool applied = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon for bulk update"
                                   : "HTTP " + std::to_string(resp.status) + " from /chapter/flags";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    applied = true;
                } else {
                    err = json_str(root, "error", "Bulk update failed");
                }
            } else {
                err = "Invalid JSON response from /chapter/flags";
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(bulk_flag_pending_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (applied) {
            for (auto& ch : chapters_) {
                ch.is_read = next_read;
            }
            mark_library_dirty_ = true;
            status_msg_ = next_read ? "Marked all chapters read" : "Cleared read status";
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

} // namespace dgui
