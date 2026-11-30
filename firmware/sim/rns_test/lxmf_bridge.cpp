// Interop harness for the office's LXMF address: our Transport and LxmfEndpoint on one simulated radio
// cell (a UDP port on 127.0.0.1), where a reference LXMF node (Python) is the other station.
//
//   lxmf-bridge <listen port> <peer port> <display name>
// Prints "LXMF_ADDRESS <hex>" first, then one line per event:
//   EVENT message <from hex> <v|u> <name>|<text>
//   EVENT delivered <to hex>
//   EVENT failed <to hex> <why>
// Reads commands from stdin: "send <to hex> <text>", "announce".
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>

#include "rns/RnsCrypto.h"
#include "rns/RnsLxmf.h"
#include "rns/RnsTransport.h"

using namespace ic::rns;

static volatile sig_atomic_t stop = 0;
static void onSignal(int) { stop = 1; }

static uint32_t nowMs() {
    using namespace std::chrono;
    static auto t0 = steady_clock::now();
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now() - t0).count()) + 1000;
}

static std::string hex(const uint8_t* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

static bool unhex(const std::string& h, uint8_t* out, size_t n) {
    if (h.size() != 2 * n) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        if (sscanf(h.c_str() + 2 * i, "%2x", &v) != 1) return false;
        out[i] = uint8_t(v);
    }
    return true;
}

int main(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: %s listenport peerport name\n", argv[0]);
        return 2;
    }
    const int listenPort = atoi(argv[1]), peerPort = atoi(argv[2]);
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);
    setvbuf(stdout, nullptr, _IOLBF, 0);

    std::unique_ptr<Transport> t(new Transport());
    if (!t->begin(nullptr, nullptr)) {
        fprintf(stderr, "no crypto\n");
        return 1;
    }
    uint8_t key[64], ratchet[32];
    crypto::randomBytes(key, sizeof key);
    crypto::randomBytes(ratchet, sizeof ratchet);
    LxmfEndpoint ep;
    if (!ep.begin(t.get(), key, ratchet, argv[3], [](const LxmfEndpoint::Event& e) {
            if (e.kind == LxmfEndpoint::Event::Message)
                printf("EVENT message %s %s %s|%s\n", hex(e.peer, 16).c_str(), e.verified ? "v" : "u", e.name.c_str(), e.text.c_str());
            else if (e.kind == LxmfEndpoint::Event::Delivered)
                printf("EVENT delivered %s\n", hex(e.peer, 16).c_str());
            else
                printf("EVENT failed %s %s\n", hex(e.peer, 16).c_str(), e.text.c_str());
        })) {
        fprintf(stderr, "endpoint did not start\n");
        return 1;
    }
    printf("LXMF_ADDRESS %s\n", hex(ep.address(), 16).c_str());

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(listenPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s < 0 || bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) {
        perror("bind");
        return 1;
    }
    sockaddr_in peer = a;
    peer.sin_port = htons(peerPort);

    Deframer air;
    std::string line;
    uint8_t buf[2048];
    while (!stop) {
        pollfd p[2] = {{s, POLLIN, 0}, {0, POLLIN, 0}};
        poll(p, 2, 10);
        const uint32_t now = nowMs();
        if (p[0].revents & POLLIN) {
            const ssize_t n = recv(s, buf, sizeof buf, 0);
            if (n > 0) {
                uint8_t f1[kFrameMax], f2[kFrameMax];
                size_t n1 = 0, n2 = 0;
                uint8_t seq;
                crypto::randomBytes(&seq, 1);
                const int k = toFrames(buf, static_cast<size_t>(n), seq, f1, &n1, f2, &n2);
                fprintf(stderr, "[lxmf-bridge] in  %zd bytes, type %d\n", n, buf[0] & 3);
                if (k >= 1) t->onFrame(f1, n1, -90, 7.5f, now);
                if (k == 2) t->onFrame(f2, n2, -90, 7.5f, now);
            }
        }
        if (p[1].revents & (POLLIN | POLLHUP)) {
            char c;
            const ssize_t n = read(0, &c, 1);
            if (n <= 0) {
                stop = 1;
            } else if (c == '\n') {
                if (line.compare(0, 5, "send ") == 0 && line.size() > 38) {
                    uint8_t to[16];
                    if (unhex(line.substr(5, 32), to, 16)) {
                        const uint32_t id = ep.send(to, line.substr(38), false, now);
                        fprintf(stderr, "[lxmf-bridge] send id %u\n", unsigned(id));
                    }
                } else if (line == "announce") {
                    ep.announceSoon(now);
                }
                line.clear();
            } else {
                line += c;
            }
        }
        ep.setClock(static_cast<int64_t>(time(nullptr)));
        t->tick(now);
        ep.tick(now);
        Frame f;
        while (t->nextFrame(now, &f)) {
            if (air.push(f.data, f.len, now) == Deframer::Packet) {
                fprintf(stderr, "[lxmf-bridge] out %zu bytes, type %d%s\n", air.length(), air.packet()[0] & 3, f.own ? " (own)" : "");
                sendto(s, air.packet(), air.length(), 0, reinterpret_cast<sockaddr*>(&peer), sizeof peer);
            }
        }
    }
    return 0;
}
