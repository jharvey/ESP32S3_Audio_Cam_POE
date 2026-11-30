// The building's radio as a Reticulum relay, and the office's LXMF address (DRAFT). See LoraRelay.h.
#include "LoraRelay.h"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "rns/RnsCrypto.h"
#include "rns/RnsLxmf.h"
#include "rns/RnsTransport.h"

namespace ic {

namespace {
constexpr size_t kInMax = 8, kOutMax = 4;   // frames waiting each way
constexpr uint32_t kStaleMs = 10000;        // a frame not sent 10 s after it was ready is dropped
constexpr size_t kLxOutMax = 24, kLxEventMax = 32;
constexpr uint32_t kLxAskMs = 10u * 60 * 1000;  // a contact never heard is asked for this often

std::string toHex(const uint8_t* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

bool fromHex(const std::string& h, uint8_t* out, size_t n) {
    if (h.size() != 2 * n) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        const char c[3] = {h[2 * i], h[2 * i + 1], 0};
        if (!std::isxdigit(static_cast<unsigned char>(c[0])) || !std::isxdigit(static_cast<unsigned char>(c[1])) || std::sscanf(c, "%2x", &v) != 1) return false;
        out[i] = uint8_t(v);
    }
    return true;
}

// The office's LXMF keys, from the school's network key: the same on every unit that has the key.
void lxKeys(const std::string& netKey, uint8_t key[64], uint8_t ratchet[32]) {
    static const char kId[] = "intercom lxmf office v1", kRatchet[] = "intercom lxmf ratchet v1";
    const uint8_t* k = reinterpret_cast<const uint8_t*>(netKey.data());
    rns::crypto::hkdf(k, netKey.size(), reinterpret_cast<const uint8_t*>(kId), sizeof kId - 1, key, 64);
    rns::crypto::hkdf(k, netKey.size(), reinterpret_cast<const uint8_t*>(kRatchet), sizeof kRatchet - 1, ratchet, 32);
}
}  // namespace

LoraRelay::LoraRelay() = default;
LoraRelay::~LoraRelay() = default;

bool LoraRelay::begin(IStore* store) {
    if (ready_) return true;
    if (!rns::crypto::available() || !store) return false;
    t_.reset(new rns::Transport());
    auto load = [store](uint8_t key[64]) {
        const std::string h = store->loadText("rns_id");
        if (h.size() != 128) return false;
        for (size_t i = 0; i < 64; i++) {
            unsigned v = 0;
            if (std::sscanf(h.c_str() + 2 * i, "%2x", &v) != 1) return false;
            key[i] = uint8_t(v);
        }
        return true;
    };
    auto save = [store](const uint8_t key[64]) {
        char h[129];
        for (size_t i = 0; i < 64; i++) std::snprintf(h + 2 * i, 3, "%02x", key[i]);
        store->saveText("rns_id", std::string(h, 128));
        rns::crypto::wipe(h, sizeof(h));
        return true;
    };
    ready_ = t_->begin(load, save);
    if (!ready_) {
        t_.reset();
        return false;
    }
    ep_.reset(new rns::LxmfEndpoint());
    char b[33];
    for (size_t i = 0; i < 16; i++) std::snprintf(b + 2 * i, 3, "%02x", t_->id()[i]);
    idHex_ = b;
    return true;
}

void LoraRelay::received(const uint8_t* data, size_t n, int rssi, float snr) {
    if (!listening() || !n || n > sizeof(In::data)) return;
    heard_++;
    std::lock_guard<std::mutex> g(mu_);
    if (in_.size() >= kInMax) {
        dropped_++;
        return;
    }
    in_.push_back(In());
    In& f = in_.back();
    std::memcpy(f.data, data, n);
    f.len = uint8_t(n);
    f.rssi = rssi;
    f.snr = snr;
    f.at = now_;
}

bool LoraRelay::next(Frame* a, Frame* b) {
    std::lock_guard<std::mutex> g(mu_);
    const uint32_t now = now_;
    while (!out_.empty() && now - out_.front().at > kStaleMs) {  // the school's own messages kept the radio busy
        const bool two = out_.front().firstOfTwo;
        out_.pop_front();
        if (two && !out_.empty()) out_.pop_front();
        stale_++;
    }
    if (out_.empty() || !listening()) return false;
    *a = out_.front();
    out_.pop_front();
    if (a->firstOfTwo) {
        if (out_.empty()) return false;  // cannot happen: the halves are queued together
        *b = out_.front();
        out_.pop_front();
    }
    return true;
}

// ---- the office's LXMF address ----

void LoraRelay::lxConfigure(bool on, const std::string& netKey, const std::string& name, const std::vector<std::string>& contacts) {
    std::lock_guard<std::mutex> g(mu_);
    if (on == lxOn_ && netKey == lxKey_ && name == lxName_ && contacts == lxWatch_) return;
    if (netKey != lxKey_ || on != lxOn_) {
        lxAddr_.clear();
        if (on && !netKey.empty() && rns::crypto::available() && rns::crypto::init()) {
            uint8_t key[64], ratchet[32];
            lxKeys(netKey, key, ratchet);
            rns::LxIdentity id;
            if (rns::lxmf::identity(key, &id)) lxAddr_ = toHex(id.dest, rns::kHashLen);
            rns::crypto::wipe(key, sizeof key);
            rns::crypto::wipe(ratchet, sizeof ratchet);
            rns::crypto::wipe(&id, sizeof id);
        }
    }
    lxOn_ = on;
    lxKey_ = netKey;
    lxName_ = name;
    lxWatch_ = contacts;
    lxDirty_ = true;
}

std::string LoraRelay::lxAddress() const {
    std::lock_guard<std::mutex> g(mu_);
    return lxAddr_;
}

bool LoraRelay::lxSend(const std::string& toHex_, const std::string& text, bool urgent) {
    uint8_t to[rns::kHashLen];
    if (!fromHex(toHex_, to, sizeof to) || text.empty() || text.size() > rns::lxmf::kMaxText) return false;
    std::lock_guard<std::mutex> g(mu_);
    if (lxOut_.size() >= kLxOutMax) {
        if (!urgent) return false;
        for (auto it = lxOut_.end(); it != lxOut_.begin();) {  // an alarm pushes out the newest that is not one
            --it;
            if (!it->urgent) {
                lxOut_.erase(it);
                break;
            }
        }
        if (lxOut_.size() >= kLxOutMax) return false;
    }
    lxOut_.push_back(LxOut{toHex_, text, urgent});
    return true;
}

bool LoraRelay::lxPoll(LxEvent* e) {
    std::lock_guard<std::mutex> g(mu_);
    if (lxEvents_.empty()) return false;
    *e = lxEvents_.front();
    lxEvents_.pop_front();
    return true;
}

std::vector<LoraRelay::LxContact> LoraRelay::lxContacts() const {
    std::lock_guard<std::mutex> g(mu_);
    return lxContacts_;
}

std::string LoraRelay::lxStatus() const {
    std::lock_guard<std::mutex> g(mu_);
    return lxStatus_;
}

// The relay task: starts or stops the address as the settings and this unit's role change.
void LoraRelay::lxApply() {
    bool on, dirty;
    std::string key, name;
    {
        std::lock_guard<std::mutex> g(mu_);
        on = lxOn_ && lxSender_ && !lxKey_.empty();
        dirty = lxDirty_;
        lxDirty_ = false;
        key = lxKey_;
        name = lxName_;
    }
    if (!ep_) return;
    if (on && ep_->active() && dirty) {
        uint8_t k[64], r[32];
        lxKeys(key, k, r);
        rns::LxIdentity id;
        const bool sameKey = rns::lxmf::identity(k, &id) && std::memcmp(id.dest, ep_->address(), rns::kHashLen) == 0;
        rns::crypto::wipe(k, sizeof k);
        rns::crypto::wipe(r, sizeof r);
        rns::crypto::wipe(&id, sizeof id);
        if (sameKey)
            ep_->setName(name);
        else
            ep_->end();  // another network key: another address, started below
    }
    if (on && !ep_->active()) {
        uint8_t k[64], r[32];
        lxKeys(key, k, r);
        ep_->begin(t_.get(), k, r, name, [this](const rns::LxmfEndpoint::Event& ev) {
            LxEvent e;
            e.kind = ev.kind == rns::LxmfEndpoint::Event::Message ? LxEvent::Message : ev.kind == rns::LxmfEndpoint::Event::Delivered ? LxEvent::Delivered : LxEvent::Failed;
            e.peer = toHex(ev.peer, rns::kHashLen);
            e.name = ev.name;
            e.verified = ev.verified;
            if (ev.kind == rns::LxmfEndpoint::Event::Message) {
                e.text = ev.text;
            } else {
                e.why = ev.text;
                for (size_t i = 0; i < lxSent_.size(); i++)
                    if (lxSent_[i].id == ev.id) {
                        e.text = lxSent_[i].text;
                        e.urgent = lxSent_[i].urgent;
                        lxSent_.erase(lxSent_.begin() + long(i));
                        break;
                    }
            }
            std::lock_guard<std::mutex> g(mu_);
            if (lxEvents_.size() >= kLxEventMax) lxEvents_.pop_front();
            lxEvents_.push_back(e);
        });
        rns::crypto::wipe(k, sizeof k);
        rns::crypto::wipe(r, sizeof r);
    } else if (!on && ep_->active()) {
        ep_->end();
        lxSent_.clear();
        lxAsked_.clear();
    }
}

void LoraRelay::work() {
    if (!t_) return;
    const uint32_t now = now_;
    const bool act = active();
    lxApply();
    const bool lx = ep_ && ep_->active();
    std::deque<In> in;
    std::deque<LxOut> lxOut;
    {
        std::lock_guard<std::mutex> g(mu_);
        in.swap(in_);
        lxOut.swap(lxOut_);
        if (!act)  // nothing relayed goes out; the office's own messages stay
            for (size_t i = 0; i < out_.size();)
                if (out_[i].own && lx)
                    i++;
                else
                    out_.erase(out_.begin() + long(i));
    }
    if (act != applied_) {  // not the building's radio any more, or an emergency: nothing relayed goes out
        t_->hold(!act);
        if (!act) t_->dropQueued();
        applied_ = act;
    }
    if (act || lx)
        for (const In& f : in) t_->onFrame(f.data, f.len, f.rssi, f.snr, f.at);
    t_->tick(now);
    if (lx) {
        ep_->setClock(lxUtc_);
        if (lxAnnounce_.exchange(false)) ep_->announceSoon(now);
        for (const LxOut& o : lxOut) {
            uint8_t to[rns::kHashLen];
            fromHex(o.to, to, sizeof to);
            const uint32_t id = ep_->send(to, o.text, o.urgent, now);
            if (id) {
                lxSent_.push_back(LxSent{id, o.text, o.urgent});
            } else {
                LxEvent e;
                e.kind = LxEvent::Failed;
                e.peer = o.to;
                e.text = o.text;
                e.urgent = o.urgent;
                e.why = "too many messages are waiting";
                std::lock_guard<std::mutex> g(mu_);
                lxEvents_.push_back(e);
            }
        }
        ep_->tick(now);
    } else if (!lxOut.empty()) {
        std::lock_guard<std::mutex> g(mu_);
        for (const LxOut& o : lxOut) {
            LxEvent e;
            e.kind = LxEvent::Failed;
            e.peer = o.to;
            e.text = o.text;
            e.urgent = o.urgent;
            e.why = "this unit does not speak for the office's address now";
            lxEvents_.push_back(e);
        }
    }
    if (now - lxStatusAt_ >= 1000 || !lxStatusAt_) {  // what the audio thread may read, refreshed once a second
        lxStatusAt_ = now ? now : 1;
        std::vector<std::string> watch;
        {
            std::lock_guard<std::mutex> g(mu_);
            watch = lxWatch_;
        }
        std::vector<LxContact> cs;
        for (const std::string& w : watch) {
            LxContact c;
            c.addr = w;
            uint8_t d[rns::kHashLen];
            if (lx && fromHex(w, d, sizeof d)) {
                c.heard = ep_->known(d, &c.name);
                // A contact not heard yet is asked for, so that the first alarm does not have to wait for it.
                const auto it = lxAsked_.find(w);
                if (!c.heard && (it == lxAsked_.end() || now - it->second >= kLxAskMs) && t_->requestPath(d, now)) lxAsked_[w] = now;
            }
            cs.push_back(c);
        }
        char b[260];
        if (lx) {
            const rns::LxmfEndpoint::Stats& s = ep_->stats();
            std::snprintf(b, sizeof(b), "announced %u times; messages sent %u (delivered %u, failed %u, waiting %u), received %u (bad signature %u, not readable %u)",
                          unsigned(s.announces), unsigned(s.queued), unsigned(s.delivered), unsigned(s.failed), unsigned(ep_->pending()), unsigned(s.received),
                          unsigned(s.badSignature), unsigned(s.undecryptable + s.malformed));
        } else {
            b[0] = 0;
        }
        std::lock_guard<std::mutex> g(mu_);
        lxContacts_ = cs;
        lxStatus_ = b;
    }
    if (!act && !lx) return;
    rns::Frame f, f2;
    for (;;) {
        {
            std::lock_guard<std::mutex> g(mu_);
            if (out_.size() + 2 > kOutMax) break;
        }
        if (!t_->nextFrame(now, &f)) break;
        Frame o;
        std::memcpy(o.data, f.data, f.len);
        o.len = f.len;
        o.at = now;
        o.firstOfTwo = f.firstOfTwo;
        o.own = f.own;
        Frame o2;
        if (f.firstOfTwo) {
            if (!t_->nextFrame(now, &f2)) {
                dropped_++;
                continue;
            }
            std::memcpy(o2.data, f2.data, f2.len);
            o2.len = f2.len;
            o2.at = now;
            o2.own = f.own;
        }
        std::lock_guard<std::mutex> g(mu_);
        out_.push_back(o);
        if (o.firstOfTwo) out_.push_back(o2);
    }
}

std::string LoraRelay::status() const {
    if (!ready_) return "Reticulum relay: not available (this build has no crypto library)";
    const rns::Stats& s = t_->stats();
    char b[400];
    std::snprintf(b, sizeof(b),
                  "Reticulum relay: %s; transport id %s\n"
                  "    heard %u frames (%u Reticulum packets), %u announces checked, %u passed on; %u paths and %u links known\n"
                  "    passed on %u packets, %u link packets, %u proofs; path requests %u (answered %u, passed on %u)\n"
                  "    sent %u frames; dropped %u (queue full or not sent in time %u, bad signature %u, damaged %u)",
                  active() ? "ON (this unit is the building's radio)" : "off here (only the building's radio relays, never during an emergency)", idHex_.c_str(),
                  unsigned(heard_), unsigned(s.packetsIn), unsigned(s.announcesValid), unsigned(s.announcesRelayed), unsigned(s.paths), unsigned(s.links),
                  unsigned(s.packetsForwarded), unsigned(s.linkPacketsForwarded), unsigned(s.proofsForwarded + s.linkProofsForwarded), unsigned(s.pathRequestsIn),
                  unsigned(s.pathRequestsAnswered), unsigned(s.pathRequestsForwarded), unsigned(s.framesOut),
                  unsigned(dropped_ + stale_ + s.dropQueueFull + s.dropTooLate), unsigned(dropped_ + stale_ + s.dropQueueFull + s.dropTooLate), unsigned(s.dropBadSignature),
                  unsigned(s.dropMalformed + s.dropSplit));
    return b;
}

}  // namespace ic
