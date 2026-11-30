// Reticulum transport node (relay) for one LoRa radio. Original code, MIT licence; written from the
// Reticulum manual and the behaviour of the reference implementation (Python RNS 1.6), not copied from it.
//
// What it does: other people's Reticulum devices (Sideband, RNode, T-Deck) in range of the school's
// repeater can reach each other through it, even when they cannot hear each other.
//  - Announces: checks the signature (Ed25519) and that the destination hash belongs to the key, keeps a
//    path table (destination -> who passed it on, hops, expiry, random blobs heard, the announce itself),
//    and rebroadcasts each new announce as a transport node does: hops + 1, HEADER_2 with our transport
//    id, after a random 0-0.5 s, one retry 5.5 s later, stopped early when another node is heard passing
//    it on. Old or replayed announces do not change a path.
//  - Path requests: answered from the path table (0.4 s grace, so the destination itself can answer
//    first). Requests for unknown destinations are passed on (once per destination per 20 s, see
//    Options), and the answer is rebroadcast as a path response.
//  - Packets in transport (HEADER_2 with our transport id): passed to the next hop, or turned into
//    HEADER_1 for the last hop. Link requests through us go in a link table; the link proof is checked
//    against the destination's key before it is passed back, then link traffic is repeated both ways.
//    Proofs for plain packets we passed on find their way back through a reverse table.
//  - De-duplication by packet hash (bounded list).
//
// One local destination (setLocal, used by the office's LXMF address in RnsLxmf.h): packets for it are
// handed to the owner, path requests for it are answered by the owner, and the owner's own packets
// (sendOwn) go out before anything relayed, also while relaying is held.
//
// Limits: one interface only. No IFAC (frames with the IFAC flag are counted and dropped). No links
// or resources of our own. Announce stamps and path request stamps are relayed
// untouched but not checked (the reference does not enforce them yet). Link MTU signalling in link
// requests is removed when we pass them on, as the reference does for an RNode interface, so links
// through us use the 500-byte MTU. No announce rate limiting per destination, no path re-balancing.
// Path requests for unknown destinations are passed on on the same radio; the reference never sends
// a request back out of the interface it came from, but here both sides of the repeater share one
// radio, so this is what makes it useful.
// Tables are fixed size (RnsConfig.h); when one is full the oldest entry goes. Bad input never throws;
// it is counted in Stats and dropped. Not thread-safe: call everything from one task. An announce costs
// one Ed25519 check (several ms on the ESP32-S3), so do not call onFrame from the audio thread.
//
// Sending: the core never sends by itself. Outgoing packets wait in a queue, each with a time before
// which it must not go; the caller sends its own traffic first and drains this queue with nextFrame()
// when the air is free and its airtime budget allows. A packet over 254 bytes comes out as two frames
// that must be sent back to back. A packet left unsent for Options::maxWaitMs is dropped.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

#include "RnsConfig.h"
#include "RnsFraming.h"
#include "RnsPacket.h"

