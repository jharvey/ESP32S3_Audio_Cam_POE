// The building's radio as a Reticulum relay, and the office's LXMF address (DRAFT, not run on a radio yet).
//
// Frames heard by the LoRa radio that are not the school's own (they do not start with 0xC5) are Reticulum frames
// from other people's devices: Sideband phones, RNodes, T-Decks running RatSpeak. On the building's radio they go to
// the relay core in rns/ (our own MIT code), which passes them on as a Reticulum transport node does. Other units
// drop them.
//
// The relay core is slow for audio (an announce costs an Ed25519 check, several ms on the ESP32-S3), so it runs in
// its own task: the radio side (LoraLink, on the audio thread) only puts frames into a small queue and takes frames
// out of another one, under a lock that is held for a copy and never longer. The school's own messages always go
// first; other people's traffic gets what airtime is left, up to a share ("lora relay N", percent), and none at all
// during an emergency (everything waiting is dropped then).
//
// The office's LXMF address ("lxmf on", rns/RnsLxmf.h). The school has one LXMF address, the same whichever unit is
// the building's radio at the moment: its keys are worked out from the school's network key, so every unit that has
// the key has the address. (Changing the network key changes the address.) The building's radio announces it, sends
// the office's messages (alarms first) and takes in messages written to it. These are the school's own messages:
// they go before anything relayed and they are sent during an emergency too.
//
// Without a task of its own (the desktop simulator) LoraLink calls work() itself.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Hal.h"

namespace ic {
namespace rns {
class Transport;
class LxmfEndpoint;
}

class LoraRelay {
public:
    struct Frame {
        uint8_t data[255];
        uint8_t len = 0;
        bool firstOfTwo = false;  // the second half of a long packet follows: send it straight after this one
        bool own = false;         // the office's own (LXMF), not relayed
        uint32_t at = 0;          // ms, when it was ready
    };
    // Something the office's LXMF address has to tell the unit.
    struct LxEvent {
        enum Kind : uint8_t { Message = 0, Delivered, Failed } kind = Message;
        std::string peer;       // the other address, 32 hex digits
        std::string name;       // its display name, when its announce was heard
        std::string text;       // Message: the text. Delivered, Failed: the text that was sent
        std::string why;        // Failed: the reason
        bool verified = false;  // Message: signed by the address it says it is from
        bool urgent = false;    // Delivered, Failed: it was an alarm
    };
    struct LxContact {
        std::string addr;       // 32 hex digits
        bool heard = false;     // its announce was heard: a message can go at once
        std::string name;       // the display name it announces
    };
    LoraRelay();
    ~LoraRelay();
    // Makes the relay (about 90 kB, in PSRAM on the ESP32) and its identity, kept in the store as "rns_id".
    // false = no crypto library in this build.
    bool begin(IStore* store);
    bool ready() const { return ready_; }

    // The radio side (the audio thread). Each takes the lock only for a copy.
    void setNow(uint32_t ms) { now_ = ms; }
    void setActive(bool on) { active_ = on; }  // only the building's radio relays, and never during an emergency
    bool active() const { return active_ && ready_; }
    bool listening() const { return ready_ && (active_ || (lxOn_ && lxSender_)); }  // Reticulum frames are wanted
    void received(const uint8_t* data, size_t n, int rssi, float snr);
    bool next(Frame* a, Frame* b);  // a frame to send; b too when a.firstOfTwo. false = nothing ready

    // The office's LXMF address. All of these may be called from the audio thread.
    void lxConfigure(bool on, const std::string& netKey, const std::string& name, const std::vector<std::string>& contacts);
    void lxSetSender(bool on) { lxSender_ = on; }   // this unit is the building's radio: it speaks for the address
    void lxSetClock(int64_t utc) { lxUtc_ = utc; }
    bool lxOn() const { return lxOn_; }
    std::string lxAddress() const;                   // 32 hex digits, "" = switched off, no network key or no crypto
    bool lxSend(const std::string& toHex, const std::string& text, bool urgent);  // false = bad address or queue full
    void lxAnnounce() { lxAnnounce_ = true; }
    bool lxPoll(LxEvent* e);
    std::vector<LxContact> lxContacts() const;
    std::string lxStatus() const;

    // The relay task: everything slow happens here.
    void work();

    std::string status() const;
    uint32_t heard() const { return heard_; }
    uint32_t dropped() const { return dropped_; }

private:
    struct In {
        uint8_t data[255];
        uint8_t len;
        int rssi;
        float snr;
        uint32_t at;
    };
    struct LxOut {
        std::string to, text;
        bool urgent;
    };
    struct LxSent {
        uint32_t id;
        std::string text;
        bool urgent;
    };
    void lxApply();

    std::unique_ptr<rns::Transport> t_;
    std::unique_ptr<rns::LxmfEndpoint> ep_;
    bool ready_ = false, applied_ = false;
    mutable std::mutex mu_;
    std::deque<In> in_;
    std::deque<Frame> out_;
    std::atomic<uint32_t> now_{0};
    std::atomic<bool> active_{false};
    std::atomic<uint32_t> heard_{0}, dropped_{0}, stale_{0};
    std::string idHex_;

    // LXMF: settings (under mu_), then what only the relay task touches.
    std::atomic<bool> lxOn_{false}, lxSender_{false}, lxAnnounce_{false};
    std::atomic<int64_t> lxUtc_{0};
    bool lxDirty_ = false;
    std::string lxKey_, lxName_, lxAddr_, lxStatus_;
    std::vector<std::string> lxWatch_;
    std::vector<LxContact> lxContacts_;
    std::deque<LxOut> lxOut_;
    std::deque<LxEvent> lxEvents_;
    std::vector<LxSent> lxSent_;
    uint32_t lxStatusAt_ = 0;
    std::map<std::string, uint32_t> lxAsked_;  // contacts asked for, and when
};

}  // namespace ic
