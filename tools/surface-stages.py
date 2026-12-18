#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack the crack opacity masks supplied with Mineclonia. No texture redraw."""
import sys
from pathlib import Path
from PIL import Image

root=Path(sys.argv[1]) if len(sys.argv)>1 else Path('mineclonia')
source=root/"mods/HUD/mcl_base_textures/textures/crack_anylength.png"
with Image.open(source) as image:
    assert image.size==(16,160)
    alpha=image.convert("RGBA").getchannel("A").tobytes()
out=["/* Supplied Mineclonia crack_anylength.png. See third_party/Mineclonia. */",
     "static const unsigned char crack_alpha[10][256]={"]
for j in range(10):
    out.append("{")
    for y in range(16):
        at=j*256+y*16
        out.append(" "+",".join(str((b*32+127)//255) for b in alpha[at:at+16])+",")
    out.append("},")
out.append("};")
(Path(__file__).resolve().parents[1]/"src/game/surface.inc").write_text("\n".join(out)+"\n")
