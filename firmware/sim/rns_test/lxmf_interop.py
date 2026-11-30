#!/usr/bin/env python3
# Interop test for the office's LXMF address: a reference LXMF node (Python RNS + LXMF, the code Sideband
# is built on) and our own endpoint (lxmf-bridge) on one simulated radio cell. Checks that
#   1. the reference node hears our announce when it asks for the path, with a ratchet key and our name,
#   2. a message from us arrives there with a valid signature, and we get its proof (delivered),
#   3. a single-packet ("opportunistic") message from the reference node arrives here, is checked against
#      its announce, shows its display name, and the reference node counts it as delivered.
# Test tool only, never shipped. Needs `pip install rns lxmf`.
#   python3 lxmf_interop.py run <path to lxmf-bridge> [work dir]
import json, os, shutil, signal, socket, subprocess, sys, threading, time

OFFICE_NAME = "School office"
PEER_NAME = "Robin"
TO_PEER = "LOCKDOWN at 10:32. Red button, room 214."
TO_OFFICE = "Robin here, gym is locked, 14 with me."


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


def node(cfg, office_hex, info_file, result_file):
    import RNS, LXMF
    RNS.Reticulum(cfg)
    office = bytes.fromhex(office_hex)
    router = LXMF.LXMRouter(storagepath=cfg + "/lxmf")
    ident = RNS.Identity()
    me = router.register_delivery_identity(ident, display_name=PEER_NAME)
    got = []
    router.register_delivery_callback(lambda m: got.append(m))
    res = {}

    # 1. Our address is not known yet (its first announce went out before this node started): ask for it.
    RNS.Transport.request_path(office)
    res["announce_heard"] = wait_for(lambda: RNS.Identity.recall(office) is not None, 60)
    if res["announce_heard"]:
        res["ratchet"] = RNS.Identity.current_ratchet_id(office) is not None
        res["name"] = LXMF.display_name_from_app_data(RNS.Identity.recall_app_data(office))
        res["hops"] = RNS.Transport.hops_to(office)

    router.announce(me.hash)
    with open(info_file + ".tmp", "w") as f:
        json.dump({"addr": me.hash.hex()}, f)
    os.rename(info_file + ".tmp", info_file)

    # 2. The office writes to us.
    res["received"] = wait_for(lambda: len(got) > 0, 90)
    if res["received"]:
        m = got[0]
        res["received_text"] = m.content_as_string()
        res["received_title"] = m.title_as_string()
        res["received_signature_ok"] = bool(m.signature_validated)
        res["received_from_office"] = m.source_hash == office
        res["received_method"] = m.method
        res["received_age_s"] = round(abs(time.time() - m.timestamp), 1)

    # 3. We write to the office, in one packet.
    if res["announce_heard"]:
        dest = RNS.Destination(RNS.Identity.recall(office), RNS.Destination.OUT, RNS.Destination.SINGLE, "lxmf", "delivery")
        lxm = LXMF.LXMessage(dest, me, TO_OFFICE, title="", desired_method=LXMF.LXMessage.OPPORTUNISTIC)
        router.handle_outbound(lxm)
        res["sent_delivered"] = wait_for(lambda: lxm.state == LXMF.LXMessage.DELIVERED, 90)
        res["sent_method"] = lxm.method
        res["sent_state"] = lxm.state
    json.dump(res, open(result_file, "w"))
    time.sleep(2)


def free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def run(bridge, work):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work + "/N")
    p_bridge, p_node = free_port(), free_port()
    open(f"{work}/N/config", "w").write(config(p_node, p_bridge))
    info, result = f"{work}/node.json", f"{work}/result.json"
    br = subprocess.Popen([bridge, str(p_bridge), str(p_node), OFFICE_NAME], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=open(f"{work}/bridge.log", "w"), text=True)
    office = br.stdout.readline().split()[1]
    print("the office's address", office)
    events = []
    threading.Thread(target=lambda: [events.append(l.strip()) for l in br.stdout], daemon=True).start()
    time.sleep(3)  # our first announce goes out with nobody listening
    me = os.path.abspath(__file__)
    n = subprocess.Popen([sys.executable, me, "node", f"{work}/N", office, info, result],
                         stdout=open(f"{work}/node.log", "w"), stderr=subprocess.STDOUT)
    peer = None
    try:
        if wait_for(lambda: os.path.exists(info), 90):
            peer = json.load(open(info))["addr"]
            time.sleep(2)  # its announce reaches us
            br.stdin.write(f"send {peer} {TO_PEER}\n")
            br.stdin.flush()
        n.wait(timeout=400)
    finally:
        if n.poll() is None:
            n.kill()
        time.sleep(1)
        br.send_signal(signal.SIGTERM)
        br.wait(timeout=10)
    res = json.load(open(result)) if os.path.exists(result) else {}
    print(json.dumps(res, indent=1))
    print("bridge events:", events)
    checks = {
        "announce heard, with a ratchet and our name": res.get("announce_heard") and res.get("ratchet") and res.get("name") == OFFICE_NAME,
        "our message arrived, signature valid": res.get("received") and res.get("received_text") == TO_PEER and res.get("received_signature_ok")
                                                 and res.get("received_from_office") and res.get("received_age_s", 99) < 30,
        "we got its proof": peer is not None and f"EVENT delivered {peer}" in events,
        "its message arrived here, verified, with its name": peer is not None and f"EVENT message {peer} v {PEER_NAME}|{TO_OFFICE}" in events,
        "it counts its message as delivered": bool(res.get("sent_delivered")),
    }
    for k, v in checks.items():
        print("  [ok]  " if v else "  [FAIL]", k)
    passed = all(checks.values())
    print("LXMF INTEROP", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    if sys.argv[1] == "node":
        node(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    else:
        sys.exit(run(os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3] if len(sys.argv) > 3 else "lxmf-interop-run")))