namespace ic {
namespace rns {

// Lower goes first when several are ready.
enum class FrameKind : uint8_t { Data = 0, PathResponse = 1, PathRequest = 2, Announce = 3 };

struct Frame {
    uint8_t data[kFrameMax];     // with the RNode header byte
    uint8_t len = 0;
    uint32_t notBeforeMs = 0;
    FrameKind kind = FrameKind::Data;
    bool firstOfTwo = false;     // the next frame is the second half; send it right after this one
    bool own = false;            // from our local destination (sendOwn), not relayed
};

struct Stats {
    uint32_t framesIn = 0, framesOut = 0, packetsIn = 0, packetsOut = 0;
    uint32_t announcesValid = 0;      // announces with a good signature and hash
    uint32_t announcesIgnored = 0;    // ... that were not newer than what we had (repeats, replays)
    uint32_t announcesRelayed = 0;    // rebroadcasts queued for the caller
    uint32_t rebroadcastsStopped = 0; // stopped because another node was heard passing it on
    uint32_t pathRequestsIn = 0, pathRequestsAnswered = 0, pathRequestsForwarded = 0;
    uint32_t pathResponsesOut = 0;
    uint32_t packetsForwarded = 0, linkRequestsForwarded = 0, linkProofsForwarded = 0;
    uint32_t linkPacketsForwarded = 0, proofsForwarded = 0;
    uint32_t pathsEvicted = 0, linksEvicted = 0;
    // Dropped, by reason.
    uint32_t dropIfac = 0;            // IFAC flag set
    uint32_t dropNotRns = 0;          // first byte is not a Reticulum frame header
    uint32_t dropSplit = 0;           // half of a split packet that lost its partner
    uint32_t dropMalformed = 0;
    uint32_t dropTooBig = 0;
    uint32_t dropHops = 0;            // hop limit, or a PLAIN/GROUP packet from further than one hop
    uint32_t dropDuplicate = 0;       // heard before
    uint32_t dropOtherTransport = 0;  // in transport for another transport node (normal)
    uint32_t dropBadSignature = 0, dropBadHash = 0, dropKeyMismatch = 0;
    uint32_t dropNoPath = 0;          // in transport through us, but we know no path
    uint32_t dropLinkNotReady = 0;    // link packet before its proof, or with unexpected hops
    uint32_t dropBadLinkProof = 0;
    uint32_t dropPathRequest = 0;     // malformed, repeated or rate limited path request
    uint32_t dropQueueFull = 0, dropTooLate = 0, dropHeld = 0, dropCleared = 0;
    uint32_t localIn = 0, ownOut = 0, ownProofs = 0;  // the local destination: packets for it, sent by it, proofs for them
    uint16_t paths = 0, links = 0;
};

class Transport {
public:
    using LoadKey = std::function<bool(uint8_t key[64])>;        // false = no key stored yet
    using SaveKey = std::function<bool(const uint8_t key[64])>;
    struct Options {
        bool forwardPathRequests = true;   // pass on requests for unknown destinations (see above)
        uint32_t pathRequestGapMs = 1000;  // and then at most one every this many ms
        uint32_t maxWaitMs = 30000;        // a queued packet not sent by then is dropped
        uint32_t extraProofMs = 5000;      // added to the link proof wait, for a slow, shared channel
        uint32_t pathRequestWaitMs = 30000;  // how long an answer to a request we passed on is still
                                             // passed back (the reference: 15 s; phones that make a stamp
                                             // for the answer can take longer)
    };

    Transport();
    // Loads our transport identity (64 bytes: X25519 private key, then Ed25519 seed; the same layout as
    // a Reticulum identity file) or makes one and saves it. False = no crypto library.
    bool begin(LoadKey load, SaveKey save, const Options& opt);
    bool begin(LoadKey load, SaveKey save) { return begin(load, save, Options()); }
    bool ready() const { return ready_; }
    const uint8_t* id() const { return id_; }            // transport id = identity hash, 16 bytes
    const uint8_t* publicKey() const { return pub_; }    // 64 bytes

    // A received LoRa frame, header byte included.
    void onFrame(const uint8_t* buf, size_t len, int rssi, float snr, uint32_t nowMs);
    // A whole received packet without the header byte (tests, or another way of framing).
    void onPacket(const uint8_t* raw, size_t len, uint32_t nowMs);
    void tick(uint32_t nowMs);

    bool nextFrame(uint32_t nowMs, Frame* out);  // false = nothing ready to send now
    bool hasFrame(uint32_t nowMs) const;
    size_t queued() const;                        // frames waiting, ready or not
    void dropQueued();                            // drops everything relayed that is waiting (an emergency)
    void hold(bool on);                           // while on, nothing relayed is queued (tables still learn)
    bool held() const { return held_; }

