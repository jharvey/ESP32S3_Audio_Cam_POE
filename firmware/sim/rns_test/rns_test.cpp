// Host tests for the Reticulum transport core (src/core/rns). Builds packets with libsodium the way a
// Reticulum node does and checks what the core does with them. Exit code 0 = all passed.
#include <sodium.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "rns/RnsCrypto.h"
#include "rns/RnsFraming.h"
#include "rns/RnsPacket.h"
#include "rns/RnsTransport.h"

using namespace ic::rns;
using Bytes = std::vector<uint8_t>;

static int failures = 0, checks = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        checks++;                                                        \
        if (!(c)) {                                                      \
            failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                \
    } while (0)

static Bytes trunc16(const Bytes& b) {
    uint8_t h[16];
    truncatedHash(b.data(), b.size(), h);
    return Bytes(h, h + 16);
}
static Bytes cat(std::initializer_list<Bytes> l) {
    Bytes r;
    for (auto& b : l) r.insert(r.end(), b.begin(), b.end());
    return r;
}
static Bytes rnd(size_t n) {
    Bytes b(n);
    randombytes_buf(b.data(), n);
    return b;
}

// A Reticulum identity: X25519 + Ed25519.
struct Ident {
    uint8_t xprv[32], edsk[64];
    Bytes pub;  // 64
    Bytes hash;
    Ident() {
        uint8_t xpub[32], edpub[32];
        randombytes_buf(xprv, 32);
        crypto_scalarmult_base(xpub, xprv);
        crypto_sign_keypair(edpub, edsk);
        pub = cat({Bytes(xpub, xpub + 32), Bytes(edpub, edpub + 32)});
        hash = trunc16(pub);
    }
    Bytes sign(const Bytes& m) const {
        uint8_t s[64];
        crypto_sign_detached(s, nullptr, m.data(), m.size(), edsk);
        return Bytes(s, s + 64);
    }
    Bytes edpub() const { return Bytes(pub.begin() + 32, pub.end()); }
};

static Bytes nameHash(const std::string& name) {
    uint8_t h[32];
    crypto_hash_sha256(h, reinterpret_cast<const uint8_t*>(name.data()), name.size());
    return Bytes(h, h + 10);
}
static Bytes destHash(const Ident& id, const std::string& name) { return trunc16(cat({nameHash(name), id.hash})); }

static Bytes header1(uint8_t flags, uint8_t hops, const Bytes& dest, uint8_t context, const Bytes& data) {
    Bytes r{flags, hops};
    r.insert(r.end(), dest.begin(), dest.end());
    r.push_back(context);
    r.insert(r.end(), data.begin(), data.end());
    return r;
}
static Bytes header2(uint8_t flags, uint8_t hops, const Bytes& tid, const Bytes& dest, uint8_t context, const Bytes& data) {
    Bytes r{static_cast<uint8_t>(flags | 0x40), hops};
    r.insert(r.end(), tid.begin(), tid.end());
    r.insert(r.end(), dest.begin(), dest.end());
    r.push_back(context);
    r.insert(r.end(), data.begin(), data.end());
    return r;
}

struct AnnOpts {
    uint64_t emitted = 1700000000;
    Bytes app;
    uint8_t hops = 0;
    uint8_t context = 0;
    bool badSig = false;
    Bytes forceDest;  // wrong destination hash, signed correctly
};
static Bytes announce(const Ident& id, const std::string& name, const AnnOpts& o = AnnOpts()) {
    Bytes dest = o.forceDest.empty() ? destHash(id, name) : o.forceDest;
    Bytes blob = rnd(5);
    for (int i = 4; i >= 0; i--) blob.push_back(static_cast<uint8_t>(o.emitted >> (8 * i)));
    Bytes nh = nameHash(name);
    Bytes sig = id.sign(cat({dest, id.pub, nh, blob, o.app}));
    if (o.badSig) sig[10] ^= 1;
    return header1(0x01, o.hops, dest, o.context, cat({id.pub, nh, blob, sig, o.app}));
}

