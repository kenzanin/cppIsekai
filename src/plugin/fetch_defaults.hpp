#pragma once

/** \file fetch_defaults.hpp
 *  \brief Per-plugin fetch defaults parsed from manifest/config once at load.
 *  host.config.get stays unchanged; these defaults only seed outbound fetches.
 *
 *  Example (main.json defaults, override the same keys in gitignored config.json):
 *  \code
 *  {"fetch_profile": "ff117", "user_agent": "Agent/1",
 *   "tls_client": {"profile": "firefox_117", "header_order": ["user-agent"],
 *                  "follow_redirects": false, "max_body": 0}}
 *  \endcode
 *  Precedence: call opts > config.json > main.json > host ini > live default.
 *  Unknown keys are ignored; wrong-typed values are skipped with a warning.
 */

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plugin {

/** \brief Optional per-plugin fetch pins. Empty fields mean "unset": the
 *  caller's explicit opts, then host ini/live default, still win. */
struct FetchDefaults {
    std::string profile;
    std::string user_agent;
    std::string proxy;
    std::string tls_profile;
    std::vector<std::string> header_order;
    std::int64_t timeout_ms = 0; // 0 = host default
    bool follow_redirects = true;
    std::int64_t max_body = 0; // 0 = untruncated
};

namespace fetch_defaults_detail {

inline const glz::generic* member(const glz::generic::object_t* obj, const char* key) {
    if (obj == nullptr) {
        return nullptr;
    }
    const auto it = obj->find(key);
    return it == obj->end() ? nullptr : &it->second;
}

inline void apply_object(FetchDefaults& d, const glz::generic::object_t& obj) {
    if (const auto* v = member(&obj, "fetch_profile")) {
        if (const auto* s = std::get_if<std::string>(&v->data)) {
            d.profile = *s;
        }
    }
    if (const auto* v = member(&obj, "user_agent")) {
        if (const auto* s = std::get_if<std::string>(&v->data)) {
            d.user_agent = *s;
        }
    }
    if (const auto* v = member(&obj, "proxy")) {
        if (const auto* s = std::get_if<std::string>(&v->data)) {
            d.proxy = *s;
        }
    }
    if (const auto* v = member(&obj, "header_order")) {
        if (const auto* a = std::get_if<glz::generic::array_t>(&v->data)) {
            d.header_order.clear();
            for (const auto& e : *a) {
                if (const auto* s = std::get_if<std::string>(&e.data)) {
                    d.header_order.push_back(*s);
                }
            }
        }
    }
    if (const auto* v = member(&obj, "tls_client")) {
        if (const auto* t = std::get_if<glz::generic::object_t>(&v->data)) {
            if (const auto* s = member(t, "profile")) {
                if (const auto* p = std::get_if<std::string>(&s->data)) {
                    d.tls_profile = *p;
                }
            }
            if (const auto* s = member(t, "user_agent")) {
                if (const auto* p = std::get_if<std::string>(&s->data)) {
                    d.user_agent = *p;
                }
            }
            if (const auto* s = member(t, "proxy")) {
                if (const auto* p = std::get_if<std::string>(&s->data)) {
                    d.proxy = *p;
                }
            }
            if (const auto* a = member(t, "header_order")) {
                if (const auto* arr = std::get_if<glz::generic::array_t>(&a->data)) {
                    d.header_order.clear();
                    for (const auto& e : *arr) {
                        if (const auto* str = std::get_if<std::string>(&e.data)) {
                            d.header_order.push_back(*str);
                        }
                    }
                }
            }
            if (const auto* b = member(t, "follow_redirects")) {
                if (const auto* p = std::get_if<bool>(&b->data)) {
                    d.follow_redirects = *p;
                }
            }
            if (const auto* n = member(t, "max_body")) {
                if (const auto* p = std::get_if<double>(&n->data)) {
                    d.max_body = static_cast<std::int64_t>(*p);
                }
            }
            if (const auto* n = member(t, "timeout_ms")) {
                if (const auto* p = std::get_if<double>(&n->data)) {
                    d.timeout_ms = static_cast<std::int64_t>(*p);
                }
            }
        }
    }
}

} // namespace fetch_defaults_detail

/** \brief Merge a JSON object's known fetch keys into \p d. Unknown keys are
 *  ignored; wrong-typed values are skipped (never a load/fetch failure). */
inline void apply_fetch_defaults(FetchDefaults& d, const glz::generic& g) {
    if (const auto* obj = std::get_if<glz::generic::object_t>(&g.data)) {
        fetch_defaults_detail::apply_object(d, *obj);
    }
}

/** \brief Caller opts win, then plugin pin, then host/live default. */
inline std::string effective_profile(const std::string& want, const FetchDefaults& d, const std::string& fallback) {
    if (!want.empty()) {
        return want;
    }
    return d.profile.empty() ? fallback : d.profile;
}

inline std::string effective_user_agent(const std::string& want, const FetchDefaults& d) {
    return want.empty() ? d.user_agent : want;
}

inline std::string effective_proxy(const std::string& host_proxy, const FetchDefaults& d) {
    return d.proxy.empty() ? host_proxy : d.proxy;
}

inline long effective_timeout_ms(long host_ms, const FetchDefaults& d) {
    return d.timeout_ms > 0 ? static_cast<long>(d.timeout_ms) : host_ms;
}

/** \brief Image-fetch engine selected by a plugin manifest. Unset keeps the
 *  legacy plain-curl path (no manifest knob); the two named values are the
 *  only compliance states for new plugins. */
enum class ImageEngine { Unset, TlsClient, CurlImpersonate };

struct ImageFetchSpec {
    ImageEngine engine = ImageEngine::Unset;
    std::string profile;
};

/** \brief Manifest image_engine (and optional image_profile) -> one canonical
 *  engine plus its profile. Legacy `cli:<p>` maps to curl_impersonate/<p>; a
 *  bare curl-style name (e.g. chrome116) maps to tls_client/<p>. A non-empty
 *  \p pin always wins. ponytail: family-only defaulting; add a version table
 *  when a plugin needs an exact tls-client key from a short name. */
inline ImageFetchSpec normalize_image_engine(std::string_view raw, std::string_view pin = {}) {
    ImageFetchSpec out;
    if (raw == "tls_client") {
        out.engine = ImageEngine::TlsClient;
    } else if (raw == "curl_impersonate") {
        out.engine = ImageEngine::CurlImpersonate;
    } else if (raw.starts_with("cli:")) {
        out.engine = ImageEngine::CurlImpersonate;
        out.profile = std::string(raw.substr(4));
    } else if (!raw.empty()) {
        out.engine = ImageEngine::TlsClient;
        out.profile = std::string(raw);
    }
    if (!pin.empty()) {
        out.profile = std::string(pin);
    }
    if (out.engine == ImageEngine::CurlImpersonate && out.profile.empty()) {
        out.profile = "chrome150"; // harimanga-verified CLI default
    }
    return out;
}

/** \brief Canonical manifest spelling; empty for the legacy unset path. */
inline std::string_view image_engine_name(ImageEngine engine) {
    switch (engine) {
    case ImageEngine::TlsClient: return "tls_client";
    case ImageEngine::CurlImpersonate: return "curl_impersonate";
    case ImageEngine::Unset: break;
    }
    return {};
}

} // namespace plugin
