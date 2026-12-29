#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::add_to_library(const HttpClient& client, const std::string& plugin, const std::string& id,
                                const std::string& name, const std::string& cover, std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (adding_) {
            return;
        }
        adding_ = true;
        error_.clear();
        status_msg_ = "Adding to library...";
    }

    worker_.post([this, client, plugin, id, name, cover, gen]() {
        std::string payload;
        if (glz::write_json(detail::AddLibraryRequest{plugin, id, name, cover}, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                adding_ = false;
                error_ = "Failed to serialize add request";
                status_msg_.clear();
            }
            return;
        }

        const HttpResponse resp = client.post_json("/api/library", payload);
        bool saved = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to add manga"
                                   : "HTTP " + std::to_string(resp.status) + " from POST /api/library";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    saved = true;
                } else {
                    err = json_str(root, "error", "Failed to add manga");
                }
            } else {
                err = "Invalid JSON response from POST /api/library";
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(adding_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (saved) {
            // The chapters and the detail payload were already fetched for the
            // unsaved title, so the page itself needs no reload -- only the
            // saved-only controls and the library grid change.
            in_library_ = true;
            mark_library_dirty_ = true;
            status_msg_ = "Added to library";
            error_.clear();
        } else if (!err.empty()) {
            error_ = std::move(err);
            status_msg_.clear();
        }
    });
}

// REQ-DGUI-05: the replacement candidate reached from the migrate search page
// takes the old entry's place -- POST /api/migrate rekeys it and carries the
// read boundary + reader position (REQ-LIBRARY-SAVE-01).
void DetailView::migrate_here(AppState& state) {
    {
        std::lock_guard lock(mutex_);
        if (migrating_) {
            return;
        }
        migrating_ = true;
        error_.clear();
        status_msg_ = "Migrating...";
    }
    const std::string from_plugin = state.migrate_from.plugin;
    const std::string from_slug = state.migrate_from.id;
    const std::string to_plugin = state.selected_manga.plugin;
    const std::string to_slug = state.selected_manga.id;
    {
        std::lock_guard lock(mutex_);
        migrated_from_plugin_ = from_plugin;
        migrated_from_id_ = from_slug;
    }

    // No generation guard: the outcome belongs to AppState, not to this page.
    worker_.post([this, &state, from_plugin, from_slug, to_plugin, to_slug]() {
        const std::string payload = migrate_request_body(from_plugin, from_slug, to_plugin, to_slug);
        const HttpResponse resp = payload.empty() ? HttpResponse{} : state.client.post_json("/api/migrate", payload);
        bool ok = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to migrate"
                                   : "HTTP " + std::to_string(resp.status) + " from /api/migrate";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    ok = true;
                } else {
                    err = json_str(root, "error", "Migration failed");
                }
            } else {
                err = "Invalid JSON response from /api/migrate";
            }
        }

        std::lock_guard lock(mutex_);
        // The outcome belongs to AppState, not to the open Detail page: the user
        // may have navigated away while recompute_dup_groups ran for seconds.
        // Never discard it on a generation mismatch (REQ-DGUI-33).
        migrating_ = false;
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        has_migration_result_ = true;
        migration_ok_ = ok;
        migration_error_ = err;
        if (ok) {
            mark_library_dirty_ = true;
            status_msg_.clear();
        } else if (!err.empty()) {
            error_ = err;
            status_msg_.clear();
        }
    });
}

void DetailView::remove_manga(const HttpClient& client, const std::string& plugin, const std::string& id,
                              std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (removing_) {
            return;
        }
        removing_ = true;
        error_.clear();
        status_msg_ = "Removing from library...";
    }

    worker_.post([this, client, plugin, id, gen]() {
        const detail::RemoveLibraryRequest req{plugin, id};
        std::string payload;
        if (glz::write_json(req, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            if (gen == request_gen_) {
                removing_ = false;
                error_ = "Failed to serialize remove request";
                status_msg_.clear();
            }
            return;
        }

        const HttpResponse resp = client.post_json("/api/library/remove", payload);
        bool ok = false;
        std::string err;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon to remove manga"
                                   : "HTTP " + std::to_string(resp.status) + " from /api/library/remove";
        } else {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (json_bool(root, "ok", false)) {
                    ok = true;
                } else {
                    err = json_str(root, "error", "Failed to remove from library");
                }
            } else {
                err = "Invalid JSON response from /api/library/remove";
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(removing_, gen, request_gen_)) {
            return;
        }
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (ok) {
            mark_library_dirty_ = true;
            navigate_to_library_ = true;
            status_msg_.clear();
        } else {
            error_ = std::move(err);
            status_msg_.clear();
        }
    });
}

} // namespace dgui
