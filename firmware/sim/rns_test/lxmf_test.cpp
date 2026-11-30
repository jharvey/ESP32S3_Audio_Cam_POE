// Host tests for the office's LXMF address (src/core/rns/RnsLxmf.*) and the crypto it needs.
// Two addresses, each on its own Transport, talk over a pretend radio. Exit code 0 = all passed.
#include <sodium.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "rns/RnsCrypto.h"
#include "rns/RnsLxmf.h"
#include "rns/RnsTransport.h"

using namespace ic::rns;

static int failures = 0, checks = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        checks++;                                                        \
        if (!(c)) {                                                      \
            failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                \
    } while (0)

static std::vector<uint8_t> unhex(const char* h) {
    std::vector<uint8_t> b;
    for (size_t i = 0; h[i] && h[i + 1]; i += 2) {
        unsigned v = 0;
        sscanf(h + i, "%2x", &v);
        b.push_back(uint8_t(v));
    }
    return b;
}

static void testCrypto() {
    // AES-256, FIPS 197 appendix C.3 (CBC with a zero IV: the first block is the plain cipher).
    uint8_t key[32], iv[16] = {}, out[64], back[64];
    for (int i = 0; i < 32; i++) key[i] = uint8_t(i);
    const auto pt = unhex("00112233445566778899aabbccddeeff");
    const auto ct = unhex("8ea2b7ca516745bfeafc49904b496089");
    CHECK(crypto::aes256CbcEncrypt(key, iv, pt.data(), 16, out) == 32);
    CHECK(memcmp(out, ct.data(), 16) == 0);
    CHECK(crypto::aes256CbcDecrypt(key, iv, out, 32, back) == 16);
    CHECK(memcmp(back, pt.data(), 16) == 0);
    // Every length round-trips, against libsodium-independent padding rules.
    for (size_t n = 0; n <= 48; n++) {
        uint8_t in[48], enc[64], dec[64], k2[32], iv2[16];
        randombytes_buf(in, sizeof in);
        randombytes_buf(k2, sizeof k2);
        randombytes_buf(iv2, sizeof iv2);
        const size_t e = crypto::aes256CbcEncrypt(k2, iv2, in, n, enc);
        CHECK(e == (n / 16 + 1) * 16);
        CHECK(crypto::aes256CbcDecrypt(k2, iv2, enc, e, dec) == n);
        CHECK(memcmp(in, dec, n) == 0);
        if (n == 20) {
            k2[0] ^= 1;  // another key: the padding is wrong (nearly always) or the text differs
            const size_t d = crypto::aes256CbcDecrypt(k2, iv2, enc, e, dec);
            CHECK(d != n || memcmp(in, dec, n) != 0);
            CHECK(crypto::aes256CbcDecrypt(k2, iv2, enc, e - 1, dec) == 0);
        }
    }
    // HMAC-SHA256, RFC 4231 test case 2.
    uint8_t mac[32];
    crypto::hmacSha256(reinterpret_cast<const uint8_t*>("Jefe"), 4, reinterpret_cast<const uint8_t*>("what do ya want for nothing?"), 28, mac);
    CHECK(memcmp(mac, unhex("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843").data(), 32) == 0);
    // HKDF-SHA256, RFC 5869 test case 3 (no salt, no info).
    uint8_t ikm[22], okm[42];
    memset(ikm, 0x0b, sizeof ikm);
    crypto::hkdf(ikm, sizeof ikm, nullptr, 0, okm, sizeof okm);
    CHECK(memcmp(okm, unhex("8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8").data(), 42) == 0);
    // Sign and check.
    uint8_t seed[32], pub[32], sig[64];
    randombytes_buf(seed, sizeof seed);
    CHECK(crypto::ed25519Public(seed, pub));
    CHECK(crypto::ed25519Sign(seed, ikm, sizeof ikm, sig));
    CHECK(crypto::ed25519Verify(sig, ikm, sizeof ikm, pub));
    sig[5] ^= 1;
    CHECK(!crypto::ed25519Verify(sig, ikm, sizeof ikm, pub));
}

