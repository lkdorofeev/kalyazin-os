# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build an isolated, disposable texture bank using unmodified Mineclonia 0.124.1.

Only names and registry properties live in the repository. Media and converted
models stay in the build directory. No executable from the data tree is loaded.
"""
import argparse
from pathlib import Path
from functools import lru_cache
import json, gzip, re, sys, subprocess, shutil
from PIL import Image, ImageFont, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('source', type=Path, help='Unpacked Mineclonia 0.124.1 game')
parser.add_argument('output', type=Path, help='Private build directory')
parser.add_argument('wallpaper', type=Path, help='Kalyazin RGB565 RLE')
args = parser.parse_args()
mcl = args.source.resolve()
stage = args.output.resolve()
if not (mcl/'README.md').is_file() or 'Version: 0.124.1' not in (mcl/'README.md').read_text():
    parser.error('Provide the Mineclonia 0.124.1 game directory')
if stage in (ROOT, mcl) or mcl in stage.parents or stage in ROOT.parents:
    parser.error('Use a separate output directory')
if stage.exists() and any(stage.iterdir()):
    parser.error('Build into an empty directory')
game = stage/'src/game'
engine = stage/'src/engine'
registry = stage/'third_party/Mineclonia'
mobs = registry/'mobs'
for d in (game,engine,mobs,stage/'tools',stage/'assets'):
    d.mkdir(parents=True,exist_ok=True)
for path in (ROOT/'tools').glob('*.py'):
    shutil.copyfile(path,stage/'tools'/path.name)
for name in ('catalog.inc','spells.inc','rules.h','expansion.h'):
    shutil.copyfile(ROOT/'src/game'/name,game/name)
shutil.copyfile(ROOT/'src/engine/atlas.c',engine/'atlas.c')
shutil.copyfile(args.wallpaper,stage/'assets/rt64.rle')
for name in ('items','entities'):
    data=(ROOT/'data'/(name+'.jsonl')).read_bytes()
    (registry/('smart-'+name+'.jsonl.gz')).write_bytes(gzip.compress(data,mtime=0))
rows = [json.loads(line) for line in (ROOT/'data/items.jsonl').read_text().splitlines()]
names = ['air'] + sorted({row['name'] for row in rows}-{'air',''})
ids = {name:i for i,name in enumerate(names)}
assert len(names)==3606
(registry/'ids.json').write_text(json.dumps(ids))
png = {p.name:p for p in sorted((mcl/'mods').rglob('*.png'))}
for name in sorted(png):
    if name.startswith(('mobs_mc_', 'mcl_skins_character_', 'mcl_minecarts_minecart.',
                        'mcl_boats_texture_oak_boat.', 'extra_mobs_piglin.', 'mcl_end_crystal.')):
        shutil.copyfile(png[name],mobs/name)

def run(tool,*options,dest=None):
    cmd=[sys.executable,'-B',str(stage/'tools'/(tool+'.py')),str(mcl),*options]
    if dest is None:
        subprocess.run(cmd,check=True,cwd=stage)
    else:
        with (game/dest).open('w') as f:
            subprocess.run(cmd,check=True,cwd=stage,stdout=f)

def values(seq):
    return ','.join(map(str,seq))

def rgb565(c):
    r,g,b=c[:3]
    return max(1,((r&248)<<8)|((g&252)<<3)|(b>>3))

def palette():
    # Give terrain twice the area of other samples. Zero is transparent.
    swatches=[]
    for name,path in sorted(png.items()):
        if not name.startswith(('default_','mcl_core_', 'mcl_trees_', 'mobs_mc_','mcl_armor_inv_', 'mcl_wool_','mcl_flowers_')):
            continue
        with Image.open(path) as f:
            pixels=list(f.convert('RGBA').resize((16,16),Image.Resampling.NEAREST).getdata())
        band=[c[:3] for c in pixels if c[3]>=128]
        swatches.extend(band * (2 if name.startswith(('default_','mcl_core_')) else 1))
    swatches.extend([(0,0,0)]*((-len(swatches))%256))
    sheet=Image.new('RGB',(256,len(swatches)//256))
    sheet.putdata(swatches)
    colors=sheet.quantize(colors=237,method=Image.Quantize.MEDIANCUT).getpalette()
    return [0]+[rgb565(colors[i:i+3]) for i in range(0,711,3)]+[rgb565((i,i,i)) for i in range(0,256,15)]
pal=palette()
assert len(pal)==256
rgb=[((c>>8)&248,(c>>3)&252,(c<<3)&248) for c in pal]
@lru_cache(None)
def index(c):
    if len(c)==4 and c[3]<48:
        return 0
    r,g,b=c[:3]
    return min(range(1,256),key=lambda i:3*(rgb[i][0]-r)**2+4*(rgb[i][1]-g)**2+2*(rgb[i][2]-b)**2)
def image(name):
    with Image.open(png[name]) as f:
        return f.convert('RGBA')

def base_tiles():
    # Fallback material IDs follow the engine's four compact color banks.
    # The detailed game atlas from game-art.py supersedes them per face.
    order=['dirt_with_grass','dirt_with_grass','dirt','stone','cobble','wood_oak',
           'tree_oak','tree_oak','leaves_oak','glass','water_source','sand',
           'snowblock','brick_block','wool','obsidian','stone_with_coal','stone_with_iron',
           'stone_with_gold','poppy','dandelion','torch','stonebrick','furnace',
           'chest','bookshelf','bedrock','gravel','wood_oak','stone','wood_oak','cobble']
    meta={row['name'].split(':')[-1]:row.get('tiles') or [row.get('icon','')] for row in rows}
    tiles=[]
    for i,name in enumerate(order):
        files=meta.get(name,['default_stone.png'])
        spec=files[min(2 if i in (1,6) else 0,len(files)-1)]
        path=re.search(r'[A-Za-z0-9_.-]+\.png',spec)
        tile=image(path[0] if path and path[0] in png else 'default_stone.png')
        if tile.height>tile.width:tile=tile.crop((0,0,tile.width,tile.width))
        tile=tile.resize((16,16),Image.Resampling.NEAREST)
        if i in (0,8):
            tile.putdata([(r*88//128,min(255,g*136//128),b*56//128,a) for r,g,b,a in tile.getdata()])
        tiles.append('{'+values(index(c) for c in tile.getdata())+'}')
    (game/'classic.inc').write_text('static const uint16_t indexed_palette[256]={'+values(pal)+'};\n'
        +'static const uint8_t indexed_tiles[][256]={\n'+',\n'.join(tiles)+'};\n'
        +'static const uint8_t tile_index[128]={'+values(list(range(32))*4)+'};\n')
base_tiles()
run('actor-art')
run('creatures')
run('creatures','--collars')
run('game-art')
run('surface-stages')
run('navigation')
run('pack-guard',dest='guard.inc')
run('field-art')

def armor():
    # Use Mineclonia's own wearable layers. Join helmet, torso and boots
    # for the outer model, keeping the leggings separate for animation.
    icons=[]; entries=[]; wear=[]; slots=[]
    for m,metal in enumerate(('leather','copper','chain','iron','gold','diamond','netherite')):
        layers=[Image.new('RGBA',(64,32)) for _ in range(2)]
        for part in ('helmet','chestplate','leggings','boots'):
            key=part+'_'+metal
            layer=image('mcl_armor_'+key+'.png')
            assert layer.size==(64,32)
            layers[int(part=='leggings')].alpha_composite(layer)
            logo=image('mcl_armor_inv_'+key+'.png').resize((16,16),Image.Resampling.NEAREST)
            icons.append([index(c) for c in logo.getdata()])
            entries.append('[%d]=%d,'%(ids['mcl_armor:'+key],len(icons)))
            if not m:
                slots.append([0x9cf3 if c[3]>100 else 0 for c in logo.getdata()])
        wear.extend([index(c) for c in im.getdata()] for im in layers)
    slots.append([0x9cf3 if 2<=y<=13 and abs(2*x-15)<min(11,2*(15-y)) else 0
                  for y in range(16) for x in range(16)])
    mask=image('chestplate_trim.png').resize((16,16),Image.Resampling.NEAREST)
    grad=[0 if a<128 else 1+(r>>5) for r,g,b,a in mask.getdata()]
    with (game/'kit.inc').open('w') as out:
        print('static const uint8_t kit_entry[ITEMS]={\n'+'\n'.join(entries)+'\n};',file=out)
        print('static const Pixel kit_wear_rgb[]={'+values(pal)+'};',file=out)
        print('#define kit_icons_rgb kit_wear_rgb',file=out)
        for key,array,ctype in [('kit_empty',slots,'Pixel'),('kit_icons',icons,'uint8_t'),('kit_wear',wear,'uint8_t')]:
            print('static const %s %s[][%d]={'%(ctype,key,len(array[0])),file=out)
            for row in array:
                print('{'+values(row)+'},',file=out)
            print('};',file=out)
        print('static const uint8_t plate_mask[256]={'+values(grad)+'};',file=out)
        print('static const uint8_t kit_shine[16384]={',file=out)
        for y in range(128):
            print(values(max(0,15-abs(((x+y*3//2)%32)-16)) for x in range(128))+',',file=out)
        print('};',file=out)
armor()

def lettering():
    # Downsample the first DejaVu face in the public desktop atlas. Each
    # game glyph stores eight bitmap rows followed by an advance.
    atlas=(ROOT/'src/ui/atlas.h').read_text()
    data=bytes(map(int,re.findall(r'\d+',atlas.split('char alpha[]={',1)[1].split('};',1)[0])))
    metrics=re.findall(r'\{(\d+),(\d+),(\d+),(\d+),(-?\d+),(-?\d+)\}',atlas)[:95]
    assert len(metrics)==95
    with (game/'glyphs.inc').open('w') as out:
        print('static const uint8_t gamefont[96][9]={',file=out)
        for glyph in metrics:
            offset,w,h,advance,x,y=map(int,glyph)
            mask=Image.frombytes('L',(w,h),data[offset:offset+w*h])
            ww=min(8,max(1,(2*w+1)//3))
            hh=min(8,max(1,(2*h+1)//3))
            mask=mask.resize((ww,hh),Image.Resampling.LANCZOS)
            tile=Image.new('L',(8,8))
            tile.paste(mask,(0,min(8-hh,max(0,6+(y-13)*2//3))))
            lines=[sum((tile.getpixel((i,j))>=82)<<i for i in range(8)) for j in range(8)]
            print('{'+values(lines+[max(v.bit_length() for v in lines) or 3])+'},',file=out)
        print('};',file=out)
lettering()

def meters():
    # Single-pixel beveled meters. All shapes share the half-point cutoff.
    heart=['..##.##..','.#######.','#########','#########','.#######.',
           '..#####..','...###...','....#....','.........']
    shield=['..#...#..','.##...##.','#########','#########','.#######.',
            '.#######.','.#######.','.#######.','.........']
    food=['...####..','..######.','..#######','..#######','..######.',
          '.######..','###......','###......','.#.......']
    def shape(rows):
        for y,row in enumerate(rows):
            for x,c in enumerate(row):
                if c=='.':yield 0
                elif x in (0,8) or y in (0,8) or '.' in (row[x-1],row[x+1],rows[y-1][x],rows[y+1][x]):yield 1
                elif y==2 and x in (2,3):yield 4
                elif y>=4 and (rows[y+1][x-1]=='.' or rows[y+1][x+1]=='.' or y>=5):yield 3
                else:yield 2
    cold=[0,1,0x528a,0x31a6,0x7bcf]
    silver=[0,1,0xdedb,0x9492,0xffff]
    with (game/'bar.inc').open('w') as out:
        print('enum { HEART_EMPTY,HEART_RED,HEART_ABSORB,HEART_POISON,HEART_WITHER };',file=out)
        print('static const uint8_t heart_shape[81]={'+values(shape(heart))+'};',file=out)
        print('static const Pixel heart_ink[][5]={',file=out)
        for fill,shadow,shine in [(0x39c7,0x2124,0x526a),(0xf8a3,0xa0c2,0xfed9),
                                   (0xfdc3,0xcba1,0xffd2),(0x9d63,0x54a2,0xefb0),(0x20a4,0x18c6,0x9c73)]:
            print('{0,0,'+values([fill,shadow,shine])+'},',file=out)
        print('};',file=out)
        for key,rows,inks in [('shield',shield,silver),('shield_off',shield,cold),('shield_half',shield,silver),
                              ('food',food,[0,1,0xdb43,0x9161,0xff78]),('spoiled',food,[0,1,0x95c0,0x63a2,0xfeb3]),
                              ('food_off',food,cold)]:
            pix=[(cold if key=='shield_half' and i%9>=5 else inks)[v] for i,v in enumerate(shape(rows))]
            print('static const Pixel bar_'+key+'[81]={'+values(pix)+'};',file=out)
meters()
run('wilderness')
run('trial-rooms')
run('end-city')
note=image('mcl_particles_note.png')
note=note.crop(note.getbbox()).resize((9,10),Image.Resampling.NEAREST)
mask=[sum((note.getpixel((x,y))[3]>64)<<x for x in range(9)) for y in range(10)]
(game/'note-particle.inc').write_text('const uint16_t note_pixels[10]={'+values(mask)+'};\n')
bubble=image('mcl_particles_bubble.png')
assert bubble.size==(8,8)
pixels=[(r<<16)|(g<<8)|b if a else 0 for r,g,b,a in bubble.getdata()]
table=sorted(set(pixels))
assert len(table)==5 and table[0]==0
(game/'bubble.inc').write_text('static const unsigned rgb[5]={'+values(table)+'};\n'
    +'static const uint8_t sample[64]={'+values(table.index(n) for n in pixels)+'};\n')
print('Local media conversion complete')
