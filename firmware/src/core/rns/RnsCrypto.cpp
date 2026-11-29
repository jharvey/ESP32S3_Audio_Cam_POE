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

void randomBytes(uint8_t* out, size_t len) { randombytes_buf(out, len); }

void wipe(void* p, size_t len) { sodium_memzero(p, len); }

#else

bool available() { return false; }
bool init() { return false; }
void sha256(const uint8_t*, size_t, uint8_t out[32]) { memset(out, 0, 32); }
bool ed25519Verify(const uint8_t*, const uint8_t*, size_t, const uint8_t*) { return false; }
bool ed25519Public(const uint8_t*, uint8_t*) { return false; }
bool x25519Public(const uint8_t*, uint8_t*) { return false; }
void randomBytes(uint8_t* out, size_t len) { memset(out, 0, len); }
void wipe(void* p, size_t len) {
    volatile uint8_t* v = static_cast<volatile uint8_t*>(p);
    while (len--) *v++ = 0;
}

#endif

}  // namespace crypto
}  // namespace rns
}  // namespace ic
