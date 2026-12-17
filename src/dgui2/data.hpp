#pragma once

// Library data + cover images for the FLTK shell. One worker thread does the
// blocking HTTP (httplib) and image decode; the FLTK thread only reads finished
// snapshots, so the event loop never stalls on the daemon.

#include "http.hpp"
#include "model.hpp"

#include <FL/Fl_Image.H>

#include <vips/vips.h>

#include <BS_thread_pool.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace dgui2 {

/// \brief What one cover request knows: the cache path and its decode state.
enum class CoverState { Pending, Ready, Failed };

/// \brief One daemon title plus the labels the cards need.
struct Title {
    LibraryItem item;      // the shared model row
    std::string label;     // manifest plugin name, fallback id
    std::string cover_key; // /cache/img path, '' when the row has no cover
};

/// \brief Thread-safe library + cover store. All HTTP happens on its worker.
class Library {
public:
    /// \brief Start with a daemon base URL (same default as dgui).
    explicit Library(std::string base_url = "http://127.0.0.1:8090") : client_(std::move(base_url)) {}

    /// \brief Queued library reload; ignored while one is already in flight.
    void refresh() {
        bool expected = false;
        if (!loading_.compare_exchange_strong(expected, true)) {
            return;
        }
        const HttpClient client = client_;
        pool_.detach_task([this, client] { load(client); });
    }

    /// \brief Queued GET of /api/plugins to fill the plugin labels.
    void load_plugin_names() {
        bool expected = false;
        if (!names_loading_.compare_exchange_strong(expected, true)) {
            return;
        }
        const HttpClient client = client_;
        pool_.detach_task([this, client] {
            std::map<std::string, std::string> names;
            const HttpResponse res = client.get("/api/plugins");
            glz::generic root;
            if (res.ok() && glz::read_json(root, res.body) == glz::error_code{} && root.is_object()) {
                const auto& obj = root.get_object();
                if (const auto it = obj.find("data"); it != obj.end() && it->second.is_array()) {
                    for (const auto& el : it->second.get_array()) {
                        if (!el.is_object()) {
                            continue;
                        }
                        const auto& row = el.get_object();
                        const std::string key = dgui::json_str(row, "key");
                        const std::string name = dgui::json_str(row, "name");
                        if (!key.empty() && !name.empty()) {
                            names[key] = name;
                        }
                    }
                }
            }
            std::lock_guard lock(mutex_);
            plugin_names_ = std::move(names);
            names_loading_ = false;
        });
    }

    /// \brief Snapshot of the last loaded rows (labels resolved).
    [[nodiscard]] std::vector<Title> titles() const {
        std::lock_guard lock(mutex_);
        return titles_;
    }

    /// \brief True while a library request is in flight.
    [[nodiscard]] bool loading() const { return loading_.load(); }

    /// \brief True when the last request reached the daemon.
    [[nodiscard]] bool online() const { return online_.load(); }

    /// \brief Last load error, '' on success.
    [[nodiscard]] std::string error() const {
        std::lock_guard lock(mutex_);
        return error_;
    }

    /// \brief One cover's state and decoded pixels, by /cache/img path.
    struct Cover {
        CoverState state = CoverState::Pending;
        std::shared_ptr<Fl_Image> image;
    };

    /// \brief The cover for \p key: queues its fetch on first ask, never retries a failure.
    [[nodiscard]] Cover cover(const std::string& key) {
        if (key.empty()) {
            return {};
        }
        {
            std::lock_guard lock(mutex_);
            const auto it = covers_.find(key);
            if (it != covers_.end()) {
                return it->second;
            }
            covers_[key] = {};
        }
        const HttpClient client = client_;
        pool_.detach_task([this, client, key] { load_cover(client, key); });
        return {};
    }

    /// \brief Base URL of the daemon this library talks to.
    [[nodiscard]] std::string base_url() const { return client_.base_url(); }

    /// \brief Re-hit the daemon: library rows and plugin labels (the sidebar's
    ///  Reconnect button). A load already in flight makes this a no-op.
    void reload() {
        refresh();
        load_plugin_names();
    }

private:
    void load(const HttpClient& client) {
        const HttpResponse res = client.get("/api/library");
        std::vector<Title> rows;
        std::string err;
        if (res.ok()) {
            rows = parse(res.body, err);
        } else {
            err = res.status == 0 ? "Cannot reach daemon at " + client.base_url()
                                 : "HTTP " + std::to_string(res.status) + " from /api/library";
        }
        std::lock_guard lock(mutex_);
        online_ = res.status > 0;
        if (err.empty()) {
            titles_ = std::move(rows);
            error_.clear();
        } else {
            error_ = std::move(err);
        }
        loading_ = false;
    }