static std::unique_ptr<Transport> make(Bytes* store = nullptr) {
    std::unique_ptr<Transport> t(new Transport());
    auto load = [store](uint8_t k[64]) {
        if (!store || store->size() != 64) return false;
        memcpy(k, store->data(), 64);
        return true;
    };
    auto save = [store](const uint8_t k[64]) {
        if (store) store->assign(k, k + 64);
        return true;
    };
    bool ok = t->begin(load, save);
    CHECK(ok);
    return t;
}

// Everything the core wants sent by now, joined back into packets.
static std::vector<Bytes> drain(Transport& t, uint32_t now, int* frames = nullptr) {
    std::vector<Bytes> out;
    Deframer d;
    Frame f;
    int n = 0;
    while (t.nextFrame(now, &f)) {
        n++;
        if (d.push(f.data, f.len, now) == Deframer::Packet) out.emplace_back(d.packet(), d.packet() + d.length());
    }
    if (frames) *frames = n;
    return out;
}
static void feed(Transport& t, const Bytes& p, uint32_t now) { t.onPacket(p.data(), p.size(), now); }

static Bytes trunc16Raw(const uint8_t* p) { return Bytes(p, p + 16); }

// ---- tests ----

static void testPacket() {
    Bytes dest = rnd(16), tid = rnd(16), data = rnd(40);
    Bytes raw = header2(0x20 | 0x10 | (2 << 2) | 2, 7, tid, dest, 0x0B, data);
    Packet p;
    CHECK(parse(raw.data(), raw.size(), &p));
    CHECK(p.header2 && p.contextFlag && p.transport && p.destType == DestType::Plain && p.type == PacketType::LinkRequest);
    CHECK(p.hops == 7 && p.context == 0x0B && p.dataLen == 40);
    CHECK(memcmp(p.transportId, tid.data(), 16) == 0 && memcmp(p.dest, dest.data(), 16) == 0);
    uint8_t out[600];
    size_t n = build(p, out, sizeof out);
    CHECK(n == raw.size() && memcmp(out, raw.data(), n) == 0);
    CHECK(build(p, out, 20) == 0);

    Bytes r1 = header1(0x00, 0, dest, 0, data);
    CHECK(parse(r1.data(), r1.size(), &p) && !p.header2 && p.dataLen == 40);
    CHECK(!parse(r1.data(), 18, &p));
    Bytes h2short = header2(0, 0, tid, dest, 0, {});
    CHECK(!parse(h2short.data(), 34, &p));
    Bytes ifac = r1;
    ifac[0] |= 0x80;
    CHECK(!parse(ifac.data(), ifac.size(), &p));

    // The hash ignores hops, header type and transport id.
    Bytes a = header1(0x0D, 0, dest, 5, data), b = header2(0x1D, 9, tid, dest, 5, data);
    uint8_t ha[32], hb[32];
    packetHash(a.data(), a.size(), ha);
    packetHash(b.data(), b.size(), hb);
    CHECK(memcmp(ha, hb, 32) == 0);
    Bytes c = a;
    c.back() ^= 1;
    packetHash(c.data(), c.size(), hb);
    CHECK(memcmp(ha, hb, 32) != 0);
}

static void testFraming() {
    Bytes pkt = rnd(400);
    uint8_t f1[255], f2[255];
    size_t n1, n2;
    CHECK(toFrames(pkt.data(), pkt.size(), 0xA7, f1, &n1, f2, &n2) == 2);
    CHECK(n1 == 255 && n2 == 400 - 254 + 1 && f1[0] == 0xA1 && f2[0] == 0xA1);
    Deframer d;
    CHECK(d.push(f1, n1, 0) == Deframer::Waiting);
    CHECK(d.push(f2, n2, 10) == Deframer::Packet);
    CHECK(d.length() == 400 && memcmp(d.packet(), pkt.data(), 400) == 0);
    // Orphan second half, half that times out, half replaced by a whole frame.
    CHECK(d.push(f2, n2, 20) == Deframer::Orphan);
    CHECK(d.push(f1, n1, 30) == Deframer::Waiting);
    CHECK(d.push(f2, n2, 30 + kSplitWaitMs + 1) == Deframer::Orphan);
    Bytes small = rnd(100);
    uint8_t s1[255];
    size_t sn;
    CHECK(toFrames(small.data(), small.size(), 0x30, s1, &sn, f2, &n2) == 1 && sn == 101 && s1[0] == 0x30);
    CHECK(d.push(f1, n1, 100) == Deframer::Waiting);
    CHECK(d.push(s1, sn, 101) == Deframer::Packet && d.length() == 100);
    CHECK(d.droppedHalves() == 4);
    uint8_t school[10] = {0xC5, 1, 2, 3};
    CHECK(d.push(school, sizeof school, 200) == Deframer::Bad);
    CHECK(!isRnsHeader(0xC5));
    CHECK(toFrames(pkt.data(), 509, 0, f1, &n1, f2, &n2) == 0);
}