static void testMessage() {
    uint8_t ka[64], kb[64];
    randombytes_buf(ka, sizeof ka);
    randombytes_buf(kb, sizeof kb);
    LxIdentity a, b;
    CHECK(lxmf::identity(ka, &a));
    CHECK(lxmf::identity(kb, &b));
    CHECK(memcmp(a.dest, b.dest, 16) != 0);

    uint8_t body[lxmf::kBodyMax], id[32];
    const std::string text = "LOCKDOWN at 10:32. Red button, room 214.";
    const size_t n = lxmf::pack(a, b.dest, 1795000000.5, "", text, body, sizeof body, id);
    CHECK(n == 16 + 64 + 1 + 9 + 2 + 2 + text.size() + 1);
    lxmf::Message m;
    const uint8_t* sig = nullptr;
    uint8_t signedPart[700];
    size_t sl = 0;
    CHECK(lxmf::unpack(b.dest, body, n, &m, &sig, signedPart, &sl));
    CHECK(m.text == text && m.title.empty() && m.time == 1795000000.5);
    CHECK(memcmp(m.source, a.dest, 16) == 0 && memcmp(m.hash, id, 32) == 0);
    CHECK(crypto::ed25519Verify(sig, signedPart, sl, a.pub + 32));
    // Read as if it had been sent to someone else: the signature does not fit.
    CHECK(lxmf::unpack(a.dest, body, n, &m, &sig, signedPart, &sl));
    CHECK(!crypto::ed25519Verify(sig, signedPart, sl, a.pub + 32));
    // With a stamp as a fifth part (other senders add one): the same message id, the signature still fits.
    uint8_t stamped[lxmf::kBodyMax + 40];
    memcpy(stamped, body, n);
    stamped[80] = 0x95;
    stamped[n] = 0xc4;
    stamped[n + 1] = 32;
    randombytes_buf(stamped + n + 2, 32);
    CHECK(lxmf::unpack(b.dest, stamped, n + 34, &m, &sig, signedPart, &sl));
    CHECK(memcmp(m.hash, id, 32) == 0 && m.text == text);
    CHECK(crypto::ed25519Verify(sig, signedPart, sl, a.pub + 32));
    // Damaged or cut short: refused, never read past the end.
    for (size_t cut = 0; cut < n; cut++) CHECK(!lxmf::unpack(b.dest, body, cut, &m, &sig, signedPart, &sl));
    for (int i = 0; i < 2000; i++) {
        uint8_t junk[200];
        randombytes_buf(junk, sizeof junk);
        const size_t len = 80 + randombytes_uniform(120);
        lxmf::unpack(b.dest, junk, len, &m, &sig, signedPart, &sl);
    }
    CHECK(lxmf::pack(a, b.dest, 1.0, "", std::string(lxmf::kMaxText + 1, 'x'), body, sizeof body, id) == 0);
    CHECK(lxmf::pack(a, b.dest, 1.0, "", std::string(lxmf::kMaxText, 'x'), body, sizeof body, id) > 0);

    // The token: only the receiver reads it, with its own key or with its ratchet key.
    uint8_t token[500], plain[500], ratchetPrv[32], ratchetPub[32];
    randombytes_buf(ratchetPrv, sizeof ratchetPrv);
    crypto::x25519Public(ratchetPrv, ratchetPub);
    const size_t bl = lxmf::pack(a, b.dest, 2.0, "", "hello", body, sizeof body, id);
    size_t tl = lxmf::encrypt(b.pub, b.hash, body, bl, token, sizeof token);
    CHECK(tl == 80 + (bl / 16 + 1) * 16);
    CHECK(lxmf::decrypt(b.prv, b.hash, token, tl, plain, sizeof plain) == bl && memcmp(plain, body, bl) == 0);
    CHECK(lxmf::decrypt(a.prv, b.hash, token, tl, plain, sizeof plain) == 0);
    CHECK(lxmf::decrypt(ratchetPrv, b.hash, token, tl, plain, sizeof plain) == 0);
    token[60] ^= 1;
    CHECK(lxmf::decrypt(b.prv, b.hash, token, tl, plain, sizeof plain) == 0);
    tl = lxmf::encrypt(ratchetPub, b.hash, body, bl, token, sizeof token);
    CHECK(lxmf::decrypt(ratchetPrv, b.hash, token, tl, plain, sizeof plain) == bl);
    CHECK(lxmf::decrypt(b.prv, b.hash, token, tl, plain, sizeof plain) == 0);
    CHECK(lxmf::encrypt(b.pub, b.hash, body, bl, token, 60) == 0);

    // Announce data: the parts are where a receiver looks for them, and the name comes back out.
    uint8_t ann[300];
    const size_t al = lxmf::announce(a, ratchetPub, "School office", 1795000000, ann, sizeof ann);
    lxmf::AnnounceParts parts;
    CHECK(al > 0 && lxmf::split(ann, al, true, &parts));
    CHECK(memcmp(parts.pub, a.pub, 64) == 0 && memcmp(parts.ratchet, ratchetPub, 32) == 0);
    CHECK(lxmf::displayName(parts.app, parts.appLen) == "School office");
    CHECK(lxmf::displayName(reinterpret_cast<const uint8_t*>("Old style"), 9) == "Old style");
}

