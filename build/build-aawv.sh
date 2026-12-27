#!/usr/bin/env bash
# EntryNav2 AA HUD payload (standalone: its own renderer, menu and service — nothing of the CarPlay HUD is used or touched).
#   build/build-aawv.sh <dist> <en2wv checkout> <renderer build base> <cerary> <wide view> <version>
#     en2wv checkout       : shinjy0720/Entrynav2_Carplay_Hud_Wide_View (en2wv/build.sh, en2wv/menu)
#     renderer build base  : the "installer" tree that repo's release assembles (tools/ + the MINI patch chain + upstream zips)
# Puts in <dist>/aahud/:
#   bin/aa-hud-shim.so   our shim: LD_PRELOAD into entry-aad, Android Auto guidance -> iAP2 -> /tmp/aahud/carplay_rgd.sock
#   bin/mini_hud_aa      the EntryNav2 Wide View renderer, the same build with its own settings (/var/local/data/aahud) and RAM files
#                        (/tmp/aahud): it draws Android Auto only; the CarPlay one (hud-bridge / mini_hud) is left as it is
#   systemd/en2-aa-hud.service   its own service (/opt/aa-hud/mini_hud_aa)
#   menu/En2AaHudMenu/   the iDrive menu "AA HUD 고급설정" (Connected), switches in /var/local/data/aahud
#   cameras.bin          the speed camera DB (as the Wide View release)
#   entry-aad.wrapper    /opt/aa/entry-aad's replacement (the original kept as entry-aad.orig)
set -euo pipefail
DIST="$1"; EN2WV=$(cd "$2" && pwd); BASE=$(cd "$3" && pwd); CER=$(cd "$4" && pwd); WV=$(cd "$5" && pwd); VER="$6"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
ZIG="${ZIG:-zig}"
command -v "$ZIG" >/dev/null 2>&1 || ZIG="python3 -m ziglang"
export ZIG
mkdir -p "$DIST"
DIST=$(cd "$DIST" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$DIST/aahud/bin" "$DIST/aahud/systemd" "$DIST/aahud/menu/En2AaHudMenu"

echo "[1/5] aa-hud-shim.so"
$ZIG cc -target arm-linux-gnueabihf.2.15 -mcpu=cortex_a15+neon -O2 -s -Wall -Wextra -Werror -shared -fPIC -std=gnu11 \
  -I"$HERE/aa" "$HERE/aa/en2_aawv_shim.c" -ldl -lpthread -Wl,-soname,aa-hud-shim.so -o "$DIST/aahud/bin/aa-hud-shim.so"

echo "[2/5] mini_hud_aa (the EntryNav2 Wide View renderer, AA's own paths)"
EN2_SW_DIR=/var/local/data/aahud EN2_TMP_DIR=/tmp/aahud bash "$EN2WV/en2wv/build.sh" "$BASE" "$CER" "$WV" "$W/r" "aa-$VER"
cp "$W/r/en2hud/bin/mini_hud" "$DIST/aahud/bin/mini_hud_aa"
if strings "$DIST/aahud/bin/mini_hud_aa" | grep -E '^/(tmp/carplay_rgd|tmp/minihud|var/local/data/minihud)'; then
  echo "FAIL: the AA renderer still names the CarPlay renderer's paths (above)"; exit 1
fi

echo "[3/5] iDrive menu 'AA HUD 고급설정' (Connected)"
python3 "$HERE/build/make_aa_menu.py" "$EN2WV/en2wv/menu" "$W/menu"
MHM_DEFS='-DMHM_DIR="/var/local/data/aahud" -DMHM_LOG="/tmp/aahud-menu.log"' bash "$W/menu/build_menu.sh" "$W/m"
cp "$W/m/En2AaHudMenu-connected/"* "$DIST/aahud/menu/En2AaHudMenu/"

echo "[4/5] service, cameras, wrapper"
cp "$HERE/systemd/en2-aa-hud.service" "$DIST/aahud/systemd/"
cp "$BASE/tools/adas/data/cameras.bin" "$DIST/aahud/cameras.bin"
cp "$HERE/wrapper/entry-aad" "$DIST/aahud/entry-aad.wrapper"
chmod 0755 "$DIST/aahud/bin/"* "$DIST/aahud/entry-aad.wrapper"

echo "[5/5] check: 32-bit ARM"
python3 - "$DIST/aahud/bin/aa-hud-shim.so" "$DIST/aahud/bin/mini_hud_aa" "$DIST/aahud/menu/En2AaHudMenu/libEn2AaHudMenu.so" <<'PY'
import struct, sys, os
bad = 0
for f in sys.argv[1:]:
    h = open(f, "rb").read(20)
    ok = h[:4] == b"\x7fELF" and h[4] == 1 and h[5] == 1 and struct.unpack("<H", h[18:20])[0] == 40
    print(("OK  " if ok else "BAD ") + os.path.basename(f))
    bad += not ok
sys.exit(1 if bad else 0)
PY
find "$DIST/aahud" -type f | sort