static void testIdentity() {
    Bytes store;
    auto t1 = make(&store);
    CHECK(store.size() == 64);
    auto t2 = make(&store);
    CHECK(memcmp(t1->id(), t2->id(), 16) == 0);
    Bytes pub(t1->publicKey(), t1->publicKey() + 64);
    Bytes id = trunc16(pub);
    CHECK(memcmp(id.data(), t1->id(), 16) == 0);
    // Public keys follow from the stored private keys the way Reticulum derives them.
    uint8_t xpub[32], edpub[32], edsk[64];
    crypto_scalarmult_base(xpub, store.data());
    crypto_sign_seed_keypair(edpub, edsk, store.data() + 32);
    CHECK(memcmp(xpub, t1->publicKey(), 32) == 0 && memcmp(edpub, t1->publicKey() + 32, 32) == 0);
    auto t3 = make();
    CHECK(memcmp(t3->id(), t1->id(), 16) != 0);
}

static void testAnnounce() {
    auto t = make();
    Ident b;
    Bytes dest = destHash(b, "ictest.echo");
    Bytes ann = announce(b, "ictest.echo", {1700000000, {'h', 'i'}});
    feed(*t, ann, 1000);
    CHECK(t->stats().announcesValid == 1 && t->stats().paths == 1);
    Transport::PathInfo pi;
    CHECK(t->path(dest.data(), &pi) && pi.hops == 1 && memcmp(pi.nextHop, dest.data(), 16) == 0);
    CHECK(drain(*t, 1000).empty());

    // Rebroadcast within 0.5 s: HEADER_2, our transport id, hops 1, same data.
    t->tick(1501);
    auto out = drain(*t, 1501);
    CHECK(out.size() == 1);
    if (out.size() == 1) {
        Packet p, q;
        CHECK(parse(out[0].data(), out[0].size(), &p) && parse(ann.data(), ann.size(), &q));
        CHECK(p.header2 && p.transport && p.type == PacketType::Announce && p.hops == 1 && p.context == 0);
        CHECK(memcmp(p.transportId, t->id(), 16) == 0 && memcmp(p.dest, dest.data(), 16) == 0);
        CHECK(p.dataLen == q.dataLen && memcmp(p.data, q.data, q.dataLen) == 0);
        uint8_t h1[32], h2[32];
        packetHash(out[0].data(), out[0].size(), h1);
        packetHash(ann.data(), ann.size(), h2);
        CHECK(memcmp(h1, h2, 32) == 0);
    }
    // One retry 5.5 s later, then nothing.
    t->tick(4000);
    CHECK(drain(*t, 4000).empty());
    t->tick(7100);
    CHECK(drain(*t, 7100).size() == 1);
    t->tick(20000);
    CHECK(drain(*t, 20000).empty());
    CHECK(t->stats().announcesRelayed == 2);

    // The same announce again: no change.
    feed(*t, ann, 21000);
    CHECK(t->stats().announcesIgnored == 1);
    // Bad signature, hash that does not belong to the key.
    feed(*t, announce(b, "ictest.echo", {1700000100, {}, 0, 0, true}), 22000);
    CHECK(t->stats().dropBadSignature == 1);
    AnnOpts wrong;
    wrong.forceDest = rnd(16);
    feed(*t, announce(b, "ictest.echo", wrong), 22000);
    CHECK(t->stats().dropBadHash == 1);
    // Older (replayed) announce from further away: ignored; a newer one: taken.
    AnnOpts old;
    old.emitted = 1699999000;
    old.hops = 3;
    feed(*t, announce(b, "ictest.echo", old), 23000);
    CHECK(t->stats().announcesIgnored == 2);
    CHECK(t->path(dest.data(), &pi) && pi.hops == 1);
    AnnOpts newer;
    newer.emitted = 1700000500;
    newer.hops = 0;
    feed(*t, announce(b, "ictest.echo", newer), 24000);
    CHECK(t->stats().announcesValid == 4);
    // Same destination hash, other key: refused (needs a hash collision in real life; forced here).
    Ident c;
    AnnOpts clash;
    clash.forceDest = dest;
    clash.emitted = 1700000900;
    feed(*t, announce(c, "ictest.echo", clash), 25000);
    CHECK(t->stats().dropBadHash == 2);  // caught by the hash check first
    // Malformed: too short, PLAIN announce.
    Bytes shortAnn(ann.begin(), ann.begin() + 100);
    feed(*t, shortAnn, 26000);
    Bytes plain = ann;
    plain[0] |= (2 << 2);
    feed(*t, plain, 26000);
    CHECK(t->stats().dropMalformed == 2);

    // Expiry after a week.
    t->tick(24000 + Transport::kPathExpireMs + 1);
    CHECK(!t->path(dest.data(), nullptr) && t->stats().paths == 0);
}

