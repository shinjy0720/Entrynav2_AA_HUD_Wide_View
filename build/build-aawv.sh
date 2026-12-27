#!/usr/bin/env bash
# EntryNav2 Android Auto HUD Wide View payload.
#   build/build-aawv.sh <dist>
# Puts in <dist>/aahud/:
#   bin/aa-hud-shim.so   our shim (aa/en2_aawv_shim.c): LD_PRELOAD into entry-aad, Android Auto guidance -> iAP2 -> Wide View
#   entry-aad.wrapper    /opt/aa/entry-aad's replacement (the original kept as entry-aad.orig)
# No renderer: the EntryNav2 Wide View (mini_hud, "EntryNav2 CarPlay HUD") draws. 32-bit ARM, glibc 2.15 (EntryNav2).
set -euo pipefail
DIST="$1"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
ZIG="${ZIG:-zig}"
command -v "$ZIG" >/dev/null 2>&1 || ZIG="python3 -m ziglang"
mkdir -p "$DIST/aahud/bin"
echo "[1/2] aa-hud-shim.so"
$ZIG cc -target arm-linux-gnueabihf.2.15 -mcpu=cortex_a15+neon -O2 -Wall -Wextra -Werror -shared -fPIC -std=gnu11 \
  -I"$HERE/aa" "$HERE/aa/en2_aawv_shim.c" -ldl -lpthread -Wl,-soname,aa-hud-shim.so -o "$DIST/aahud/bin/aa-hud-shim.so"
chmod 0755 "$DIST/aahud/bin/aa-hud-shim.so"
echo "[2/2] wrapper"
cp "$HERE/wrapper/entry-aad" "$DIST/aahud/entry-aad.wrapper"
chmod 0755 "$DIST/aahud/entry-aad.wrapper"
python3 - "$DIST/aahud/bin/aa-hud-shim.so" <<'PY'
import struct, sys
h = open(sys.argv[1], "rb").read(20)
ok = h[:4] == b"\x7fELF" and h[4] == 1 and h[5] == 1 and struct.unpack("<H", h[18:20])[0] == 40
print(("OK  " if ok else "BAD ") + "aa-hud-shim.so: 32-bit ARM")
sys.exit(0 if ok else 1)
PY
