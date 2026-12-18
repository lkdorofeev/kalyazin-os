#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Import the Mineclonia clock, compass and map swatches exactly."""
import argparse, gzip, hashlib, json, pathlib
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument('game',type=pathlib.Path,nargs='?',default=pathlib.Path('mineclonia'))
p.add_argument('--out',type=pathlib.Path)
args=p.parse_args()
src=args.game/'mods'
root=pathlib.Path(__file__).resolve().parents[1]
game=args.out or root/'src/game'
game.mkdir(parents=True,exist_ok=True)
lib=root/'third_party/Mineclonia'
hashes=[]
def source(path,override=None):
    f=src/'ITEMS'/path
    hashes.append(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+str(f.relative_to(src)))
    return f
def rgb565(r,g,b,a):
    if a<128:return 0
    return max(1,(r>>3)<<11|(g>>2)<<5|(b>>3))
art=['/* Frames from Mineclonia, converted to RGB565 by tools/navigation.py. */',
     'static const Pixel instrument_pixels[128][256]={']
for folder,name,count in [('clock','clock',64),('compass','compass',32),('compass','recovery_compass',32)]:
    for frame in range(count):
        im=Image.open(source(f'mcl_{folder}/textures/mcl_{folder}_{name}_{frame:02d}.png',
                f'item/{name}_{frame:02d}.png')).convert('RGBA')
        assert im.size==(16,16)
        art.append('{'+','.join(str(rgb565(*px)) for px in im.getdata())+'},')
art.append('};')
for name in ('map_background','player_arrow','player_dot'):
    sprite=Image.open(source('mcl_maps/textures/mcl_maps_'+name+'.png',
             'map/decorations/player.png' if name=='player_arrow' else None)).convert('RGBA')
    if name=='player_arrow' and sprite.size==(8,8):
        assert not sprite.crop((0,0,1,8)).getbbox()
        sprite=sprite.crop((1,0,8,8))
    if name=='player_arrow':assert sprite.size==(7,8)
    pixels=[rgb565(*p) for p in sprite.getdata()]
    art.append(f'static const Pixel guide_{name}[]={{')
    for i in range(0,len(pixels),sprite.width):
        art.append(','.join(map(str,pixels[i:i+sprite.width]))+',')
    art.append('};')
# Keep both map badges in RGB565 just like the moving dials. The shared
# world palette loses several parchment shades, particularly on a filled
# map. In Mineclonia the opaque markings are colored black on that item.
for item,kind in [('map_empty','map'),('map_filled','filled_map')]:
    tile=Image.open(source('mcl_maps/textures/mcl_maps_'+item+'.png',
                           'item/'+kind+'.png')).convert('RGBA')
    assert tile.size==(16,16)
    pixels=[rgb565(*p) for p in tile.getdata()]
    if kind=='filled_map':
        overlay=Image.open(source('mcl_maps/textures/mcl_maps_map_filled_markings.png',
                                  'item/filled_map_markings.png')).convert('RGBA')
        assert overlay.size==tile.size
        for i,(_,_,_,a) in enumerate(overlay.getdata()):
            if a>=128:pixels[i]=rgb565(0,0,0,a)
    art.append('static const Pixel guide_'+item+'[256]={'+','.join(map(str,pixels))+'};')
art.append('#define guide_village guide_player_dot')
(game/'instruments.inc').write_text('\n'.join(art)+'\n')
swatches=json.loads(source('mcl_maps/colors.json').read_text())
ids=json.loads((lib/'ids.json').read_text())
groups={i['name']:i.get('groups') or {} for i in map(json.loads,gzip.open(lib/'smart-items.jsonl.gz','rt'))}
def color(k):
    if not k or k=='air':return 0
    v=swatches.get(k)
    if not v:
        if groups[k].get('leaves'):v=[61,99,44,189]
        elif groups[k].get('water'):v=[38,98,129,224]
        elif groups[k].get('lava'):v=[226,88,10]
        else:return 0
    if isinstance(v[0],list):v=v[min(5,len(v)-1)]
    r,g,b,a=(v+[255])[:4]
    return int(a)<<24|int(r)<<16|int(g)<<8|int(b)
data=[color(k) for k in sorted(ids,key=ids.get)]
(game/'mapcolors.inc').write_text('/* Mineclonia mcl_maps swatches, indexed by native node ID. */\nstatic const uint32_t swatch[ITEMS]={\n'+
    '\n'.join(','.join('0x%08xu'%c if c else '0' for c in data[i:i+16])+',' for i in range(0,len(data),16))+'\n};\n')
((args.out or lib)/'navigation.sha256').write_text('\n'.join(hashes)+'\n')
print(f'128 instrument frames and two map icons, {sum(1 for c in data if c)} map colors')