struct Node {
    std::unique_ptr<Transport> t{new Transport()};
    LxmfEndpoint ep;
    std::vector<LxmfEndpoint::Event> ev;
    bool start(const char* name) {
        uint8_t key[64], ratchet[32];
        randombytes_buf(key, sizeof key);
        randombytes_buf(ratchet, sizeof ratchet);
        if (!t->begin(nullptr, nullptr)) return false;
        return ep.begin(t.get(), key, ratchet, name, [this](const LxmfEndpoint::Event& e) { ev.push_back(e); });
    }
    int count(LxmfEndpoint::Event::Kind k) const {
        int n = 0;
        for (const auto& e : ev) n += e.kind == k;
        return n;
    }
};

struct Air {
    bool aToB = true, bToA = true;
    int dropProofsFromB = 0;  // this many proofs from B are lost
    uint32_t framesA = 0, framesB = 0;
};

static void run(Node& a, Node& b, Air& air, uint32_t& now, uint32_t ms) {
    for (const uint32_t end = now + ms; now < end; now += 100) {
        a.t->tick(now);
        b.t->tick(now);
        a.ep.tick(now);
        b.ep.tick(now);
        Frame f;
        while (a.t->nextFrame(now, &f)) {
            air.framesA++;
            if (air.aToB) b.t->onFrame(f.data, f.len, -80, 6.0f, now);
        }
        while (b.t->nextFrame(now, &f)) {
            air.framesB++;
            const bool proof = f.len > 1 && (f.data[1] & 3) == 3;
            if (proof && air.dropProofsFromB > 0) {
                air.dropProofsFromB--;
                continue;
            }
            if (air.bToA) a.t->onFrame(f.data, f.len, -80, 6.0f, now);
        }
    }
}