static void testSplitAnnounce() {
    auto t = make();
    Ident b;
    AnnOpts o;
    o.app = rnd(300);  // 448-byte announce: two frames
    Bytes ann = announce(b, "ictest.big", o);
    uint8_t f1[255], f2[255];
    size_t n1, n2;
    CHECK(toFrames(ann.data(), ann.size(), 0x50, f1, &n1, f2, &n2) == 2);
    t->onFrame(f1, n1, -80, 5.0f, 100);
    CHECK(t->stats().announcesValid == 0);
    t->onFrame(f2, n2, -80, 5.0f, 150);
    CHECK(t->stats().announcesValid == 1 && t->stats().framesIn == 2);
    t->tick(700);
    Frame f;
    CHECK(t->queued() == 2);
    CHECK(t->nextFrame(700, &f) && f.firstOfTwo && f.len == 255 && (f.data[0] & 1));
    uint8_t h = f.data[0];
    CHECK(t->nextFrame(700, &f) && !f.firstOfTwo && f.data[0] == h && f.len == ann.size() + 16 - 254 + 1);
    // Too big to rebroadcast with our transport id added: refused.
    AnnOpts huge;
    huge.app = rnd(340);
    Bytes big = announce(b, "ictest.huge", huge);
    feed(*t, big, 800);
    CHECK(t->stats().dropTooBig == 1);
    // Not ours, IFAC, garbage.
    uint8_t school[12] = {0xC5, 0, 1};
    t->onFrame(school, sizeof school, 0, 0, 900);
    CHECK(t->stats().dropNotRns == 1);
    Bytes ifac = header1(0x80, 0, rnd(16), 0, rnd(30));
    feed(*t, ifac, 900);
    CHECK(t->stats().dropIfac == 1);
    for (int i = 0; i < 20000; i++) {
        Bytes g = rnd(1 + randombytes_uniform(255));
        g[0] &= 0xF1;
        t->onFrame(g.data(), g.size(), 0, 0, 1000 + i);
        if (i % 100 == 0) t->tick(1000 + i);
    }
    drain(*t, 30000);
    CHECK(true);  // still here
}

static void testDedupeAndCaps() {
    auto t = make();
    Bytes d = header1(0x00, 0, rnd(16), 0, rnd(20));
    feed(*t, d, 0);
    feed(*t, d, 1);
    CHECK(t->stats().dropDuplicate == 1);
    std::vector<Bytes> many;
    for (int i = 0; i < RNS_HASH_CAP + 50; i++) many.push_back(header1(0x00, 0, rnd(16), 0, rnd(20)));
    for (auto& m : many) feed(*t, m, 10);
    uint32_t before = t->stats().dropDuplicate;
    feed(*t, many.front(), 20);  // forgotten by now
    CHECK(t->stats().dropDuplicate == before);
    feed(*t, many.back(), 20);
    CHECK(t->stats().dropDuplicate == before + 1);

    // Path table cap.
    auto u = make();
    std::vector<Ident> ids(RNS_PATH_CAP + 10);
    for (size_t i = 0; i < ids.size(); i++) feed(*u, announce(ids[i], "ictest.cap"), 100 + i);
    CHECK(u->stats().paths == RNS_PATH_CAP && u->stats().pathsEvicted == 10);
    CHECK(!u->path(destHash(ids[0], "ictest.cap").data(), nullptr));
    CHECK(u->path(destHash(ids.back(), "ictest.cap").data(), nullptr));
    // Output queue cap: never more than RNS_TXQ_CAP packets.
    u->tick(10000);
    CHECK(u->queued() <= RNS_TXQ_CAP);
    CHECK(u->stats().dropQueueFull > 0);
}

