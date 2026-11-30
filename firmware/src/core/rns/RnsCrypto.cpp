// libsodium behind RnsCrypto.h.
#include "RnsCrypto.h"

#include <cstring>

#if defined(__has_include)
#if __has_include(<sodium.h>)
#include <sodium.h>
#define RNS_HAVE_SODIUM 1
#endif
#endif

namespace ic {
namespace rns {
namespace crypto {

#ifdef RNS_HAVE_SODIUM

bool available() { return true; }
bool init() { return sodium_init() >= 0; }

void sha256(const uint8_t* data, size_t len, uint8_t out[32]) { crypto_hash_sha256(out, data, len); }

bool ed25519Verify(const uint8_t sig[64], const uint8_t* msg, size_t len, const uint8_t pub[32]) {
    return crypto_sign_verify_detached(sig, msg, len, pub) == 0;
}

bool ed25519Public(const uint8_t seed[32], uint8_t pub[32]) {
    uint8_t sk[crypto_sign_SECRETKEYBYTES];
    bool ok = crypto_sign_seed_keypair(pub, sk, seed) == 0;
    sodium_memzero(sk, sizeof sk);
    return ok;
}

bool x25519Public(const uint8_t prv[32], uint8_t pub[32]) { return crypto_scalarmult_base(pub, prv) == 0; }

bool ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t len, uint8_t sig[64]) {
    uint8_t pk[crypto_sign_PUBLICKEYBYTES], sk[crypto_sign_SECRETKEYBYTES];
    bool ok = crypto_sign_seed_keypair(pk, sk, seed) == 0 && crypto_sign_detached(sig, nullptr, msg, len, sk) == 0;
    sodium_memzero(sk, sizeof sk);
    return ok;
}

bool x25519(const uint8_t prv[32], const uint8_t pub[32], uint8_t shared[32]) { return crypto_scalarmult(shared, prv, pub) == 0; }

void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t len, uint8_t out[32]) {
    crypto_auth_hmacsha256_state st;
    crypto_auth_hmacsha256_init(&st, key, keyLen);
    crypto_auth_hmacsha256_update(&st, data, len);
    crypto_auth_hmacsha256_final(&st, out);
    sodium_memzero(&st, sizeof st);
}

bool equal(const uint8_t* a, const uint8_t* b, size_t len) { return sodium_memcmp(a, b, len) == 0; }

void randomBytes(uint8_t* out, size_t len) { randombytes_buf(out, len); }

void wipe(void* p, size_t len) { sodium_memzero(p, len); }

#else

bool available() { return false; }
bool init() { return false; }
void sha256(const uint8_t*, size_t, uint8_t out[32]) { memset(out, 0, 32); }
bool ed25519Verify(const uint8_t*, const uint8_t*, size_t, const uint8_t*) { return false; }
bool ed25519Public(const uint8_t*, uint8_t*) { return false; }
bool x25519Public(const uint8_t*, uint8_t*) { return false; }
bool ed25519Sign(const uint8_t*, const uint8_t*, size_t, uint8_t*) { return false; }
bool x25519(const uint8_t*, const uint8_t*, uint8_t*) { return false; }
void hmacSha256(const uint8_t*, size_t, const uint8_t*, size_t, uint8_t out[32]) { memset(out, 0, 32); }
bool equal(const uint8_t* a, const uint8_t* b, size_t len) {
    uint8_t d = 0;
    for (size_t i = 0; i < len; i++) d |= a[i] ^ b[i];
    return d == 0;
}
void randomBytes(uint8_t* out, size_t len) { memset(out, 0, len); }
void wipe(void* p, size_t len) {
    volatile uint8_t* v = static_cast<volatile uint8_t*>(p);
    while (len--) *v++ = 0;
}

#endif

void hkdf(const uint8_t* ikm, size_t ikmLen, const uint8_t* salt, size_t saltLen, uint8_t* out, size_t outLen) {
    static const uint8_t zeros[32] = {};
    uint8_t prk[32], t[32 + 1], block[32];
    if (!salt || !saltLen) {
        salt = zeros;
        saltLen = sizeof zeros;
    }
    hmacSha256(salt, saltLen, ikm, ikmLen, prk);
    size_t done = 0, tLen = 0;
    for (uint8_t n = 1; done < outLen; n++) {
        t[tLen] = n;  // T(n) = HMAC(prk, T(n-1) | n)
        hmacSha256(prk, sizeof prk, t, tLen + 1, block);
        size_t take = outLen - done < 32 ? outLen - done : 32;
        memcpy(out + done, block, take);
        done += take;
        memcpy(t, block, 32);
        tLen = 32;
    }
    wipe(prk, sizeof prk);
    wipe(t, sizeof t);
    wipe(block, sizeof block);
}

}  // namespace crypto
}  // namespace rns
}  // namespace ic
