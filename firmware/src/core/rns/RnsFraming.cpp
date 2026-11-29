#include "RnsFraming.h"

#include <cstring>

namespace ic {
namespace rns {

Deframer::Result Deframer::push(const uint8_t* frame, size_t len, uint32_t nowMs) {
    expire(nowMs);
    if (!frame || len < 2 || len > kFrameMax || !isRnsHeader(frame[0])) return Bad;
    uint8_t seq = frame[0] & 0xF0;
    const uint8_t* body = frame + 1;
    size_t n = len - 1;
    if (!(frame[0] & kSplitFlag)) {
        if (waiting_) {
            waiting_ = false;
            dropped_++;
        }
        memcpy(buf_, body, n);
        len_ = n;
        return Packet;
    }
    if (waiting_ && seq == seq_) {
        waiting_ = false;
        memcpy(buf_ + kFramePart, body, n);
        len_ = kFramePart + n;
        return Packet;
    }
    if (waiting_) {
        waiting_ = false;
        dropped_++;
    }
    // A first half is always full; a shorter split frame can only be a second half.
    if (n != kFramePart) {
        dropped_++;
        return Orphan;
    }
    memcpy(buf_, body, n);
    waiting_ = true;
    seq_ = seq;
    since_ = nowMs;
    return Waiting;
}

void Deframer::expire(uint32_t nowMs) {
    if (waiting_ && nowMs - since_ > kSplitWaitMs) {
        waiting_ = false;
        dropped_++;
    }
}

int toFrames(const uint8_t* pkt, size_t len, uint8_t seq, uint8_t* f1, size_t* n1, uint8_t* f2, size_t* n2) {
    if (!pkt || !len || len > kPacketMax) return 0;
    uint8_t h = seq & 0xF0;
    if (len <= kFramePart) {
        f1[0] = h;
        memcpy(f1 + 1, pkt, len);
        *n1 = len + 1;
        return 1;
    }
    h |= kSplitFlag;
    f1[0] = h;
    memcpy(f1 + 1, pkt, kFramePart);
    *n1 = kFrameMax;
    f2[0] = h;
    memcpy(f2 + 1, pkt + kFramePart, len - kFramePart);
    *n2 = len - kFramePart + 1;
    return 2;
}

}  // namespace rns
}  // namespace ic
