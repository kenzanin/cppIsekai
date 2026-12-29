#include "wasm_internal.hpp"

#include "imports/host_imports.hpp"

#include <array>
#include <string>
#include <string_view>

namespace plugin::wasm {
namespace {

struct Import {
    const char* name;
    const char* sig; // m3 link notation, m3_core.h ConvertTypeCharToTypeId
    M3RawCall fn;
};

// Import names, signatures and order are the plugin ABI: bodies live one
// topic TU per domain under imports/, this table is the only registration site.
constexpr std::array kImports{
    Import{.name = "now", .sig = "I", .fn = imports::host_now},
    Import{.name = "log_info", .sig = "v(ii)", .fn = imports::host_log_info},
    Import{.name = "fs_read", .sig = "i(iiii)", .fn = imports::host_fs_read},
    Import{.name = "storage_get", .sig = "i(iiii)", .fn = imports::host_storage_get},
    Import{.name = "storage_set", .sig = "v(iiii)", .fn = imports::host_storage_set},
    Import{.name = "http_fetch", .sig = "i(iiiiii)", .fn = imports::host_http_fetch},
    Import{.name = "http_fetch_body", .sig = "i(iiiiii)", .fn = imports::host_http_fetch_body},
    Import{.name = "http_get_json", .sig = "i(iiiiii)", .fn = imports::host_http_get_json},
    Import{.name = "http_post_json", .sig = "i(iiiiiiii)", .fn = imports::host_http_post_json},
    Import{.name = "plugin_param", .sig = "i(iiii)", .fn = imports::host_plugin_param},
    Import{.name = "re2_match", .sig = "i(iiiiii)", .fn = imports::host_re2_match},
    Import{.name = "re2_find", .sig = "i(iiiiii)", .fn = imports::host_re2_find},
    Import{.name = "re2_find_all", .sig = "i(iiiiiiiiii)", .fn = imports::host_re2_find_all},
    Import{.name = "re2_replace", .sig = "i(iiiiiiiiii)", .fn = imports::host_re2_replace},
    Import{.name = "re2_quote", .sig = "i(iiii)", .fn = imports::host_re2_quote},
    Import{.name = "re2_find_index", .sig = "i(iiiiii)", .fn = imports::host_re2_find_index},
    Import{.name = "html_select", .sig = "i(iiiii)", .fn = imports::host_html_select},
    Import{.name = "html_attr", .sig = "i(iiiiiii)", .fn = imports::host_html_attr},
    Import{.name = "html_xpath", .sig = "i(iiiiii)", .fn = imports::host_html_xpath},
    Import{.name = "url_encode", .sig = "i(iiii)", .fn = imports::host_url_encode},
    Import{.name = "url_decode", .sig = "i(iiii)", .fn = imports::host_url_decode},
    Import{.name = "text_normalize_status", .sig = "i(iiii)", .fn = imports::host_text_normalize_status},
    Import{.name = "text_chapter_num", .sig = "I(ii)", .fn = imports::host_text_chapter_num},
    Import{.name = "text_date_to_iso", .sig = "i(iiii)", .fn = imports::host_text_date_to_iso},
    Import{.name = "text_trim", .sig = "i(iiii)", .fn = imports::host_text_trim},
    Import{.name = "text_unescape", .sig = "i(iiii)", .fn = imports::host_text_unescape},
    Import{.name = "text_clean", .sig = "i(iiii)", .fn = imports::host_text_clean},
    Import{.name = "text_strip_html", .sig = "i(iiii)", .fn = imports::host_text_strip_html},
    Import{.name = "codec_base64_encode", .sig = "i(iiii)", .fn = imports::host_codec_base64_encode},
    Import{.name = "codec_base64_decode", .sig = "i(iiii)", .fn = imports::host_codec_base64_decode},
    Import{.name = "codec_hex_encode", .sig = "i(iiii)", .fn = imports::host_codec_hex_encode},
    Import{.name = "codec_hex_decode", .sig = "i(iiii)", .fn = imports::host_codec_hex_decode},
    Import{.name = "crypto_sha256_hex", .sig = "i(iiii)", .fn = imports::host_crypto_sha256_hex},
    Import{.name = "crypto_md5_hex", .sig = "i(iiii)", .fn = imports::host_crypto_md5_hex},
    Import{.name = "crypto_hmac_sha256_hex", .sig = "i(iiiiii)", .fn = imports::host_crypto_hmac_sha256_hex},
    Import{.name = "crypto_aes_gcm_decrypt", .sig = "i(iiiiiiiiii)", .fn = imports::host_crypto_aes_gcm_decrypt},
    Import{.name = "browser_call", .sig = "i(iiiiii)", .fn = imports::host_browser_call},
};

} // namespace

bool link_imports(IM3Module module, Instance& inst, std::string& err) {
    for (const Import& imp : kImports) {
        const M3Result e = m3_LinkRawFunctionEx(module, "env", imp.name, imp.sig, imp.fn, &inst);
        if (e != nullptr && std::string_view{e} != std::string_view{m3Err_functionLookupFailed}) {
            err = std::string("link ") + imp.name + ": " + e;
            return false;
        }
    }
    return true;
}

} // namespace plugin::wasm
