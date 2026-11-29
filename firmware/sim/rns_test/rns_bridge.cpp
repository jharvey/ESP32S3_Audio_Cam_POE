// Interop harness: our Reticulum Transport as the only link between two simulated radio cells.
// Each cell is one Python RNS instance with a UDPInterface on 127.0.0.1. A packet from a cell is cut
// into RNode frames and given to the Transport as if heard on the radio; what the Transport sends is
// heard by both cells (one radio on the roof). The cells never hear each other directly.
//
//   rns-bridge <cell1 listen port> <cell1 peer port> <cell2 listen port> <cell2 peer port>
//              <key file> <stats file> [frame gap ms]
// Prints "TRANSPORT_ID <hex>" first. Writes the stats to the stats file every second and on SIGTERM.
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
#include <memory>
#include <string>

#include "rns/RnsCrypto.h"
#include "rns/RnsTransport.h"

using namespace ic::rns;

static volatile sig_atomic_t stop = 0;
static void onSignal(int) { stop = 1; }

static uint32_t nowMs() {
    using namespace std::chrono;
    static auto t0 = steady_clock::now();
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now() - t0).count());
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

static int udpSocket(int port) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s < 0 || bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) {
        perror("bind");
        exit(1);
    }
    return s;
}

static void sendTo(int s, int port, const uint8_t* p, size_t n) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(s, p, n, 0, reinterpret_cast<sockaddr*>(&a), sizeof a);
}

static const char* typeName(const uint8_t* p, size_t n) {
    if (n < 2) return "?";
    static const char* t[] = {"DATA", "ANNOUNCE", "LINKREQUEST", "PROOF"};
    return t[p[0] & 3];
}

static void log(const char* dir, const uint8_t* p, size_t n) {
    Packet q;
    if (!parse(p, n, &q)) {
        fprintf(stderr, "[bridge] %s %zu bytes (unparsed)\n", dir, n);
        return;
    }
    fprintf(stderr, "[bridge] %s %s h%d hops=%u dest=%s ctx=%02x len=%zu\n", dir, typeName(p, n), q.header2 ? 2 : 1,
            q.hops, hex(q.dest, 8).c_str(), q.context, n);
}

static void writeStats(const char* path, const Transport& t) {
    const Stats& s = t.stats();
    FILE* f = fopen(path, "w");
    if (!f) return;
#define S(x) fprintf(f, "%s=%lu\n", #x, static_cast<unsigned long>(s.x));
    S(framesIn) S(framesOut) S(packetsIn) S(packetsOut) S(announcesValid) S(announcesIgnored) S(announcesRelayed)
    S(rebroadcastsStopped) S(pathRequestsIn) S(pathRequestsAnswered) S(pathRequestsForwarded) S(pathResponsesOut)
    S(packetsForwarded) S(linkRequestsForwarded) S(linkProofsForwarded) S(linkPacketsForwarded) S(proofsForwarded)
    S(dropIfac) S(dropNotRns) S(dropSplit) S(dropMalformed) S(dropTooBig) S(dropHops) S(dropDuplicate)
    S(dropOtherTransport) S(dropBadSignature) S(dropBadHash) S(dropKeyMismatch) S(dropNoPath) S(dropLinkNotReady)
    S(dropBadLinkProof) S(dropPathRequest) S(dropQueueFull) S(dropTooLate) S(paths) S(links)
#undef S
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 7) {
        fprintf(stderr, "usage: %s c1listen c1peer c2listen c2peer keyfile statsfile [framegapms]\n", argv[0]);
        return 2;
    }
    int listen[2] = {atoi(argv[1]), atoi(argv[3])}, peer[2] = {atoi(argv[2]), atoi(argv[4])};
    std::string keyFile = argv[5];
    const char* statsFile = argv[6];
    uint32_t gapMs = argc > 7 ? static_cast<uint32_t>(atoi(argv[7])) : 0;
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);

    std::unique_ptr<Transport> t(new Transport());
    auto load = [&](uint8_t k[64]) {
        FILE* f = fopen(keyFile.c_str(), "rb");
        if (!f) return false;
        bool ok = fread(k, 1, 64, f) == 64;
        fclose(f);
        return ok;
    };
    auto save = [&](const uint8_t k[64]) {
        FILE* f = fopen(keyFile.c_str(), "wb");
        if (!f) return false;
        fwrite(k, 1, 64, f);
        fclose(f);
        return true;
    };
    if (!t->begin(load, save)) {
        fprintf(stderr, "no crypto\n");
        return 1;
    }
    printf("TRANSPORT_ID %s\n", hex(t->id(), 16).c_str());
    fflush(stdout);

    int sock[2] = {udpSocket(listen[0]), udpSocket(listen[1])};
    Deframer air;  // what a listener in either cell makes of our frames
    uint32_t lastStats = 0, lastTx = 0;
    uint8_t buf[2048];
    while (!stop) {
        pollfd p[2] = {{sock[0], POLLIN, 0}, {sock[1], POLLIN, 0}};
        poll(p, 2, 10);
        for (int c = 0; c < 2; c++) {
            if (!(p[c].revents & POLLIN)) continue;
            ssize_t n = recv(sock[c], buf, sizeof buf, 0);
            if (n <= 0) continue;
            log(c == 0 ? "cell1 ->" : "cell2 ->", buf, static_cast<size_t>(n));
            uint8_t f1[kFrameMax], f2[kFrameMax];
            size_t n1 = 0, n2 = 0;
            uint8_t seq;
            crypto::randomBytes(&seq, 1);
            int k = toFrames(buf, static_cast<size_t>(n), seq, f1, &n1, f2, &n2);
            if (k == 0) {
                fprintf(stderr, "[bridge] packet of %zd bytes does not fit in two frames\n", n);
                continue;
            }
            t->onFrame(f1, n1, -90, 7.5f, nowMs());
            if (k == 2) t->onFrame(f2, n2, -90, 7.5f, nowMs());
        }
        uint32_t now = nowMs();
        t->tick(now);
        Frame f;
        while ((gapMs == 0 || now - lastTx >= gapMs) && t->nextFrame(now, &f)) {
            lastTx = now;
            if (air.push(f.data, f.len, now) == Deframer::Packet) {
                log("air   <-", air.packet(), air.length());
                for (int c = 0; c < 2; c++) sendTo(sock[c], peer[c], air.packet(), air.length());
            }
            if (gapMs && !f.firstOfTwo) break;
        }
        if (now - lastStats >= 1000) {
            lastStats = now;
            writeStats(statsFile, *t);
        }
    }
    writeStats(statsFile, *t);
    return 0;
}
