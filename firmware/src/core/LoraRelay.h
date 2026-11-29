// The building's radio as a Reticulum relay (DRAFT, not run on a radio yet).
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
// Without a task of its own (the desktop simulator) LoraLink calls work() itself.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include "Hal.h"

namespace ic {
namespace rns {
class Transport;
}

class LoraRelay {
public:
    struct Frame {
        uint8_t data[255];
        uint8_t len = 0;
        bool firstOfTwo = false;  // the second half of a long packet follows: send it straight after this one
        uint32_t at = 0;          // ms, when it was ready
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
    void received(const uint8_t* data, size_t n, int rssi, float snr);
    bool next(Frame* a, Frame* b);  // a frame to send; b too when a.firstOfTwo. false = nothing ready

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
    std::unique_ptr<rns::Transport> t_;
    bool ready_ = false, applied_ = false;
    mutable std::mutex mu_;
    std::deque<In> in_;
    std::deque<Frame> out_;
    std::atomic<uint32_t> now_{0};
    std::atomic<bool> active_{false};
    std::atomic<uint32_t> heard_{0}, dropped_{0}, stale_{0};
    std::string idHex_;
};

}  // namespace ic
