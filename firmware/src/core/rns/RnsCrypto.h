// The few crypto functions the Reticulum transport core needs, so the library behind them is easy
// to swap. RnsCrypto.cpp uses libsodium (ISC licence; espressif__libsodium in the ESP32 framework).
// Built without libsodium, available() is false and the transport core does not start.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ic {
namespace rns {
namespace crypto {

bool available();
bool init();  // call once before anything else; false = no crypto
void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
// Ed25519 signature check (RFC 8032, as Reticulum uses it).
bool ed25519Verify(const uint8_t sig[64], const uint8_t* msg, size_t len, const uint8_t pub[32]);
// Public keys from private ones: Ed25519 from its 32-byte seed, X25519 from its 32-byte scalar.
bool ed25519Public(const uint8_t seed[32], uint8_t pub[32]);
bool x25519Public(const uint8_t prv[32], uint8_t pub[32]);
// What a local destination (the office's LXMF address, RnsLxmf.h) needs on top of the relay:
bool ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t len, uint8_t sig[64]);
bool x25519(const uint8_t prv[32], const uint8_t pub[32], uint8_t shared[32]);  // false = a weak public key
void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t len, uint8_t out[32]);
// HKDF-SHA256 (RFC 5869) with no info field, as Reticulum uses it. outLen up to 255 * 32.
void hkdf(const uint8_t* ikm, size_t ikmLen, const uint8_t* salt, size_t saltLen, uint8_t* out, size_t outLen);
// AES-256-CBC with PKCS#7 padding (RnsAes.cpp, our own code: libsodium has no CBC). Encrypt writes
// len rounded up to the next 16 (always at least one byte of padding) and returns that; decrypt returns
// the plain length, 0 = bad length or padding. in and out may be the same buffer.
size_t aes256CbcEncrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, size_t len, uint8_t* out);
size_t aes256CbcDecrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, size_t len, uint8_t* out);
bool equal(const uint8_t* a, const uint8_t* b, size_t len);  // in constant time
void randomBytes(uint8_t* out, size_t len);
void wipe(void* p, size_t len);

}  // namespace crypto
}  // namespace rns
}  // namespace ic
