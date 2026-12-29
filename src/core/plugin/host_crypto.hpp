/** \brief host.crypto.* cores (P7): SHA-256 / MD5 / HMAC-SHA256 via
 *  hash-library, AES-GCM decryption built on tiny-aes-c (block cipher only —
 *  CTR keystream + GHASH live here). Hex strings in/out; nil on any failure
 *  or tag mismatch (plaintext only returns verified).
 *
 *  GCM per NIST SP 800-38D: GHASH over AAD||pad||CT||pad||len-block with the
 *  x^128+x^7+x^2+x+1 polynomial (0xE1 leading byte); 96-bit IVs used directly
 *  as J0, longer IVs derived via GHASH. Tag is always 16 bytes.
 */
#pragma once

#include "core/plugin/host_codecs.hpp" // hex_decode + the optional convention

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <optional>
#include <string>
#include <string_view>

// Vendored pin (third_party/tiny-aes, same upstream commit as the xmake
// package): the prebuilt package lib is 128-only, so the tiny-aes256 target
// compiles this copy with AES256; no __cplusplus guard upstream. The define
// is repeated here because target defines do not propagate to consumers --
// keep it identical to the tiny-aes256 add_defines or the ctx ABI diverges.
#define AES256 1
extern "C" {
#include "aes.h"
}

#include <md5.h>
#include <sha256.h>
#include <hmac.h>

namespace plugin::host_crypto {

/** \brief Lowercase-hex SHA-256 (hash-library getHash contract). */
inline std::string sha256_hex(std::string_view data) {
    SHA256 h;
    h.add(data.data(), data.size());
    return h.getHash();
}

/** \brief Lowercase-hex MD5. */
inline std::string md5_hex(std::string_view data) {
    MD5 h;
    h.add(data.data(), data.size());
    return h.getHash();
}

/** \brief Lowercase-hex HMAC-SHA256(data, key) — spec arg order; the
 *  hash-library free template takes the key last. */
inline std::string hmac_sha256_hex(std::string_view data, std::string_view key) {
    return hmac<SHA256>(data.data(), data.size(), key.data(), key.size());
}

namespace detail {

// GF(2^128) multiply per NIST SP 800-38D: MSB-first bits of `a`, `v` evolves by
// right-shift with the 0xE1<<?? reduction entering at the top byte. The
// mirrored left-shift form gives wrong tags against published vectors --
// validated against GCM-spec TC4 (76fc6ece...) before landing here.
using Block = std::array<uint8_t, 16>;

inline void gmul(const Block& a, const Block& b, Block& out) {
    Block z{};
    Block v = b;
    for (int i = 0; i < 16; ++i) {
        for (unsigned mask = 0x80U; mask != 0U; mask >>= 1U) {
            if ((static_cast<unsigned>(a[i]) & mask) != 0U) {
                for (int k = 0; k < 16; ++k) {
                    z[k] = static_cast<uint8_t>(z[k] ^ v[k]);
                }
            }
            const auto carry = static_cast<bool>((static_cast<unsigned>(v[15]) & 1U) != 0U);
            for (int k = 15; k > 0; --k) {
                v[k] = static_cast<uint8_t>((static_cast<unsigned>(v[k]) >> 1U) |
                                              (static_cast<unsigned>(v[k - 1]) << 7U));
            }
            v[0] = static_cast<uint8_t>((static_cast<unsigned>(v[0]) >> 1U) ^ (carry ? 0xE1U : 0U));
        }
    }
    out = z;
}

// GHASH: y = y xor block; y *= H, over zero-padded data then the 16-byte
// (64-bit bitlen A || 64-bit bitlen C) trailer appended by the caller.
inline void ghash(const Block& h, const uint8_t* data, size_t len, Block& y) {
    for (size_t off = 0; off < len; off += 16) {
        Block block{};
        const size_t n = (len - off < 16) ? len - off : 16;
        std::memcpy(block.data(), data + off, n);
        for (int k = 0; k < 16; ++k) {
            y[k] = static_cast<uint8_t>(y[k] ^ block[k]);
        }
        Block tmp{};
        gmul(y, h, tmp);
        y = tmp;
    }
}

inline void inc32(Block& ctr) {
    for (int i = 15; i >= 12; --i) {
        if (++ctr[i] != 0) {
            break;
        }
    }
}

// XOR data with the CTR keystream starting at counter block j0.
inline void ctr_xor(AES_ctx& ctx, const Block& j0, const std::string& in, std::string& out) {
    Block ctr = j0;
    out.clear();
    out.reserve(in.size());
    for (size_t off = 0; off < in.size(); off += 16) {
        inc32(ctr);
        Block ks = ctr;
        AES_ECB_encrypt(&ctx, ks.data());
        const size_t n = (in.size() - off < 16) ? in.size() - off : 16;
        for (size_t k = 0; k < n; ++k) {
            out.push_back(static_cast<char>(in[off + k] ^ static_cast<char>(ks[k])));
        }
    }
}

} // namespace detail

/** \brief AES-GCM decrypt, hex in (iv, ciphertext, 16-byte tag, key), raw
 *  plaintext out; nil on tag mismatch / malformed input. Key 16/24/32 bytes
 *  as compiled into the pinned tiny-aes; tag length must be 16. */
inline std::optional<std::string> aes_gcm_decrypt(std::string_view iv_hex, std::string_view ct_hex,
                                                  std::string_view tag_hex, std::string_view key_hex) {
    const auto iv = host_codec::hex_decode(std::string(iv_hex));
    const auto ct = host_codec::hex_decode(std::string(ct_hex));
    const auto tag = host_codec::hex_decode(std::string(tag_hex));
    const auto key = host_codec::hex_decode(std::string(key_hex));
    // 256-bit keys only: the pinned tiny-aes is compiled AES256 (single-keylen
    // library); a 16/24-byte key would read past the buffer inside init.
    if (!iv || !ct || !tag || !key || tag->size() != 16 || key->size() != 32) {
        return std::nullopt;
    }

    AES_ctx ctx;
    AES_init_ctx(&ctx, reinterpret_cast<const uint8_t*>(key->data()));

    // H = Ek(0^128).
    detail::Block h{};
    AES_ECB_encrypt(&ctx, h.data());

    // J0: 96-bit IV used verbatim with a fixed 1; otherwise GHASH-derived.
    detail::Block j0{};
    if (iv->size() == 12) {
        std::memcpy(j0.data(), iv->data(), 12);
        j0[12] = 0;
        j0[13] = 0;
        j0[14] = 0;
        j0[15] = 1;
    } else {
        std::string buf(reinterpret_cast<const char*>(iv->data()), iv->size());
        buf.resize((((iv->size() + 15) / 16) * 16) + 16, '\0'); // pad + len block slot
        const uint64_t bits = static_cast<uint64_t>(iv->size()) * 8U;
        for (int k = 0; k < 8; ++k) {
            // trailer block = 0^64 || len: same shape as the tag's lenblk
            buf[buf.size() - 8 + k] = static_cast<char>((bits >> (56U - (8U * static_cast<unsigned>(k)))) & 0xFFU);
        }
        detail::ghash(h, reinterpret_cast<const uint8_t*>(buf.data()), buf.size(), j0);
    }

    // Tag over AAD(empty)||CT: S = GHASH(CT||pad||len), T = Ek(J0) xor S.
    const size_t ct_len = ct->size();
    std::string gbuf;
    gbuf.resize((((ct_len + 15) / 16) * 16) + 16, '\0');
    std::ranges::copy(*ct, gbuf.begin());
    const uint64_t bits = static_cast<uint64_t>(ct_len) * 8U;
    detail::Block lenblk{}; // len(A) = 0 (no aad), len(C) big-endian bits
    for (int k = 0; k < 8; ++k) {
        lenblk[15 - k] = static_cast<uint8_t>((bits >> (8U * static_cast<unsigned>(k))) & 0xFFU);
    }
    std::memcpy(gbuf.data() + gbuf.size() - 16, lenblk.data(), 16);
    detail::Block s{};
    detail::ghash(h, reinterpret_cast<const uint8_t*>(gbuf.data()), gbuf.size(), s);

    detail::Block expect = j0;
    AES_ECB_encrypt(&ctx, expect.data());
    for (int k = 0; k < 16; ++k) {
        expect[k] = static_cast<uint8_t>(expect[k] ^ s[k]);
        // uint8 compare: char sign-extends >=0x80 tag bytes on the != path
        if (expect[k] != static_cast<uint8_t>((*tag)[k])) {
            return std::nullopt; // unverified plaintext never leaves
        }
    }

    std::string pt;
    detail::ctr_xor(ctx, j0, *ct, pt);
    return pt;
}

} // namespace plugin::host_crypto

