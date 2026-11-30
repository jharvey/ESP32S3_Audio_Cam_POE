// AES-256 in CBC mode with PKCS#7 padding, for Reticulum's encrypted packets (RnsCrypto.h). Original
// code, MIT licence, written from FIPS 197. Small rather than fast: one block at a time, the S-box is
// worked out at first use. Table lookups depend on the data, so this is not hardened against an
// attacker who can time it closely; the only user is a slow LoRa link.
#include <cstring>

#include "RnsCrypto.h"

namespace ic {
namespace rns {
namespace crypto {

namespace {

uint8_t sbox[256], inv[256];
bool tablesReady = false;

uint8_t rotl8(uint8_t x, int n) { return uint8_t((x << n) | (x >> (8 - n))); }
uint8_t xtime(uint8_t x) { return uint8_t((x << 1) ^ ((x & 0x80) ? 0x1B : 0)); }
uint8_t mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return r;
}

void makeTables() {
    // p runs through every non-zero element (powers of 3), q is its inverse.
    uint8_t p = 1, q = 1;
    do {
        p = uint8_t(p ^ (p << 1) ^ ((p & 0x80) ? 0x1B : 0));
        q ^= uint8_t(q << 1);
        q ^= uint8_t(q << 2);
        q ^= uint8_t(q << 4);
        if (q & 0x80) q ^= 0x09;
        uint8_t x = uint8_t(q ^ rotl8(q, 1) ^ rotl8(q, 2) ^ rotl8(q, 3) ^ rotl8(q, 4));
        sbox[p] = uint8_t(x ^ 0x63);
    } while (p != 1);
    sbox[0] = 0x63;
    for (int i = 0; i < 256; i++) inv[sbox[i]] = uint8_t(i);
    tablesReady = true;
}

constexpr int kRounds = 14, kKeyWords = 8;

struct Key {
    uint8_t rk[4 * 4 * (kRounds + 1)];  // 15 round keys of 16 bytes
};

void expand(const uint8_t key[32], Key* k) {
    if (!tablesReady) makeTables();
    memcpy(k->rk, key, 32);
    uint8_t rcon = 1;
    for (int i = kKeyWords; i < 4 * (kRounds + 1); i++) {
        uint8_t t[4];
        memcpy(t, k->rk + 4 * (i - 1), 4);
        if (i % kKeyWords == 0) {
            uint8_t a = t[0];
            t[0] = uint8_t(sbox[t[1]] ^ rcon);
            t[1] = sbox[t[2]];
            t[2] = sbox[t[3]];
            t[3] = sbox[a];
            rcon = xtime(rcon);
        } else if (i % kKeyWords == 4) {
            for (int j = 0; j < 4; j++) t[j] = sbox[t[j]];
        }
        for (int j = 0; j < 4; j++) k->rk[4 * i + j] = uint8_t(k->rk[4 * (i - kKeyWords) + j] ^ t[j]);
    }
}

void addKey(uint8_t s[16], const uint8_t* rk) {
    for (int i = 0; i < 16; i++) s[i] ^= rk[i];
}

// The state is column-major: s[4 * column + row].
void encryptBlock(const Key& k, uint8_t s[16]) {
    addKey(s, k.rk);
    for (int r = 1; r <= kRounds; r++) {
        uint8_t t[16];
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++) t[4 * c + row] = sbox[s[4 * ((c + row) & 3) + row]];  // SubBytes + ShiftRows
        if (r < kRounds) {
            for (int c = 0; c < 4; c++) {
                const uint8_t* a = t + 4 * c;
                uint8_t all = uint8_t(a[0] ^ a[1] ^ a[2] ^ a[3]);
                s[4 * c + 0] = uint8_t(a[0] ^ all ^ xtime(uint8_t(a[0] ^ a[1])));
                s[4 * c + 1] = uint8_t(a[1] ^ all ^ xtime(uint8_t(a[1] ^ a[2])));
                s[4 * c + 2] = uint8_t(a[2] ^ all ^ xtime(uint8_t(a[2] ^ a[3])));
                s[4 * c + 3] = uint8_t(a[3] ^ all ^ xtime(uint8_t(a[3] ^ a[0])));
            }
        } else {
            memcpy(s, t, 16);
        }
        addKey(s, k.rk + 16 * r);
    }
}

void decryptBlock(const Key& k, uint8_t s[16]) {
    addKey(s, k.rk + 16 * kRounds);
    for (int r = kRounds - 1; r >= 0; r--) {
        uint8_t t[16];
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++) t[4 * ((c + row) & 3) + row] = inv[s[4 * c + row]];  // inverse ShiftRows + SubBytes
        addKey(t, k.rk + 16 * r);
        if (r > 0) {
            for (int c = 0; c < 4; c++) {
                const uint8_t* a = t + 4 * c;
                s[4 * c + 0] = uint8_t(mul(a[0], 14) ^ mul(a[1], 11) ^ mul(a[2], 13) ^ mul(a[3], 9));
                s[4 * c + 1] = uint8_t(mul(a[0], 9) ^ mul(a[1], 14) ^ mul(a[2], 11) ^ mul(a[3], 13));
                s[4 * c + 2] = uint8_t(mul(a[0], 13) ^ mul(a[1], 9) ^ mul(a[2], 14) ^ mul(a[3], 11));
                s[4 * c + 3] = uint8_t(mul(a[0], 11) ^ mul(a[1], 13) ^ mul(a[2], 9) ^ mul(a[3], 14));
            }
        } else {
            memcpy(s, t, 16);
        }
    }
}

}  // namespace

size_t aes256CbcEncrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, size_t len, uint8_t* out) {
    Key k;
    expand(key, &k);
    uint8_t prev[16], block[16];
    memcpy(prev, iv, 16);
    const size_t total = (len / 16 + 1) * 16;
    const uint8_t pad = uint8_t(total - len);
    for (size_t off = 0; off < total; off += 16) {
        for (size_t i = 0; i < 16; i++) block[i] = uint8_t((off + i < len ? in[off + i] : pad) ^ prev[i]);
        encryptBlock(k, block);
        memcpy(out + off, block, 16);
        memcpy(prev, block, 16);
    }
    wipe(&k, sizeof k);
    wipe(block, sizeof block);
    return total;
}

size_t aes256CbcDecrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* in, size_t len, uint8_t* out) {
    if (!len || len % 16) return 0;
    Key k;
    expand(key, &k);
    uint8_t prev[16], cur[16], block[16];
    memcpy(prev, iv, 16);
    for (size_t off = 0; off < len; off += 16) {
        memcpy(cur, in + off, 16);
        memcpy(block, cur, 16);
        decryptBlock(k, block);
        for (size_t i = 0; i < 16; i++) out[off + i] = uint8_t(block[i] ^ prev[i]);
        memcpy(prev, cur, 16);
    }
    wipe(&k, sizeof k);
    wipe(block, sizeof block);
    const uint8_t pad = out[len - 1];
    if (pad < 1 || pad > 16) return 0;
    uint8_t bad = 0;
    for (size_t i = 0; i < pad; i++) bad |= uint8_t(out[len - 1 - i] ^ pad);
    return bad ? 0 : len - pad;
}

}  // namespace crypto
}  // namespace rns
}  // namespace ic
