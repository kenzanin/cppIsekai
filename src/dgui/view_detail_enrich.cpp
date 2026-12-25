#include "view_detail_internal.hpp"

namespace dgui {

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

} // namespace dgui