    // Same field mapping as dgui's parse_library_payload (view_library.cpp).
    [[nodiscard]] std::vector<Title> parse(const std::string& body, std::string& err) {
        std::vector<Title> out;
        glz::generic parsed;
        if (glz::read_json(parsed, body) != glz::error_code{} || !parsed.is_object()) {
            err = "Invalid JSON response from /api/library";
            return out;
        }
        const auto& root = parsed.get_object();
        if (!dgui::json_bool(root, "ok", false)) {
            err = dgui::json_str(root, "error", "Failed to load library");
            return out;
        }
        const auto data_it = root.find("data");
        if (data_it == root.end() || !data_it->second.is_array()) {
            err = "Missing library data array";
            return out;
        }
        for (const auto& el : data_it->second.get_array()) {
            if (!el.is_object()) {
                continue;
            }
            const auto& obj = el.get_object();
            LibraryItem item;
            item.plugin = dgui::json_str(obj, "plugin");
            item.slug = dgui::json_str(obj, "slug");
            item.name = dgui::json_str(obj, "name", item.slug);
            item.cover = dgui::json_str(obj, "cover");
            item.cover_path = dgui::cover_cache_path(item.cover, item.plugin, item.slug);
            item.status = dgui::json_str(obj, "status");
            item.state = dgui::json_str(obj, "state", "live");
            item.total_ch = dgui::json_int(obj, "total_ch");
            item.read_ch = dgui::json_int(obj, "read_ch");
            item.status_flags = dgui::json_int(obj, "status_flags");
            item.dup_group = dgui::json_int(obj, "dup_group");
            item.added_at = static_cast<std::int64_t>(dgui::json_double(obj, "added_at"));
            item.last_read_at = static_cast<std::int64_t>(dgui::json_double(obj, "last_read_at"));
            item.updated_at = static_cast<std::int64_t>(dgui::json_double(obj, "updated_at"));
            item.pinned = dgui::json_bool(obj, "pinned");
            Title row;
            const auto name_it = plugin_names_.find(item.plugin);
            row.label = name_it == plugin_names_.end() ? item.plugin : name_it->second;
            row.cover_key = item.cover_path;
            row.item = std::move(item);
            out.push_back(std::move(row));
        }
        return out;
    }

    void load_cover(const HttpClient& client, const std::string& key) {
        const HttpResponse res = client.get(key);
        std::shared_ptr<Fl_Image> img;
        if (res.ok()) {
            img = decode(res.body);
        }
        std::lock_guard lock(mutex_);
        Cover& slot = covers_[key];
        slot.state = img ? CoverState::Ready : CoverState::Failed;
        slot.image = std::move(img);
    }

    // Covers come back as whatever the daemon transcoded (avif/webp/png/jpeg),
    // so one libvips decode covers every format instead of a per-format if-chain.
    static std::shared_ptr<Fl_Image> decode(const std::string& bytes) {
        static const bool vips_ok = VIPS_INIT("cppisekai-dgui2") == 0;
        if (!vips_ok || bytes.empty()) {
            return {};
        }
        VipsImage* img = vips_image_new_from_buffer(bytes.data(), bytes.size(), "", nullptr);
        if (img == nullptr) {
            return {};
        }
        VipsImage* rgba = nullptr;
        if (vips_colourspace(img, &rgba, VIPS_INTERPRETATION_sRGB, nullptr) != 0) {
            g_object_unref(img);
            return {};
        }
        g_object_unref(img);
        VipsImage* opaque = rgba;
        if (vips_image_get_bands(rgba) == 3 && vips_addalpha(rgba, &opaque, nullptr) == 0) {
            g_object_unref(rgba);
        }
        std::shared_ptr<Fl_Image> out;
        if (vips_image_get_bands(opaque) == 4) {
            void* buf = vips_image_write_to_memory(opaque, nullptr);
            const int w = vips_image_get_width(opaque);
            const int h = vips_image_get_height(opaque);
            if (buf != nullptr && w > 0 && h > 0) {
                const auto n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U;
                auto* pixels = new uchar[n];
                std::copy_n(static_cast<const uchar*>(buf), n, pixels);
                auto image = std::make_shared<Fl_RGB_Image>(pixels, w, h, 4);
                image->alloc_array = 1; // the Fl_RGB_Image owns (and delete[]s) the copy
                out = std::move(image);
            }
            if (buf != nullptr) {
                g_free(buf);
            }
        }
        g_object_unref(opaque);
        return out;
    }

    HttpClient client_;
    BS::thread_pool<> pool_{1};
    mutable std::mutex mutex_;
    std::vector<Title> titles_;
    std::string error_;
    std::map<std::string, std::string> plugin_names_;
    std::map<std::string, Cover> covers_;
    std::atomic<bool> loading_{false};
    std::atomic<bool> names_loading_{false};
    std::atomic<bool> online_{false};
};

} // namespace dgui2