    const Stats& stats() const { return st_; }
    int lastRssi() const { return rssi_; }
    float lastSnr() const { return snr_; }

    struct PathInfo {
        uint8_t nextHop[kHashLen];
        uint8_t hops;
        uint32_t expiresMs;
    };
    bool path(const uint8_t dest[kHashLen], PathInfo* out) const;

    // ---- one local destination ----
    // A DATA packet for the local destination (already checked as not heard before). hash = its packet hash.
    using LocalFn = std::function<void(const Packet& p, const uint8_t hash[kFullHashLen], uint32_t nowMs)>;
    // A proof that no relayed packet was waiting for: dest = the truncated hash of the packet it proves.
    using ProofFn = std::function<void(const uint8_t dest[kHashLen], const uint8_t* data, size_t len, uint32_t nowMs)>;
    // Someone asks for the path to the local destination: the owner announces.
    using AskedFn = std::function<void(uint32_t nowMs)>;
    void setLocal(const uint8_t dest[kHashLen], LocalFn onData, ProofFn onProof, AskedFn onAsked);
    void clearLocal();
    // Sends a packet of our own. A DATA packet for a SINGLE destination goes by the path table (false =
    // no path known); announces and proofs are broadcast. hashOut (optional) gets the packet hash.
    bool sendOwn(const Packet& p, FrameKind kind, uint32_t nowMs, uint8_t hashOut[kFullHashLen] = nullptr);
    size_t ownQueued() const;                     // packets of our own still waiting
    // The newest announce heard from a destination: its key, name hash, blob, [ratchet], signature, app data.
    bool announceOf(const uint8_t dest[kHashLen], const uint8_t** data, size_t* len, bool* hasRatchet) const;
    // Asks the neighbourhood for the path to a destination (at most one a second in all).
    bool requestPath(const uint8_t dest[kHashLen], uint32_t nowMs);
    bool hasLink(const uint8_t linkId[kHashLen], bool* validated = nullptr) const;

    static constexpr uint32_t kPathExpireMs = 7u * 24 * 3600 * 1000;  // a week, as the reference
    static constexpr uint32_t kRebroadcastWindowMs = 500;
    static constexpr uint32_t kRetryGapMs = 5500;
    static constexpr uint32_t kPathRequestGraceMs = 400;
    static constexpr uint32_t kPathRequestMinMs = 20000;
    static constexpr uint32_t kLinkTimeoutMs = 900000;    // 15 min without traffic
    static constexpr uint32_t kHopTimeoutMs = 6000;
    static constexpr uint32_t kReverseTimeoutMs = 180000;
    static constexpr uint8_t kMaxHops = 128;

private:
    struct PathEntry {
        bool used = false;
        uint8_t dest[kHashLen];
        uint8_t nextHop[kHashLen];
        uint8_t hops = 0;
        uint32_t seenMs = 0, expiresMs = 0;
        uint64_t emitted = 0;            // newest announce emit time heard (seconds, from the blob)
        uint8_t blobs[RNS_BLOBS_PER_PATH][kRandomLen];
        uint8_t nBlobs = 0, nextBlob = 0;
        bool annContextFlag = false;
        uint16_t annLen = 0;
        uint8_t ann[kMtu - kHeader2Len];  // the announce data: key, name hash, blob, ..., signature, app data
    };
    struct LinkEntry {
        bool used = false, validated = false;
        uint8_t id[kHashLen], dest[kHashLen];
        uint8_t sigPub[32];
        uint8_t remHops = 0, takenHops = 0;
        uint32_t seenMs = 0, proofByMs = 0;
    };
    struct ReverseEntry {
        bool used = false;
        uint8_t hash[kHashLen];
        uint32_t ms = 0;
    };
    struct AnnEntry {
        bool used = false, pathResponse = false;
        uint8_t dest[kHashLen];
        uint32_t dueMs = 0;
        uint8_t retries = 0, hops = 0, localRebroadcasts = 0;
    };
    struct DiscEntry {
        bool used = false, waiting = false;
        uint8_t dest[kHashLen];
        uint32_t sentMs = 0;
    };
    struct TxItem {
        bool used = false;
        FrameKind kind = FrameKind::Data;
        uint8_t dest[kHashLen];
        uint32_t notBeforeMs = 0, seq = 0;
        uint16_t len = 0;
        bool own = false;
        uint8_t raw[kPacketMax];
    };

