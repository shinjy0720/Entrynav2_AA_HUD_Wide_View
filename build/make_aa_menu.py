#!/usr/bin/env python3
"""The AA HUD menu: a copy of the EntryNav2 Wide View menu (Entrynav2_Carplay_Hud_Wide_View en2wv/menu) made our own plugin.

    python3 build/make_aa_menu.py <en2wv/menu dir> <out dir>

Its own plugin name (En2AaHudMenu), Etch connector (208: MiniHudMenu 207, EntryAad 210), image id (57101), title "AA HUD 고급설정";
the switch folder /var/local/data/aahud is given at build time (MHM_DEFS). The rows stay those of the CarPlay menu: the AA renderer is
the same renderer. Each replacement must hit, else the source changed and the build stops.
"""
import os
import shutil
import sys

src, out = sys.argv[1:3]
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(src, out)
SUBS = {
    'make_menu.py': [("NAME = 'MiniHudMenu'", "NAME = 'En2AaHudMenu'"), ('CONNECTOR = 207', 'CONNECTOR = 208'),
                     ("('top', 'CP HUD 고급설정', [", "('top', 'AA HUD 고급설정', ["),
                     ("'CarPlay 길안내 HUD에 표시'", "'Android Auto 길안내 HUD에 표시'"),
                     ('imageId="57001"', 'imageId="57101"'), ("('57001.png'", "('57101.png'")],
    'mhm.cpp': [('"CP HUD Advanced (EntryNav2)"', '"AA HUD Advanced (EntryNav2)"')],
}
for name, pairs in SUBS.items():
    p = os.path.join(out, name)
    s = open(p, encoding='utf-8').read()
    for a, b in pairs:
        if a not in s:
            sys.exit('make_aa_menu: not found in %s: %s' % (name, a))
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8').write(s)
for root, _, files in os.walk(out):  # every other mention of the plugin's name (symbols, files, logs)
    for f in files:
        p = os.path.join(root, f)
        try:
            s = open(p, encoding='utf-8').read()
        except UnicodeDecodeError:
            continue
        if 'MiniHudMenu' in s:
            open(p, 'w', encoding='utf-8').write(s.replace('MiniHudMenu', 'En2AaHudMenu'))
print('AA HUD menu source in', out)
