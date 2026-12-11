#include "view_detail.hpp"

#include "ui_style.hpp"
#include "view_tools.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace dgui {

namespace detail {

struct RemoveLibraryRequest {
    std::string plugin;
    std::string slug;
};

struct PinRequest {
    std::string plugin;
    std::string slug;
    bool pinned = false;
};

struct DimRequest {
    std::string plugin;
    std::string slug;
    bool on = false;
};

struct ChapterStateRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
};

struct ChapterSkipRequest {
    bool skipped = false;
    std::string plugin;
    std::string slug;
};

struct ChapterFlagsSetRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
    int set = 0;
};

struct ChapterFlagsClearRequest {
    std::string plugin;
    std::string slug;
    std::vector<std::string> ids;
    int clear = 0;
};

struct ChapterFlagsAllSetRequest {
    std::string plugin;
    std::string slug;
    bool all = true;
    int set = 1;
};

struct ChapterFlagsAllClearRequest {
    std::string plugin;
    std::string slug;
    bool all = true;
    int clear = 1;
};

struct ResetEnrichRequest {
    std::string plugin;
    std::string slug;
    std::string mode;
};

// Same envelope SearchView::save_manga posts: POST /api/library keys the row on
// plugin+slug and uses name/cover as the pre-materialization display fields.
struct AddLibraryRequest {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;
};

} // namespace detail

namespace {

constexpr int kChapterFlagRead = 1 << 0;
constexpr int kChapterFlagSkip = 1 << 1;

std::string format_chapter_number(double num) {
    char buf[32];
    const double rounded = std::round(num);
    if (std::fabs(num - rounded) < 1e-6) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rounded));
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f", num);
        std::string s(buf);
        while (!s.empty() && s.back() == '0') {
            s.pop_back();
        }
        if (!s.empty() && s.back() == '.') {
            s.pop_back();
        }
        return s;
    }
    return std::string(buf);
}

std::string format_release_date(const std::string& raw) {
    if (raw.empty() || raw == "0") {
        return {};
    }
    const bool all_digits = std::all_of(raw.begin(), raw.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    if (all_digits) {
        try {
            const auto epoch = static_cast<std::time_t>(std::stoll(raw));
            if (epoch <= 0) {
                return {};
            }
            std::tm tm_utc{};
            if (gmtime_r(&epoch, &tm_utc) != nullptr) {
                char buf[16];
                if (std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm_utc) > 0) {
                    return std::string(buf);
                }
            }
        } catch (...) {
            return raw;
        }
    }
    if (raw.size() >= 10 && raw[4] == '-' && raw[7] == '-') {
        return raw.substr(0, 10);
    }
    return raw;
}

bool parse_detail_payload(const std::string& body, const std::string& plugin, const std::string& slug,
                          const std::string& fallback_title, DetailMetadata& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/detail";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Failed to load manga detail");
        return false;
    }
    const auto data_it = root.find("data");
    if (data_it == root.end() || !data_it->second.is_object()) {
        err = "Missing data object in /api/detail response";
        return false;
    }
    const auto& obj = data_it->second.get_object();

    DetailMetadata meta;
    meta.name = json_str(obj, "name");
    if (meta.name.empty()) {
        meta.name = json_str(obj, "title");
    }
    if (meta.name.empty()) {
        meta.name = fallback_title.empty() ? slug : fallback_title;
    }
    meta.cover = json_str(root, "chosen_cover");
    if (meta.cover.empty()) {
        meta.cover = json_str(obj, "cover");
    }
    meta.cover_path = cover_cache_path(meta.cover, plugin, slug);
    meta.status = json_str(obj, "status");
    meta.authors = json_join_strings(obj, "authors");
    if (meta.authors.empty()) {
        meta.authors = json_str(obj, "author");
    }
    meta.artists = json_join_strings(obj, "artists");
    meta.tags = json_join_strings(obj, "tags");
    meta.synopsis = json_str(obj, "description");
    if (meta.synopsis.empty()) {
        meta.synopsis = json_str(obj, "synopsis");
    }
    if (const auto rel_it = obj.find("release_at"); rel_it != obj.end()) {
        if (const auto* s = std::get_if<std::string>(&rel_it->second.data); s != nullptr) {
            meta.release_at = format_release_date(*s);
        } else if (const auto* n = std::get_if<double>(&rel_it->second.data); n != nullptr) {
            meta.release_at = format_release_date(std::to_string(static_cast<long long>(*n)));
        }
    }
    meta.status_flags = json_int(obj, "status_flags");
    meta.cached = json_bool(root, "cached", false);
    meta.is_novel = json_bool(obj, "is_novel", false);

    out = std::move(meta);
    err.clear();
    return true;
}

bool parse_chapters_payload(const std::string& body, std::vector<ChapterItem>& out, bool& cached_out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/chapters";
        return false;
    }
    const auto& root = parsed.get_object();
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Failed to load chapters");
        return false;
    }
    cached_out = json_bool(root, "cached", false);
    const auto data_it = root.find("data");
    if (data_it == root.end()) {
        out.clear();
        err.clear();
        return true;
    }
    if (!data_it->second.is_array()) {
        // Empty Lua tables serialize as `{}` when no chapters exist.
        if (data_it->second.is_object() && data_it->second.get_object().empty()) {
            out.clear();
            err.clear();
            return true;
        }
        err = "Invalid data field in /api/chapters response";
        return false;
    }

    std::vector<ChapterItem> chapters;
    const auto& arr = data_it->second.get_array();
    chapters.reserve(arr.size());
    for (const auto& el : arr) {
        if (!el.is_object()) {
            continue;
        }
        const auto& obj = el.get_object();
        ChapterItem ch;
        ch.id = json_str(obj, "id");
        if (ch.id.empty()) {
            continue;
        }
        ch.number = json_double(obj, "number", 0.0);
        ch.number_text = format_chapter_number(ch.number);
        ch.title = json_str(obj, "title");
        if (ch.title.empty()) {
            ch.title = "Chapter " + ch.number_text;
        }
        if (const auto rel_it = obj.find("release_at"); rel_it != obj.end()) {
            if (const auto* s = std::get_if<std::string>(&rel_it->second.data); s != nullptr) {
                ch.release_at = *s;
            } else if (const auto* n = std::get_if<double>(&rel_it->second.data); n != nullptr) {
                ch.release_at = std::to_string(static_cast<long long>(*n));
            }
        }
        ch.date_text = format_release_date(ch.release_at);
        const int flags = json_int(obj, "flags", 0);
        ch.is_read = (flags & kChapterFlagRead) != 0;
        ch.is_skipped = (flags & kChapterFlagSkip) != 0;
        chapters.push_back(std::move(ch));
    }

    out = std::move(chapters);
    err.clear();
    return true;
}

