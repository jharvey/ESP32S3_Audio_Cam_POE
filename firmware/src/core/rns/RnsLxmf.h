// LXMF messages for one local address (the school office), on top of the Reticulum transport core.
// Original code, MIT licence; written from the Reticulum manual and the behaviour of the reference
// implementations (Python RNS 1.6, LXMF 1.3), not copied from them.
//
// What it does: the office gets an LXMF address, so staff with a T-Deck, or a phone with Sideband, can
// be sent short text messages over LoRa (an alarm, "all clear", a note from the office) and can write
// back. Only the small, connectionless kind of LXMF message is spoken ("opportunistic" delivery: the
// whole message in one encrypted Reticulum packet, answered with a proof):
//  - Announce: our key, a ratchet key, and the display name, every 30 minutes and whenever someone asks
//    for the path to us. Sideband sends single-packet messages only to addresses that announce a
//    ratchet, which is why there is one; it never changes, so it adds no forward secrecy here.
//  - Sending: the message is signed (Ed25519), encrypted to the receiver's newest announce (X25519,
//    HKDF-SHA256, AES-256-CBC, HMAC-SHA256: a Reticulum "token") and sent by the path table. No announce
//    heard yet: a path request goes out and the message waits. The receiver's proof marks it delivered;
//    without one it is sent again, three times in all, then reported as failed.
//  - Receiving: decrypted, the signature checked against the sender's announce when we have heard one
//    (otherwise the message is passed up marked "not verified" and the sender's path is asked for),
//    proved, and passed up once (a message that arrives again is proved again but not passed up again).
//
// Limits: no links, so no long messages (text up to kMaxText bytes), no attachments, no propagation
// nodes, no stamps (an address that demands a stamp will not take our messages), no fields. Messages
// need the time of day; without a clock nothing is announced or sent.
// Not thread-safe: call everything from the task that runs the Transport.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "RnsPacket.h"
#include "RnsTransport.h"

namespace ic {
namespace rns {

struct LxIdentity {
    uint8_t prv[64];        // X25519 private key, then Ed25519 seed (a Reticulum identity file)
    uint8_t pub[kPubKeyLen];
    uint8_t hash[kHashLen];
    uint8_t dest[kHashLen];  // its lxmf.delivery address
};

namespace lxmf {

constexpr size_t kMaxText = 280;        // bytes of text in one message
constexpr size_t kBodyMax = 16 + 64 + 24 + kMaxText;  // source | signature | packed payload
constexpr size_t kTokenOverhead = 32 + 16 + 32;        // one-time key, IV, HMAC (plus 1-16 bytes of padding)

bool identity(const uint8_t key[64], LxIdentity* id);
// The lxmf.delivery address of an identity hash.
void address(const uint8_t idHash[kHashLen], uint8_t dest[kHashLen]);

// A Reticulum token for one receiver: one-time X25519 key | IV | AES-256-CBC | HMAC-SHA256.
// toKey = the receiver's ratchet key, or the first 32 bytes of its public key. 0 = no room or a bad key.
size_t encrypt(const uint8_t toKey[32], const uint8_t toIdHash[kHashLen], const uint8_t* plain, size_t len, uint8_t* out, size_t max);
size_t decrypt(const uint8_t prv[32], const uint8_t idHash[kHashLen], const uint8_t* token, size_t len, uint8_t* out, size_t max);

// The body of a message as it goes into the packet: source | signature | msgpack [time, title, text, {}].
// msgHash gets the message id. 0 = too long.
size_t pack(const LxIdentity& from, const uint8_t to[kHashLen], double time, const std::string& title, const std::string& text, uint8_t* out,
            size_t max, uint8_t msgHash[kFullHashLen]);
struct Message {
    uint8_t source[kHashLen];
    uint8_t hash[kFullHashLen];
    double time = 0;
    std::string title, text;
};
// Reads a body. sig points into body; signedPart (dest | source | payload | hash, up to kBodyMax + 48 bytes)
// is what the signature covers.
bool unpack(const uint8_t to[kHashLen], const uint8_t* body, size_t len, Message* m, const uint8_t** sig, uint8_t* signedPart, size_t* signedLen);

// Announce data for an address: key | name hash | blob | ratchet | signature | app data. 0 = no room.
size_t announce(const LxIdentity& id, const uint8_t ratchetPub[32], const std::string& name, uint64_t emitS, uint8_t* out, size_t max);
// The display name in an lxmf.delivery announce's app data ("" = none).
std::string displayName(const uint8_t* app, size_t len);
// The parts of a stored announce (Transport::announceOf).
struct AnnounceParts {
    const uint8_t* pub = nullptr;      // 64 bytes
    const uint8_t* ratchet = nullptr;  // 32 bytes, or null
    const uint8_t* app = nullptr;
    size_t appLen = 0;
};
bool split(const uint8_t* ann, size_t len, bool hasRatchet, AnnounceParts* out);

}  // namespace lxmf

class LxmfEndpoint {
public:
    struct Event {
        enum Kind : uint8_t { Message = 0, Delivered, Failed } kind = Message;
        uint8_t peer[kHashLen] = {};
        std::string name;      // Message: the sender's display name, when its announce was heard
        std::string text;      // Message: the text. Failed: why
        bool verified = false; // Message: the signature was checked against the sender's announce
        uint32_t id = 0;       // Delivered, Failed: what send() returned
    };
    using EventFn = std::function<void(const Event&)>;
    struct Stats {
        uint32_t queued = 0, sent = 0, delivered = 0, failed = 0, received = 0, repeats = 0;
        uint32_t undecryptable = 0, malformed = 0, badSignature = 0, announces = 0, pathRequests = 0;
    };

