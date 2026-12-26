// =============================================================================
// src/std/crypto/runtime.cpp - `std/crypto` implementation TU.
//
// OWNERSHIP: the std/crypto family (src/std/crypto/**). Selected (compiled +
// linked, with -lsodium) only when a program imports "std/crypto" - see
// src/std/crypto/native.hpp.
//
// Backend notes: libsodium 1.0.22 static (vendor/third_party/libsodium, D70). Do not
// gate AES-256-GCM on crypto_aead_aes256gcm_is_available(): in this pinned
// build it returns 0 while the round-trip works (known-answer covered by
// tests/areas/executions/cases/stdlib/crypto), so this TU never consults it.
//
// The exact surface (names, digest encodings, the AES envelope and the throw
// sites) is documented in cp3/std/crypto.hpp.
// =============================================================================
#include "cp3/std/crypto.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <sodium.h>

#include "cp3/core/error.hpp"

namespace cp3::runtime::crypto {

namespace {

// Node's cap for crypto.randomBytes; keeps an absurd size a catchable cp3
// error instead of a std::bad_alloc (which no cp3 `catch` can take).
constexpr double kMaxRandomBytes = 2147483647.0;  // 2^31 - 1

// Lazy, once: libsodium initializes on the first crypto entry point (never
// at program startup, so a program that imports std/crypto but calls
// nothing crypto-backed - or a program that never imports it - pays
// nothing). A hand-rolled once (not std::call_once) because a throwing
// init must also fail the callers blocked behind it in this call, and the
// next call must retry - exactly as the per-call form behaved.
void ensureInit() {
    static std::mutex initMutex;
    static bool initialized = false;
    std::lock_guard<std::mutex> lock(initMutex);
    if (initialized) return;
    if (sodium_init() < 0) {
        throw Thrown::make(std::string("crypto: libsodium failed to initialize"));
    }
    initialized = true;
}

// A catchable cp3 error value (docs/language-spec/07): the generated
// `catch (e)` binds the boxed value this carries.
[[noreturn]] void fail(const std::string& message) {
    throw Thrown::make(message);
}

std::size_t checkedLength(double length, const char* what) {
    if (!(length >= 0.0) || length != std::floor(length) ||
        length > kMaxRandomBytes) {
        fail(std::string(what) +
             ": size must be a non-negative integer below 2^31");
    }
    return static_cast<std::size_t>(length);
}

std::string toHex(const unsigned char* data, std::size_t size) {
    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(kDigits[data[i] >> 4]);
        out.push_back(kDigits[data[i] & 0x0f]);
    }
    return out;
}

std::string toBase64(const unsigned char* data, std::size_t size) {
    std::vector<char> text(
        sodium_base64_encoded_len(size, sodium_base64_VARIANT_ORIGINAL));
    sodium_bin2base64(text.data(), text.size(), data, size,
                      sodium_base64_VARIANT_ORIGINAL);
    return std::string(text.data());
}

std::vector<unsigned char> fromBase64(const std::string& text) {
    // A base64 text of length L decodes to at most ceil(L / 4) * 3 bytes.
    std::vector<unsigned char> bytes((text.size() / 4 + 1) * 3);
    std::size_t size = 0;
    if (sodium_base642bin(bytes.data(), bytes.size(), text.data(), text.size(),
                          nullptr, &size, nullptr,
                          sodium_base64_VARIANT_ORIGINAL) != 0) {
        fail("crypto.AES256Decrypt: ciphertext is not valid base64");
    }
    bytes.resize(size);
    return bytes;
}

// The 32-byte AES key derived from the caller's key string. BLAKE2b-256 is
// unkeyed and needs no salt: the input is the caller's whole secret, and the
// docs leave the derivation open.
void deriveKey(const std::string& key,
               unsigned char out[crypto_aead_aes256gcm_KEYBYTES]) {
    crypto_generichash(out, crypto_aead_aes256gcm_KEYBYTES,
                       reinterpret_cast<const unsigned char*>(key.data()),
                       key.size(), nullptr, 0);
}

}  // namespace

std::string randomUuid() {
    ensureInit();
    unsigned char bytes[16];
    randombytes_buf(bytes, sizeof(bytes));
    // RFC 4122 version 4 + variant 1 bits, so the output is a valid v4 UUID.
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0fU) | 0x40U);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3fU) | 0x80U);

    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(36);
    for (std::size_t i = 0; i < sizeof(bytes); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out.push_back('-');
        out.push_back(kDigits[bytes[i] >> 4]);
        out.push_back(kDigits[bytes[i] & 0x0f]);
    }
    return out;
}

