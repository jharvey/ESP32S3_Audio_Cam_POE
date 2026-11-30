#include "RnsTransport.h"

#include <cstring>

#include "RnsCrypto.h"

namespace ic {
namespace rns {

namespace {

bool due(uint32_t now, uint32_t t) { return static_cast<int32_t>(now - t) >= 0; }
bool same(const uint8_t* a, const uint8_t* b) { return memcmp(a, b, kHashLen) == 0; }

// Announce data: public key | name hash | random blob | [ratchet] | signature | app data.
constexpr size_t kAnnMin = kPubKeyLen + kNameHashLen + kRandomLen + kSigLen;
constexpr size_t kBlobAt = kPubKeyLen + kNameHashLen;

uint64_t emitTime(const uint8_t* blob) {
    uint64_t t = 0;
    for (size_t i = 5; i < kRandomLen; i++) t = (t << 8) | blob[i];
    return t;
}

// Path request data: destination | requester's transport id | tag | optional 16-byte stamp extension.
constexpr size_t kPrLegacy = 2 * kHashLen, kPrPlain = 3 * kHashLen, kPrStamped = 3 * kHashLen + 16;
constexpr uint8_t kExtMarker = 0xC1;
constexpr size_t kLinkKeys = 64, kLinkMtuBytes = 3;

}  // namespace

Transport::Transport() = default;

bool Transport::begin(LoadKey load, SaveKey save, const Options& opt) {
    opt_ = opt;
    ready_ = false;
    if (!crypto::available() || !crypto::init()) return false;
    uint8_t key[64];
    if (!(load && load(key))) {
        crypto::randomBytes(key, sizeof key);
        if (save) save(key);
    }
    bool ok = crypto::x25519Public(key, pub_) && crypto::ed25519Public(key + 32, pub_ + 32);
    crypto::wipe(key, sizeof key);
    if (!ok) return false;
    truncatedHash(pub_, kPubKeyLen, id_);
    // Destination hash of a PLAIN destination: hash of its name hash alone.
    static const char kName[] = "rnstransport.path.request";
    uint8_t full[kFullHashLen];
    crypto::sha256(reinterpret_cast<const uint8_t*>(kName), sizeof kName - 1, full);
    truncatedHash(full, kNameHashLen, prDest_);
    ready_ = true;
    return true;
}

// ---- input ----

void Transport::onFrame(const uint8_t* buf, size_t len, int rssi, float snr, uint32_t nowMs) {
    if (!ready_) return;
    st_.framesIn++;
    rssi_ = rssi;
    snr_ = snr;
    if (!buf || len < 2 || len > kFrameMax) {
        st_.dropMalformed++;
        return;
    }
    if (!isRnsHeader(buf[0])) {
        st_.dropNotRns++;
        return;
    }
    Deframer::Result r = deframer_.push(buf, len, nowMs);
    st_.dropSplit += deframer_.droppedHalves() - deframerDropped_;
    deframerDropped_ = deframer_.droppedHalves();
    if (r == Deframer::Packet) handle(deframer_.packet(), deframer_.length(), nowMs);
}

void Transport::onPacket(const uint8_t* raw, size_t len, uint32_t nowMs) {
    if (ready_) handle(raw, len, nowMs);
}

void Transport::handle(const uint8_t* raw, size_t len, uint32_t now) {
    st_.packetsIn++;
    if (!raw || len < 2) {
        st_.dropMalformed++;
        return;
    }
    if (raw[0] & 0x80) {
        st_.dropIfac++;
        return;
    }
    if (len > kPacketMax) {
        st_.dropTooBig++;
        return;
    }
    Packet p;
    if (!parse(raw, len, &p)) {
        st_.dropMalformed++;
        return;
    }
    if (p.hops >= kMaxHops) {
        st_.dropHops++;
        return;
    }
    uint8_t hash[kFullHashLen];
    packetHash(raw, len, hash);

    // Filter, as a transport node does.
    if (p.header2 && p.type != PacketType::Announce && !same(p.transportId, id_)) {
        st_.dropOtherTransport++;
        return;
    }
    bool noDedupe = p.context == ctx::Keepalive || p.context == ctx::ResourceReq || p.context == ctx::ResourcePrf ||
                    p.context == ctx::Resource || p.context == ctx::CacheRequest || p.context == ctx::Channel;
    if (!noDedupe) {
        if (p.destType == DestType::Plain || p.destType == DestType::Group) {
            if (p.type == PacketType::Announce) {
                st_.dropMalformed++;
                return;
            }
            if (p.hops > 1) {
                st_.dropHops++;
                return;
            }
        } else if (seenHash(hash)) {
            // A repeated announce still goes on: it tells us another node has passed it on.
            if (!(p.type == PacketType::Announce && p.destType == DestType::Single)) {
                st_.dropDuplicate++;
                return;
            }
        }
    }
    p.hops++;
    // Packets of links through us are remembered only once we pass them on, and link proofs never:
    // on a shared channel we may hear them before it is our turn.
    bool linkPacket = findLink(p.dest) != nullptr;
    if (!linkPacket && !(p.type == PacketType::Proof && p.context == ctx::LrProof) &&
        !(p.destType == DestType::Plain || p.destType == DestType::Group))
        rememberHash(hash);

    if (p.type == PacketType::Announce) {
        handleAnnounce(p, len, now);
    } else if (haveLocal_ && p.type == PacketType::Data && p.destType == DestType::Single && same(p.dest, localDest_)) {
        st_.localIn++;
        if (localFn_) localFn_(p, hash, now);
    } else if (p.destType == DestType::Plain && p.type == PacketType::Data && same(p.dest, prDest_)) {
        handlePathRequest(p, now);
    } else if (p.header2) {
        handleTransit(p, raw, len, hash, now);
    } else if (linkPacket && p.type != PacketType::LinkRequest && p.context != ctx::LrProof) {
        handleLinkTraffic(p, raw, len, hash, now);
    } else if (p.type == PacketType::Proof) {
        if (p.context == ctx::LrProof)
            handleLinkProof(p, raw, len, now);
        else
            handleProof(p, raw, len, now);
    }
    // Anything else is a broadcast for someone near the sender; a relay has nothing to do with it.
    countTables();
}

// ---- announces ----

void Transport::handleAnnounce(const Packet& p, size_t rawLen, uint32_t now) {
    // A HEADER_1 announce must leave room for our transport id.
    if (rawLen > kMtu || (!p.header2 && rawLen > kMtu - kHashLen)) {
        st_.dropTooBig++;
        return;
    }
    if (haveLocal_ && same(p.dest, localDest_)) return;  // our own, passed on by a neighbour
    size_t ratchet = p.contextFlag ? kRatchetLen : 0;
    if (p.destType != DestType::Single || p.dataLen < kAnnMin + ratchet) {
        st_.dropMalformed++;
        return;
    }
    const uint8_t* d = p.data;
    const uint8_t* pub = d;
    const uint8_t* nameHash = d + kPubKeyLen;
    const uint8_t* blob = d + kBlobAt;
    size_t signedHead = kBlobAt + kRandomLen + ratchet;  // key, name hash, blob, ratchet
    const uint8_t* sig = d + signedHead;
    const uint8_t* app = sig + kSigLen;
    size_t appLen = p.dataLen - signedHead - kSigLen;

    // Signed: destination hash | key | name hash | blob | ratchet | app data.
    uint8_t msg[kHashLen + kMtu];
    memcpy(msg, p.dest, kHashLen);
    memcpy(msg + kHashLen, d, signedHead);
    memcpy(msg + kHashLen + signedHead, app, appLen);
    if (!crypto::ed25519Verify(sig, msg, kHashLen + signedHead + appLen, pub + 32)) {
        st_.dropBadSignature++;
        return;
    }
    // Destination hash = hash of (name hash | identity hash), identity hash = hash of the key.
    uint8_t mat[kNameHashLen + kHashLen], expect[kHashLen];
    memcpy(mat, nameHash, kNameHashLen);
    truncatedHash(pub, kPubKeyLen, mat + kNameHashLen);
    truncatedHash(mat, sizeof mat, expect);
    if (!same(expect, p.dest)) {
        st_.dropBadHash++;
        return;
    }
    PathEntry* pe = findPath(p.dest);
    if (pe && memcmp(pe->ann, pub, kPubKeyLen) != 0) {
        st_.dropKeyMismatch++;
        return;
    }
    st_.announcesValid++;

    const uint8_t* from = p.dest;  // heard from the destination itself
    if (p.header2) {
        from = p.transportId;
        // Someone else rebroadcast it: at our hop count (a neighbour did our job), or one further
        // (a node that heard ours passed it on). Either way our retries may not be needed.
        AnnEntry* a = findAnn(p.dest, false);
        if (a && p.hops - 1 == a->hops) {
            a->localRebroadcasts++;
            if (a->retries > 0 && a->localRebroadcasts >= 2) {
                a->used = false;
                a = nullptr;
                unqueueAnnounce(p.dest);
                st_.rebroadcastsStopped++;
            }
        }
        if (a && p.hops - 1 == a->hops + 1 && a->retries > 0 && !due(now, a->dueMs)) {
            a->used = false;
            unqueueAnnounce(p.dest);
            st_.rebroadcastsStopped++;
        }
    }

    // Does it change the path? Only a newer announce (by its emit time) that we have not heard before,
    // or any unheard one once the path has expired.
    uint64_t emitted = emitTime(blob);
    bool blobKnown = false;
    if (pe)
        for (uint8_t i = 0; i < pe->nBlobs; i++)
            if (memcmp(pe->blobs[i], blob, kRandomLen) == 0) blobKnown = true;
    bool add;
    if (!pe)
        add = true;
    else if (p.hops <= pe->hops)
        add = !blobKnown && emitted > pe->emitted;
    else if (due(now, pe->expiresMs))
        add = !blobKnown;
    else
        add = !blobKnown && emitted > pe->emitted;
    if (!add) {
        st_.announcesIgnored++;
        return;
    }
    if (!pe) {
        pe = newPath(p.dest);
        if (!pe) return;
    }
    memcpy(pe->nextHop, from, kHashLen);
    pe->hops = p.hops;
    pe->seenMs = now;
    pe->expiresMs = now + kPathExpireMs;
    memcpy(pe->blobs[pe->nextBlob], blob, kRandomLen);
    pe->nextBlob = (pe->nextBlob + 1) % RNS_BLOBS_PER_PATH;
    if (pe->nBlobs < RNS_BLOBS_PER_PATH) pe->nBlobs++;
    if (emitted > pe->emitted) pe->emitted = emitted;
    pe->annContextFlag = p.contextFlag;
    pe->annLen = static_cast<uint16_t>(p.dataLen);
    memcpy(pe->ann, d, p.dataLen);

    // A path response is not rebroadcast, unless we passed on the request it answers.
    if (p.context != ctx::PathResponse) {
        unqueueAnnounce(p.dest);
        setAnn(p.dest, false, now + randomMs(kRebroadcastWindowMs), 0, p.hops);
    }
    DiscEntry* de = findDisc(p.dest);
    if (de && de->waiting) {
        de->waiting = false;
        setAnn(p.dest, true, now, 1, p.hops);
    }
}

void Transport::runAnnounces(uint32_t now) {
    for (AnnEntry& a : anns_) {
        if (!a.used) continue;
        if (a.retries > 1) {  // first send and one retry done (a path response: its one send)
            a.used = false;
            continue;
        }
        if (!due(now, a.dueMs)) continue;
        PathEntry* pe = findPath(a.dest);
        if (!pe) {
            a.used = false;
            continue;
        }
        a.dueMs = now + kRetryGapMs;
        a.retries++;
        Packet q;
        q.header2 = true;
        q.transport = true;
        q.contextFlag = pe->annContextFlag;
        q.destType = DestType::Single;
        q.type = PacketType::Announce;
        q.hops = a.hops;
        memcpy(q.transportId, id_, kHashLen);
        memcpy(q.dest, a.dest, kHashLen);
        q.context = a.pathResponse ? ctx::PathResponse : ctx::None;
        q.data = pe->ann;
        q.dataLen = pe->annLen;
        uint8_t raw[kMtu];
        size_t n = build(q, raw, sizeof raw);
        if (!n) continue;
        if (queue(a.pathResponse ? FrameKind::PathResponse : FrameKind::Announce, a.dest, raw, n, now)) {
            if (a.pathResponse)
                st_.pathResponsesOut++;
            else
                st_.announcesRelayed++;
        }
    }
}

// ---- path requests ----

void Transport::handlePathRequest(const Packet& p, uint32_t now) {
    size_t n = p.dataLen;
    if (n != kPrLegacy && n != kPrPlain && n != kPrStamped) {
        st_.dropPathRequest++;
        return;
    }
    const uint8_t* d = p.data;
    const uint8_t* dest = d;
    const uint8_t* requester = n >= kPrPlain ? d + kHashLen : nullptr;
    const uint8_t* tag = n == kPrLegacy ? d + kHashLen : d + 2 * kHashLen;
    const uint8_t* ext = n == kPrStamped ? d + kPrPlain : nullptr;

    // Each request (destination + tag) is handled once, however many times we hear it.
    uint8_t u[2 * kHashLen], tagHash[kHashLen];
    memcpy(u, dest, kHashLen);
    memcpy(u + kHashLen, tag, kHashLen);
    truncatedHash(u, sizeof u, tagHash);
    if (seenTag(tagHash)) {
        st_.dropDuplicate++;
        return;
    }
    rememberTag(tagHash);
    st_.pathRequestsIn++;
    if (haveLocal_ && same(dest, localDest_)) {  // for us: the owner announces
        st_.pathRequestsAnswered++;
        if (askedFn_) askedFn_(now);
        return;
    }

    PathEntry* pe = findPath(dest);
    if (pe) {
        if (requester && same(requester, pe->nextHop)) return;  // the requester is our way there
        if (!findAnn(dest, true)) {
            setAnn(dest, true, now + kPathRequestGraceMs, 1, pe->hops);
            st_.pathRequestsAnswered++;
        }
        return;
    }
    if (!opt_.forwardPathRequests) return;
    DiscEntry* de = findDisc(dest);
    if (de && !due(now, de->sentMs + kPathRequestMinMs)) {
        de->waiting = true;
        st_.dropPathRequest++;
        return;
    }
    if (prForwarded_ && !due(now, lastPrForwardMs_ + opt_.pathRequestGapMs)) {
        st_.dropPathRequest++;
        return;
    }
    if (held_) {
        st_.dropHeld++;
        return;
    }
    if (!de) {
        for (DiscEntry& e : disc_)
            if (!e.used) {
                de = &e;
                break;
            }
        if (!de) {
            de = &disc_[0];
            for (DiscEntry& e : disc_)
                if (static_cast<int32_t>(e.sentMs - de->sentMs) < 0) de = &e;
        }
        de->used = true;
        memcpy(de->dest, dest, kHashLen);
    }
    de->waiting = true;
    de->sentMs = now;

    // Our own request with the same tag (so nodes that heard the first one ignore it) and the
    // stamp extension passed on as it came; a relay that has none marks it 0xC1 0xFF, as the reference.
    uint8_t data[kPrStamped];
    memcpy(data, dest, kHashLen);
    memcpy(data + kHashLen, id_, kHashLen);
    memcpy(data + 2 * kHashLen, tag, kHashLen);
    if (ext) {
        memcpy(data + kPrPlain, ext, 16);
    } else {
        data[kPrPlain] = kExtMarker;
        data[kPrPlain + 1] = 0xFF;
        memset(data + kPrPlain + 2, 0, 14);
    }
    Packet q;
    q.destType = DestType::Plain;
    q.type = PacketType::Data;
    memcpy(q.dest, prDest_, kHashLen);
    q.data = data;
    q.dataLen = sizeof data;
    uint8_t raw[kHeader1Len + kPrStamped];
    size_t len = build(q, raw, sizeof raw);
    if (len && queue(FrameKind::PathRequest, dest, raw, len, now)) {
        st_.pathRequestsForwarded++;
        lastPrForwardMs_ = now;
        prForwarded_ = true;
    }
}

// ---- packets in transport ----

void Transport::handleTransit(const Packet& p, const uint8_t* raw, size_t len, const uint8_t* hash, uint32_t now) {
    PathEntry* pe = findPath(p.dest);
    if (!pe) {
        st_.dropNoPath++;
        return;
    }
    const uint8_t* body = raw + 2 + kHashLen;  // destination, context, data
    size_t bodyLen = len - 2 - kHashLen;
    uint8_t out[kPacketMax];
    size_t n;
    if (pe->hops > 1) {  // on to the next transport node
        out[0] = raw[0];
        out[1] = p.hops;
        memcpy(out + 2, pe->nextHop, kHashLen);
        memcpy(out + 2 + kHashLen, body, bodyLen);
        n = len;
    } else {  // the destination is in range: HEADER_1, broadcast
        out[0] = raw[0] & 0x0F;
        out[1] = p.hops;
        memcpy(out + 2, body, bodyLen);
        n = 2 + bodyLen;
    }

    if (p.type == PacketType::LinkRequest) {
        if (p.dataLen < kLinkKeys) {
            st_.dropMalformed++;
            return;
        }
        // Link id: truncated hash of the hashable part without anything after the two keys.
        size_t s = hashableStart(raw, len);
        size_t extra = p.dataLen - kLinkKeys;
        uint8_t buf[1 + kPacketMax];
        buf[0] = raw[0] & 0x0F;
        memcpy(buf + 1, raw + s, len - s - extra);
        uint8_t linkId[kHashLen];
        truncatedHash(buf, 1 + len - s - extra, linkId);
        if (p.dataLen == kLinkKeys + kLinkMtuBytes) n -= kLinkMtuBytes;  // no link MTU upgrade over LoRa

        LinkEntry* le = findLink(linkId);
        if (!le) {
            for (LinkEntry& e : links_)
                if (!e.used) {
                    le = &e;
                    break;
                }
        }
        if (!le) {  // full: the oldest link still waiting for its proof, else the oldest one
            for (LinkEntry& e : links_)
                if (!e.validated && (!le || static_cast<int32_t>(e.seenMs - le->seenMs) < 0)) le = &e;
            if (!le) {
                le = &links_[0];
                for (LinkEntry& e : links_)
                    if (static_cast<int32_t>(e.seenMs - le->seenMs) < 0) le = &e;
            }
            st_.linksEvicted++;
        }
        le->used = true;
        le->validated = false;
        memcpy(le->id, linkId, kHashLen);
        memcpy(le->dest, p.dest, kHashLen);
        memcpy(le->sigPub, pe->ann + 32, 32);
        le->remHops = pe->hops;
        le->takenHops = p.hops;
        le->seenMs = now;
        le->proofByMs = now + kHopTimeoutMs * (pe->hops > 1 ? pe->hops : 1) + opt_.extraProofMs;
        st_.linkRequestsForwarded++;
    } else {
        ReverseEntry* r = nullptr;
        for (ReverseEntry& e : reverse_)
            if (!e.used || same(e.hash, hash)) {
                r = &e;
                break;
            }
        if (!r) {
            r = &reverse_[0];
            for (ReverseEntry& e : reverse_)
                if (static_cast<int32_t>(e.ms - r->ms) < 0) r = &e;
        }
        r->used = true;
        memcpy(r->hash, hash, kHashLen);
        r->ms = now;
        st_.packetsForwarded++;
    }
    pe->seenMs = now;
    queue(FrameKind::Data, p.dest, out, n, now);
}

void Transport::handleLinkTraffic(const Packet& p, const uint8_t* raw, size_t len, const uint8_t* hash,
                                  uint32_t now) {
    LinkEntry* le = findLink(p.dest);
    // One radio: both ends are on the same side, so only the hop count tells the direction apart.
    if (!le || !le->validated || (p.hops != le->remHops && p.hops != le->takenHops)) {
        st_.dropLinkNotReady++;
        return;
    }
    rememberHash(hash);
    le->seenMs = now;
    if (PathEntry* pe = findPath(le->dest)) pe->seenMs = now;
    repeat(raw, len, p.hops, now);
    st_.linkPacketsForwarded++;
}

void Transport::handleLinkProof(const Packet& p, const uint8_t* raw, size_t len, uint32_t now) {
    LinkEntry* le = findLink(p.dest);
    if (!le) return;  // not a link through us
    if (p.hops != le->remHops) {
        st_.dropLinkNotReady++;
        return;
    }
    // signature | destination's link key (32) | optional MTU signalling (3); signed over
    // link id | that key | destination's signing key | signalling.
    if (p.dataLen != kSigLen + 32 && p.dataLen != kSigLen + 32 + kLinkMtuBytes) {
        st_.dropMalformed++;
        return;
    }
    uint8_t msg[kHashLen + 32 + 32 + kLinkMtuBytes];
    size_t m = 0;
    memcpy(msg, p.dest, kHashLen);
    m += kHashLen;
    memcpy(msg + m, p.data + kSigLen, 32);
    m += 32;
    memcpy(msg + m, le->sigPub, 32);
    m += 32;
    if (p.dataLen > kSigLen + 32) {
        memcpy(msg + m, p.data + kSigLen + 32, kLinkMtuBytes);
        m += kLinkMtuBytes;
    }
    if (!crypto::ed25519Verify(p.data, msg, m, le->sigPub)) {
        st_.dropBadLinkProof++;
        return;
    }
    le->validated = true;
    le->seenMs = now;
    repeat(raw, len, p.hops, now);
    st_.linkProofsForwarded++;
}

void Transport::handleProof(const Packet& p, const uint8_t* raw, size_t len, uint32_t now) {
    for (ReverseEntry& r : reverse_) {
        if (r.used && same(r.hash, p.dest)) {
            r.used = false;
            repeat(raw, len, p.hops, now);
            st_.proofsForwarded++;
            return;
        }
    }
    if (haveLocal_ && proofFn_) proofFn_(p.dest, p.data, p.dataLen, now);
}

// ---- the local destination ----

void Transport::setLocal(const uint8_t dest[kHashLen], LocalFn onData, ProofFn onProof, AskedFn onAsked) {
    memcpy(localDest_, dest, kHashLen);
    localFn_ = onData;
    proofFn_ = onProof;
    askedFn_ = onAsked;
    haveLocal_ = true;
}

void Transport::clearLocal() {
    haveLocal_ = false;
    for (TxItem& t : txq_)
        if (t.used && t.own) t.used = false;
}

bool Transport::sendOwn(const Packet& p, FrameKind kind, uint32_t nowMs, uint8_t hashOut[kFullHashLen]) {
    if (!ready_) return false;
    Packet q = p;
    q.hops = 0;
    q.header2 = false;
    q.transport = false;
    if (q.type == PacketType::Data && q.destType == DestType::Single) {
        PathEntry* pe = findPath(q.dest);
        if (!pe) return false;
        if (pe->hops > 1) {  // through the transport node the announce came from
            q.header2 = true;
            q.transport = true;
            memcpy(q.transportId, pe->nextHop, kHashLen);
        }
        pe->seenMs = nowMs;
    }
    uint8_t raw[kMtu];
    size_t n = build(q, raw, sizeof raw);
    if (!n) return false;
    uint8_t hash[kFullHashLen];
    packetHash(raw, n, hash);
    if (hashOut) memcpy(hashOut, hash, kFullHashLen);
    rememberHash(hash);  // our own packet, heard back from a relay, is not for us
    if (!queue(kind, q.dest, raw, n, nowMs, true)) return false;
    st_.ownOut++;
    return true;
}

size_t Transport::ownQueued() const {
    size_t n = 0;
    for (const TxItem& t : txq_) n += t.used && t.own;
    return n;
}

bool Transport::announceOf(const uint8_t dest[kHashLen], const uint8_t** data, size_t* len, bool* hasRatchet) const {
    const PathEntry* pe = findPath(dest);
    if (!pe || pe->annLen < kAnnMin) return false;
    if (data) *data = pe->ann;
    if (len) *len = pe->annLen;
    if (hasRatchet) *hasRatchet = pe->annContextFlag;
    return true;
}

bool Transport::requestPath(const uint8_t dest[kHashLen], uint32_t nowMs) {
    if (!ready_ || (ownPrSent_ && !due(nowMs, lastOwnPrMs_ + 1000))) return false;
    uint8_t data[kPrPlain];
    memcpy(data, dest, kHashLen);
    memcpy(data + kHashLen, id_, kHashLen);
    crypto::randomBytes(data + 2 * kHashLen, kHashLen);
    Packet q;
    q.destType = DestType::Plain;
    q.type = PacketType::Data;
    memcpy(q.dest, prDest_, kHashLen);
    q.data = data;
    q.dataLen = sizeof data;
    uint8_t raw[kHeader1Len + kPrPlain];
    size_t n = build(q, raw, sizeof raw);
    if (!n || !queue(FrameKind::PathRequest, dest, raw, n, nowMs, true)) return false;
    uint8_t u[2 * kHashLen], tagHash[kHashLen];  // a neighbour passing it on is not asked to us again
    memcpy(u, dest, kHashLen);
    memcpy(u + kHashLen, data + 2 * kHashLen, kHashLen);
    truncatedHash(u, sizeof u, tagHash);
    rememberTag(tagHash);
    lastOwnPrMs_ = nowMs;
    ownPrSent_ = true;
    return true;
}

void Transport::repeat(const uint8_t* raw, size_t len, uint8_t hops, uint32_t now) {
    uint8_t out[kPacketMax];
    memcpy(out, raw, len);
    out[1] = hops;
    const uint8_t* dest = (raw[0] & 0x40) ? raw + 2 + kHashLen : raw + 2;
    queue(FrameKind::Data, dest, out, len, now);
}

// ---- housekeeping ----

void Transport::tick(uint32_t nowMs) {
    if (!ready_) return;
    runAnnounces(nowMs);
    cull(nowMs);
    countTables();
}

void Transport::cull(uint32_t now) {
    for (PathEntry& e : paths_)
        if (e.used && due(now, e.expiresMs)) e.used = false;
    for (LinkEntry& e : links_) {
        if (!e.used) continue;
        if (e.validated ? due(now, e.seenMs + kLinkTimeoutMs) : due(now, e.proofByMs)) e.used = false;
    }
    for (ReverseEntry& e : reverse_)
        if (e.used && due(now, e.ms + kReverseTimeoutMs)) e.used = false;
    for (DiscEntry& e : disc_) {
        if (!e.used) continue;
        if (due(now, e.sentMs + opt_.pathRequestWaitMs)) e.waiting = false;
        if (!e.waiting && due(now, e.sentMs + kPathRequestMinMs)) e.used = false;
    }
    for (TxItem& t : txq_) {
        if (t.used && due(now, t.notBeforeMs + opt_.maxWaitMs)) {
            t.used = false;
            st_.dropTooLate++;
        }
    }
    deframer_.expire(now);
    st_.dropSplit += deframer_.droppedHalves() - deframerDropped_;
    deframerDropped_ = deframer_.droppedHalves();
}

void Transport::countTables() {
    uint16_t n = 0;
    for (const PathEntry& e : paths_) n += e.used;
    st_.paths = n;
    n = 0;
    for (const LinkEntry& e : links_) n += e.used;
    st_.links = n;
}

uint32_t Transport::randomMs(uint32_t max) {
    uint32_t r = 0;
    crypto::randomBytes(reinterpret_cast<uint8_t*>(&r), sizeof r);
    return r % (max + 1);
}

// ---- output queue ----

bool Transport::queue(FrameKind kind, const uint8_t* dest, const uint8_t* raw, size_t len, uint32_t notBefore, bool own) {
    if (held_ && !own) {
        st_.dropHeld++;
        return false;
    }
    if (!len || len > kPacketMax) {
        st_.dropTooBig++;
        return false;
    }
    TxItem* slot = nullptr;
    for (TxItem& t : txq_)
        if (!t.used) {
            slot = &t;
            break;
        }
    if (!slot) {
        // Full: a lower kind pushes out the newest of the highest kind waiting. Our own packets push out
        // anything relayed and are never pushed out.
        TxItem* worst = nullptr;
        for (TxItem& t : txq_)
            if (!t.own && (!worst || t.kind > worst->kind || (t.kind == worst->kind && static_cast<int32_t>(t.seq - worst->seq) > 0)))
                worst = &t;
        st_.dropQueueFull++;
        if (!worst || (!own && worst->kind <= kind)) return false;
        slot = worst;
    }
    slot->used = true;
    slot->own = own;
    slot->kind = kind;
    memcpy(slot->dest, dest, kHashLen);
    slot->notBeforeMs = notBefore;
    slot->seq = txSeq_++;
    slot->len = static_cast<uint16_t>(len);
    memcpy(slot->raw, raw, len);
    return true;
}

void Transport::unqueueAnnounce(const uint8_t* dest) {
    for (TxItem& t : txq_)
        if (t.used && t.kind == FrameKind::Announce && same(t.dest, dest)) t.used = false;
}

bool Transport::nextFrame(uint32_t nowMs, Frame* out) {
    if (!ready_ || !out) return false;
    if (haveSecond_) {
        *out = second_;
        haveSecond_ = false;
        st_.framesOut++;
        return true;
    }
    TxItem* best = nullptr;
    for (TxItem& t : txq_) {
        if (!t.used || !due(nowMs, t.notBeforeMs)) continue;
        if (!best || (t.own && !best->own) ||
            (t.own == best->own && (t.kind < best->kind || (t.kind == best->kind && static_cast<int32_t>(t.seq - best->seq) < 0))))
            best = &t;
    }
    if (!best) return false;
    best->used = false;
    uint8_t seq = 0;
    crypto::randomBytes(&seq, 1);
    size_t n1 = 0, n2 = 0;
    int k = toFrames(best->raw, best->len, seq, out->data, &n1, second_.data, &n2);
    if (!k) {
        st_.dropTooBig++;
        return false;
    }
    out->len = static_cast<uint8_t>(n1);
    out->notBeforeMs = best->notBeforeMs;
    out->kind = best->kind;
    out->firstOfTwo = k == 2;
    out->own = best->own;
    if (k == 2) {
        second_.own = best->own;
        second_.len = static_cast<uint8_t>(n2);
        second_.notBeforeMs = best->notBeforeMs;
        second_.kind = best->kind;
        second_.firstOfTwo = false;
        haveSecond_ = true;
    }
    st_.framesOut++;
    st_.packetsOut++;
    return true;
}

bool Transport::hasFrame(uint32_t nowMs) const {
    if (haveSecond_) return true;
    for (const TxItem& t : txq_)
        if (t.used && due(nowMs, t.notBeforeMs)) return true;
    return false;
}

size_t Transport::queued() const {
    size_t n = haveSecond_ ? 1 : 0;
    for (const TxItem& t : txq_)
        if (t.used) n += t.len > kFramePart ? 2 : 1;
    return n;
}

void Transport::dropQueued() {
    for (TxItem& t : txq_)
        if (t.used && !t.own) {
            t.used = false;
            st_.dropCleared++;
        }
    if (haveSecond_ && !second_.own) {
        haveSecond_ = false;
        st_.dropCleared++;
    }
    for (AnnEntry& a : anns_) a.used = false;  // or they would be back within seconds
}

void Transport::hold(bool on) { held_ = on; }

// ---- tables ----

bool Transport::seenHash(const uint8_t* h) const {
    for (size_t i = 0; i < nHashes_; i++)
        if (same(hashes_[i], h)) return true;
    return false;
}

void Transport::rememberHash(const uint8_t* h) {
    if (seenHash(h)) return;
    memcpy(hashes_[nextHash_], h, kHashLen);
    nextHash_ = (nextHash_ + 1) % RNS_HASH_CAP;
    if (nHashes_ < RNS_HASH_CAP) nHashes_++;
}

bool Transport::seenTag(const uint8_t* h) const {
    for (size_t i = 0; i < nTags_; i++)
        if (same(tags_[i], h)) return true;
    return false;
}

void Transport::rememberTag(const uint8_t* h) {
    memcpy(tags_[nextTag_], h, kHashLen);
    nextTag_ = (nextTag_ + 1) % RNS_TAG_CAP;
    if (nTags_ < RNS_TAG_CAP) nTags_++;
}

Transport::PathEntry* Transport::findPath(const uint8_t* dest) {
    for (PathEntry& e : paths_)
        if (e.used && same(e.dest, dest)) return &e;
    return nullptr;
}

const Transport::PathEntry* Transport::findPath(const uint8_t* dest) const {
    for (const PathEntry& e : paths_)
        if (e.used && same(e.dest, dest)) return &e;
    return nullptr;
}

Transport::PathEntry* Transport::newPath(const uint8_t* dest) {
    PathEntry* pe = nullptr;
    for (PathEntry& e : paths_)
        if (!e.used) {
            pe = &e;
            break;
        }
    if (!pe) {  // full: the one heard from or used least recently goes
        pe = &paths_[0];
        for (PathEntry& e : paths_)
            if (static_cast<int32_t>(e.seenMs - pe->seenMs) < 0) pe = &e;
        st_.pathsEvicted++;
    }
    pe->used = true;
    memcpy(pe->dest, dest, kHashLen);
    pe->nBlobs = pe->nextBlob = 0;
    pe->emitted = 0;
    pe->hops = 0;
    return pe;
}

Transport::LinkEntry* Transport::findLink(const uint8_t* id) {
    for (LinkEntry& e : links_)
        if (e.used && same(e.id, id)) return &e;
    return nullptr;
}

const Transport::LinkEntry* Transport::findLink(const uint8_t* id) const {
    for (const LinkEntry& e : links_)
        if (e.used && same(e.id, id)) return &e;
    return nullptr;
}

Transport::AnnEntry* Transport::findAnn(const uint8_t* dest, bool pathResponse) {
    for (AnnEntry& a : anns_)
        if (a.used && a.pathResponse == pathResponse && same(a.dest, dest)) return &a;
    return nullptr;
}

void Transport::setAnn(const uint8_t* dest, bool pathResponse, uint32_t dueMs, uint8_t retries, uint8_t hops) {
    if (held_) {
        st_.dropHeld++;
        return;
    }
    AnnEntry* a = findAnn(dest, pathResponse);
    if (!a)
        for (AnnEntry& e : anns_)
            if (!e.used) {
                a = &e;
                break;
            }
    if (!a) {  // full: the one due last goes
        a = &anns_[0];
        for (AnnEntry& e : anns_)
            if (static_cast<int32_t>(e.dueMs - a->dueMs) > 0) a = &e;
        st_.dropQueueFull++;
    }
    a->used = true;
    a->pathResponse = pathResponse;
    memcpy(a->dest, dest, kHashLen);
    a->dueMs = dueMs;
    a->retries = retries;
    a->hops = hops;
    a->localRebroadcasts = 0;
}

Transport::DiscEntry* Transport::findDisc(const uint8_t* dest) {
    for (DiscEntry& e : disc_)
        if (e.used && same(e.dest, dest)) return &e;
    return nullptr;
}

bool Transport::path(const uint8_t dest[kHashLen], PathInfo* out) const {
    const PathEntry* pe = findPath(dest);
    if (!pe) return false;
    if (out) {
        memcpy(out->nextHop, pe->nextHop, kHashLen);
        out->hops = pe->hops;
        out->expiresMs = pe->expiresMs;
    }
    return true;
}

bool Transport::hasLink(const uint8_t linkId[kHashLen], bool* validated) const {
    const LinkEntry* le = findLink(linkId);
    if (le && validated) *validated = le->validated;
    return le != nullptr;
}

}  // namespace rns
}  // namespace ic