    // key: 64 bytes (X25519 private key, Ed25519 seed); ratchetPrv: 32 bytes. The transport must be ready.
    bool begin(Transport* t, const uint8_t key[64], const uint8_t ratchetPrv[32], const std::string& name, EventFn fn);
    void end();
    bool active() const { return t_ != nullptr; }
    const uint8_t* address() const { return id_.dest; }
    void setName(const std::string& name);
    void setClock(int64_t utc) { utc_ = utc; }      // seconds since 1970, 0 = not known
    // Queues a message. Urgent ones go first. Returns its id, 0 = the text is too long or the queue is full.
    uint32_t send(const uint8_t to[kHashLen], const std::string& text, bool urgent, uint32_t nowMs);
    void announceSoon(uint32_t nowMs);              // at most once every kAnnounceGapMs
    void tick(uint32_t nowMs);
    size_t pending() const;
    // Has this address been heard (so a message can be sent at once)? name = its display name.
    bool known(const uint8_t dest[kHashLen], std::string* name = nullptr) const;
    const Stats& stats() const { return st_; }

    static constexpr uint32_t kAnnounceEveryMs = 30u * 60 * 1000;
    static constexpr uint32_t kAnnounceGapMs = 30000;
    static constexpr uint32_t kRetryMs = 30000;       // then 60 s
    static constexpr uint8_t kTries = 3;
    static constexpr uint32_t kNoPathMs = 10u * 60 * 1000;  // a message for an address never heard waits this long
    static constexpr uint32_t kPathAskMs = 30000;
    static constexpr size_t kQueue = 16;

private:
    struct Out {
        bool used = false, urgent = false, waiting = false;  // waiting: sent, no proof yet
        uint32_t id = 0, createdMs = 0, nextMs = 0, askedMs = 0, seq = 0;
        bool asked = false, packed = false;
        uint8_t to[kHashLen];
        uint8_t tries = 0;
        uint8_t packetHash[kFullHashLen];
        std::string text;
        uint8_t body[lxmf::kBodyMax];
        size_t bodyLen = 0;
    };
    void onData(const Packet& p, const uint8_t* hash, uint32_t now);
    void onProof(const uint8_t* dest, const uint8_t* data, size_t len, uint32_t now);
    void sendAnnounce(uint32_t now);
    void trySend(Out& o, uint32_t now);
    void finish(Out& o, bool delivered, const char* why);

    Transport* t_ = nullptr;
    LxIdentity id_{};
    uint8_t ratchetPrv_[32] = {}, ratchetPub_[32] = {};
    std::string name_;
    EventFn fn_;
    int64_t utc_ = 0;
    uint64_t lastEmit_ = 0;
    uint32_t annDueMs_ = 0, lastAnnMs_ = 0;
    bool annDue_ = false, announced_ = false;
    uint32_t nextId_ = 1, seq_ = 0;
    Out out_[kQueue];
    uint8_t seen_[16][kHashLen] = {};   // ids of the last messages received
    size_t nSeen_ = 0, nextSeen_ = 0;
    Stats st_;
};

}  // namespace rns
}  // namespace ic