std::string randomBytes(double length) {
    ensureInit();
    const std::size_t size = checkedLength(length, "crypto.randomBytes");
    std::string out(size, '\0');
    if (size != 0) randombytes_buf(out.data(), size);
    return out;
}

std::string randomBytes(std::uint64_t length) {
    ensureInit();
    if (length > static_cast<std::uint64_t>(kMaxRandomBytes)) {
        fail("crypto.randomBytes: size must be a non-negative integer below 2^31");
    }
    std::string out(static_cast<std::size_t>(length), '\0');
    if (length != 0) randombytes_buf(out.data(), static_cast<std::size_t>(length));
    return out;
}

std::string sha256(std::string_view data) {
    ensureInit();
    // Hashing is deterministic and this one-entry thread-local cache helps
    // callers repeatedly digest the same small immutable value. Keep the
    // retained key bounded so a single unusually large input is never pinned
    // for the lifetime of a worker thread. Each thread owns its own cache.
    struct Cache {
        std::string input;
        std::string hex;
        bool valid = false;
    };
    thread_local Cache cache;
    constexpr std::size_t kCacheableBytes = 4096;
    if (cache.valid && data.size() <= kCacheableBytes &&
        data == cache.input) {
        return cache.hex;
    }
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(digest,
                       reinterpret_cast<const unsigned char*>(data.data()),
                       data.size());
    std::string hex = toHex(digest, sizeof(digest));
    if (data.size() <= kCacheableBytes) {
        if (data.empty()) cache.input.clear();
        else cache.input.assign(data.data(), data.size());
        cache.hex = hex;
        cache.valid = true;
    } else {
        cache.input.clear();
        cache.hex.clear();
        cache.valid = false;
    }
    return hex;
}

std::string sha512(std::string_view data) {
    ensureInit();
    unsigned char digest[crypto_hash_sha512_BYTES];
    crypto_hash_sha512(digest,
                       reinterpret_cast<const unsigned char*>(data.data()),
                       data.size());
    return toHex(digest, sizeof(digest));
}

std::string aes256Encrypt(const std::string& key, const std::string& data) {
    ensureInit();
    unsigned char k[crypto_aead_aes256gcm_KEYBYTES];
    deriveKey(key, k);

    unsigned char nonce[crypto_aead_aes256gcm_NPUBBYTES];
    randombytes_buf(nonce, sizeof(nonce));

    std::vector<unsigned char> combined(data.size() +
                                        crypto_aead_aes256gcm_ABYTES);
    unsigned long long clen = 0;
    if (crypto_aead_aes256gcm_encrypt(
            combined.data(), &clen,
            reinterpret_cast<const unsigned char*>(data.data()), data.size(),
            nullptr, 0, nullptr, nonce, k) != 0) {
        fail("crypto.AES256: encryption failed");
    }
    combined.resize(static_cast<std::size_t>(clen));

    std::vector<unsigned char> envelope;
    envelope.reserve(sizeof(nonce) + combined.size());
    envelope.insert(envelope.end(), nonce, nonce + sizeof(nonce));
    envelope.insert(envelope.end(), combined.begin(), combined.end());
    return toBase64(envelope.data(), envelope.size());
}

std::string aes256Decrypt(const std::string& key, const std::string& encrypted) {
    ensureInit();
    const std::vector<unsigned char> envelope = fromBase64(encrypted);
    constexpr std::size_t kNonceBytes = crypto_aead_aes256gcm_NPUBBYTES;
    constexpr std::size_t kTagBytes = crypto_aead_aes256gcm_ABYTES;
    if (envelope.size() < kNonceBytes + kTagBytes) {
        fail("crypto.AES256Decrypt: ciphertext envelope is too short");
    }
    unsigned char k[crypto_aead_aes256gcm_KEYBYTES];
    deriveKey(key, k);

    const unsigned char* nonce = envelope.data();
    const unsigned char* cipher = envelope.data() + kNonceBytes;
    const unsigned long long clen =
        static_cast<unsigned long long>(envelope.size() - kNonceBytes);
    // At least one byte keeps `data()` non-null for a zero-length message.
    std::vector<unsigned char> message(
        static_cast<std::size_t>(clen) - kTagBytes + 1);
    unsigned long long mlen = 0;
    if (crypto_aead_aes256gcm_decrypt(message.data(), &mlen, nullptr, cipher,
                                      clen, nullptr, 0, nonce, k) != 0) {
        fail("crypto.AES256Decrypt: authentication failed (wrong key or "
             "tampered ciphertext)");
    }
    return std::string(reinterpret_cast<const char*>(message.data()),
                       static_cast<std::size_t>(mlen));
}

