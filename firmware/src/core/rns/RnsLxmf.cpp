// LXMF messages for one local address. See RnsLxmf.h.
#include "RnsLxmf.h"

#include <cstring>

#include "RnsCrypto.h"

namespace ic {
namespace rns {

namespace {

bool due(uint32_t now, uint32_t t) { return static_cast<int32_t>(now - t) >= 0; }

constexpr char kAspect[] = "lxmf.delivery";

void nameHash(uint8_t out[kNameHashLen]) {
    uint8_t full[kFullHashLen];
    crypto::sha256(reinterpret_cast<const uint8_t*>(kAspect), sizeof kAspect - 1, full);
    memcpy(out, full, kNameHashLen);
}

// ---- just enough msgpack ----

uint32_t be(const uint8_t* p, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++) v = (v << 8) | p[i];
    return v;
}

// The position after the value at pos, 0 = damaged.
size_t skip(const uint8_t* b, size_t pos, size_t end, int depth) {
    if (pos >= end || depth > 8) return 0;
    const uint8_t c = b[pos];
    size_t head = 1, body = 0, items = 0;
    auto need = [&](size_t n) { return pos + n <= end; };
    if (c <= 0x7f || c >= 0xe0 || c == 0xc0 || c == 0xc2 || c == 0xc3) {
    } else if (c >= 0x80 && c <= 0x8f) {
        items = size_t(c & 0x0f) * 2;
    } else if (c >= 0x90 && c <= 0x9f) {
        items = c & 0x0f;
    } else if (c >= 0xa0 && c <= 0xbf) {
        body = c & 0x1f;
    } else {
        switch (c) {
            case 0xc4: case 0xd9: head = 2; if (!need(2)) return 0; body = b[pos + 1]; break;
            case 0xc5: case 0xda: head = 3; if (!need(3)) return 0; body = be(b + pos + 1, 2); break;
            case 0xc6: case 0xdb: head = 5; if (!need(5)) return 0; body = be(b + pos + 1, 4); break;
            case 0xc7: head = 3; if (!need(3)) return 0; body = b[pos + 1]; break;
            case 0xc8: head = 4; if (!need(4)) return 0; body = be(b + pos + 1, 2); break;
            case 0xc9: head = 6; if (!need(6)) return 0; body = be(b + pos + 1, 4); break;
            case 0xca: case 0xce: case 0xd2: head = 5; break;
            case 0xcb: case 0xcf: case 0xd3: head = 9; break;
            case 0xcc: case 0xd0: head = 2; break;
            case 0xcd: case 0xd1: head = 3; break;
            case 0xd4: head = 3; break;
            case 0xd5: head = 4; break;
            case 0xd6: head = 6; break;
            case 0xd7: head = 10; break;
            case 0xd8: head = 18; break;
            case 0xdc: head = 3; if (!need(3)) return 0; items = be(b + pos + 1, 2); break;
            case 0xdd: head = 5; if (!need(5)) return 0; items = be(b + pos + 1, 4); break;
            case 0xde: head = 3; if (!need(3)) return 0; items = size_t(be(b + pos + 1, 2)) * 2; break;
            case 0xdf: head = 5; if (!need(5)) return 0; items = size_t(be(b + pos + 1, 4)) * 2; break;
            default: return 0;  // 0xc1 is never used
        }
    }
    if (body > end || pos + head + body > end) return 0;
    pos += head + body;
    if (items > end) return 0;  // each item is at least a byte
    for (size_t i = 0; i < items; i++) {
        pos = skip(b, pos, end, depth + 1);
        if (!pos) return 0;
    }
    return pos;
}

// A bin or str value: where its bytes are. False = something else.
bool bytesAt(const uint8_t* b, size_t pos, size_t end, const uint8_t** data, size_t* len) {
    if (pos >= end) return false;
    const uint8_t c = b[pos];
    size_t head, n;
    if (c >= 0xa0 && c <= 0xbf) {
        head = 1;
        n = c & 0x1f;
    } else if ((c == 0xc4 || c == 0xd9) && pos + 2 <= end) {
        head = 2;
        n = b[pos + 1];
    } else if ((c == 0xc5 || c == 0xda) && pos + 3 <= end) {
        head = 3;
        n = be(b + pos + 1, 2);
    } else {
        return false;
    }
    if (pos + head + n > end) return false;
    *data = b + pos + head;
    *len = n;
    return true;
}

bool numberAt(const uint8_t* b, size_t pos, size_t end, double* out) {
    if (pos >= end) return false;
    const uint8_t c = b[pos];
    if (c <= 0x7f) {
        *out = c;
        return true;
    }
    if (c == 0xcb && pos + 9 <= end) {
        uint64_t v = 0;
        for (int i = 0; i < 8; i++) v = (v << 8) | b[pos + 1 + i];
        double d;
        memcpy(&d, &v, sizeof d);
        *out = d;
        return true;
    }
    if (c == 0xca && pos + 5 <= end) {
        uint32_t v = be(b + pos + 1, 4);
        float f;
        memcpy(&f, &v, sizeof f);
        *out = f;
        return true;
    }
    if ((c == 0xce || c == 0xd2) && pos + 5 <= end) {
        *out = be(b + pos + 1, 4);
        return true;
    }
    if ((c == 0xcf || c == 0xd3) && pos + 9 <= end) {
        uint64_t v = 0;
        for (int i = 0; i < 8; i++) v = (v << 8) | b[pos + 1 + i];
        *out = double(v);
        return true;
    }
    return false;
}

size_t putBin(uint8_t* out, const std::string& s) {
    size_t n = 0;
    if (s.size() < 256) {
        out[n++] = 0xc4;
        out[n++] = uint8_t(s.size());
    } else {
        out[n++] = 0xc5;
        out[n++] = uint8_t(s.size() >> 8);
        out[n++] = uint8_t(s.size());
    }
    memcpy(out + n, s.data(), s.size());
    return n + s.size();
}

}  // namespace

namespace lxmf {

void address(const uint8_t idHash[kHashLen], uint8_t dest[kHashLen]) {
    uint8_t mat[kNameHashLen + kHashLen];
    nameHash(mat);
    memcpy(mat + kNameHashLen, idHash, kHashLen);
    truncatedHash(mat, sizeof mat, dest);
}

bool identity(const uint8_t key[64], LxIdentity* id) {
    if (!crypto::available() || !crypto::init()) return false;
    memcpy(id->prv, key, 64);
    if (!crypto::x25519Public(key, id->pub) || !crypto::ed25519Public(key + 32, id->pub + 32)) return false;
    truncatedHash(id->pub, kPubKeyLen, id->hash);
    address(id->hash, id->dest);
    return true;
}

size_t encrypt(const uint8_t toKey[32], const uint8_t toIdHash[kHashLen], const uint8_t* plain, size_t len, uint8_t* out, size_t max) {
    const size_t ct = (len / 16 + 1) * 16, total = 32 + 16 + ct + 32;
    if (total > max) return 0;
    uint8_t eph[32], shared[32], key[64];
    crypto::randomBytes(eph, sizeof eph);
    bool ok = crypto::x25519Public(eph, out) && crypto::x25519(eph, toKey, shared);
    crypto::wipe(eph, sizeof eph);
    if (!ok) return 0;
    crypto::hkdf(shared, sizeof shared, toIdHash, kHashLen, key, sizeof key);  // signing key, then encryption key
    crypto::wipe(shared, sizeof shared);
    uint8_t* iv = out + 32;
    crypto::randomBytes(iv, 16);
    crypto::aes256CbcEncrypt(key + 32, iv, plain, len, iv + 16);
    crypto::hmacSha256(key, 32, iv, 16 + ct, iv + 16 + ct);
    crypto::wipe(key, sizeof key);
    return total;
}

size_t decrypt(const uint8_t prv[32], const uint8_t idHash[kHashLen], const uint8_t* token, size_t len, uint8_t* out, size_t max) {
    if (len < 32 + 16 + 16 + 32 || (len - 80) % 16) return 0;
    const size_t ct = len - 80;
    if (ct > max) return 0;
    uint8_t shared[32], key[64], mac[32];
    if (!crypto::x25519(prv, token, shared)) return 0;
    crypto::hkdf(shared, sizeof shared, idHash, kHashLen, key, sizeof key);
    crypto::wipe(shared, sizeof shared);
    crypto::hmacSha256(key, 32, token + 32, 16 + ct, mac);
    size_t n = 0;
    if (crypto::equal(mac, token + len - 32, 32)) n = crypto::aes256CbcDecrypt(key + 32, token + 32, token + 48, ct, out);
    crypto::wipe(key, sizeof key);
    return n;
}

size_t pack(const LxIdentity& from, const uint8_t to[kHashLen], double time, const std::string& title, const std::string& text, uint8_t* out,
            size_t max, uint8_t msgHash[kFullHashLen]) {
    if (text.size() > kMaxText || title.size() > 255) return 0;
    const size_t payloadMax = 1 + 9 + 3 + title.size() + 3 + text.size() + 1;
    if (2 * kHashLen + kSigLen + payloadMax > kBodyMax + kHashLen || kHashLen + kSigLen + payloadMax > max) return 0;
    // What is hashed and signed: destination | source | payload.
    uint8_t buf[2 * kHashLen + kBodyMax + kFullHashLen];
    memcpy(buf, to, kHashLen);
    memcpy(buf + kHashLen, from.dest, kHashLen);
    uint8_t* pl = buf + 2 * kHashLen;
    size_t n = 0;
    pl[n++] = 0x94;  // [time, title, text, fields]
    pl[n++] = 0xcb;
    uint64_t bits;
    memcpy(&bits, &time, sizeof bits);
    for (int i = 7; i >= 0; i--) pl[n++] = uint8_t(bits >> (8 * i));
    n += putBin(pl + n, title);
    n += putBin(pl + n, text);
    pl[n++] = 0x80;  // no fields
    const size_t hashed = 2 * kHashLen + n;
    crypto::sha256(buf, hashed, msgHash);
    memcpy(buf + hashed, msgHash, kFullHashLen);
    uint8_t sig[kSigLen];
    if (!crypto::ed25519Sign(from.prv + 32, buf, hashed + kFullHashLen, sig)) return 0;
    memcpy(out, from.dest, kHashLen);
    memcpy(out + kHashLen, sig, kSigLen);
    memcpy(out + kHashLen + kSigLen, pl, n);
    return kHashLen + kSigLen + n;
}

bool unpack(const uint8_t to[kHashLen], const uint8_t* body, size_t len, Message* m, const uint8_t** sig, uint8_t* signedPart, size_t* signedLen) {
    const size_t head = kHashLen + kSigLen;
    if (len < head + 5 || len > kBodyMax + 96) return false;  // room for a stamp after the four parts
    const uint8_t* pl = body + head;
    const size_t n = len - head;
    size_t count, pos;
    if (pl[0] >= 0x90 && pl[0] <= 0x9f) {
        count = pl[0] & 0x0f;
        pos = 1;
    } else if (pl[0] == 0xdc && n >= 3) {
        count = be(pl + 1, 2);
        pos = 3;
    } else {
        return false;
    }
    if (count < 4) return false;
    const size_t first = pos;
    const uint8_t *t = nullptr, *c = nullptr;
    size_t tl = 0, cl = 0;
    if (!numberAt(pl, pos, n, &m->time)) return false;
    if (!(pos = skip(pl, pos, n, 0))) return false;
    if (!bytesAt(pl, pos, n, &t, &tl)) return false;
    if (!(pos = skip(pl, pos, n, 0))) return false;
    if (!bytesAt(pl, pos, n, &c, &cl)) return false;
    if (!(pos = skip(pl, pos, n, 0))) return false;
    if (!(pos = skip(pl, pos, n, 0))) return false;  // fields
    const size_t four = pos;
    for (size_t i = 4; i < count; i++)  // a stamp, or whatever a later version adds: not part of the message id
        if (!(pos = skip(pl, pos, n, 0))) return false;
    if (pos != n) return false;
    if (four - first > kBodyMax) return false;
    memcpy(m->source, body, kHashLen);
    m->title.assign(reinterpret_cast<const char*>(t), tl);
    m->text.assign(reinterpret_cast<const char*>(c), cl);
    // destination | source | the four parts as a list of four | hash of all that.
    size_t s = 0;
    memcpy(signedPart, to, kHashLen);
    s += kHashLen;
    memcpy(signedPart + s, body, kHashLen);
    s += kHashLen;
    if (count == 4) {
        memcpy(signedPart + s, pl, four);
        s += four;
    } else {
        signedPart[s++] = 0x94;
        memcpy(signedPart + s, pl + first, four - first);
        s += four - first;
    }
    crypto::sha256(signedPart, s, m->hash);
    memcpy(signedPart + s, m->hash, kFullHashLen);
    *signedLen = s + kFullHashLen;
    *sig = body + kHashLen;
    return true;
}

size_t announce(const LxIdentity& id, const uint8_t ratchetPub[32], const std::string& name, uint64_t emitS, uint8_t* out, size_t max) {
    const std::string nm = name.substr(0, 48);
    uint8_t app[3 + 48 + 1];
    size_t al = 0;
    app[al++] = 0x92;  // [display name, stamp cost]
    al += putBin(app + al, nm);
    app[al++] = 0xc0;  // no stamp wanted
    const size_t headLen = kPubKeyLen + kNameHashLen + kRandomLen + kRatchetLen;
    if (headLen + kSigLen + al > max) return 0;
    uint8_t msg[kHashLen + kPubKeyLen + kNameHashLen + kRandomLen + kRatchetLen + sizeof app];
    size_t n = 0;
    memcpy(msg, id.dest, kHashLen);
    n += kHashLen;
    memcpy(msg + n, id.pub, kPubKeyLen);
    n += kPubKeyLen;
    nameHash(msg + n);
    n += kNameHashLen;
    crypto::randomBytes(msg + n, 5);
    for (int i = 0; i < 5; i++) msg[n + 5 + i] = uint8_t(emitS >> (8 * (4 - i)));
    n += kRandomLen;
    memcpy(msg + n, ratchetPub, kRatchetLen);
    n += kRatchetLen;
    memcpy(msg + n, app, al);
    n += al;
    uint8_t sig[kSigLen];
    if (!crypto::ed25519Sign(id.prv + 32, msg, n, sig)) return 0;
    memcpy(out, msg + kHashLen, headLen);
    memcpy(out + headLen, sig, kSigLen);
    memcpy(out + headLen + kSigLen, app, al);
    return headLen + kSigLen + al;
}

std::string displayName(const uint8_t* app, size_t len) {
    if (!app || !len) return "";
    const uint8_t* d = nullptr;
    size_t n = 0;
    if ((app[0] >= 0x90 && app[0] <= 0x9f) || app[0] == 0xdc) {  // [name, stamp cost, ...]
        const size_t pos = app[0] == 0xdc ? 3 : 1;
        if (!bytesAt(app, pos, len, &d, &n)) return "";
    } else {  // older versions: the name alone
        d = app;
        n = len;
    }
    std::string s;
    for (size_t i = 0; i < n && s.size() < 48; i++)
        if (d[i] >= 0x20 && d[i] != 0x7f) s += char(d[i]);
    return s;
}

bool split(const uint8_t* ann, size_t len, bool hasRatchet, AnnounceParts* out) {
    const size_t head = kPubKeyLen + kNameHashLen + kRandomLen + (hasRatchet ? kRatchetLen : 0);
    if (!ann || len < head + kSigLen) return false;
    out->pub = ann;
    out->ratchet = hasRatchet ? ann + kPubKeyLen + kNameHashLen + kRandomLen : nullptr;
    out->app = ann + head + kSigLen;
    out->appLen = len - head - kSigLen;
    return true;
}

}  // namespace lxmf

// ---- the endpoint ----

bool LxmfEndpoint::begin(Transport* t, const uint8_t key[64], const uint8_t ratchetPrv[32], const std::string& name, EventFn fn) {
    end();
    if (!t || !t->ready() || !lxmf::identity(key, &id_)) return false;
    memcpy(ratchetPrv_, ratchetPrv, 32);
    if (!crypto::x25519Public(ratchetPrv_, ratchetPub_)) return false;
    name_ = name;
    fn_ = fn;
    t_ = t;
    annDue_ = true;  // as soon as the clock is known
    annDueMs_ = 0;
    announced_ = false;
    t_->setLocal(
        id_.dest, [this](const Packet& p, const uint8_t* hash, uint32_t now) { onData(p, hash, now); },
        [this](const uint8_t* dest, const uint8_t* data, size_t len, uint32_t now) { onProof(dest, data, len, now); },
        [this](uint32_t now) { announceSoon(now); });
    return true;
}

void LxmfEndpoint::end() {
    if (t_) t_->clearLocal();
    t_ = nullptr;
    for (Out& o : out_) o.used = false;
    crypto::wipe(id_.prv, sizeof id_.prv);
    crypto::wipe(ratchetPrv_, sizeof ratchetPrv_);
}

void LxmfEndpoint::setName(const std::string& name) {
    if (name == name_) return;
    name_ = name;
    annDue_ = true;
}

uint32_t LxmfEndpoint::send(const uint8_t to[kHashLen], const std::string& text, bool urgent, uint32_t nowMs) {
    if (!t_ || text.empty() || text.size() > lxmf::kMaxText) return 0;
    Out* slot = nullptr;
    for (Out& o : out_)
        if (!o.used) {
            slot = &o;
            break;
        }
    if (!slot && urgent) {  // an alarm pushes out the newest message that is not one
        for (Out& o : out_)
            if (!o.urgent && (!slot || static_cast<int32_t>(o.seq - slot->seq) > 0)) slot = &o;
        if (slot) finish(*slot, false, "dropped: an alarm needed its place in the queue");
    }
    if (!slot) return 0;
    *slot = Out();
    slot->used = true;
    slot->urgent = urgent;
    slot->id = nextId_++;
    if (!nextId_) nextId_ = 1;
    slot->seq = seq_++;
    slot->createdMs = slot->nextMs = nowMs;
    memcpy(slot->to, to, kHashLen);
    slot->text = text;
    st_.queued++;
    return slot->id;
}

void LxmfEndpoint::announceSoon(uint32_t nowMs) {
    if (annDue_) return;
    annDue_ = true;
    annDueMs_ = announced_ && !due(nowMs, lastAnnMs_ + kAnnounceGapMs) ? lastAnnMs_ + kAnnounceGapMs : nowMs;
}

size_t LxmfEndpoint::pending() const {
    size_t n = 0;
    for (const Out& o : out_) n += o.used;
    return n;
}

bool LxmfEndpoint::known(const uint8_t dest[kHashLen], std::string* name) const {
    const uint8_t* ann = nullptr;
    size_t len = 0;
    bool ratchet = false;
    lxmf::AnnounceParts parts;
    if (!t_ || !t_->announceOf(dest, &ann, &len, &ratchet) || !lxmf::split(ann, len, ratchet, &parts)) return false;
    if (name) *name = lxmf::displayName(parts.app, parts.appLen);
    return true;
}

void LxmfEndpoint::sendAnnounce(uint32_t now) {
    uint64_t emit = uint64_t(utc_);
    if (emit <= lastEmit_) emit = lastEmit_ + 1;  // never older than the last one, or it would be ignored
    uint8_t data[kMtu];
    const size_t n = lxmf::announce(id_, ratchetPub_, name_, emit, data, sizeof data - kHeader2Len);
    if (!n) return;
    Packet p;
    p.type = PacketType::Announce;
    p.destType = DestType::Single;
    p.contextFlag = true;  // a ratchet key follows the blob
    memcpy(p.dest, id_.dest, kHashLen);
    p.data = data;
    p.dataLen = n;
    if (!t_->sendOwn(p, FrameKind::Announce, now)) return;
    lastEmit_ = emit;
    lastAnnMs_ = now;
    announced_ = true;
    annDue_ = false;
    st_.announces++;
}

void LxmfEndpoint::finish(Out& o, bool delivered, const char* why) {
    Event e;
    e.kind = delivered ? Event::Delivered : Event::Failed;
    memcpy(e.peer, o.to, kHashLen);
    e.id = o.id;
    e.text = delivered ? "" : why;
    known(o.to, &e.name);
    o.used = false;
    if (delivered)
        st_.delivered++;
    else
        st_.failed++;
    if (fn_) fn_(e);
}

void LxmfEndpoint::trySend(Out& o, uint32_t now) {
    const uint8_t* ann = nullptr;
    size_t annLen = 0;
    bool ratchet = false;
    lxmf::AnnounceParts parts;
    if (!t_->announceOf(o.to, &ann, &annLen, &ratchet) || !lxmf::split(ann, annLen, ratchet, &parts)) {
        if (due(now, o.createdMs + kNoPathMs)) {
            finish(o, false, "this address was never heard on the air (it has to announce itself in range once)");
            return;
        }
        if ((!o.asked || due(now, o.askedMs + kPathAskMs)) && t_->requestPath(o.to, now)) {
            o.asked = true;
            o.askedMs = now;
            st_.pathRequests++;
        }
        o.nextMs = now + 2000;
        return;
    }
    if (o.waiting && o.tries >= kTries) {
        finish(o, false, "no answer after 3 tries (out of range or switched off)");
        return;
    }
    if (t_->ownQueued() > 0 || !utc_) {  // one at a time, so the radio can pace them
        o.nextMs = now + 300;
        return;
    }
    if (!o.packed) {
        uint8_t id[kFullHashLen];
        o.bodyLen = lxmf::pack(id_, o.to, double(utc_), "", o.text, o.body, sizeof o.body, id);
        if (!o.bodyLen) {
            finish(o, false, "the text is too long");
            return;
        }
        o.packed = true;
    }
    uint8_t idHash[kHashLen], token[kMtu];
    truncatedHash(parts.pub, kPubKeyLen, idHash);
    const size_t n = lxmf::encrypt(parts.ratchet ? parts.ratchet : parts.pub, idHash, o.body, o.bodyLen, token, sizeof token - kHeader2Len);
    Packet p;
    p.type = PacketType::Data;
    p.destType = DestType::Single;
    memcpy(p.dest, o.to, kHashLen);
    p.data = token;
    p.dataLen = n;
    if (!n || !t_->sendOwn(p, FrameKind::Data, now, o.packetHash)) {
        o.nextMs = now + 2000;
        return;
    }
    o.tries++;
    o.waiting = true;
    o.nextMs = now + kRetryMs * o.tries;
    st_.sent++;
}

void LxmfEndpoint::tick(uint32_t now) {
    if (!t_) return;
    if (!annDue_ && announced_ && due(now, lastAnnMs_ + kAnnounceEveryMs)) {
        annDue_ = true;
        annDueMs_ = now;
    }
    if (annDue_ && utc_ && (!announced_ || due(now, annDueMs_))) sendAnnounce(now);
    // Alarms first, then in the order they were queued.
    for (int pass = 0; pass < 2; pass++) {
        for (;;) {
            Out* next = nullptr;
            for (Out& o : out_)
                if (o.used && o.urgent == (pass == 0) && due(now, o.nextMs) && (!next || static_cast<int32_t>(o.seq - next->seq) < 0)) next = &o;
            if (!next) break;
            const uint32_t was = next->nextMs;
            trySend(*next, now);
            if (next->used && next->nextMs == was) next->nextMs = now + 300;  // never spin on one message
        }
    }
}

void LxmfEndpoint::onProof(const uint8_t* dest, const uint8_t* data, size_t len, uint32_t) {
    for (Out& o : out_) {
        if (!o.used || !o.waiting || memcmp(o.packetHash, dest, kHashLen) != 0) continue;
        const uint8_t* sig = nullptr;
        if (len == kSigLen)
            sig = data;  // the signature alone
        else if (len == kFullHashLen + kSigLen && crypto::equal(data, o.packetHash, kFullHashLen))
            sig = data + kFullHashLen;  // the packet hash, then the signature
        const uint8_t* ann = nullptr;
        size_t annLen = 0;
        bool ratchet = false;
        lxmf::AnnounceParts parts;
        if (!sig || !t_->announceOf(o.to, &ann, &annLen, &ratchet) || !lxmf::split(ann, annLen, ratchet, &parts)) return;
        if (!crypto::ed25519Verify(sig, o.packetHash, kFullHashLen, parts.pub + 32)) return;
        finish(o, true, "");
        return;
    }
}

void LxmfEndpoint::onData(const Packet& p, const uint8_t* hash, uint32_t now) {
    uint8_t plain[kMtu];
    size_t n = lxmf::decrypt(ratchetPrv_, id_.hash, p.data, p.dataLen, plain, sizeof plain);
    if (!n) n = lxmf::decrypt(id_.prv, id_.hash, p.data, p.dataLen, plain, sizeof plain);
    if (!n) {
        st_.undecryptable++;
        return;
    }
    lxmf::Message m;
    const uint8_t* sig = nullptr;
    uint8_t signedPart[2 * kHashLen + kMtu + kFullHashLen];
    size_t signedLen = 0;
    if (!lxmf::unpack(id_.dest, plain, n, &m, &sig, signedPart, &signedLen)) {
        st_.malformed++;
        return;
    }
    Event e;
    const uint8_t* ann = nullptr;
    size_t annLen = 0;
    bool ratchet = false;
    lxmf::AnnounceParts parts;
    if (t_->announceOf(m.source, &ann, &annLen, &ratchet) && lxmf::split(ann, annLen, ratchet, &parts)) {
        if (!crypto::ed25519Verify(sig, signedPart, signedLen, parts.pub + 32)) {
            st_.badSignature++;
            return;
        }
        e.verified = true;
        e.name = lxmf::displayName(parts.app, parts.appLen);
    } else if (t_->requestPath(m.source, now)) {  // so the next one can be checked, and answered
        st_.pathRequests++;
    }
    // The proof: our signature over the packet hash, addressed to the first half of that hash.
    uint8_t proof[kSigLen];
    if (crypto::ed25519Sign(id_.prv + 32, hash, kFullHashLen, proof)) {
        Packet q;
        q.type = PacketType::Proof;
        q.destType = DestType::Single;
        memcpy(q.dest, hash, kHashLen);
        q.data = proof;
        q.dataLen = sizeof proof;
        t_->sendOwn(q, FrameKind::Data, now);
    }
    for (size_t i = 0; i < nSeen_; i++)
        if (memcmp(seen_[i], m.hash, kHashLen) == 0) {  // sent again because our proof was lost
            st_.repeats++;
            return;
        }
    memcpy(seen_[nextSeen_], m.hash, kHashLen);
    nextSeen_ = (nextSeen_ + 1) % 16;
    if (nSeen_ < 16) nSeen_++;
    st_.received++;
    e.kind = Event::Message;
    memcpy(e.peer, m.source, kHashLen);
    e.text = m.title.empty() ? m.text : m.title + ": " + m.text;
    if (fn_) fn_(e);
}

}  // namespace rns
}  // namespace ic
