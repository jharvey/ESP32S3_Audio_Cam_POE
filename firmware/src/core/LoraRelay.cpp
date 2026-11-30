// The building's radio as a Reticulum relay (DRAFT). See LoraRelay.h.
#include "LoraRelay.h"

#include <cstdio>
#include <cstring>

#include "rns/RnsCrypto.h"
#include "rns/RnsTransport.h"

namespace ic {

namespace {
constexpr size_t kInMax = 8, kOutMax = 4;   // frames waiting each way
constexpr uint32_t kStaleMs = 10000;        // a frame not sent 10 s after it was ready is dropped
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
    char b[33];
    for (size_t i = 0; i < 16; i++) std::snprintf(b + 2 * i, 3, "%02x", t_->id()[i]);
    idHex_ = b;
    return true;
}

void LoraRelay::received(const uint8_t* data, size_t n, int rssi, float snr) {
    if (!active() || !n || n > sizeof(In::data)) return;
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
    if (out_.empty() || !active()) return false;
    *a = out_.front();
    out_.pop_front();
    if (a->firstOfTwo) {
        if (out_.empty()) return false;  // cannot happen: the halves are queued together
        *b = out_.front();
        out_.pop_front();
    }
    return true;
}

void LoraRelay::work() {
    if (!t_) return;
    const uint32_t now = now_;
    const bool act = active();
    std::deque<In> in;
    {
        std::lock_guard<std::mutex> g(mu_);
        in.swap(in_);
        if (!act) out_.clear();
    }
    if (act != applied_) {  // not the building's radio any more, or an emergency: nothing more goes out
        t_->hold(!act);
        if (!act) t_->dropQueued();
        applied_ = act;
    }
    if (act)
        for (const In& f : in) t_->onFrame(f.data, f.len, f.rssi, f.snr, f.at);
    t_->tick(now);
    if (!act) return;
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
        Frame o2;
        if (f.firstOfTwo) {
            if (!t_->nextFrame(now, &f2)) {
                dropped_++;
                continue;
            }
            std::memcpy(o2.data, f2.data, f2.len);
            o2.len = f2.len;
            o2.at = now;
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
