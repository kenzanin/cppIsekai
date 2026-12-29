#include "view_detail_internal.hpp"

namespace dgui {
namespace detail {

std::string sanitize_filename(std::string_view slug) {
    std::string out;
    out.reserve(slug.size());
    for (const unsigned char c : slug) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('_');
        }
    }
    if (out.empty()) {
        return "export";
    }
    return out;
}

std::filesystem::path choose_export_path(const std::string& slug) {
    const std::string fname = sanitize_filename(slug) + ".cbz";
    std::error_code ec;
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        const std::filesystem::path downloads = std::filesystem::path(home) / "Downloads";
        if (std::filesystem::is_directory(downloads, ec)) {
            return downloads / fname;
        }
    }
    const std::filesystem::path data_exports = std::filesystem::path("data") / "exports";
    std::filesystem::create_directories(data_exports, ec);
    if (!ec && std::filesystem::is_directory(data_exports, ec)) {
        return data_exports / fname;
    }
    return std::filesystem::path(fname);
}

std::string format_bytes(std::size_t bytes) {
    char buf[32];
    if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%zu B", bytes);
    }
    return std::string(buf);
}

} // namespace detail

void DetailView::export_cbz(const HttpClient& client, const std::string& plugin, const std::string& id,
                            const std::string& chapter_slug, std::uint64_t gen) {
    const bool single_chapter = !chapter_slug.empty();
    {
        std::lock_guard lock(mutex_);
        if (exporting_) {
            return;
        }
        exporting_ = true;
        exporting_chapter_ = chapter_slug;
        error_.clear();
        status_msg_ = single_chapter ? "Exporting chapter CBZ..." : "Exporting CBZ...";
    }

    worker_.post([this, client, plugin, id, chapter_slug, single_chapter, gen]() {
        // Chapter export reuses /export/cbz: the slug carries the cache sub-dir
        // ("<manga>/chNNN"), exactly like the Web detail button.
        const std::string export_slug = single_chapter ? id + "/" + chapter_slug : id;
        const std::string path = "/export/cbz?plugin=" + url_encode(plugin) + "&slug=" + url_encode(export_slug);
        const HttpResponse resp = client.get(path);

        std::string err;
        std::string msg;
        if (!resp.ok()) {
            err = resp.status == 0 ? "Cannot reach daemon for CBZ export"
                                   : "HTTP " + std::to_string(resp.status) + " from /export/cbz";
        } else {
            const std::string stem = single_chapter ? id + "-" + chapter_slug : id;
            const std::filesystem::path out_path = detail::choose_export_path(stem);
            std::ofstream ofs(out_path, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                err = "Failed to open output file: " + out_path.string();
            } else {
                ofs.write(resp.body.data(), static_cast<std::streamsize>(resp.body.size()));
                ofs.close();
                if (!ofs) {
                    err = "Failed to write CBZ file: " + out_path.string();
                } else {
                    msg = "Exported CBZ (" + detail::format_bytes(resp.body.size()) + ") -> " + out_path.string();
                }
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(exporting_, gen, request_gen_)) {
            return;
        }
        exporting_chapter_.clear();
        has_online_update_ = true;
        last_online_ = resp.status > 0;
        if (err.empty()) {
            status_msg_ = std::move(msg);
        } else {
            error_ = std::move(err);
            status_msg_.clear();
        }
    });
}

} // namespace dgui