static void testTransit() {
    auto t = make();
    Ident b;
    Bytes bDest = destHash(b, "ictest.echo");
    feed(*t, announce(b, "ictest.echo"), 0);
    t->tick(600);
    drain(*t, 600);
    Bytes us(t->id(), t->id() + 16);

    // Data in transport to B: comes out HEADER_1, broadcast, hops 1, same body.
    Bytes payload = rnd(60);
    Bytes in = header2(0x10, 0, us, bDest, 0, payload);
    feed(*t, in, 1000);
    auto out = drain(*t, 1000);
    CHECK(out.size() == 1 && t->stats().packetsForwarded == 1);
    Bytes expect = header1(0x00, 1, bDest, 0, payload);
    CHECK(out.size() == 1 && out[0] == expect);
    // For another transport node: ignored. To an unknown destination: dropped.
    feed(*t, header2(0x10, 0, rnd(16), bDest, 0, rnd(10)), 1001);
    CHECK(t->stats().dropOtherTransport == 1);
    feed(*t, header2(0x10, 0, us, rnd(16), 0, rnd(10)), 1002);
    CHECK(t->stats().dropNoPath == 1);
    // B's proof for it (addressed to the truncated packet hash) goes back.
    uint8_t ph[32];
    packetHash(in.data(), in.size(), ph);
    Bytes proof = header1(0x03, 0, trunc16Raw(ph), 0, cat({Bytes(ph, ph + 32), rnd(64)}));
    feed(*t, proof, 1100);
    out = drain(*t, 1100);
    CHECK(out.size() == 1 && t->stats().proofsForwarded == 1);
    if (out.size() == 1) CHECK(out[0][1] == 1);

    // Link request through us, with MTU signalling: passed on without it.
    Bytes keys = rnd(64), mtu{0x20, 0x01, 0xF4};
    Bytes lr = header2(0x10 | 0x02, 0, us, bDest, 0, cat({keys, mtu}));
    feed(*t, lr, 2000);
    out = drain(*t, 2000);
    CHECK(out.size() == 1 && t->stats().linkRequestsForwarded == 1);
    Bytes lrOut = header1(0x02, 1, bDest, 0, keys);
    CHECK(out.size() == 1 && out[0] == lrOut);
    // Link id = hash of the hashable part without the signalling.
    Bytes hashable = cat({Bytes{0x02}, bDest, Bytes{0}, keys});
    Bytes linkId = trunc16(hashable);
    bool valid = true;
    CHECK(t->hasLink(linkId.data(), &valid) && !valid);
    // Link packet before the proof: dropped.
    feed(*t, header1(0x0C, 0, linkId, 0, rnd(30)), 2100);
    CHECK(t->stats().dropLinkNotReady == 1);
    // Bad proof, then a good one signed by B.
    Bytes peer = rnd(32);
    Bytes sig = b.sign(cat({linkId, peer, b.edpub()}));
    Bytes badSig = sig;
    badSig[3] ^= 1;
    feed(*t, header1(0x0F, 0, linkId, 0xFF, cat({badSig, peer})), 2200);
    CHECK(t->stats().dropBadLinkProof == 1);
    Bytes lp = header1(0x0F, 0, linkId, 0xFF, cat({sig, peer}));
    feed(*t, lp, 2300);
    out = drain(*t, 2300);
    CHECK(out.size() == 1 && t->stats().linkProofsForwarded == 1);
    CHECK(t->hasLink(linkId.data(), &valid) && valid);
    // Link traffic both ways (both one hop from us), once each.
    Bytes ld = header1(0x0C, 0, linkId, 0, rnd(80));
    feed(*t, ld, 2400);
    feed(*t, ld, 2401);
    out = drain(*t, 2401);
    CHECK(out.size() == 1 && t->stats().linkPacketsForwarded == 1);
    if (out.size() == 1) CHECK(out[0][1] == 1);
    // Keepalives are not de-duplicated.
    Bytes ka = header1(0x0C, 0, linkId, 0xFA, Bytes{0xFF});
    feed(*t, ka, 2500);
    feed(*t, ka, 2600);
    CHECK(t->stats().linkPacketsForwarded == 3);
    // Wrong hop count: not passed on.
    feed(*t, header1(0x0C, 3, linkId, 0, rnd(20)), 2700);
    CHECK(t->stats().dropLinkNotReady == 2);
    // A link that goes quiet is dropped after 15 minutes.
    t->tick(2600 + Transport::kLinkTimeoutMs + 1);
    CHECK(!t->hasLink(linkId.data()));
    // An unproven link goes after its proof time.
    Bytes lr2 = header2(0x10 | 0x02, 0, us, bDest, 0, rnd(64));
    feed(*t, lr2, 3000000);
    CHECK(t->stats().links == 1);
    t->tick(3000000 + Transport::kHopTimeoutMs + 6000);
    CHECK(t->stats().links == 0);
}