// --- Ledger D extensions (append-only) ---------------------------------------

std::string hmacSha256(std::string_view key, std::string_view data) {
    ensureInit();
    crypto_auth_hmacsha256_state state;
    if (crypto_auth_hmacsha256_init(
            &state, reinterpret_cast<const unsigned char*>(key.data()),
            key.size()) != 0 ||
        crypto_auth_hmacsha256_update(
            &state, reinterpret_cast<const unsigned char*>(data.data()),
            data.size()) != 0) {
        fail("crypto.hmacSha256: HMAC initialization failed");
    }
    unsigned char mac[crypto_auth_hmacsha256_BYTES];
    if (crypto_auth_hmacsha256_final(&state, mac) != 0) {
        fail("crypto.hmacSha256: HMAC finalization failed");
    }
    return toHex(mac, sizeof(mac));
}

std::string hmacSha512(std::string_view key, std::string_view data) {
    ensureInit();
    crypto_auth_hmacsha512_state state;
    if (crypto_auth_hmacsha512_init(
            &state, reinterpret_cast<const unsigned char*>(key.data()),
            key.size()) != 0 ||
        crypto_auth_hmacsha512_update(
            &state, reinterpret_cast<const unsigned char*>(data.data()),
            data.size()) != 0) {
        fail("crypto.hmacSha512: HMAC initialization failed");
    }
    unsigned char mac[crypto_auth_hmacsha512_BYTES];
    if (crypto_auth_hmacsha512_final(&state, mac) != 0) {
        fail("crypto.hmacSha512: HMAC finalization failed");
    }
    return toHex(mac, sizeof(mac));
}

std::string blake2b(std::string_view data) {
    ensureInit();
    unsigned char digest[crypto_generichash_BYTES];
    if (crypto_generichash(
            digest, sizeof(digest),
            reinterpret_cast<const unsigned char*>(data.data()), data.size(),
            nullptr, 0) != 0) {
        fail("crypto.blake2b: hashing failed");
    }
    return toHex(digest, sizeof(digest));
}

std::string getRandomValues(double length) {
    ensureInit();
    const std::size_t size = checkedLength(length, "crypto.getRandomValues");
    std::string out(size, '\0');
    if (size != 0) randombytes_buf(out.data(), size);
    return out;
}

std::string getRandomValues(std::uint64_t length) {
    ensureInit();
    if (length > static_cast<std::uint64_t>(kMaxRandomBytes)) {
        fail("crypto.getRandomValues: size must be a non-negative integer below 2^31");
    }
    std::string out(static_cast<std::size_t>(length), '\0');
    if (length != 0) randombytes_buf(out.data(), static_cast<std::size_t>(length));
    return out;
}

namespace {

// Canonical UUID parsing shared by uuidParse/uuidValidate/uuidVersion.
// Returns false (writing nothing meaningful) unless `text` is exactly
// 36 chars: hex digits with '-' at positions 8, 13, 18, 23.
bool tryParseUuid(const std::string& text, unsigned char out[16]) {
    if (text.size() != 36) return false;
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::size_t byteIdx = 0;
    int hi = -1;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') return false;
            continue;
        }
        const int v = hexVal(c);
        if (v < 0) return false;
        if (hi < 0) {
            hi = v;
        } else {
            out[byteIdx++] = static_cast<unsigned char>((hi << 4) | v);
            hi = -1;
        }
    }
    return byteIdx == 16 && hi < 0;
}

}  // namespace

std::string uuidParse(const std::string& text) {
    ensureInit();
    unsigned char bytes[16];
    if (!tryParseUuid(text, bytes)) {
        fail("crypto.uuidParse: not a canonical UUID string");
    }
    return std::string(reinterpret_cast<const char*>(bytes), sizeof(bytes));
}

bool uuidValidate(const std::string& text) {
    unsigned char bytes[16];
    return tryParseUuid(text, bytes);
}

double uuidVersion(const std::string& text) {
    unsigned char bytes[16];
    if (!tryParseUuid(text, bytes)) return 0.0;
    return static_cast<double>((bytes[6] >> 4) & 0x0fU);
}

std::string sha256Raw(std::string_view data) {
    ensureInit();
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(digest,
                       reinterpret_cast<const unsigned char*>(data.data()),
                       data.size());
    return std::string(reinterpret_cast<const char*>(digest), sizeof(digest));
}

}  // namespace cp3::runtime::crypto
