#include "core/envelope.hpp"
#include "core/enrich_core/enrich.hpp"


namespace core::enrich {

std::optional<std::string> stored_source(const std::string& fetched_json, const std::string& id,
                                         const std::string& kind, std::int64_t& out_fetched_at) {
    glz::generic fetched;
    if (glz::read_json(fetched, fetched_json) || !fetched.is_array()) {
        return std::nullopt;
    }
    for (const auto& entry : fetched.get_array()) {
        if (!entry.is_object()) {
            continue;
        }
        const auto& obj = entry.get_object();
        const auto* const src = obj.find("source");
        if (src == obj.end()) {
            continue;
        }
        const auto* s = std::get_if<std::string>(&src->second.data);
        if (s == nullptr || *s != id) {
            continue;
        }
        // entries are keyed (source, kind); a missing kind is a legacy detail entry
        const auto* const k = obj.find("kind");
        const auto* ks = k != obj.end() ? std::get_if<std::string>(&k->second.data) : nullptr;
        if (((ks != nullptr) ? *ks : std::string("detail")) != kind) {
            continue;
        }
        glz::generic out;
        auto& o = out.data.emplace<glz::generic::object_t>();
        o["ok"].data = true;
        o["cached"].data = true;
        o["source"].data = id;
        const auto* const at = obj.find("fetched_at");
        double at_d = 0;
        if (at != obj.end()) {
            if (const auto* d = std::get_if<double>(&at->second.data)) {
                at_d = *d;
            }
        }
        out_fetched_at = static_cast<std::int64_t>(at_d);
        o["fetched_at"].data = at_d;
        const auto* const data = obj.find("data");
        o["data"] = data != obj.end() ? data->second : glz::generic{};
        return glz::write_json(out).value_or(std::string{});
    }
    return std::nullopt;
}

} // namespace core::enrich
