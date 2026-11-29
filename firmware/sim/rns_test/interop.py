#!/usr/bin/env python3
# Interop test: two reference Reticulum (Python RNS) instances that can only reach each other through
# our Transport (rns-bridge). A hears only cell 1, B only cell 2. Checks that
#   1. B's announce reaches A through us (A's path: 2 hops, next hop = our transport id),
#   2. a packet from A to B gets its proof back (delivery receipt),
#   3. a Link from A to B comes up and carries data both ways, including packets over 254 bytes
#      (two LoRa frames each),
#   4. a path request from A is answered by us from our path table,
#   5. a path request for a destination we do not know is passed on, and B's answer reaches A.
# Test tool only, never shipped. Needs `pip install rns`.
#   python3 interop.py run <path to rns-bridge> [work dir]
import json, os, random, shutil, signal, socket, subprocess, sys, time

APP = "ictest"


def config(port_listen, port_forward):
    return f"""[reticulum]
  enable_transport = No
  share_instance = No
  panic_on_interface_error = No

[logging]
  loglevel = 4

[interfaces]
  [[Cell]]
    type = UDPInterface
    enabled = yes
    listen_ip = 127.0.0.1
    listen_port = {port_listen}
    forward_ip = 127.0.0.1
    forward_port = {port_forward}
"""


def wait_for(cond, timeout, step=0.2):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return True
        time.sleep(step)
    return False


def node_b(cfg, info_file):
    import RNS
    RNS.Reticulum(cfg)
    ident = RNS.Identity()
    echo = RNS.Destination(ident, RNS.Destination.IN, RNS.Destination.SINGLE, APP, "echo")
    echo.set_proof_strategy(RNS.Destination.PROVE_ALL)
    hidden = RNS.Destination(ident, RNS.Destination.IN, RNS.Destination.SINGLE, APP, "hidden")

    def on_link(link):
        def on_packet(data, packet):
            RNS.Packet(link, b"pong:" + data).send()
        link.set_packet_callback(on_packet)
    echo.set_link_established_callback(on_link)
    echo.set_packet_callback(lambda data, packet: None)

    with open(info_file + ".tmp", "w") as f:
        json.dump({"echo": echo.hash.hex(), "hidden": hidden.hash.hex()}, f)
    os.rename(info_file + ".tmp", info_file)
    echo.announce(app_data=b"school relay test")
    while True:
        time.sleep(1)


def node_a(cfg, info_file, tid_hex, result_file):
    import RNS
    RNS.Reticulum(cfg)
    tid = bytes.fromhex(tid_hex)
    info = json.load(open(info_file))
    echo_hash = bytes.fromhex(info["echo"])
    hidden_hash = bytes.fromhex(info["hidden"])
    res = {}

    def path_ok(h):
        return RNS.Transport.has_path(h) and RNS.Transport.hops_to(h) == 2 and RNS.Transport.next_hop(h) == tid

    # 1. Announce through us.
    t0 = time.time()
    res["announce_via_us"] = wait_for(lambda: path_ok(echo_hash), 180)
    res["announce_s"] = round(time.time() - t0, 1)
    if RNS.Transport.has_path(echo_hash):
        res["announce_hops"] = RNS.Transport.hops_to(echo_hash)
        res["announce_next_hop"] = RNS.Transport.next_hop(echo_hash).hex()
    if not res["announce_via_us"]:
        json.dump(res, open(result_file, "w"))
        return

    ident = RNS.Identity.recall(echo_hash)
    dest = RNS.Destination(ident, RNS.Destination.OUT, RNS.Destination.SINGLE, APP, "echo")

    # 2. Packet and its proof.
    receipt = RNS.Packet(dest, b"ping").send()
    res["packet_proof"] = wait_for(lambda: receipt.status == RNS.PacketReceipt.DELIVERED, 60)
    if res["packet_proof"]:
        res["packet_rtt_s"] = round(receipt.get_rtt(), 2)

    # 3. Link.
    got = []
    link = RNS.Link(dest)
    res["link_active"] = wait_for(lambda: link.status == RNS.Link.ACTIVE, 60)
    if res["link_active"]:
        link.set_packet_callback(lambda data, packet: got.append(data))
        RNS.Packet(link, b"hello").send()
        res["link_echo"] = wait_for(lambda: b"pong:hello" in got, 60)
        big = bytes(random.getrandbits(8) for _ in range(380))
        RNS.Packet(link, big).send()
        res["link_echo_big"] = wait_for(lambda: b"pong:" + big in got, 60)
        link.teardown()

    # 4. Path request answered by us: forget the path and ask again.
    with RNS.Transport.path_table_lock:
        RNS.Transport.path_table.pop(echo_hash, None)
    RNS.Transport.request_path(echo_hash)
    res["path_request_answered"] = wait_for(lambda: path_ok(echo_hash), 60)

    # 5. Path request for a destination only B knows: we pass it on, B answers, we pass the answer on.
    # Asked again every 25 s, as a client would, in case the first answer came too late.
    res["path_request_forwarded"] = False
    for attempt in range(5):
        RNS.Transport.request_path(hidden_hash)
        if wait_for(lambda: path_ok(hidden_hash), 25):
            res["path_request_forwarded"] = True
            res["path_request_forwarded_tries"] = attempt + 1
            break

    json.dump(res, open(result_file, "w"))


