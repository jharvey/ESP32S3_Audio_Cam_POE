// Reticulum packets: reading and writing the header, and the packet hash.
//
// A packet on the wire (all of it, no length fields):
//   0      flags: bit 7 IFAC (interface access code follows; not supported here), bit 6 header type
//          (0 = HEADER_1, 1 = HEADER_2), bit 5 context flag, bit 4 propagation (0 broadcast,
//          1 transport), bits 3-2 destination type, bits 1-0 packet type
//   1      hops
//   2-17   HEADER_2 only: transport id, the transport node that is to pass the packet on
//   ..     destination hash, 16 bytes
//   ..     context, 1 byte
//   ..     data, the rest
// The packet hash is SHA-256 over the low four bits of the flags followed by everything after the hops
// and the transport id. It stays the same while the packet travels, so it is used to spot a packet
// heard twice; its first 16 bytes are the "truncated" hash that proofs are addressed to.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ic {
namespace rns {

constexpr size_t kMtu = 500;          // largest Reticulum packet
constexpr size_t kHashLen = 16;       // destination hashes, identity hashes, transport ids, link ids
constexpr size_t kFullHashLen = 32;
constexpr size_t kNameHashLen = 10;
constexpr size_t kPubKeyLen = 64;     // X25519 public key, then Ed25519 public key
constexpr size_t kSigLen = 64;
constexpr size_t kRandomLen = 10;     // announce random blob: 5 random bytes, then 5 bytes of emit time
constexpr size_t kRatchetLen = 32;
constexpr size_t kHeader1Len = 2 + kHashLen + 1;
constexpr size_t kHeader2Len = 2 + 2 * kHashLen + 1;

enum class PacketType : uint8_t { Data = 0, Announce = 1, LinkRequest = 2, Proof = 3 };
enum class DestType : uint8_t { Single = 0, Group = 1, Plain = 2, Link = 3 };

// Context byte values the transport core looks at.
namespace ctx {
constexpr uint8_t None = 0x00, Resource = 0x01, ResourceReq = 0x03, ResourcePrf = 0x05, CacheRequest = 0x08,
                  PathResponse = 0x0B, Channel = 0x0E, Keepalive = 0xFA, LrProof = 0xFF;
}

struct Packet {
    bool ifac = false;
    bool header2 = false;
    bool contextFlag = false;
    bool transport = false;          // propagation type: false = broadcast
    DestType destType = DestType::Single;
    PacketType type = PacketType::Data;
    uint8_t hops = 0;
    uint8_t transportId[kHashLen] = {};  // HEADER_2 only
    uint8_t dest[kHashLen] = {};
    uint8_t context = 0;
    const uint8_t* data = nullptr;   // parse(): points into the raw bytes
    size_t dataLen = 0;

    uint8_t flags() const;
};

// Reads a packet. False = too short, IFAC set, or longer than maxLen.
bool parse(const uint8_t* raw, size_t len, Packet* p, size_t maxLen = 508);
// Writes a packet into out. Returns its length, 0 = it does not fit in max.
size_t build(const Packet& p, uint8_t* out, size_t max);
// Where the hashed part starts (see above); 0 = malformed.
size_t hashableStart(const uint8_t* raw, size_t len);
void packetHash(const uint8_t* raw, size_t len, uint8_t out[kFullHashLen]);
void truncatedHash(const uint8_t* data, size_t len, uint8_t out[kHashLen]);

}  // namespace rns
}  // namespace ic