namespace plugin::host_crypto {

/** \brief AES-GCM encrypt, hex in (iv, key), raw plaintext in; ciphertext with
 *  the appended 16-byte tag out as raw bytes. Companion to aes_gcm_decrypt for
 *  client-side attestation flows (mkissa aaReq): same J0/GHASH machinery,
 *  keystream from J0+1, tag = Ek(J0) xor GHASH(CT||pad||len). Key must be
 *  32 bytes (pinned tiny-aes AES256); 96-bit IVs only (J0 direct), matching
 *  every current producer. */
inline std::optional<std::string> aes_gcm_encrypt(std::string_view iv_hex, std::string_view plaintext,
                                                  std::string_view key_hex) {
    const auto iv = host_codec::hex_decode(std::string(iv_hex));
    const auto key = host_codec::hex_decode(std::string(key_hex));
    if (!iv || !key || iv->size() != 12 || key->size() != 32) {
        return std::nullopt;
    }

    AES_ctx ctx;
    AES_init_ctx(&ctx, reinterpret_cast<const uint8_t*>(key->data()));

    detail::Block h{};
    AES_ECB_encrypt(&ctx, h.data());

    detail::Block j0{};
    std::memcpy(j0.data(), iv->data(), 12);
    j0[12] = 0;
    j0[13] = 0;
    j0[14] = 0;
    j0[15] = 1;

    // CT = PT xor CTR(J0+1..); tag = Ek(J0) xor GHASH(CT||pad||len).
    std::string ct;
    detail::ctr_xor(ctx, j0, std::string(plaintext), ct);

    const size_t ct_len = ct.size();
    std::string gbuf;
    gbuf.resize((((ct_len + 15) / 16) * 16) + 16, '\0');
    std::ranges::copy(ct, gbuf.begin());
    const uint64_t bits = static_cast<uint64_t>(ct_len) * 8U;
    detail::Block lenblk{};
    for (int k = 0; k < 8; ++k) {
        lenblk[15 - k] = static_cast<uint8_t>((bits >> (8U * static_cast<unsigned>(k))) & 0xFFU);
    }
    std::memcpy(gbuf.data() + gbuf.size() - 16, lenblk.data(), 16);
    detail::Block s{};
    detail::ghash(h, reinterpret_cast<const uint8_t*>(gbuf.data()), gbuf.size(), s);

    detail::Block tag = j0;
    AES_ECB_encrypt(&ctx, tag.data());
    for (int k = 0; k < 16; ++k) {
        tag[k] = static_cast<uint8_t>(tag[k] ^ s[k]);
    }

    std::string out = std::move(ct);
    out.append(reinterpret_cast<const char*>(tag.data()), 16);
    return out;
}

/** \brief AES-128-CBC decrypt (OpenSSL EVP via dlopen), hex in, raw plaintext
 *  out; nil on malformed input. Used for mangago's imgsrcs blob (ZeroPadding,
 *  so the caller strips trailing NULs). */
inline std::optional<std::string> aes_cbc_decrypt(std::string_view iv_hex, std::string_view ct_hex,
                                                  std::string_view key_hex, bool no_padding = false) {
    struct Evp {
        void* (*ctx_new)();
        void (*ctx_free)(void*);
        const void* (*aes_cbc)();
        int (*init)(void*, const void*, void*, const unsigned char*, const unsigned char*);
        int (*update)(void*, unsigned char*, int*, const unsigned char*, int);
        int (*final)(void*, unsigned char*, int*);
        int (*padding)(void*, int);
    };
    static const Evp* api = [] -> const Evp* {
        void* h = dlopen("libcrypto.so.3", RTLD_LAZY | RTLD_LOCAL);
        if (h == nullptr) { h = dlopen("libcrypto.so", RTLD_LAZY | RTLD_LOCAL); }
        if (h == nullptr) { return nullptr; }
        auto* e = new Evp{};
        e->ctx_new = reinterpret_cast<decltype(Evp::ctx_new)>(dlsym(h, "EVP_CIPHER_CTX_new"));
        e->ctx_free = reinterpret_cast<decltype(Evp::ctx_free)>(dlsym(h, "EVP_CIPHER_CTX_free"));
        e->aes_cbc = reinterpret_cast<decltype(Evp::aes_cbc)>(dlsym(h, "EVP_aes_128_cbc"));
        e->init = reinterpret_cast<decltype(Evp::init)>(dlsym(h, "EVP_DecryptInit_ex"));
        e->update = reinterpret_cast<decltype(Evp::update)>(dlsym(h, "EVP_DecryptUpdate"));
        e->final = reinterpret_cast<decltype(Evp::final)>(dlsym(h, "EVP_DecryptFinal_ex"));
        e->padding = reinterpret_cast<decltype(Evp::padding)>(dlsym(h, "EVP_CIPHER_CTX_set_padding"));
        if (e->ctx_new == nullptr || e->ctx_free == nullptr || e->aes_cbc == nullptr || e->init == nullptr ||
            e->update == nullptr || e->final == nullptr || e->padding == nullptr) {
            return nullptr;
        }
        return e;
    }();
    if (api == nullptr) { return std::nullopt; }
    const auto iv = host_codec::hex_decode(std::string(iv_hex));
    const auto ct = host_codec::hex_decode(std::string(ct_hex));
    const auto key = host_codec::hex_decode(std::string(key_hex));
    if (!iv || !ct || !key || iv->size() != 16 || key->size() != 16 || ct->empty() || ct->size() % 16 != 0) {
        return std::nullopt;
    }
    void* ctx = api->ctx_new();
    if (ctx == nullptr) { return std::nullopt; }
    std::string out(ct->size() + 16, '\0');
    int n1 = 0;
    int n2 = 0;
    const bool ok = api->init(ctx, api->aes_cbc(), nullptr,
                              reinterpret_cast<const unsigned char*>(key->data()),
                              reinterpret_cast<const unsigned char*>(iv->data())) == 1 &&
                    api->padding(ctx, no_padding ? 0 : 1) == 1 &&
                    api->update(ctx, reinterpret_cast<unsigned char*>(out.data()), &n1,
                                reinterpret_cast<const unsigned char*>(ct->data()), static_cast<int>(ct->size())) == 1 &&
                    api->final(ctx, reinterpret_cast<unsigned char*>(out.data()) + n1, &n2) == 1;
    api->ctx_free(ctx);
    if (!ok) { return std::nullopt; }
    out.resize(static_cast<std::size_t>(n1) + static_cast<std::size_t>(n2));
    return out;
}

} // namespace plugin::host_crypto
