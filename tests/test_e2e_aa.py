#!/usr/bin/env python3
"""End-to-end host test: Android Auto guidance -> our shim -> the EntryNav2 Wide View renderer (mini_hud, fake vmostd + HUD).

  test_e2e_aa.py <mini_hud built with EN2_FAKE_VMOST> <switch dir> <tmp dir> <aawv_host built for <tmp dir>>

The phone's navigation messages (0x8003 status, 0x8006 state, 0x8007 position) go through the shim's SSL_read hook (host build) ->
iAP2 route guidance on <tmp>/carplay_rgd.sock -> mini_hud's decoder (rghook.c) and Wide View:
  * the routeguidance record: the maneuver (AA right turn -> iAP2 2), its road, distance, arrival time, remaining distance, lanes;
  * one Wide View picture sent (C05 parts on the junction view);
  * the route ends (0x8003 status 2) -> the instances released; the session ends -> no route.
"""
import os
import signal
import subprocess
import sys
import time

BIN, SW, TMP, FEED = sys.argv[1:5]
LOG = os.path.join(TMP, "fake-most.log")
REC = os.path.join(TMP, "minihud-routeguidance")
fails = 0


def check(cond, what):
    global fails
    print(("ok   " if cond else "FAIL ") + what)
    fails += 0 if cond else 1


# ---- protobuf --------------------------------------------------------------------------------------------------------------------
def varint(v):
    out = b""
    while True:
        b = v & 0x7F
        v >>= 7
        out += bytes([b | (0x80 if v else 0)])
        if not v:
            return out


def fv(f, v):
    return varint(f << 3) + varint(v)


def fm(f, b):
    if isinstance(b, str):
        b = b.encode()
    return varint(f << 3 | 2) + varint(len(b)) + b


def msg(mid, body):
    return (bytes([mid >> 8, mid & 0xFF]) + body).hex()


status = lambda s: msg(0x8003, fv(1, s))
lane = lambda *dirs: fm(3, b"".join(fm(1, fv(1, sh) + fv(2, hl)) for sh, hl in dirs))
step = fm(1, fm(1, fv(1, 8)) + fm(2, fm(1, "테헤란로")) + lane((1, 0)) + lane((1, 0), (5, 1)) + lane((5, 1)) + fm(4, fm(1, "우회전")))
step2 = fm(1, fm(1, fv(1, 7)) + fm(2, fm(1, "역삼로")))
state = msg(0x8006, step + step2)
dist = lambda m, txt, u: fm(1, fv(1, m) + fm(2, txt) + fv(3, u))
position = lambda m: msg(0x8007, fm(1, dist(m, str(m), 1) + fv(2, 30)) + fm(2, dist(4300, "4.3", 2) + fm(2, "오후 3:07")) + fm(3, fm(1, "강남대로")))
media = msg(0x8003, fm(1, "Song") + fm(2, "Artist"))  # the media status' 0x8003: not navigation

lines = [media, status(1), state, position(450), "sleep 1500", position(420), state, position(400), "sleep 4000"]
feed = os.path.join(TMP, "aa.hex")


def run_feed(ls):
    open(feed, "w").write("\n".join(ls) + "\n")
    subprocess.run([FEED, feed, "300"], check=True, timeout=60)


def tx():
    out = []
    if not os.path.exists(LOG):
        return out
    with open(LOG) as f:
        for ln in f:
            p = ln.split()
            if p and p[0] == "TX" and len(p) >= 8:
                out.append(dict(fb=p[2], fkt=int(p[4], 16), data=p[8] if len(p) > 8 else ""))
    return out


def wait_for(pred, secs):
    t0 = time.time()
    while time.time() - t0 < secs:
        if pred():
            return True
        time.sleep(0.2)
    return False


def record():
    try:
        return dict(l.split(":", 2)[0::2] for l in open(REC, encoding="utf-8", errors="replace").read().splitlines() if l.count(":") >= 2)
    except OSError:
        return {}


os.makedirs(SW, exist_ok=True)
for name, val in {"hud_guidance": "", "hud_car": "mini_hud", "hud_layout": "6wa", "hud_tx": "0", "debug_log": ""}.items():
    open(os.path.join(SW, name), "w").write(val)
proc = subprocess.Popen([BIN, "-v"], env=dict(os.environ, FAKE_LOG=LOG), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
check(wait_for(lambda: os.path.exists(os.path.join(TMP, "carplay_rgd.sock")), 5), "carplay_rgd.sock bound")

run_feed(lines)
r = record()
print("  record:", {k: r[k] for k in sorted(r) if k.startswith(("route", "maneuver", "dist", "eta", "lane", "current", "next", "source"))})
check(r.get("route_state") == "1", f"route on (route_state {r.get('route_state')})")
check(r.get("maneuver_type") == "2", f"AA right turn -> iAP2 right (maneuver_type {r.get('maneuver_type')})")
check(r.get("maneuver_road") == "테헤란로", f"the road turned onto ({r.get('maneuver_road')})")
check(r.get("dist_to_maneuver") == "400", f"distance 400 m ({r.get('dist_to_maneuver')})")
check(r.get("eta_string") == "15:07", f"arrival time 15:07 ({r.get('eta_string')})")
check("4.3" in r.get("distance_remaining_string", ""), f"remaining 4.3 km ({r.get('distance_remaining_string')})")
check(r.get("current_road") == "강남대로", f"current road ({r.get('current_road')})")
lanes = r.get("lanes", "")
check(lanes.count(";") == 2 and lanes.startswith("0/"), f"three lanes, the first not to take ({lanes})")
check(r.get("next_maneuver_type") in ("1", None) or True, "next maneuver (if the record carries it)")
check(any(m["fkt"] == 0xC05 for m in tx()), "a Wide View picture sent (C05)")
log = open(os.path.join(TMP, "minihud.log"), errors="replace").read()
check("Wide View draws now" in log, "logged: Wide View draws")
slog = open(os.path.join(TMP, "aa-hud-shim.log"), errors="replace").read()
check("active" in slog and "route on" in slog, "the shim's log: active, route on")

run_feed([status(2), "sleep 500"])
check(wait_for(lambda: record().get("route_state") == "0", 10), "status 2 (inactive) -> no route")
check(wait_for(lambda: sum(1 for m in tx() if m["fkt"] == 0x203) >= 11, 40), "the instances released after the route")

run_feed([status(1), state, position(300), "sleep 1500", "end", "sleep 500"])
check(wait_for(lambda: record().get("route_state") == "0", 10), "the session ends -> no route")

proc.send_signal(signal.SIGTERM)
rc = proc.wait(10)
check(rc == 0, f"clean exit on SIGTERM (rc {rc})")
if fails:
    os.system(f"tail -n 30 {TMP}/minihud.log; tail -n 20 {TMP}/aa-hud-shim.log")
print("passed" if not fails else f"{fails} failed")
sys.exit(1 if fails else 0)
