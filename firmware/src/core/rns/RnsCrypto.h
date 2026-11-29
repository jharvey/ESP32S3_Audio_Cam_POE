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
void randomBytes(uint8_t* out, size_t len);
void wipe(void* p, size_t len);

}  // namespace crypto
}  // namespace rns
}  // namespace ic
