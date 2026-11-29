#include "RnsPacket.h"

#include <cstring>

#include "RnsCrypto.h"

namespace ic {
namespace rns {

uint8_t Packet::flags() const {
    return (ifac ? 0x80 : 0) | (header2 ? 0x40 : 0) | (contextFlag ? 0x20 : 0) | (transport ? 0x10 : 0) |
           ((static_cast<uint8_t>(destType) & 3) << 2) | (static_cast<uint8_t>(type) & 3);
}

bool parse(const uint8_t* raw, size_t len, Packet* p, size_t maxLen) {
    if (!raw || !p || len < kHeader1Len || len > maxLen) return false;
    uint8_t f = raw[0];
    p->ifac = f & 0x80;
    if (p->ifac) return false;
    p->header2 = f & 0x40;
    p->contextFlag = f & 0x20;
    p->transport = f & 0x10;
    p->destType = static_cast<DestType>((f >> 2) & 3);
    p->type = static_cast<PacketType>(f & 3);
    p->hops = raw[1];
    size_t at = 2;
    if (p->header2) {
        if (len < kHeader2Len) return false;
        memcpy(p->transportId, raw + at, kHashLen);
        at += kHashLen;
    } else {
        memset(p->transportId, 0, kHashLen);
    }
    memcpy(p->dest, raw + at, kHashLen);
    at += kHashLen;
    p->context = raw[at++];
    p->data = raw + at;
    p->dataLen = len - at;
    return true;
}

size_t build(const Packet& p, uint8_t* out, size_t max) {
    size_t need = (p.header2 ? kHeader2Len : kHeader1Len) + p.dataLen;
    if (!out || need > max || (p.dataLen && !p.data)) return 0;
    size_t at = 0;
    out[at++] = p.flags();
    out[at++] = p.hops;
    if (p.header2) {
        memcpy(out + at, p.transportId, kHashLen);
        at += kHashLen;
    }
    memcpy(out + at, p.dest, kHashLen);
    at += kHashLen;
    out[at++] = p.context;
    if (p.dataLen) memmove(out + at, p.data, p.dataLen);
    return need;
}

size_t hashableStart(const uint8_t* raw, size_t len) {
    if (!raw || len < kHeader1Len) return 0;
    size_t start = (raw[0] & 0x40) ? 2 + kHashLen : 2;
    return start < len ? start : 0;
}

void packetHash(const uint8_t* raw, size_t len, uint8_t out[kFullHashLen]) {
    uint8_t buf[1 + 512];
    size_t s = hashableStart(raw, len);
    size_t n = 0;
    buf[n++] = raw ? (raw[0] & 0x0F) : 0;
    if (s && len - s <= sizeof buf - 1) {
        memcpy(buf + 1, raw + s, len - s);
        n += len - s;
    }
    crypto::sha256(buf, n, out);
}

void truncatedHash(const uint8_t* data, size_t len, uint8_t out[kHashLen]) {
    uint8_t full[kFullHashLen];
    crypto::sha256(data, len, full);
    memcpy(out, full, kHashLen);
}

}  // namespace rns
}  // namespace ic
