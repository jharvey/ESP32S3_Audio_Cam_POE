// Reticulum packets in LoRa frames, as RNode devices put them on the air.
//
// Every frame starts with one header byte: the high four bits are a random sequence number, bit 0 is the
// split flag, bits 1-3 are zero. A packet of up to 254 bytes goes in one frame. A longer one (up to 508)
// goes in two frames with the same header byte, the first one full (header + 254 bytes), sent back to
// back. The receiver joins two split frames with the same sequence number; a split frame with another
// number replaces a waiting half, a frame without the flag drops it, and a half waits 5 s at most.
// The low four bits of the header byte are 0 or 1, so a Reticulum frame never starts with the school's
// own 0xC5.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ic {
namespace rns {

constexpr size_t kFrameMax = 255;     // one LoRa frame
constexpr size_t kFramePart = 254;    // packet bytes in one frame
constexpr size_t kPacketMax = 2 * kFramePart;
constexpr uint8_t kSplitFlag = 0x01;
constexpr uint32_t kSplitWaitMs = 5000;

// True if this byte can start a Reticulum frame.
inline bool isRnsHeader(uint8_t b) { return (b & 0x0E) == 0; }

// Joins frames back into packets.
class Deframer {
public:
    enum Result : uint8_t { Packet = 0, Waiting, Bad, Orphan };
    // On Packet, packet()/length() hold the whole packet. Bad = not a Reticulum frame or empty,
    // Orphan = a second half without its first half. droppedHalves() counts halves that lost their partner.
    Result push(const uint8_t* frame, size_t len, uint32_t nowMs);
    void expire(uint32_t nowMs);  // drops a half that has waited too long
    void reset() { waiting_ = false; }
    const uint8_t* packet() const { return buf_; }
    size_t length() const { return len_; }
    uint32_t droppedHalves() const { return dropped_; }

private:
    uint8_t buf_[kPacketMax];
    size_t len_ = 0;
    bool waiting_ = false;
    uint8_t seq_ = 0;
    uint32_t since_ = 0;
    uint32_t dropped_ = 0;
};

// Cuts a packet into one or two frames, header byte = seq (high nibble) plus the split flag.
// Returns the number of frames (0 = empty or too long). f2/n2 are only written for two frames.
int toFrames(const uint8_t* pkt, size_t len, uint8_t seq, uint8_t* f1, size_t* n1, uint8_t* f2, size_t* n2);

}  // namespace rns
}  // namespace ic