static void testEndpoints() {
    Node a, b;
    Air air;
    uint32_t now = 1000;
    CHECK(a.start("School office"));
    CHECK(b.start("Robin"));
    // No clock: nothing is announced.
    run(a, b, air, now, 5000);
    CHECK(air.framesA == 0 && air.framesB == 0);
    CHECK(!a.ep.known(b.ep.address()));
    a.ep.setClock(1795000000);
    b.ep.setClock(1795000000);
    run(a, b, air, now, 5000);
    std::string name;
    CHECK(a.ep.known(b.ep.address(), &name) && name == "Robin");
    CHECK(b.ep.known(a.ep.address(), &name) && name == "School office");
    // Its own announce, passed on by the other side, is not passed on again.
    CHECK(a.t->stats().announcesRelayed <= 1 && b.t->stats().announcesRelayed <= 1);

    // A message, proved and delivered once.
    const uint32_t id = a.ep.send(b.ep.address(), "Lunch is 10 minutes late today.", false, now);
    CHECK(id != 0);
    run(a, b, air, now, 5000);
    CHECK(b.count(LxmfEndpoint::Event::Message) == 1);
    CHECK(!b.ev.empty() && b.ev.back().text == "Lunch is 10 minutes late today." && b.ev.back().verified && b.ev.back().name == "School office");
    CHECK(!b.ev.empty() && memcmp(b.ev.back().peer, a.ep.address(), 16) == 0);
    CHECK(a.count(LxmfEndpoint::Event::Delivered) == 1 && !a.ev.empty() && a.ev.back().id == id);
    CHECK(a.ep.pending() == 0);

    // And back.
    b.ep.send(a.ep.address(), "Thanks.", false, now);
    run(a, b, air, now, 5000);
    CHECK(a.count(LxmfEndpoint::Event::Message) == 1 && a.ev.back().text == "Thanks." && a.ev.back().verified);
    CHECK(b.count(LxmfEndpoint::Event::Delivered) == 1);

    // The proof is lost: the message is sent again, shown once, and then counted as delivered.
    air.dropProofsFromB = 1;
    a.ep.send(b.ep.address(), "Second message.", false, now);
    run(a, b, air, now, 20000);
    CHECK(b.count(LxmfEndpoint::Event::Message) == 2 && a.count(LxmfEndpoint::Event::Delivered) == 1);
    run(a, b, air, now, 30000);
    CHECK(b.count(LxmfEndpoint::Event::Message) == 2 && b.ep.stats().repeats == 1);
    CHECK(a.count(LxmfEndpoint::Event::Delivered) == 2);

    // Out of range: three tries, then reported as failed.
    air.aToB = false;
    const uint32_t lost = a.ep.send(b.ep.address(), "Nobody hears this.", false, now);
    const uint32_t sentBefore = a.ep.stats().sent;
    run(a, b, air, now, 200000);
    CHECK(a.ep.stats().sent == sentBefore + 3);
    CHECK(a.count(LxmfEndpoint::Event::Failed) == 1 && a.ev.back().id == lost);
    CHECK(b.count(LxmfEndpoint::Event::Message) == 2);
    air.aToB = true;

    // An address never heard: a path request goes out, then it is given up.
    uint8_t nobody[16];
    randombytes_buf(nobody, sizeof nobody);
    a.ep.send(nobody, "Anyone?", false, now);
    run(a, b, air, now, 60000);
    CHECK(a.ep.stats().pathRequests >= 2 && a.ep.pending() == 1);
    run(a, b, air, now, 10 * 60000);
    CHECK(a.count(LxmfEndpoint::Event::Failed) == 2 && a.ep.pending() == 0);

    // An emergency: relaying is held, the office's own messages still go, alarms before the rest.
    a.t->hold(true);
    a.t->dropQueued();
    a.ep.send(b.ep.address(), "ordinary", false, now);
    a.ep.send(b.ep.address(), "LOCKDOWN", true, now);
    run(a, b, air, now, 10000);
    CHECK(b.count(LxmfEndpoint::Event::Message) == 4);
    CHECK(b.ev.size() >= 2 && b.ev[b.ev.size() - 2].text == "LOCKDOWN" && b.ev.back().text == "ordinary");
    a.t->hold(false);

    // A full queue: an alarm still gets in, an ordinary message does not.
    air.aToB = false;
    for (size_t i = 0; i < LxmfEndpoint::kQueue; i++) CHECK(a.ep.send(b.ep.address(), "fill", false, now) != 0);
    CHECK(a.ep.send(b.ep.address(), "one more", false, now) == 0);
    const int failedBefore = a.count(LxmfEndpoint::Event::Failed);
    CHECK(a.ep.send(b.ep.address(), "EVACUATE", true, now) != 0);
    CHECK(a.count(LxmfEndpoint::Event::Failed) == failedBefore + 1);
    air.aToB = true;

    // Someone asks for the path to us: we announce again (not more than once in 30 s).
    const uint32_t ann = a.ep.stats().announces;
    a.ep.announceSoon(now);
    a.ep.announceSoon(now);
    run(a, b, air, now, 40000);
    CHECK(a.ep.stats().announces == ann + 1);

    // A message forged in another sender's name is dropped.
    Node c;
    CHECK(c.start("Mallory"));
    c.ep.setClock(1795000000);
    Air air2;
    uint32_t now2 = now;
    b.ep.announceSoon(now2);
    run(c, b, air2, now2, 5000);  // B and C know each other
    // C packs a message that claims to come from A.
    uint8_t ka[64];
    randombytes_buf(ka, sizeof ka);
    LxIdentity fake;
    lxmf::identity(ka, &fake);
    memcpy(fake.dest, a.ep.address(), 16);  // A's address, C's own key
    uint8_t body[lxmf::kBodyMax], mid[32], token[500];
    const size_t bl = lxmf::pack(fake, b.ep.address(), 1795000100.0, "", "ALL CLEAR", body, sizeof body, mid);
    const uint8_t* annData = nullptr;
    size_t annLen = 0;
    bool ratchet = false;
    lxmf::AnnounceParts parts;
    CHECK(c.t->announceOf(b.ep.address(), &annData, &annLen, &ratchet) && lxmf::split(annData, annLen, ratchet, &parts));
    uint8_t idHash[16];
    truncatedHash(parts.pub, 64, idHash);
    const size_t tl = lxmf::encrypt(parts.ratchet, idHash, body, bl, token, sizeof token);
    Packet p;
    p.type = PacketType::Data;
    p.destType = DestType::Single;
    memcpy(p.dest, b.ep.address(), 16);
    p.data = token;
    p.dataLen = tl;
    const int before = b.count(LxmfEndpoint::Event::Message);
    const uint32_t badBefore = b.ep.stats().badSignature;
    CHECK(c.t->sendOwn(p, FrameKind::Data, now2));
    run(c, b, air2, now2, 3000);
    CHECK(b.count(LxmfEndpoint::Event::Message) == before);
    CHECK(b.ep.stats().badSignature == badBefore + 1);
}

int main() {
    if (sodium_init() < 0) return 2;
    testCrypto();
    testMessage();
    testEndpoints();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
