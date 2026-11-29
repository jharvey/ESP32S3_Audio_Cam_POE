// Fixed table sizes for the Reticulum transport core (rns/). Nothing in rns/ grows past these.
// Change any of them with -D at build time. Memory is roughly
//   RNS_PATH_CAP x 600 bytes (each path keeps the announce, to answer path requests with it)
// + RNS_TXQ_CAP x 530 + RNS_HASH_CAP x 16 + a few kB, about 90 kB with the values below,
// so on the ESP32-S3 make the Transport object in PSRAM.
#pragma once

#ifndef RNS_PATH_CAP
#define RNS_PATH_CAP 128      // destinations we know a path to
#endif
#ifndef RNS_LINK_CAP
#define RNS_LINK_CAP 32       // links running through us
#endif
#ifndef RNS_REVERSE_CAP
#define RNS_REVERSE_CAP 64    // packets we passed on and whose proof may come back
#endif
#ifndef RNS_HASH_CAP
#define RNS_HASH_CAP 512      // packet hashes remembered, to drop packets heard twice
#endif
#ifndef RNS_ANNOUNCE_CAP
#define RNS_ANNOUNCE_CAP 24   // announce rebroadcasts and path answers waiting for their time
#endif
#ifndef RNS_TXQ_CAP
#define RNS_TXQ_CAP 16        // packets waiting for the caller to send them
#endif
#ifndef RNS_BLOBS_PER_PATH
#define RNS_BLOBS_PER_PATH 8  // announce random blobs remembered per destination (replay check)
#endif
#ifndef RNS_TAG_CAP
#define RNS_TAG_CAP 128       // path request tags remembered (each request is handled once)
#endif
#ifndef RNS_DISCOVERY_CAP
#define RNS_DISCOVERY_CAP 16  // path requests we passed on, waiting for the answer
#endif
