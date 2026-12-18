# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert the upstream Mineclonia model's outward and side UVs to RGB565."""
import sys
from pathlib import Path
from PIL import Image

src=Path(sys.argv[1])/'mods/ITEMS/mcl_shields/textures/mcl_shield_base_nopattern.png'
with Image.open(src) as art:
    if art.size!=(64,64):
        raise SystemExit('Expected the original Mineclonia model atlas')
    rgba=art.convert("RGBA")

def texel(x,y):
    r,g,b,a=rgba.getpixel((x,y))
    if a!=255:
        raise SystemExit('The face includes a transparent texel')
    return f'0x{((r>>3)<<11)|((g>>2)<<5)|(b>>3):04x}'

print("/* Converted by tools/pack-guard.py using the upstream mcl_shield_base_nopattern.png.")
print(" * UVs from mcl_shield.obj. Column zero is the narrow side. */")
print("static const Pixel guard_tile[22][13]={")
for y in range(1,23):
    print('    {'+','.join(texel(x,y) for x in [13,*range(14,26)])+'},')
print('};')