static Bytes prDest() {
    Bytes nh = nameHash("rnstransport.path.request");
    return trunc16(nh);
}

static void testPathRequests() {
    auto t = make();
    Ident b;
    Bytes bDest = destHash(b, "ictest.echo");
    feed(*t, announce(b, "ictest.echo"), 0);
    t->tick(600);
    t->tick(6200);
    drain(*t, 6200);
    // Known: answered after the 0.4 s grace as a path response.
    Bytes tag = rnd(16), requester = rnd(16);
    Bytes pr = header1(0x08, 0, prDest(), 0, cat({bDest, requester, tag}));
    feed(*t, pr, 10000);
    t->tick(10100);
    CHECK(drain(*t, 10100).empty());
    t->tick(10450);
    auto out = drain(*t, 10450);
    CHECK(out.size() == 1 && t->stats().pathRequestsAnswered == 1);
    if (out.size() == 1) {
        Packet p;
        CHECK(parse(out[0].data(), out[0].size(), &p) && p.type == PacketType::Announce && p.header2);
        CHECK(p.context == ctx::PathResponse && p.hops == 1 && memcmp(p.dest, bDest.data(), 16) == 0);
    }
    t->tick(20000);
    CHECK(drain(*t, 20000).empty());  // sent once
    // Same tag again: ignored. Bad length: dropped. From hops 2: dropped (PLAIN is one hop only).
    feed(*t, pr, 21000);
    CHECK(t->stats().dropDuplicate == 1);
    feed(*t, header1(0x08, 0, prDest(), 0, rnd(20)), 21000);
    CHECK(t->stats().dropPathRequest == 1);
    feed(*t, header1(0x08, 2, prDest(), 0, cat({bDest, requester, rnd(16)})), 21000);
    CHECK(t->stats().dropHops == 1);

    // Unknown destination: passed on with our transport id and the same tag, once per 20 s.
    Ident h;
    Bytes hDest = destHash(h, "ictest.hidden");
    Bytes tag2 = rnd(16);
    feed(*t, header1(0x08, 0, prDest(), 0, cat({hDest, tag2})), 30000);  // legacy form, no transport id
    out = drain(*t, 30000);
    CHECK(out.size() == 1 && t->stats().pathRequestsForwarded == 1);
    if (out.size() == 1) {
        Packet p;
        CHECK(parse(out[0].data(), out[0].size(), &p) && p.dataLen == 64 && p.hops == 0);
        CHECK(memcmp(p.data, hDest.data(), 16) == 0 && memcmp(p.data + 16, t->id(), 16) == 0);
        CHECK(memcmp(p.data + 32, tag2.data(), 16) == 0 && p.data[48] == 0xC1 && p.data[49] == 0xFF);
    }
    feed(*t, header1(0x08, 0, prDest(), 0, cat({hDest, rnd(16), rnd(16)})), 31000);
    CHECK(drain(*t, 31000).empty());
    // The answer (a path response) is rebroadcast as one.
    AnnOpts o;
    o.context = ctx::PathResponse;
    feed(*t, announce(h, "ictest.hidden", o), 32000);
    t->tick(32000);
    out = drain(*t, 32000);
    CHECK(out.size() == 1 && t->stats().pathResponsesOut == 2);
    // A path response nobody asked us for is not rebroadcast.
    Ident k;
    feed(*t, announce(k, "ictest.other", o), 33000);
    t->tick(34000);
    CHECK(drain(*t, 34000).empty() && t->stats().paths == 3);
}

