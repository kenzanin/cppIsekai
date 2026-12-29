#pragma once

/** \file imports/host_imports.hpp
 *  \brief env.* import handler declarations, one topic TU per domain;
 *  wasm_imports.cpp owns the link table (names + order) and nothing else.
 */

#include "../wasm_internal.hpp"

#include <cstdint>

namespace plugin::wasm::imports {

// Slot convention per m3_core.h (m3ApiReturnType/GetArg): the return slot sits
// at _sp[0], arguments after it, one 8-byte cell each; an i32 occupies the low
// half. Hand-rolled rather than via the m3Api macros so the unused
// runtime/mem params stay nameless (no -Wextra noise).
inline uint32_t arg_i32(uint64_t*& sp) {
    return static_cast<uint32_t>(*sp++);
}

const void* host_now([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_log_info([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_fs_read([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_storage_get([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_storage_set([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_plugin_param([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_http_fetch([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_http_fetch_body([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_http_get_json([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_http_post_json([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_match([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_find([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_find_all([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_replace([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_quote([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_re2_find_index([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_html_select([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_html_attr([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_html_xpath([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_url_encode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_url_decode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_normalize_status([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_chapter_num([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_date_to_iso([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_trim([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_unescape([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_clean([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_text_strip_html([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_codec_base64_encode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_codec_base64_decode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_codec_hex_encode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_codec_hex_decode([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_crypto_sha256_hex([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_crypto_md5_hex([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_crypto_hmac_sha256_hex([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_crypto_aes_gcm_decrypt([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);
const void* host_browser_call([[maybe_unused]] IM3Runtime rt, [[maybe_unused]] IM3ImportContext ctx, [[maybe_unused]] uint64_t* sp, [[maybe_unused]] void* mem);

} // namespace plugin::wasm::imports
