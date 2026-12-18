#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert the upstream Mineclonia mob registrations and BB3D files to C.

No game-time mesh parser. Bind-space points are shared between faces of
each articulated section. UV orientation is pre-baked into low-cost tile
indices. All runtime geometry math, including joint motion, uses Q16.16.
"""
from pathlib import Path
from collections import Counter
from fractions import Fraction
from functools import lru_cache
from PIL import Image
import sys, json, gzip, hashlib, re
from b3d import load,ONE
root=Path(__file__).resolve().parents[1]
src=Path(sys.argv[1])/'mods/ENTITIES/mobs_mc'
game=root/'src/game'
data=root/'third_party/Mineclonia'
ids=json.loads((data/'ids.json').read_text())
def records(name):
    with gzip.open(data/('smart-'+name+'.jsonl.gz')) as f:
        return {d['name']:d for d in (json.loads(line,parse_float=Fraction) for line in f)}
base=['','pig','cow','sheep','chicken','zombie','skeleton','friend','villager','iron_golem','creeper','enderman','piglin','blaze','spider']
meta=records('entities')
items=records('items')
eggs=sorted(k[8:] for k,v in items.items() if k.startswith('mobs_mc:') and v.get('title') and not (v.get('groups') or {}).get('not_in_creative_inventory'))
names=base+[s for s in eggs if s not in base]+['wither']
assert len(eggs)==63 and all('mobs_mc:'+s in meta for s in eggs)
def cname(i):
    return 'BEAST_'+names[i].upper()
text=(game/'classic.inc').read_text()
palette=[int(x) for x in text.split('indexed_palette[256]={')[1].split('}')[0].split(',')]
colors=[((n>>8)&248,(n>>3)&252,(n<<3)&248) for n in palette]
@lru_cache(None)
def color(pixel):
    x,y,z,a=pixel
    if a<64:return 0
    return min(range(1,256),key=lambda i:3*(colors[i][0]-x)**2+4*(colors[i][1]-y)**2+2*(colors[i][2]-z)**2)
checks={}
def original(path):
    checks[str(path.relative_to(src.parents[1]))]=hashlib.sha256(path.read_bytes()).hexdigest()
    return path
@lru_cache(None)
def skin(file):
    return Image.open(original(src/'textures'/file)).convert('RGBA')
@lru_cache(None)
def tropical():
    # Bake the two colorize operations from tropical_fish.lua once.
    base=skin('extra_mobs_tropical_fish_a.png')
    over=skin('extra_mobs_tropical_fish_pattern_a_2.png')
    out=base.copy()
    for y in range(out.height):
        for x in range(out.width):
            r,g,b,a=base.getpixel((x,y))
            red,green,blue=255,153,102
            p=tuple((v*128+c*127)//255 for v,c in zip((r,g,b),(red,green,blue)))
            if over.getpixel((x,y))[3]>=128:p=(80,191,230)
            out.putpixel((x,y),p+(a,))
    return out

horses=('horse','skeleton_horse','zombie_horse')
@lru_cache(None)
def armored(base,material):
    path=src.parents[1]/'ITEMS/mcl_mobitems/textures'/f'mcl_mobitems_horse_armor_{material}.png'
    a=Image.open(original(path)).convert('RGBA')
    return Image.alpha_composite(skin(base),a)
def image(s,part,mat):
    if s=='tropical_fish':return tropical()
    if s=='wither':return skin('mobs_mc_wither_armor.png' if mat else 'mobs_mc_wither.png')
    layers=meta['mobs_mc:'+s].get('skin') or []
    if s=='wolf':
        if mat!=0:return
        layers=['mobs_mc_wolf.png']
    if s=='husk':
        if mat!=1:return
        layers=['mobs_mc_husk.png'];mat=0
    if s=='snowman' and part:return
    if s=='slime_big' and part:return
    if s=='strider' and part:return skin('mobs_mc_pig_saddle.png')
    if s in ('horse','donkey','mule','skeleton_horse','zombie_horse'):
        if not part:return
        mat=1
    if not layers:return
    file=layers[max(0,mat)] if mat<len(layers) else ''
    if file in ('','blank.png','mobs_mc_empty.png'):return
    return skin(file.split('^')[0])

def movement(joint,s):
    n=joint.lower()
    if s=='wither':
        return {'body.low':9, 'minihead.left':5, 'minihead.right':6}.get(n,0)
    if s in ('ghast','squid','glow_squid','guardian','guardian_elder'):
        if 'head' not in n and 'body' not in n and n:
            return 5 if 'left' in n else 6
    if any(k in n for k in ('ear','eye','hair','nose','head','body')):return 0
    if any(k in n for k in ('wing','fin.')):
        return 7 if 'left' in n else 8
    if 'tail' in n:return 9
    if any(k in n for k in ('leg','arm.','foot','paw')):
        return (3 if 'back' in n or 'hind' in n or 'arm.' in n else 1)+(1 if 'left' in n else 0)
    return 0
cache={}
def sample(skin,uv):
    key=(id(skin),uv)
    if key in cache:return cache[key]
    # Bilinear interpolation of UV at texel centres with exact nearest
    # sampling. Explicitly preserve mirrored orientations and cutout holes.
    w,h=skin.size
    def row(j):
        def point(x,n):
            return tuple((uv[0][i]*(32-x)+uv[1][i]*x)*(32-j)+(uv[3][i]*(32-x)+uv[2][i]*x)*j for i in (0,1))
        a=point(1,j);b=point(31,j)
        ua,va=a[0]*w,a[1]*h
        du,dv=(b[0]*w-ua)//15,(b[1]*h-va)//15
        return (color(skin.getpixel((max(0,min(w-1,(ua+x*du)>>26)),max(0,min(h-1,(va+x*dv)>>26))))) for x in range(16))
    value=bytes(v for j in range(1,32,2) for v in row(j))
    cache[key]=value
    return value

@lru_cache(None)
def image_spawn():
    return skin('mobs_mc_wither_invulnerable.png')
@lru_cache(None)
def armor_repeat():
    tex=skin('mobs_mc_wither_armor.png')
    out=Image.new('RGBA',(192,192))
    for y in range(3):
        for x in range(3):out.paste(tex,(64*x,64*y))
    return out
def geometry(s, overlay=None):
    m=meta['mobs_mc:'+s]
    brushes=load(original(src/'models'/m['props']['mesh']))
    parts=[];seen=set()
    for ix,b in enumerate(brushes):
        assert b.trs==(0,0,0,ONE,ONE,ONE,ONE,0,0,0),(s,b.trs)
        for (mat,tri),(mat2,tri2) in zip(b.faces[::2],b.faces[1::2]):
            assert mat==mat2
            skin=image(s,ix,mat)
            if skin is None:continue
            # Rotate the first triangle until its shared edge is C -> A.
            a,c,d=tri
            for _ in range(3):
                if a in tri2 and d in tri2:break
                a,c,d=c,d,a
            indexes=(a,c,d,next(i for i in tri2 if i not in tri))
            uv=tuple(b.uv[i] for i in indexes)
            # The Wither model repeats its base twice and its shell four
            # times. Keep just one face at each location in each layer.
            if s=='wither':
                key=(mat,tuple(sorted(b.points[i] for i in indexes)))
                if key in seen:continue
                seen.add(key)
                # Wither's first copy winds inwards, opposite the other
                # models. Reorder the UVs and corners together.
                indexes=(indexes[0],indexes[3],indexes[2],indexes[1])
                uv=tuple(b.uv[i] for i in indexes)
                if mat:
                    # The shell wraps on both axes. Offset the 64x64 UV
                    # into a 3x3 repeat without splitting the polygon.
                    uv=tuple(((x+ONE)//3,(y+ONE)//3) for x,y in uv)
                    skin=armor_repeat()
            tile=sample(skin,uv)
            alternatives=()
            if s=='wither' and not mat:
                glow=sample(image_spawn(),uv)
                alternatives=(glow,)*5
            if ix==1 and s in horses:
                base=m['skin'][1].split('^')[0]
                alternatives=tuple(sample(armored(base,mtrl),uv) for mtrl in ('leather','copper','iron','gold','diamond'))
                if all(a==tile for a in alternatives):alternatives=()
            if not any(tile) and not alternatives:continue
            if overlay is not None:tile=sample(overlay,uv)
            saddle=(ix==2 and s in horses+('donkey','mule')) or (ix==1 and s=='strider') or (s=='wither' and mat==1)
            joints=Counter(b.joints.get(i,('',0))[0] for i in indexes)
            joint=joints.most_common(1)[0][0]
            group=movement(joint,s)
            pos=tuple(b.points[k] for k in indexes)
            parts.append((pos,tile,group,saddle,alternatives))
    assert parts,(s,m.get('skin'))
    pos=[p for poly,t,g,saddle,alts in parts if not saddle for p in poly]
    bottom=min(p[1] for p in pos)
    top=max(p[1] for p in pos)
    size=m['box'][4]-m['box'][1]
    # Collision sizes are in block units. Coordinates are compact signed
    # Q8.8 on disk. Lossless expansion by eight bits in the native path.
    scale=Fraction(size*256,top-bottom)
    # Swimming meshes may be much longer than their hit box is tall.
    # Luanti renders these files in tenths of a block at visual_size 3.
    if s in ('cod','glow_squid','squid','salmon','tropical_fish','dolphin'):
        scale=Fraction(3*256,10*ONE)
    elif s in ('pufferfish','axolotl'):
        scale=Fraction(256,10*ONE)
    # In mobs_mc these three registrations specify rotate = 180.
    facing=-1 if s in ('axolotl','dolphin','cod') else 1
    def convert(p):
        return round(p[0]*scale*facing), round((p[1]-bottom)*scale), round(p[2]*scale*facing)
    return [(tuple(convert(p) for p in poly),tile,g,saddle,alts) for poly,tile,g,saddle,alts in parts]
def values(a):return ','.join(map(str,a))
tiles={}
vertices=[]
faces=[]
models={}
joints=[]
gear={}
def collar_masks():
    # Retain the same visible faces and per-face UV orientation as the
    # original model conversion. These 64x32 overlays are nearly uniform
    # grey. Store only their cutout coverage, then tint in the game palette.
    shapes={}
    atlas=[]
    notes=[]
    for s,path in [('cat',src/'textures/mobs_mc_cat_collar.png'),
                   ('wolf',src/'textures/mobs_mc_wolf_collar.png')]:
        img=Image.open(path).convert('RGBA')
        assert img.size==(64,32)
        cache.clear()
        mesh=geometry(s,img)
        row=[]
        for pts,tile,group,saddle,alt in sorted(mesh,key=lambda v:v[3]):
            if len(set(pts))<3:continue
            mask=tuple(sum(1<<x for x in range(16) if tile[y*16+x]) for y in range(16))
            # The long torso compresses the cat's entire band into one
            # texel. Carry the same cutout one row under the neck seam so
            # the shorter screen projection cannot hide it behind the head.
            if s=='cat' and mask[0] and not any(mask[1:]):
                mask=(mask[0],mask[0])+mask[2:]
            row.append(shapes.setdefault(mask,len(shapes)+1) if any(mask) else 0)
        assert len(row)==66 and any(row)
        notes.append('/* '+path.name+' '+hashlib.sha256(path.read_bytes()).hexdigest()+' */')
        atlas.append('{'+values(row)+'},')
        print(s,'collar on faces',[i for i,v in enumerate(row) if v])
    assert 0<len(shapes)<32
    lines=['/* Generated by tools/creatures.py --collars. Cat, then wolf. */']+notes
    lines+=['static const uint8_t collar_index[2][66]={']+atlas+['};']
    lines+=['static const uint16_t collar_rows[][16]={']+['{'+values(row)+'},' for row in shapes]+['};']
    (game/'collars.inc').write_text('\n'.join(lines)+'\n')
if '--collars' in sys.argv:
    collar_masks()
    sys.exit()
def output(s,idx):
    mesh=geometry(s)
    local={}
    start=len(faces)
    bare=None
    for points,tile,grp,saddle,alts in sorted(mesh,key=lambda v:v[3]):
        if saddle and bare is None:bare=(len(local),len(faces)-start)
        offset=bare[0] if saddle else 0
        ids4=[local.setdefault(p+(grp,saddle),len(local))-offset for p in points]
        assert min(ids4)>=0 and max(ids4)<256
        if len(set(ids4))<3:continue
        tx=tiles.setdefault(tile,240+len(tiles))
        a,b,c,d=points
        p=[b[i]-a[i] for i in range(3)]
        q=[c[i]-a[i] for i in range(3)]
        normal=[p[(i+1)%3]*q[(i+2)%3]-p[(i+2)%3]*q[(i+1)%3] for i in range(3)]
        axis=max(range(3),key=lambda i:abs(normal[i]))
        shadow=(2,(0 if normal[1]>0 else 3),1)[axis]
        if sum(bool(c) for c in tile)<225:shadow|=4
        if saddle:shadow|=8
        if alts:
            choices=tuple(tiles.setdefault(a,240+len(tiles)) for a in alts)
            shadow|=gear.setdefault(choices,len(gear)+1)<<4
        faces.append(ids4+[tx,shadow])
    pivot=[]
    for g in range(1,10):
        pts=[p for p in local if p[3]==g]
        def mid(i):return (min(p[i] for p in pts)+max(p[i] for p in pts))//2
        if not pts:pivot.append((0,0,0));continue
        x=mid(0) if g<7 else min((p[0] for p in pts),key=abs)
        pivot.append((x,max(p[1] for p in pts) if g!=9 else mid(1),mid(2) if g!=9 else max(p[2] for p in pts)))
    bare=bare or (len(local),len(faces)-start)
    models[idx]=(len(vertices),len(local),start,len(faces)-start,*bare)
    vertices.extend(point[:4] for point in local);joints.append(pivot)
    print('%-20s %4d verts, %4d quads, %4d cumulative tiles'%(s,len(local),len(faces)-start,len(tiles)))
for idx,s in enumerate(names):
    if idx>=len(base):output(s,idx)
print('Vertices',len(vertices),'quads',len(faces),'tiles',len(tiles),'peak',max(t[1] for t in models.values()))

skulls=[]
for suffix in ('','_strong'):
    im=skin('mobs_mc_wither_projectile'+suffix+'.png')
    assert im.size==(8,48)
    for j in range(6):
        face=im.crop((0,j*8,8,(j+1)*8)).resize((16,16),Image.Resampling.NEAREST)
        pix=bytes(color(c) for c in face.getdata())
        skulls.append(tiles.setdefault(pix,240+len(tiles)))
assert len(gear)<4096 and len(tiles)+240<=3838
notice='/* Generated by tools/creatures.py using the upstream Mineclonia 0.124.1 assets. */'
(data/'used-models.sha256').write_text(''.join(f'{s}  {k}\n' for k,s in sorted(checks.items())))
with (root/'src/engine/skin_size.h').open('w') as f:
    print(notice,f'#define SKIN_TILES {len(tiles)+240}',sep='\n',file=f)
with (game/'animals.inc').open('w') as f:
    print(notice,'static const uint8_t animals[SKIN_TILES-240][256]={',sep='\n',file=f)
    for t in tiles:print('{'+values(t)+'},',file=f)
    print('};',file=f)
with (game/'zoo.inc').open('w') as f:
    print('static const uint16_t skull_tiles[12]={'+values(skulls)+'};',file=f)
    print(notice,'static const ModelPoint points[]={',sep='\n',file=f)
    for v in vertices:print('{'+values(v)+'},',file=f)
    print('};\nstatic const ModelFace surfaces[]={',file=f)
    for v in faces:print('{'+values(v)+'},',file=f)
    print('};\nstatic const uint16_t armor_skin[][5]={',file=f)
    for k in gear:print('{'+values(k)+'},',file=f)
    print('};\nstatic const Model model[]={',file=f)
    for idx,p in models.items():
        v=joints[idx-len(base)]
        print('{'+values(p)+',{'+','.join('{'+values(z)+'}' for z in v)+'}},',file=f)
    print('};',file=f)
slots=[ids['mobs_mc:'+s] for s in eggs]
assert slots==sorted(slots)
with (game/'roster.h').open('w') as f:
    print(notice,'#ifndef MCL_ROSTER_H','#define MCL_ROSTER_H','enum {',sep='\n',file=f)
    for idx in range(len(base),len(names)):
        print(f'    {cname(idx)}={idx},',file=f)
    print(f'    BEAST_FOX,BEAST_GOAT,BEAST_PANDA,BEAST_BEE,MOB_TYPES,FIRST_EGG={min(slots)},LAST_EGG={max(slots)},EGG_COUNT={len(slots)},MAX_POINTS={max(t[1] for t in models.values())}',file=f)
    print('};\n#endif',file=f)
loot={'cat':'THREAD','cave_spider':'THREAD','cod':'RAW_FISH','dolphin':'RAW_FISH','donkey':'MCL_LEATHER',
      'drowned':'FLESH','evoker':'TOTEM','ghast':'1495','glow_squid':'1496','guardian':'1759','guardian_elder':'1759',
      'hoglin':'PORK','horse':'MCL_LEATHER','husk':'FLESH','illusioner':'MCL_ARROW','llama':'MCL_LEATHER',
      'magma_cube_big':'1504','mooshroom':'BEEF','mule':'MCL_LEATHER','parrot':'MCL_FEATHER','piglin_brute':'GOLD_NUGGET',
      'pillager':'MCL_ARROW','polar_bear':'RAW_FISH','pufferfish':'PUFFER','rabbit':'1511','ravager':'SADDLE','salmon':'RAW_SALMON',
      'shulker':'1517','skeleton_horse':'MCL_BONE','slime_big':'SLIME_GEL','snowman':'SNOWBALL','squid':'INK_SAC','stray':'MCL_BONE',
      'strider':'THREAD','trader_llama':'MCL_LEATHER','tropical_fish':'RAW_CLOWN','villager_zombie':'FLESH',
      'wither':'NETHER_STAR','vindicator':'EMERALD','witch':'1678','witherskeleton':'MCL_BONE','zombie_horse':'FLESH','zombified_piglin':'GOLD_NUGGET'}
with (game/'traits.inc').open('w') as f:
    print(notice,file=f)
    print('const Kind spawn_eggs[EGG_COUNT]={'+values(slots)+'};',file=f)
    print('static const uint8_t egg_type[LAST_EGG-FIRST_EGG+1]={'+values(f'[{k-min(slots)}]={names.index(s)}' for k,s in zip(slots,eggs))+'};',file=f)
    props={k:[] for k in ('HP','HEIGHT','WIDTH','LOOT','TRAITS','HIT','PACE')}
    for idx in range(len(base),len(names)):
        s=names[idx];m=meta['mobs_mc:'+s];info=m['fields'];box=m['box']
        flags=[]
        if info.get('type')=='monster':flags.append('ANGRY')
        if s in ('axolotl','cod','dolphin','glow_squid','guardian','guardian_elder','pufferfish','salmon','squid','tropical_fish'):flags.append('SWIMS')
        if s in ('ghast','bat','parrot','vex','wither'):flags.append('WINGS_AI')
        if s in ('zombie_horse','skeleton_horse','stray','wither_skeleton','witherskeleton','wither','drowned','villager_zombie','husk','zombified_piglin'):flags.append('UNDEAD')
        if s in ('cave_spider','silverfish','endermite'):flags.append('BUG')
        if info.get('fire_resistant') or s in ('strider','ghast','magma_cube_big','witherskeleton','zombified_piglin'):flags.append('FIREPROOF')
        if s in ('horse','donkey','mule','zombie_horse','skeleton_horse'):flags.append('EQUINE')
        if s in ('pillager','stray','illusioner','witch','evoker','shulker','ghast','guardian','guardian_elder'):flags.append('RANGED')
        row=[max(1,round(m['props']['hp_max'])),round(ONE*(box[4]-box[1])),round(ONE*box[3]),loot.get(s,0),
             '|'.join(flags) or '0',round(info.get('damage') or 3),max(2048,min(8300,round(info.get('movement_speed',5)*850)))]
        if s=='wither':row[0]=225  # sole half-heart pair, remainder in a flag bit
        for k,v in zip(props,row):props[k].append(f'[{cname(idx)}]={v}')
    for k,row in props.items():print('#define MORE_'+k+' '+values(row),file=f)