void apply_chapter_state_payload(const std::string& body, std::vector<ChapterItem>& chapters) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return;
    }
    const auto& root = parsed.get_object();
    std::unordered_map<std::string, std::size_t> index_by_id;
    index_by_id.reserve(chapters.size());
    for (std::size_t i = 0; i < chapters.size(); ++i) {
        index_by_id.emplace(chapters[i].id, i);
    }
    for (const auto& [cid, val] : root) {
        if (!val.is_object()) {
            continue;
        }
        const auto idx_it = index_by_id.find(cid);
        if (idx_it == index_by_id.end()) {
            continue;
        }
        ChapterItem& ch = chapters[idx_it->second];
        const auto& st = val.get_object();
        merge_chapter_state(ch, json_bool(st, "skip", ch.is_skipped), json_bool(st, "done", ch.is_read),
                            json_int(st, "read", 0), json_int(st, "total", 0), json_int(st, "cached", 0));
    }
}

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

} // namespace

void DetailView::poll_counters(const HttpClient& client, const std::string& plugin, const std::string& id,
                               std::uint64_t gen) {
    std::vector<std::string> ids;
    {
        std::lock_guard lock(mutex_);
        ids.reserve(chapters_.size());
        for (const auto& ch : chapters_) {
            ids.push_back(ch.id);
        }
    }
    if (ids.empty()) {
        return;
    }
    detail::ChapterStateRequest req;
    req.plugin = plugin;
    req.slug = id;
    req.ids = std::move(ids);
    worker_.post([this, client, req = std::move(req), gen]() {
        std::string payload;
        if (glz::write_json(req, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            poll_in_flight_ = false;
            return;
        }
        const HttpResponse resp = client.post_json("/chapter/state", payload);
        std::lock_guard lock(mutex_);
        poll_in_flight_ = false;
        // A stale poll (title switched) drops its body; a failed poll keeps the
        // counters already on screen (REQ-DGUI-36).
        if (gen != request_gen_ || !resp.ok()) {
            return;
        }
        const int before = total_cached_pages(chapters_);
        apply_chapter_state_payload(resp.body, chapters_);
        // A quiet sample proves nothing -- the worker walks its window one fetch
        // at a time and the reload's own sample lands before it writes. Keep
        // asking until the counters have sat still for the grace window.
        if (total_cached_pages(chapters_) != before) {
            last_move_ = std::chrono::steady_clock::now();
        } else if (counters_settled(last_move_, std::chrono::steady_clock::now())) {
            counters_armed_ = false;
        }
    });
}

void DetailView::load_manga(const HttpClient& client, const SelectedManga& target, std::uint64_t gen) {
    worker_.post([this, client, target, gen]() {
        const std::string encoded_pair = url_encode(target.plugin) + "/" + url_encode(target.id);
        const HttpResponse detail_resp = client.get("/api/detail/" + encoded_pair);
        const HttpResponse chapters_resp = client.get("/api/chapters/" + encoded_pair);
        const HttpResponse pos_resp = client.get("/api/position/" + encoded_pair);
        // library-pin: no dedicated saved-row endpoint exists, so the pin state
        // comes from the same envelope the Web detail page reads.
        const HttpResponse lib_resp = client.get("/api/library");
        bool in_library = false;
        bool pinned = false;
        find_library_row(lib_resp.body, target.plugin, target.id, in_library, pinned);

        DetailMetadata parsed_detail;
        std::vector<ChapterItem> parsed_chapters;
        std::string err;
        bool ch_cached = false;

        if (!detail_resp.ok()) {
            err = detail_resp.status == 0
                      ? "Cannot reach daemon at " + client.base_url()
                      : "HTTP " + std::to_string(detail_resp.status) + " from /api/detail";
        } else if (!parse_detail_payload(detail_resp.body, target.plugin, target.id, target.title, parsed_detail,
                                         err)) {
            // err populated by parse_detail_payload
        } else if (!chapters_resp.ok()) {
            err = chapters_resp.status == 0
                      ? "Cannot reach daemon at " + client.base_url()
                      : "HTTP " + std::to_string(chapters_resp.status) + " from /api/chapters";
        } else if (!parse_chapters_payload(chapters_resp.body, parsed_chapters, ch_cached, err)) {
            // err populated by parse_chapters_payload
        }

        if (err.empty()) {
            parsed_detail.cached = parsed_detail.cached || ch_cached;
            if (!parsed_chapters.empty()) {
                detail::ChapterStateRequest st_req;
                st_req.plugin = target.plugin;
                st_req.slug = target.id;
                st_req.ids.reserve(parsed_chapters.size());
                for (const auto& ch : parsed_chapters) {
                    st_req.ids.push_back(ch.id);
                }
                std::string st_payload;
                if (glz::write_json(st_req, st_payload) == glz::error_code::none) {
                    const HttpResponse st_resp = client.post_json("/chapter/state", st_payload);
                    if (st_resp.ok()) {
                        apply_chapter_state_payload(st_resp.body, parsed_chapters);
                    }
                }
            }
            if (pos_resp.ok()) {
                glz::generic pos_json;
                if (glz::read_json(pos_json, pos_resp.body) == glz::error_code::none && pos_json.is_object()) {
                    const auto& po = pos_json.get_object();
                    const double ch = json_double(po, "ch", 0.0);
                    if (ch > 0.0) {
                        parsed_detail.has_position = true;
                        parsed_detail.pos_ch = ch;
                        parsed_detail.pos_page = std::max(1, json_int(po, "page", 1));
                    }
                }
            }
        }

        const std::string chosen = enrichment_chosen_json(detail_resp.body);
        const bool online = (detail_resp.status > 0) || (chapters_resp.status > 0);
        std::lock_guard lock(mutex_);
        if (gen != request_gen_) {
            return;
        }
        loading_ = false;
        has_online_update_ = true;
        last_online_ = online;
        in_library_ = in_library;
        pinned_ = pinned;
        if (err.empty()) {
            detail_ = std::move(parsed_detail);
            chapters_ = std::move(parsed_chapters);
            chosen_json_ = chosen;
            error_.clear();
        } else {
            error_ = std::move(err);
        }
    });
}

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

void DetailView::open_enrich(const HttpClient& client, const std::string& plugin, const std::string& id, int kind,
                             std::uint64_t gen) {
    {
        std::lock_guard lock(mutex_);
        if (enrich_busy_) {
            return;
        }
        enrich_busy_ = true;
        enrich_kind_ = kind;
        enrich_error_.clear();
        enrich_cands_.clear();
        focus_picker_ = true; // the picker opens behind the focused Detail window otherwise
    }

    worker_.post([this, client, plugin, id, kind, gen]() {
        // /api/enrichment lists the loaded enrichment plugins; one cached call per
        // source returns that source's candidates for this title.
        std::vector<EnrichCandidate> cands;
        std::string err;
        const std::string query = "?plugin=" + url_encode(plugin) + "&slug=" + url_encode(id) + "&force=0";
        const std::string kind_name = kind == 2 ? "covers" : "detail";
        // Website default first: the Web wizard shows the scraper's own detail as the
        // SRC source, so every field the site emits is pickable/restorable there too.
        {
            EnrichCandidate src;
            std::string one_err;
            // SRC carries one `cover` (no `covers` list); a failed parse leaves the
            // error in src so the picker can show it like any other source.
            const bool parsed =
                parse_enrichment_candidate(client.get("/plugin/" + url_encode(plugin) + "/detail?id=" + url_encode(id)).body,
                                           "source", "SRC", false, src, one_err);
            src.source = "source";
            src.name = "SRC";
            if (kind == 2) { // detail carries one `cover`; the wizard wants the covers list
                if (parsed && src.covers.empty() && !src.cover.empty()) {
                    src.covers.push_back(src.cover);
                }
                src.ok = !src.covers.empty();
                if (!src.ok) {
                    src.error = parsed ? "No website cover" : one_err;
                }
            }
            cands.push_back(std::move(src));
        }
        const HttpResponse src_resp = client.get("/api/enrichment");
        glz::generic env;
        if (!src_resp.ok()) {
            err = src_resp.status == 0 ? "Cannot reach daemon for enrichment"
                                       : "HTTP " + std::to_string(src_resp.status) + " from /api/enrichment";
        } else if (glz::read_json(env, src_resp.body) != glz::error_code::none || !env.is_object()) {
            err = "Invalid JSON response from /api/enrichment";
        } else {
            const auto& root = env.get_object();
            const auto sources_it = root.find("sources");
            if (!json_bool(root, "ok", false) || sources_it == root.end() || !sources_it->second.is_array()) {
                err = json_str(root, "error", "No enrichment sources available");
            } else {
                for (const auto& el : sources_it->second.get_array()) {
                    if (!el.is_object()) {
                        continue;
                    }
                    const auto& src = el.get_object();
                    const std::string source_id = json_str(src, "id");
                    if (source_id.empty()) {
                        continue;
                    }
                    const HttpResponse resp =
                        client.get("/api/enrichment/" + url_encode(source_id) + "/" + kind_name + query);
                    EnrichCandidate cand;
                    std::string one_err;
                    if (!parse_enrichment_candidate(resp.body, source_id, json_str(src, "name", source_id),
                                                    kind == 2, cand, one_err)) {
                        // cand.error carries the per-source reason; the modal shows it
                    }
                    cands.push_back(std::move(cand));
                }
            }
        }

        std::lock_guard lock(mutex_);
        if (!take_reply(enrich_busy_, gen, request_gen_)) {
            return;
        }
        enrich_cands_ = std::move(cands);
        enrich_error_ = err.empty() ? std::string{} : std::move(err);
    });
}

void DetailView::apply_chosen(const HttpClient& client, const std::string& plugin, const std::string& id,
                              ChosenPatch patch, std::string label, std::uint64_t gen) {
    std::string existing;
    {
        std::lock_guard lock(mutex_);
        if (enrich_busy_) {
            return;
        }
        enrich_busy_ = true;
        enrich_error_.clear();
        existing = chosen_json_;
    }

    worker_.post([this, client, plugin, id, patch = std::move(patch), label = std::move(label), existing,
                  gen]() {
        // The POST is a full overwrite per (plugin, slug), so the stored overlay is
        // merged first -- otherwise picking a cover would drop a chosen title.
        const std::string chosen = chosen_json_merged(existing, patch);
        const std::string body = chosen_request_body(plugin, id, chosen);
        bool ok = false;
        std::string err;
        if (body.empty()) {
            err = "Failed to serialize the enrichment choice";
        } else {
            const HttpResponse resp = client.post_json("/api/enrichment/chosen", body);
            if (!resp.ok()) {
                err = resp.status == 0 ? "Cannot reach daemon to save the enrichment choice"
                                       : "HTTP " + std::to_string(resp.status) + " from /api/enrichment/chosen";
            } else {
                glz::generic parsed;
                if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object() &&
                    json_bool(parsed.get_object(), "ok", false)) {
                    ok = true;
                } else {
                    err = "Invalid JSON response from /api/enrichment/chosen";
                }
            }
        }

        bool reload = false;
        {
            std::lock_guard lock(mutex_);
            if (!take_reply(enrich_busy_, gen, request_gen_)) {
                return;
            }
            // keep the picker open: per-chip toggling is the point, and the reload
            // below refreshes the chosen highlight from the new detail envelope.
            if (ok) {
                chosen_json_ = chosen;
                status_msg_ = "Applied " + label;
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
            const std::filesystem::path out_path = choose_export_path(stem);
            std::ofstream ofs(out_path, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                err = "Failed to open output file: " + out_path.string();
            } else {
                ofs.write(resp.body.data(), static_cast<std::streamsize>(resp.body.size()));
                ofs.close();
                if (!ofs) {
                    err = "Failed to write CBZ file: " + out_path.string();
                } else {
                    msg = "Exported CBZ (" + format_bytes(resp.body.size()) + ") -> " + out_path.string();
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

// REQ-DGUI-30: add an unsaved search result from the Detail page itself.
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
            next_read ? glz::write_json(detail::ChapterFlagsSetRequest{plugin, id, {chapter_id}, kChapterFlagRead},
                                        payload)
                      : glz::write_json(detail::ChapterFlagsClearRequest{plugin, id, {chapter_id}, kChapterFlagRead},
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
            next_read ? glz::write_json(detail::ChapterFlagsAllSetRequest{plugin, id, true, kChapterFlagRead}, payload)
                      : glz::write_json(detail::ChapterFlagsAllClearRequest{plugin, id, true, kChapterFlagRead}, payload);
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

// REQ-DGUI-33: drain background work into AppState on every frame, not only
// while Detail paints. A migrate POST that lands after the user walked away
// (recompute_dup_groups can take seconds) must still drop the pending source,
// otherwise the Search banner and the disabled exchange control never clear.
bool DetailView::sync(AppState& state) {
    std::lock_guard lock(mutex_);
    if (has_online_update_) {
        state.report_request(last_online_);
        has_online_update_ = false;
    }
    if (mark_library_dirty_) {
        state.library_dirty = true;
        mark_library_dirty_ = false;
    }
    bool navigated = false;
    if (has_migration_result_) {
        has_migration_result_ = false;
        // Only the pending source this POST replaced may be dropped: cancelling
        // and starting another migration mid-flight must not clear the new one.
        if (migration_result_matches(state.migrate_from.plugin, state.migrate_from.id, migrated_from_plugin_,
                                    migrated_from_id_)) {
            state.apply_migration_result(migration_ok_, migration_error_);
        }
        if (migration_ok_) {
            // Only yank the user to the grid when they are still looking at the
            // replaced row; a user who already walked to Search keeps their page.
            navigated = state.active_view == View::Detail;
        }
    }
    if (navigate_to_library_) {
        navigate_to_library_ = false; // clear it regardless: a stale flag would yank a later Detail visit
        navigated = state.active_view == View::Detail;
    }
    if (navigated) {
        loaded_plugin_.clear();
        loaded_id_.clear();
        state.active_view = View::Library;
    }
    return navigated;
}

void DetailView::render(AppState& state) {
    if (sync(state)) {
        return; // navigated to Library: nothing of Detail paints this frame
    }
    bool trigger_load = false;
    std::uint64_t active_gen = 0;
    SelectedManga target;
    bool is_loading = false;
    bool is_refreshing = false;
    bool is_exporting = false;
    std::string exporting_chapter;
    bool is_removing = false;
    bool is_adding = false;
    bool is_migrating = false;
    bool is_bulk_pending = false;
    bool poll_now = false;
    bool in_library = false;
    bool pinned = false;
    bool is_pin_pending = false;
    bool dimmed = false;
    bool is_dim_pending = false;
    std::string error;
    std::string status_msg;
    DetailMetadata detail_snap;
    std::vector<ChapterItem> chapters_snap;
    int enrich_kind = 0;
    bool enrich_busy = false;
    std::string enrich_error;
    std::vector<EnrichCandidate> enrich_snap;
    std::string chosen_json_snap;

    {
        std::lock_guard lock(mutex_);
        const bool selection_changed =
            state.selected_manga.plugin != loaded_plugin_ || state.selected_manga.id != loaded_id_;
        // REQ-DGUI-37: the daemon came back while this title's load had failed;
        // reload it instead of leaving the header and chapter table empty.
        const bool resync = state.take_resync(resync_seen_);
        if (selection_changed || (resync && !state.selected_manga.id.empty() && !loading_)) {
            loaded_plugin_ = state.selected_manga.plugin;
            loaded_id_ = state.selected_manga.id;
            ++request_gen_;
            error_.clear();
            status_msg_.clear();
            detail_ = DetailMetadata{};
            detail_.name = state.selected_manga.title.empty() ? state.selected_manga.id : state.selected_manga.title;
            chapters_.clear();
            filter_buf_[0] = '\0';
            refreshing_ = false;
            exporting_ = false;
            removing_ = false;
            bulk_flag_pending_ = false;
            enrich_kind_ = 0;
            enrich_busy_ = false;
            focus_picker_ = false;
            enrich_error_.clear();
            enrich_cands_.clear();
            chosen_json_ = "{}";
            counters_armed_ = false; // the old title's prefetch is not this table's
            poll_in_flight_ = false;
            last_move_ = {};
            loading_ = true;
            trigger_load = !state.selected_manga.id.empty();
            target = state.selected_manga;
        }
        const bool has_selection = !state.selected_manga.id.empty();
        if (detail_needs_reload(selection_changed, state.position_dirty, has_selection)) {
            // The reader moved the position and the per-chapter read/cache counters
            // with it. Nothing else consumes this flag, so without the reload the
            // header keeps the position it loaded *before* reading: "Continue Read"
            // would then reopen -- and re-save -- the chapter the user already left.
            state.position_dirty = false;
            if (!selection_changed) {
                // REQ-DGUI-36: the prefetch worker is still writing the window's
                // spill into chapter N+1 when this reload lands, so one read cannot
                // see those files. Arm the counters poll to follow them.
                counters_armed_ = true;
                last_move_ = std::chrono::steady_clock::now(); // grace runs from the save, not from a stale sample
                last_poll_ = std::chrono::steady_clock::now();
                ++request_gen_; // a same-title reload must invalidate the load already in flight
            }
            loading_ = true;
            trigger_load = true;
            target = state.selected_manga;
        } else if (!has_selection) {
            loading_ = false; // selection cleared: nothing is in flight
        }
        // Detail is the only caller, so leaving the view simply stops the poll;
        // the arm survives and resumes when the user comes back.
        if (counters_poll_due(counters_armed_, poll_in_flight_, loading_, !chapters_.empty(),
                              std::chrono::steady_clock::now() - last_poll_)) {
            poll_in_flight_ = true;
            last_poll_ = std::chrono::steady_clock::now();
            poll_now = true;
        }

        active_gen = request_gen_;
        is_loading = loading_;
        is_refreshing = refreshing_;
        is_exporting = exporting_;
        exporting_chapter = exporting_chapter_;
        is_removing = removing_;
        is_adding = adding_;
        is_migrating = migrating_;
        is_bulk_pending = bulk_flag_pending_;
        in_library = in_library_;
        pinned = pinned_;
        is_pin_pending = pin_pending_;
        dimmed = (detail_.status_flags & 64) != 0; // kDim: persisted dim+blur cover toggle
        is_dim_pending = dim_pending_;
        error = error_;
        status_msg = status_msg_;
        detail_snap = detail_;
        chapters_snap = chapters_;
        enrich_kind = enrich_kind_;
        enrich_busy = enrich_busy_;
        enrich_error = enrich_error_;
        enrich_snap = enrich_cands_;
        chosen_json_snap = chosen_json_;
    }

    if (trigger_load) {
        load_manga(state.client, target, active_gen);
    }
    if (poll_now) {
        poll_counters(state.client, state.selected_manga.plugin, state.selected_manga.id, active_gen);
    }

    if (state.selected_manga.plugin.empty() || state.selected_manga.id.empty()) {
        if (ImGui::Button(detail_back_label(state.detail_origin))) {
            state.active_view = state.detail_origin;
        }
        ImGui::Separator();
        ImGui::TextDisabled("No manga selected.");
        return;
    }

    const std::string& plugin = state.selected_manga.plugin;
    const std::string& manga_id = state.selected_manga.id;
    const std::string display_title =
        !detail_snap.name.empty() ? detail_snap.name
                                  : (!state.selected_manga.title.empty() ? state.selected_manga.title : manga_id);

    // REQ-DGUI-05/31: only a candidate reached from the migrate search page can
    // replace the pending source; the source itself and any library card keep
    // their normal controls.

    // Top bar: back navigation left, icon-only actions right. The title is NOT repeated
    // here -- it already heads the metadata card below, and a long title pushed the
    // right-aligned action cluster into the buttons.
    // REQ-DGUI-29: back returns to whatever view opened Detail (Search keeps its
    // results, Library keeps its filters) instead of always assuming the grid.
    if (ImGui::Button(detail_back_label(state.detail_origin))) {
        state.active_view = state.detail_origin;
        return;
    }

    // REQ-DGUI-05: the replace control sits next to Back -- that is where the eye
    // already is after opening a candidate from the migrate search, and it keeps
    // the right cluster for the saved/unsaved row actions only.
    // REQ-DGUI-31: an already-saved candidate keeps its normal saved controls, so
    // the replace control is only for a candidate that is not in the library yet.
    const bool show_migrate_here = shows_migrate_here(state, in_library);
    if (show_migrate_here) {
        ImGui::SameLine();
        ImGui::BeginDisabled(is_migrating || is_loading);
        if (ImGui::Button(is_migrating ? "Migrating..." : "Migrate here")) {
            migrate_here(state);
            state.request_redraw = true; // the status line was already painted above
        }
        ImGui::EndDisabled();
    }

    // Right-aligned action cluster, computed from label widths so it stays on the
    // right edge regardless of the title length. The "|" separator before Remove
    // costs its own text width plus one item spacing -- miss that and Remove clips.
    // Migrate/Remove only exist for a saved row; an unsaved title gets one Add
    // control in their place rather than two icons whose tooltips say "save first".
    const float unsaved_w = (!in_library && !show_migrate_here)
                                ? ImGui::CalcTextSize("Add to Library").x +
                                      ImGui::GetStyle().ItemSpacing.x * 2.0f
                                : 0.0f;
    const float actions_w =
        in_library ? button_run_width({icons::kRefresh, icons::kDownload, icons::kEraser, icons::kExchange,
                                       icons::kTrash}) +
                         ImGui::CalcTextSize("|").x + ImGui::GetStyle().ItemSpacing.x
                   : button_run_width({icons::kRefresh, icons::kDownload, icons::kEraser}) + unsaved_w;
    right_align(actions_w);

    ImGui::BeginDisabled(is_loading || is_refreshing || is_removing);
    if (icon_button(icons::kRefresh, is_refreshing ? "Refreshing..." : "Refresh from the source")) {
        refresh_manga(state.client, plugin, manga_id, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(is_exporting || is_removing);
    if (icon_button(icons::kDownload, is_exporting ? "Exporting..." : "Export the cached pages as CBZ")) {
        export_cbz(state.client, plugin, manga_id, {}, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(is_loading || is_refreshing || is_removing);
    if (icon_button(icons::kEraser, "Clear this title's image cache")) {
        clear_image_cache(state.client, plugin, manga_id, active_gen);
    }
    ImGui::EndDisabled();

    if (in_library) {
        ImGui::SameLine();
        ImGui::BeginDisabled(is_removing || state.migrating());
        if (icon_button(icons::kExchange,
                        state.migrating() ? "A migration is already pending" : "Migrate: search the plugins for a replacement")) {
            state.start_migrate(plugin, manga_id, display_title);
            state.request_redraw = true;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kDanger);
        ImGui::BeginDisabled(is_removing);
        if (icon_button(icons::kTrash, is_removing ? "Removing..." : "Remove this title from the library")) {
            remove_manga(state.client, plugin, manga_id, active_gen);
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
    } else if (!show_migrate_here) { // a candidate's Migrate here lives beside Back
        ImGui::SameLine();
        ImGui::BeginDisabled(is_adding || is_loading);
        if (ImGui::Button(is_adding ? "Adding..." : "Add to Library")) {
            add_to_library(state.client, plugin, manga_id, display_title, detail_snap.cover, active_gen);
            state.request_redraw = true; // the status line was already painted above
        }
        ImGui::EndDisabled();
    }

    if (is_loading) {
        ImGui::SameLine();
        ImGui::TextDisabled("Loading...");
    }

    if (!error.empty()) {
        ImGui::TextColored(dgui::colors::kDanger, "%s", error.c_str());
    } else if (!status_msg.empty()) {
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "%s", status_msg.c_str());
    }

    ImGui::Separator();

    // Pick lowest-numbered chapter for [Start Read]: same target as the Web
    // startOrContinue, so a fresh title reads in order instead of at the newest.
    const ChapterItem* first_ch = dgui::first_chapter(chapters_snap);

    // Cover + Metadata card
    constexpr float kCoverW = 200.0f;
    constexpr float kCoverH = 284.0f;
    ImGui::BeginChild("DetailHeader", ImVec2(0.0f, kCoverH + 16.0f), false);

    render_cover_box(state.textures, detail_snap.cover_path, ImVec2(kCoverW, kCoverH), "No Cover", dimmed);
    ImGui::SameLine();

    ImGui::BeginChild("DetailMeta", ImVec2(0.0f, kCoverH), false);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
    ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kText);
    // Wrap: a 108-char title used to run off the card's right edge mid-word.
    ImGui::TextWrapped("%s", display_title.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();

    // Meta as chips: plugin / status / cached -- the Web detail shows these as
    // separate tinted pills, not one "Plugin: x | Status: y" sentence.
    const auto meta_chip = [](const char* label, ImVec4 tint) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(tint.x, tint.y, tint.z, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text, tint);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(tint.x, tint.y, tint.z, 0.45f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f));
        ImGui::TextUnformatted(label);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
    };
    meta_chip(plugin.c_str(), dgui::colors::kTextDim);
    ImGui::SameLine();
    meta_chip(detail_snap.status.empty() ? "unknown" : detail_snap.status.c_str(), dgui::colors::kAccent);
    if (detail_snap.cached) {
        ImGui::SameLine();
        meta_chip("cached", dgui::colors::kTextFaint);
    }
    // ImGui renders text as vertices, so nothing on this page is selectable; the
    // title gets an explicit button instead of a read-only field that would draw
    // an input frame over a heading.
    // ponytail: whole title only. Add drag-selection (ImGui's selectable-text
    // demo) when a view actually needs to copy part of a string.
    // +one ItemSpacing: button_run_width drops the trailing gap that right_align
    // re-adds via SameLine, which pushed the frame past the child's right edge.
    right_align(button_run_width({"Copy title"}) + ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button("Copy title")) {
        ImGui::SetClipboardText(display_title.c_str());
        status_msg_ = "Title copied to clipboard";
        state.request_redraw = true; // the message paints above the header, already drawn this frame
    }

    if (!detail_snap.authors.empty()) {
        ImGui::TextDisabled("Author: %s", detail_snap.authors.c_str());
    }
    if (!detail_snap.artists.empty() && detail_snap.artists != detail_snap.authors) {
        ImGui::TextDisabled("Artist: %s", detail_snap.artists.c_str());
    }
    if (!detail_snap.release_at.empty()) {
        ImGui::TextDisabled("Updated: %s", detail_snap.release_at.c_str());
    }
    if (!detail_snap.tags.empty()) {
        ImGui::TextDisabled("Tags: %s", detail_snap.tags.c_str());
    }

    ImGui::Separator();
    const float action_bar_h = ImGui::GetFrameHeightWithSpacing() + 8.0f;
    const float syn_avail_h = std::max(48.0f, ImGui::GetContentRegionAvail().y - action_bar_h);
    ImGui::BeginChild("DetailSynopsis", ImVec2(0.0f, syn_avail_h), false);
    if (!detail_snap.synopsis.empty()) {
        ImGui::TextWrapped("%s", detail_snap.synopsis.c_str());
    } else if (!is_loading) {
        ImGui::TextDisabled("No synopsis available.");
    }
    ImGui::EndChild();

    // Primary read action: resume the stored position when it maps to a loaded
    // chapter, otherwise start at the first chapter (Web parity).
    const ChapterItem* resume_ch = nullptr;
    if (detail_snap.has_position) {
        for (const auto& ch : chapters_snap) {
            if (std::fabs(ch.number - detail_snap.pos_ch) < 1e-4) {
                resume_ch = &ch;
                break;
            }
        }
    }
    const ChapterItem* primary_ch = resume_ch != nullptr ? resume_ch : first_ch;
    std::string primary_label = resume_ch != nullptr ? "Continue Read" : "Start Read";
    if (primary_ch != nullptr) {
        primary_label += " (Ch. " + primary_ch->number_text + ")";
        // The page is the part the reader actually resumes at; without it the
        // tooltip claims a chapter but not where inside it.
        if (resume_ch != nullptr && detail_snap.pos_page > 0) {
            primary_label += " p." + std::to_string(detail_snap.pos_page);
        }
    }
    // Primary action row: icon-only like the Web detail, full text in the tooltip.
    // A separator keeps "Mark All Read / Clear Read" visually apart from the read
    // action so the destructive Clear Read is not adjacent to Start Read.
    ImGui::BeginDisabled(primary_ch == nullptr || detail_snap.is_novel);
    if (icon_button(icons::kPlay, primary_label.c_str())) {
        state.open_reader(plugin, manga_id, primary_ch->number, primary_ch->id, display_title);
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::EndChild();
        return;
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    ImGui::BeginDisabled(chapters_snap.empty() || is_bulk_pending);
    if (icon_button(icons::kCheckSquare, "Mark all chapters read")) {
        set_all_read(state.client, plugin, manga_id, true, active_gen);
    }
    ImGui::SameLine();
    if (icon_button(icons::kMinusSquare, "Clear read flags on every chapter")) {
        set_all_read(state.client, plugin, manga_id, false, active_gen);
    }
    ImGui::EndDisabled();

    // library-pin: pin lives here, not on the library cards (a card is a read
    // shortcut); only a saved title can be pinned.
    ImGui::SameLine();
    const bool pin_busy = is_pin_pending;
    ImGui::BeginDisabled(!in_library || pin_busy);
    if (icon_button(icons::kPin, !in_library ? "save to library to pin" : (pinned ? "Unpin this title" : "Pin this title"), pinned)) {
        set_pinned(state.client, plugin, manga_id, !pinned, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!in_library || is_dim_pending);
    // Dim Cover is the merged hide+dim toggle: hides the cover image and paints
    // the translucent black + blur overlay. Persisted per-title (saved row kDim
    // bit, status_flags bit6) -- the same flag the web UI reads.
    if (icon_button(icons::kEyeSlash, !in_library ? "save to library to dim" : (dimmed ? "Remove the dim cover overlay" : "Dim the cover"), dimmed)) {
        set_dim(state.client, plugin, manga_id, !dimmed, active_gen);
        state.request_redraw = true; // off-screen POST lands later, but flip the label now
    }
    ImGui::EndDisabled();

    // Alt detail / alt cover: candidates come from the enrichment plugins
    // (same endpoints the Web detail wizards call); only saved titles enrich.
    ImGui::SameLine();
    ImGui::BeginDisabled(!in_library || enrich_busy);
    if (icon_button(icons::kPencil, !in_library ? "save to library to enrich"
                                               : "Alt detail: enrich title, synopsis, authors, artists, tags",
                    enrich_kind == 1)) {
        open_enrich(state.client, plugin, manga_id, 1, active_gen);
    }
    ImGui::SameLine();
    if (icon_button(icons::kPicture, !in_library ? "save to library to enrich" : "Alt cover: candidate covers",
                    enrich_kind == 2)) {
        open_enrich(state.client, plugin, manga_id, 2, active_gen);
    }
    ImGui::EndDisabled();

    ImGui::EndChild();
    ImGui::EndChild();

    // The action row above runs after the cover was drawn, and the modal is drawn
    // after the snapshot: re-read the live state so a click shows up in this frame.
    {
        std::lock_guard lock(mutex_);
        enrich_kind = enrich_kind_;
        enrich_busy = enrich_busy_;
        enrich_error = enrich_error_;
        enrich_snap = enrich_cands_;
    }

    // Alt detail / alt cover window: one block per enrichment source; picking a
    // field POSTs the merged `chosen` overlay and reloads the detail page.
    if (enrich_kind != 0) {
        bool open = true;
        if (focus_picker_) {
            ImGui::SetNextWindowFocus(); // a click on the Detail icon focuses Detail, not the picker
            focus_picker_ = false;
        }
        ImGui::SetNextWindowSize(ImVec2(900.0f, 640.0f), ImGuiCond_Appearing);
        if (ImGui::Begin(enrich_kind == 2 ? "Alt cover candidates" : "Alt detail candidates", &open,
                         ImGuiWindowFlags_NoCollapse)) {
            if (enrich_busy) {
                ImGui::TextDisabled("Fetching candidates from the enrichment sources...");
            }
            if (!enrich_error.empty()) {
                ImGui::TextColored(dgui::colors::kDanger, "%s", enrich_error.c_str());
            }
            const auto run_patch = [&](ChosenPatch patch, const char* what) {
                if (patch.fields.empty() && patch.lists.empty() && patch.remove.empty()) {
                    return;
                }
                apply_chosen(state.client, plugin, manga_id, std::move(patch), what, active_gen);
            };
            const ChosenNow now = parse_chosen(chosen_json_snap);
            const auto badge = [](const std::string& src) -> const char* {
                return src == "source" ? "SRC" : (src == "mangadex-enrichment" ? "MD" : "MU");
            };
            // Chip row wrapping: SameLine only when the chip still fits after the
            // previous item (the cursor already sits on the next row when queried).
            const auto same_line_if_fits = [](const std::string& label) {
                const ImGuiStyle& st = ImGui::GetStyle();
                const float w = ImGui::CalcTextSize(label.c_str()).x + st.FramePadding.x * 2.0f;
                if (ImGui::GetItemRectMax().x + st.ItemSpacing.x + w <= ImGui::GetWindowContentRegionMax().x +
                                                                       ImGui::GetWindowPos().x) {
                    ImGui::SameLine();
                }
            };
            if (enrich_kind == 2) {
                // Covers stay grouped per source (each source's grid is its own
                // referer); picking one POSTs the url exactly as before.
                for (std::size_t ci = 0; ci < enrich_snap.size(); ++ci) {
                    const EnrichCandidate& cand = enrich_snap[ci];
                    ImGui::PushID(static_cast<int>(ci));
                    ImGui::Separator();
                    ImGui::Text("%s%s", cand.name.c_str(), cand.cached ? "  (cached)" : "");
                    if (!cand.ok) {
                        ImGui::TextColored(dgui::colors::kDanger, "%s", cand.error.c_str());
                        ImGui::PopID();
                        continue;
                    }
                    ImGui::BeginDisabled(enrich_busy);
                    constexpr float kThumbW = 96.0f;
                    constexpr float kThumbH = 140.0f;
                    for (std::size_t k = 0; k < cand.covers.size(); ++k) {
                        if (k % 6 != 0) {
                            ImGui::SameLine();
                        }
                        ImGui::PushID(static_cast<int>(k));
                        const std::string path = cover_cache_path(cand.covers[k], cand.source, manga_id);
                        const Texture tex = state.textures.get(path);
                        const ImVec2 top_left = ImGui::GetCursorScreenPos();
                        const bool clicked = ImGui::InvisibleButton("##cover", ImVec2(kThumbW, kThumbH));
                        ImDrawList* draw = ImGui::GetWindowDrawList();
                        const ImVec2 bottom_right(top_left.x + kThumbW, top_left.y + kThumbH);
                        if (tex.valid()) {
                            const float sx = kThumbW / static_cast<float>(tex.width);
                            const float sy = kThumbH / static_cast<float>(tex.height);
                            const float scale = std::min(sx, sy);
                            const float draw_w = static_cast<float>(tex.width) * scale;
                            const float draw_h = static_cast<float>(tex.height) * scale;
                            const ImVec2 img_min(top_left.x + (kThumbW - draw_w) * 0.5f,
                                                 top_left.y + (kThumbH - draw_h) * 0.5f);
                            draw->AddImage(static_cast<ImTextureID>(tex.id), img_min,
                                           ImVec2(img_min.x + draw_w, img_min.y + draw_h));
                        } else {
                            draw->AddRectFilled(top_left, bottom_right, IM_COL32(28, 28, 34, 255), 4.0f);
                            const char* status = state.textures.is_failed(path) ? "broken" : "loading";
                            const ImVec2 ts = ImGui::CalcTextSize(status);
                            draw->AddText(ImVec2(top_left.x + (kThumbW - ts.x) * 0.5f,
                                                 top_left.y + (kThumbH - ts.y) * 0.5f),
                                          IM_COL32(140, 140, 155, 255), status);
                        }
                        if (ImGui::IsItemHovered()) {
                            draw->AddRect(top_left, bottom_right, IM_COL32(96, 184, 128, 255), 4.0f, 0, 2.0f);
                        }
                        if (clicked) {
                            ChosenPatch patch;
                            patch.fields.emplace_back("cover", cand.covers[k]);
                            run_patch(std::move(patch), "cover");
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
            } else {
                // Merged picker, same shape as the Web wizard: every source's
                // candidate is one chip; picking replaces the field, toggling a
                // name/tag unions it, clicking a selected chip drops the key.
                ImGui::BeginDisabled(enrich_busy);
                const auto titles = merged_titles(enrich_snap);
                if (!titles.empty()) {
                    ImGui::TextDisabled("TITLE");
                    for (std::size_t i = 0; i < titles.size(); ++i) {
                        const WizardTitle& t = titles[i];
                        ImGui::PushID(static_cast<int>(i));
                        const std::string label = (t.lang.empty() ? std::string{} : t.lang + " ") + t.title + " " +
                                                  badge(t.source);
                        if (i > 0) {
                            same_line_if_fits(label);
                        }
                        if (chip_button(label.c_str(), now.title == t.title)) {
                            ChosenPatch patch;
                            if (now.title == t.title) {
                                patch.remove.emplace_back("title");
                            } else {
                                patch.fields.emplace_back("title", t.title);
                            }
                            run_patch(std::move(patch), "title");
                        }
                        ImGui::PopID();
                    }
                }
                const auto synopses = merged_synopses(enrich_snap);
                for (std::size_t i = 0; i < synopses.size(); ++i) {
                    const WizardItem& s = synopses[i];
                    ImGui::PushID(static_cast<int>(1000 + i));
                    std::string label = "use synopsis ";
                    label += badge(s.source);
                    if (chip_button(label.c_str(), now.synopsis == s.text)) {
                        ChosenPatch patch;
                        if (now.synopsis == s.text) {
                            patch.remove.emplace_back("synopsis");
                        } else {
                            patch.fields.emplace_back("synopsis", s.text);
                        }
                        run_patch(std::move(patch), "synopsis");
                    }
                    ImGui::SameLine();
                    // One row per candidate like the Web wizard: long synopses are
                    // previewed, the full text is what gets stored on pick.
                    constexpr std::size_t kPreview = 160;
                    const std::string preview = s.text.size() > kPreview ? s.text.substr(0, kPreview) + "..." : s.text;
                    ImGui::TextWrapped("%s", preview.c_str());
                    ImGui::PopID();
                }
                const auto name_row = [&](const char* header, std::vector<WizardItem> items, const char* key,
                                          const std::vector<std::string>& selected) {
                    if (items.empty()) {
                        return;
                    }
                    ImGui::TextDisabled("%s", header);
                    ImGui::PushID(key); // rows restart at i=0: without this the author/artist/tag
                                        // chips share IDs with the title chips and clicks get eaten
                    for (std::size_t i = 0; i < items.size(); ++i) {
                        ImGui::PushID(static_cast<int>(i));
                        const bool on = std::find(selected.begin(), selected.end(), items[i].text) != selected.end();
                        const std::string label = items[i].text + " " + badge(items[i].source);
                        if (i > 0) {
                            same_line_if_fits(label);
                        }
                        if (chip_button(label.c_str(), on)) {
                            std::vector<std::string> next = selected;
                            if (on) {
                                next.erase(std::remove(next.begin(), next.end(), items[i].text), next.end());
                            } else {
                                next.push_back(items[i].text);
                            }
                            ChosenPatch patch;
                            if (next.empty()) {
                                patch.remove.emplace_back(key);
                            } else {
                                patch.lists.emplace_back(key, std::move(next));
                            }
                            run_patch(std::move(patch), key);
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                };
                name_row("AUTHORS", merged_names(enrich_snap, false, false), "author", now.author);
                name_row("ARTISTS", merged_names(enrich_snap, true, false), "artist", now.artist);
                name_row("TAGS", merged_names(enrich_snap, false, true), "tags_add", now.tags_add);
                ImGui::EndDisabled();
                // per-source errors only: covers keep their own grid above
                for (const auto& cand : enrich_snap) {
                    if (!cand.ok && cand.source != "source") {
                        ImGui::TextColored(dgui::colors::kDanger, "%s: %s", cand.name.c_str(), cand.error.c_str());
                    }
                }
            }
            ImGui::Separator();
            ImGui::BeginDisabled(enrich_busy);
            if (enrich_kind == 2 && ImGui::Button("Reset cover (back to the site's own)")) {
                reset_cover(state.client, plugin, manga_id, active_gen);
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
        if (!open) {
            enrich_kind_ = 0;
        }
    }

    ImGui::Separator();

    // Chapter filter bar
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##ch_filter", "Filter chapters...", filter_buf_, sizeof(filter_buf_));
    ImGui::SameLine();
    ImGui::Checkbox("Hide Read", &hide_read_);
    ImGui::SameLine();
    if (ImGui::Button(sort_desc_ ? "Sort: Descending" : "Sort: Ascending")) {
        sort_desc_ = !sort_desc_;
    }

    std::vector<const ChapterItem*> visible;
    visible.reserve(chapters_snap.size());
    const std::string_view filter(filter_buf_);
    for (const auto& ch : chapters_snap) {
        if (hide_read_ && ch.is_read) {
            continue;
        }
        if (!contains_icase(ch.title, filter) && !contains_icase(ch.number_text, filter)) {
            continue;
        }
        visible.push_back(&ch);
    }

    std::stable_sort(visible.begin(), visible.end(), [this](const ChapterItem* a, const ChapterItem* b) {
        return sort_desc_ ? (a->number > b->number) : (a->number < b->number);
    });

    ImGui::SameLine();
    ImGui::TextDisabled("%zu / %zu chapters", visible.size(), chapters_snap.size());

    if (visible.empty()) {
        if (!is_loading && error.empty()) {
            ImGui::TextDisabled(chapters_snap.empty() ? "No chapters found." : "No chapters match the current filter.");
        }
        return;
    }

    // Chapter table: number + title are the read shortcuts; read/skip are
    // toggle icons; CBZ exports the single chapter once fully cached.
    const ChapterItem* open_chapter = nullptr;
    constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    if (ImGui::BeginTable("ChaptersTable", static_cast<int>(detail::kChapterColumns.size()), kTableFlags,
                          ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const auto& col : detail::kChapterColumns) {
            ImGui::TableSetupColumn(col.label, col.width > 0.0f ? ImGuiTableColumnFlags_WidthFixed
                                                               : ImGuiTableColumnFlags_WidthStretch,
                                    col.width);
        }
        ImGui::TableHeadersRow();

        for (std::size_t idx = 0; idx < visible.size(); ++idx) {
            const ChapterItem& ch = *visible[idx];
            ImGui::TableNextRow();
            ImGui::PushID(ch.id.c_str());
            const bool row_busy = ch.action_pending || is_bulk_pending;

            // Skip rides beside the number: it describes the chapter, so it belongs
            // where the eye lands first, not at the far right of the row.
            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kSkip));
            ImGui::BeginDisabled(row_busy || detail_snap.is_novel);
            bool skip_checked = ch.is_skipped;
            if (ImGui::Checkbox("##skip", &skip_checked)) {
                toggle_skip(state.client, plugin, manga_id, ch.id, skip_checked, active_gen);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(ch.is_skipped ? "Unskip chapter" : "Skip chapter");
            }
            ImGui::EndDisabled();

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kNumber));
            if (ImGui::Selectable(ch.number_text.c_str(), false, ImGuiSelectableFlags_DontClosePopups,
                                  ImVec2(0.0f, 0.0f)) &&
                !detail_snap.is_novel) {
                open_chapter = &ch;
            }
            if (ImGui::IsItemHovered() && !detail_snap.is_novel) {
                ImGui::SetTooltip("Read chapter %s", ch.number_text.c_str());
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kTitle));
            if (ImGui::Selectable(ch.title.c_str(), false, ImGuiSelectableFlags_DontClosePopups,
                                  ImVec2(0.0f, 0.0f)) &&
                !detail_snap.is_novel) {
                open_chapter = &ch;
            }
            if (ImGui::IsItemHovered() && !detail_snap.is_novel) {
                ImGui::SetTooltip("Read chapter %s", ch.number_text.c_str());
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kDate));
            ImGui::TextDisabled("%s", ch.date_text.empty() ? "-" : ch.date_text.c_str());

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kPages));
            if (ch.total_pages > 0) {
                ImGui::Text("%d/%d", ch.read_pages, ch.total_pages);
            } else if (ch.read_pages > 0) {
                ImGui::Text("p.%d", ch.read_pages);
            } else {
                ImGui::TextDisabled("-");
            }

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kCached));
            if (ch.cached_pages > 0) {
                ImGui::Text("%d", ch.cached_pages);
            } else {
                ImGui::TextDisabled("-");
            }

            // Toggle icons: checkbox is the whole control (no label text).
            ImGui::BeginDisabled(row_busy || detail_snap.is_novel);
            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kRead));
            bool read_checked = ch.is_read;
            if (ImGui::Checkbox("##done", &read_checked)) {
                toggle_read(state.client, plugin, manga_id, ch.id, read_checked, active_gen);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(ch.is_read ? "Mark unread" : "Mark read");
            }
            ImGui::EndDisabled();

            ImGui::TableSetColumnIndex(std::to_underlying(detail::ChapterCell::kCbz));
            const std::string ch_slug = chapter_dir_slug(ch.number);
            const bool ready = chapter_cbz_ready(ch);
            ImGui::BeginDisabled(!ready || is_exporting);
            const bool this_exporting = is_exporting && exporting_chapter == ch_slug;
            if (ImGui::SmallButton(this_exporting ? "..." : "cbz")) {
                export_cbz(state.client, plugin, manga_id, ch_slug, active_gen);
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (!ready) {
                    ImGui::SetTooltip("Chapter not fully cached yet");
                } else {
                    ImGui::SetTooltip("Export cached chapter as %s.cbz", ch_slug.c_str());
                }
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    if (open_chapter != nullptr) {
        state.open_reader(plugin, manga_id, open_chapter->number, open_chapter->id, display_title);
    }
}

} // namespace dgui