def free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def stats(path):
    d = {}
    try:
        for line in open(path):
            k, v = line.strip().split("=")
            d[k] = int(v)
    except OSError:
        pass
    return d


def run(bridge, work):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    ports = [free_port() for _ in range(4)]  # bridge cell1, bridge cell2, A, B
    for name, listen, fwd in (("A", ports[2], ports[0]), ("B", ports[3], ports[1])):
        os.makedirs(f"{work}/{name}")
        open(f"{work}/{name}/config", "w").write(config(listen, fwd))
    info, result, statf = f"{work}/b.json", f"{work}/result.json", f"{work}/bridge.stats"
    blog = open(f"{work}/bridge.log", "w")
    br = subprocess.Popen([bridge, str(ports[0]), str(ports[2]), str(ports[1]), str(ports[3]),
                           f"{work}/bridge.key", statf], stdout=subprocess.PIPE, stderr=blog, text=True)
    tid = br.stdout.readline().split()[1]
    print("our transport id", tid)
    me = os.path.abspath(__file__)
    b = subprocess.Popen([sys.executable, me, "node-b", f"{work}/B", info],
                         stdout=open(f"{work}/b.log", "w"), stderr=subprocess.STDOUT)
    ok = wait_for(lambda: os.path.exists(info), 60)
    a = None
    try:
        if ok:
            a = subprocess.Popen([sys.executable, me, "node-a", f"{work}/A", info, tid, result],
                                 stdout=open(f"{work}/a.log", "w"), stderr=subprocess.STDOUT)
            a.wait(timeout=900)
    finally:
        for p in (a, b):
            if p and p.poll() is None:
                p.kill()
        br.send_signal(signal.SIGTERM)
        br.wait(timeout=10)
    res = json.load(open(result)) if os.path.exists(result) else {}
    print(json.dumps(res, indent=1))
    s = stats(statf)
    print("bridge:", {k: v for k, v in s.items() if v})
    keys = ["announce_via_us", "packet_proof", "link_active", "link_echo", "link_echo_big",
            "path_request_answered", "path_request_forwarded"]
    passed = all(res.get(k) for k in keys)
    print("INTEROP", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    mode = sys.argv[1]
    if mode == "node-b":
        node_b(sys.argv[2], sys.argv[3])
    elif mode == "node-a":
        node_a(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    else:
        sys.exit(run(os.path.abspath(sys.argv[2]),
                     os.path.abspath(sys.argv[3] if len(sys.argv) > 3 else "rns-interop-run")))