    void handle(const uint8_t* raw, size_t len, uint32_t now);
    void handleAnnounce(const Packet& p, size_t rawLen, uint32_t now);
    void handlePathRequest(const Packet& p, uint32_t now);
    void handleTransit(const Packet& p, const uint8_t* raw, size_t len, const uint8_t* hash, uint32_t now);
    void handleLinkTraffic(const Packet& p, const uint8_t* raw, size_t len, const uint8_t* hash, uint32_t now);
    void handleLinkProof(const Packet& p, const uint8_t* raw, size_t len, uint32_t now);
    void handleProof(const Packet& p, const uint8_t* raw, size_t len, uint32_t now);
    void runAnnounces(uint32_t now);
    void cull(uint32_t now);

    bool seenHash(const uint8_t* h) const;
    void rememberHash(const uint8_t* h);
    bool seenTag(const uint8_t* h) const;
    void rememberTag(const uint8_t* h);
    PathEntry* findPath(const uint8_t* dest);
    const PathEntry* findPath(const uint8_t* dest) const;
    PathEntry* newPath(const uint8_t* dest);
    LinkEntry* findLink(const uint8_t* id);
    const LinkEntry* findLink(const uint8_t* id) const;
    AnnEntry* findAnn(const uint8_t* dest, bool pathResponse);
    void setAnn(const uint8_t* dest, bool pathResponse, uint32_t due, uint8_t retries, uint8_t hops);
    DiscEntry* findDisc(const uint8_t* dest);
    bool queue(FrameKind kind, const uint8_t* dest, const uint8_t* raw, size_t len, uint32_t notBefore, bool own = false);
    void unqueueAnnounce(const uint8_t* dest);
    void repeat(const uint8_t* raw, size_t len, uint8_t hops, uint32_t now);
    uint32_t randomMs(uint32_t max);
    void countTables();

    bool ready_ = false, held_ = false;
    Options opt_;
    uint8_t id_[kHashLen] = {};
    uint8_t pub_[kPubKeyLen] = {};
    uint8_t prDest_[kHashLen] = {};   // rnstransport.path.request
    bool haveLocal_ = false;
    uint8_t localDest_[kHashLen] = {};
    LocalFn localFn_;
    ProofFn proofFn_;
    AskedFn askedFn_;
    uint32_t lastOwnPrMs_ = 0;
    bool ownPrSent_ = false;
    Deframer deframer_;
    uint32_t deframerDropped_ = 0;
    int rssi_ = 0;
    float snr_ = 0;

    PathEntry paths_[RNS_PATH_CAP];
    LinkEntry links_[RNS_LINK_CAP];
    ReverseEntry reverse_[RNS_REVERSE_CAP];
    AnnEntry anns_[RNS_ANNOUNCE_CAP];
    DiscEntry disc_[RNS_DISCOVERY_CAP];
    uint8_t hashes_[RNS_HASH_CAP][kHashLen];
    size_t nHashes_ = 0, nextHash_ = 0;
    uint8_t tags_[RNS_TAG_CAP][kHashLen];
    size_t nTags_ = 0, nextTag_ = 0;
    uint32_t lastPrForwardMs_ = 0;
    bool prForwarded_ = false;

    TxItem txq_[RNS_TXQ_CAP];
    uint32_t txSeq_ = 0;
    Frame second_;
    bool haveSecond_ = false;

    Stats st_;
};

}  // namespace rns
}  // namespace ic
