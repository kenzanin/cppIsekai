#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::set_pinned(const HttpClient& client, const std::string& plugin, const std::string& id,
                            bool next_pinned, std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (pin_pending_) {
            return;
        }
        pin_pending_ = true;
    }

    worker_.post([this, client, plugin, id, next_pinned, gen]() {
        std::string payload;
        if (glz::write_json(detail::PinRequest{plugin, id, next_pinned}, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                pin_pending_ = false;
                error_ = "Failed to serialize pin request";
            }
            return;
        }

        const HttpResponse resp = client.post_json("/api/library/pin", payload);
        bool applied = false;
        bool resulting_pin = next_pinned;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon for pin update"
                                   : "HTTP " + std::to_string(resp.status) + " from /api/library/pin";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    applied = true;
                    resulting_pin = json_bool(root, "pinned", next_pinned);
                } else {
                    err = json_str(root, "error", "Pin update failed");
                }
            } else {
                err = "Invalid JSON response from /api/library/pin";
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(pin_pending_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (applied) {
            pinned_ = resulting_pin;
            mark_library_dirty_ = true;
            status_msg_ = resulting_pin ? "Pinned" : "Unpinned";
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
        }
    });
}

void DetailView::set_dim(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_dim,
                         std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (dim_pending_) {
            return;
        }
        dim_pending_ = true;
    }

    worker_.post([this, client, plugin, id, next_dim, gen]() {
        std::string payload;
        if (glz::write_json(detail::DimRequest{plugin, id, next_dim}, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                dim_pending_ = false;
                error_ = "Failed to serialize dim request";
            }
            return;
        }

        const HttpResponse resp = client.post_json("/api/display/dim-blur", payload);
        std::lock_guard lock(mutex_);
        if (!take_reply(dim_pending_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (resp.ok()) {
            // render reads dimmed from detail_.status_flags, so flip the real bit
            // (a side field here would never be seen by the next frame)
            detail_.status_flags = next_dim ? (detail_.status_flags | 64) : (detail_.status_flags & ~std::uint64_t{64});
            status_msg_ = next_dim ? "Cover dimmed" : "Cover restored";
            error_.clear();
        } else {
            error_ = resp.status == 0 ? "Cannot reach daemon for dim update"
                                      : "HTTP " + std::to_string(resp.status) + " from /api/display/dim-blur";
        }
    });
}

void DetailView::refresh_manga(const HttpClient& client, const std::string& plugin, const std::string& id,
                               std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (refreshing_ || loading_) {
            return;
        }
        refreshing_ = true;
        error_.clear();
        status_msg_ = "Refreshing from source...";
    }

    worker_.post([this, client, plugin, id, gen]() {
        const std::string encoded_pair = url_encode(plugin) + "/" + url_encode(id);
        const HttpResponse resp = client.post_json("/api/refresh/" + encoded_pair, "{}");

        bool ok = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon for refresh"
                                   : "HTTP " + std::to_string(resp.status) + " from /api/refresh";
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                err = json_str(parsed.get_object(), "error", err);
            }
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    ok = true;
                } else {
                    err = json_str(root, "error", "Refresh failed");
                }
            } else {
                err = "Invalid JSON response from /api/refresh";
            }
        }

        std::string title_hint;
        {
            std::lock_guard lock(mutex_);
            if (!take_reply(refreshing_, gen, request_gen_)) {
                return;
            }
            has_online_update_ = true;
            last_online_ = resp.status > 0;
            if (!ok) {
                error_ = std::move(err);
                status_msg_.clear();
                return;
            }
            loading_ = true;
            status_msg_ = "Refreshed; reloading detail...";
            title_hint = detail_.name;
        }
        load_manga(client, SelectedManga{plugin, id, title_hint}, gen);
    });
}

} // namespace dgui