static void testLocalRebroadcast() {
    auto t = make();
    Ident b;
    Bytes ann = announce(b, "ictest.echo");
    feed(*t, ann, 0);
    t->tick(600);
    CHECK(drain(*t, 600).size() == 1);
    // Two other transport nodes rebroadcast it at our hop count: our retry is not needed.
    Packet p;
    parse(ann.data(), ann.size(), &p);
    Bytes body(ann.begin() + 2, ann.end());
    Bytes r1 = header2(0x10 | 0x01, 1, rnd(16), Bytes(p.dest, p.dest + 16), 0, Bytes(p.data, p.data + p.dataLen));
    Bytes r2 = header2(0x10 | 0x01, 1, rnd(16), Bytes(p.dest, p.dest + 16), 0, Bytes(p.data, p.data + p.dataLen));
    feed(*t, r1, 1000);
    CHECK(t->stats().rebroadcastsStopped == 0);
    feed(*t, r2, 1100);
    CHECK(t->stats().rebroadcastsStopped == 1);
    t->tick(7000);
    CHECK(drain(*t, 7000).empty());

    // Heard passed on one hop further before our retry: stopped too.
    auto u = make();
    Ident c;
    Bytes ann2 = announce(c, "ictest.echo");
    parse(ann2.data(), ann2.size(), &p);
    feed(*u, ann2, 0);
    u->tick(600);
    drain(*u, 600);
    feed(*u, header2(0x11, 2, rnd(16), Bytes(p.dest, p.dest + 16), 0, Bytes(p.data, p.data + p.dataLen)), 2000);
    CHECK(u->stats().rebroadcastsStopped == 1);
}

static void testQueueControl() {
    auto t = make();
    Ident b;
    Bytes bDest = destHash(b, "ictest.echo");
    feed(*t, announce(b, "ictest.echo"), 0);
    Bytes us(t->id(), t->id() + 16);
    Ident c;
    feed(*t, announce(c, "ictest.other"), 0);
    t->tick(600);  // two announces queued
    feed(*t, header2(0x10, 0, us, bDest, 0, rnd(30)), 700);
    Frame f;
    CHECK(t->nextFrame(700, &f) && f.kind == FrameKind::Data);  // data goes before announces
    CHECK(t->queued() == 2);
    t->dropQueued();
    CHECK(t->queued() == 0 && t->stats().dropCleared == 2);
    t->tick(7000);
    CHECK(t->queued() == 0);  // the retries were dropped too
    t->hold(true);
    feed(*t, header2(0x10, 0, us, bDest, 0, rnd(30)), 8000);
    CHECK(t->queued() == 0 && t->stats().dropHeld == 1);
    t->hold(false);
    feed(*t, header2(0x10, 0, us, bDest, 0, rnd(30)), 9000);
    CHECK(t->queued() == 1);
    // Not sent within maxWait: dropped.
    t->tick(9000 + 30001);
    CHECK(t->queued() == 0 && t->stats().dropTooLate == 1);
    // notBefore is respected.
    feed(*t, header2(0x10, 0, us, bDest, 0, rnd(30)), 50000);
    CHECK(!t->hasFrame(49999) && t->hasFrame(50000));
}

int main() {
    if (sodium_init() < 0) return 2;
    testPacket();
    testFraming();
    testIdentity();
    testAnnounce();
    testSplitAnnounce();
    testDedupeAndCaps();
    testTransit();
    testPathRequests();
    testLocalRebroadcast();
    testQueueControl();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
