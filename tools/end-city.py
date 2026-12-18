#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bake literal Mineclonia end_city templates and their treasure pool.

Run on the host with Python 3 and zstd. No source scripts or embedded Lua
are evaluated. Studio work and tests use exactly the same baked profiles.
"""
import json
import sys
from pathlib import Path
import re,subprocess,collections

root=Path(__file__).resolve().parents[1]
src=Path(sys.argv[1]) if len(sys.argv)>1 else Path('mineclonia')
end=src/'mods/ITEMS/mcl_end'
ids=json.loads((root/'third_party/Mineclonia/ids.json').read_text())

def load(path):
 s=subprocess.check_output(['zstd','-dc',str(path)]).decode()
 dimensions=[int(re.search(r"\b"+k+r"=(\d+)",s)[1]) for k in ("width","height","length")]
 w,h,d=dimensions
 names={int(i):n for i,n in re.findall(r'\[(\d+)\]="([^"]+)"',re.search(r'\bnames=\{([^}]+)\}',s)[1])}
 codes=list(map(int,re.search(r'\bnodes=\{([^}]+)\}',s)[1].rstrip(',').split(',')))
 assert len(codes)==w*h*d
 return dimensions,{(i//(h*d),i//d%h,i%d):(names[c>>8&65535],c&255,c>>24) for i,c in enumerate(codes)}
structures={p.stem[9:]:load(p) for p in sorted((end/"templates").glob("end_city_*.dat"))}

def guardians(p):
    # Read literal node metadata. Content is data, not a Lua program.
    s=subprocess.check_output(['zstd','-dc',str(p)]).decode()
    aliases=dict(re.findall(r'_\[(\d+)\]="((?:[^"\\]|\\.)*)"',s))
    data=s.split('metadata={',1)[-1]
    row=depth=0
    marked=set()
    for m in re.finditer(r'"(?:[^"\\]|\\.)*"|_\[\d+\]|[{}]',data):
        t=m[0]
        if t=='{':
            if not depth: row+=1
            depth+=1
        elif t=='}':
            if not depth: break
            depth-=1
        elif 'mobs_mc:shulker' in (aliases.get(t[2:-1],'') if t.startswith('_') else t):
            marked.add(row)
    return marked

sentinels={k:guardians(end/'templates'/('end_city_'+k+'.dat')) for k in structures}
posts=set()
air=0
purpur=ids['mcl_end:purpur_block']
pillar=ids['mcl_end:purpur_pillar']
brick=ids['mcl_end:end_bricks']
rod=ids['mcl_end:end_rod']
ladder=ids['mcl_core:ladder']
frame=ids['mcl_itemframes:frame']
chest=ids['mcl_chests:chest_small']
brewer=ids['mcl_brewing:stand_000']
floor=ids['mcl_stairs:slab_purpur_block']
blocks={}
used=set()

def quarter(x,z,r):
    return ((x,z),(z,-x),(-x,-z),(-z,x))[r&3]

def piece(key,x,y,z,r=0):
    used.add(key)
    for (i,j,k),(name,code,meta) in structures[key][1].items():
        if meta in sentinels[key]:
            assert name=='mcl_levelgen:structure_block_data', (key,name)
            dx,dz=quarter(i,k,r)
            posts.add((x+dx,y+j,z+dz))
        if name=='air' or name.startswith('mcl_levelgen:'):
            continue
        face=None
        if name.startswith('mcl_walls:endbricks_'):
            # The inventory keeps the new wall family rather than old connection masks.
            name='mcl_walls:endbricks_short_pillar'
        if name.startswith('mcl_brewing:stand_'):
            name='mcl_brewing:stand_000'
        if name.startswith(('mcl_stairs:stair_','mcl_chests:')):
            assert code<4 or 20<=code<=23
            face=code if code<4 else ((-code)&3)|4
        if name=='mcl_itemframes:frame':
            assert key=='ship' and code==2
            face=1  # fixed to the bulkhead on the +x side
        dx,dz=quarter(i,k,r)
        v=ids[name]
        if face is not None:
            v|=(((face&4)|((face+r)&3))<<12)
        blocks[x+dx,y+j,z+dz]=v

def put(x,y,z,k):
    if k: blocks[x,y,z]=k
    else: blocks.pop((x,y,z),None)

def walk(x,y,z,k=purpur):
    put(x,y,z,k)
    put(x,y+1,z,0)
    put(x,y+2,z,0)

# A connected landing, keep and lookout. +X always faces the arrival island.
piece('base_tower',8,-1,8,2)
piece('small_tower_base',-3,14,-3)
piece('small_tower_2_branch',-3,20,-2)
piece('small_tower_building_1',-2,27,-2)
piece('small_tower_building_2',-4,31,-4)
for x in range(-4,5):
    for z in range(-4,5):
        put(x,0,z,purpur if abs(x)<4 and abs(z)<4 else brick)
for x in range(1,10):
    for z in range(-1,2):
        walk(x,0,z,brick if z else purpur)
    if x in (5,8):
        for z in (-2,2):
            put(x,0,z,pillar);put(x,1,z,rod)
# Connect the original floor sections through one uninterrupted climb.
for y in (4,8,12,20,21,30):
    for x in (-1,0,1):
        for z in (-1,0,1): put(x,y,z,purpur)
for y in range(1,33):
    put(0,y,0,ladder)
    if y<20 or y>24: put(0,y,-1,pillar)

# A second, inhabited branch with a loot floor above the roofline.
piece('tower_bridge',-2,21,4,3)
piece('tower_bridge_extension',-2,21,11,3)
piece('house_2layer',-3,21,17)
piece('house_layer_2',-5,25,15)
piece('house_loot_floor',-7,29,13)
piece('roof_layer_2',-6,35,14)
for z in range(1,20): walk(0,21,z)
for y in range(22,32):
    put(0,y,20,ladder)
    put(0,y,21,pillar)
for x in (-3,-2,-1,0,1): walk(x,29,19,brick)
for z in (18,19,20,21): walk(-3,29,z,brick)
put(0,21,20,purpur)
# Floating ship. The sloped dock consists of half-height steps.
piece('tower_bridge',-10,21,-2)
piece('tower_bridge_extension',-17,21,-2)
piece('end_ship_dock_1',-28,21,-3)
piece('ship',-57,22,-4)
for x in range(-18,0): walk(x,21,0)
for n in range(1,11):
    y=21+n//2
    x=-18-n
    walk(x,y,0)
    if n&1:
        put(x,y+1,0,floor)
        put(x,y+3,0,0)
# The gangway lands alongside the rear chest. Preserve the two upper
# chests, the original cabin with its flanking chests and the ship's mast.
for x in range(-40,-28): walk(x,26,1)
walk(-29,26,0)
for y in range(24,29): put(-40,y,1,ladder)
walk(-39,23,1)
walk(-39,23,0)
walk(-41,23,0)
put(-40,23,1,purpur)
assert blocks[-38,25,0]==frame|(1<<12)
assert blocks[-37,25,0]!=0
assert sum((k&4095)==chest for k in blocks.values())==5
assert sum((k&4095)==brewer for k in blocks.values())==2
assert sum((k&4095)==frame for k in blocks.values())==1

# Column-offset table plus deduplicated, bottom-up vertical runs. Unused
# cells have offset zero. Air is implicit above the landing and over void.
columns=collections.defaultdict(list)
for (x,y,z),node in blocks.items():
    assert 0<=y<64 and 0<node<32768,(x,y,z,node)
    columns[x,z].append((y,node))
x0=min(k[0] for k in columns)
x1=max(k[0] for k in columns)
z0=min(k[1] for k in columns)
z1=max(k[1] for k in columns)
runs=[(0,0,0)]
table={}
indices=[]
for z in range(z0,z1+1):
    for x in range(x0,x1+1):
        profile=[]
        for y,k in sorted(columns.get((x,z),())):
            if profile and profile[-1][1]==y and profile[-1][2]==k:
                profile[-1]=(profile[-1][0],y+1,k)
            else: profile.append((y,y+1,k))
        key=tuple(profile)
        if key and key not in table:
            table[key]=len(runs)
            runs.extend(key)
            runs.append((0,0,0))
        indices.append(table.get(key,0))
assert len(runs)<65536

def packed(values,n):
    return '\n'.join('    '+','.join(values[i:i+n])+',' for i in range(0,len(values),n))

heading='/* Generated by tools/end-city.py from Mineclonia mcl_end. */\n'
geometry=heading
geometry+=f'enum {{ CITY_LEFT={x0},CITY_RIGHT={x1},CITY_BACK={z0},CITY_FRONT={z1} }};\n'
geometry+='static const uint16_t spire_index[]={\n'+packed(list(map(str,indices)),19)+'\n};\n'
geometry+='static const struct {uint8_t bottom,top;uint16_t node;} spire_runs[]={\n'
geometry+=packed(['{%d,%d,%d}'%row for row in runs],6)+'\n};\n'
# Positions occupied by a joined deck or another section stay clear.
markers=sorted(p for p in posts if p not in blocks)
geometry+='static const int8_t spire_post[][3]={\n'+packed(['{%d,%d,%d}'%p for p in markers],5)+'\n};\n'
source=(end/'end_city.lua').read_text().split('local end_city_loot = {',1)[1].split('mcl_levelgen.register_loot_table',1)[0]
assert re.findall(r'stacks_(?:min|max)\s*=\s*(\d+)',source)==['2','6','1','1']
first,second=source.split('stacks_min = 1,')
entries=[]
total=0
for body in re.findall(r'\{([^{}]*)\}',first):
    fields=dict(re.findall(r'(\w+)\s*=\s*"?([^"\s,]+)',body))
    k=ids[fields['itemstring']]
    weight=int(fields.get('weight','1'))
    total+=weight
    bonus=',EQUIPMENT,20,39' if fields.get('func')=='enchant_20_39' else ',PLAIN,0,0'
    entries.append('{%d,%d,%s,%s%s}'%(k,weight,fields.get('amount_min','1'),fields.get('amount_max','1'),bonus))
assert len(entries)==23 and 'nothing = true' in second and 'weight = 14' in second and '"mcl_armor:spire"' in second
prizes=heading+'enum { CITY_WEIGHT=%d,CITY_SPIRE=%d,CITY_HEAL=%d };\n'%(total,ids['mcl_armor:spire'],ids['mcl_potions:healing'])
prizes+='static const Chance spire_prizes[]={\n'+packed(entries,3)+'\n};\n'
# The orb uses the mob palette and one cached face. No new renderer IDs.
from PIL import Image
image=src/'mods/ENTITIES/mobs_mc/textures/mobs_mc_shulkerbullet.png'
numbers=(root/'src/game/classic.inc').read_text().split('indexed_palette[256]={')[1].split('}')[0]
colors=[((n>>8)&248,(n>>3)&252,(n<<3)&248) for n in map(int,numbers.split(','))]
def index(r,g,b,a):
    if a<64:return 0
    return min(range(1,256),key=lambda i:3*(r-colors[i][0])**2+4*(g-colors[i][1])**2+2*(b-colors[i][2])**2)
with Image.open(image) as icon:
    assert icon.size==(8,8)
    ids8=[str(index(*pixel)) for pixel in icon.convert('RGBA').getdata()]
orb='/* Packed from Mineclonia mobs_mc_shulkerbullet.png by tools/end-city.py. */\n'
orb+='static const uint8_t lift_sprite[64]={\n'+packed(ids8,8)+'\n};\n'
for filename,data in [('spire_city.inc',geometry),('spire_prizes.inc',prizes),('spire_orb.inc',orb)]:
    out=root/'src/game'/filename
    if not out.exists() or out.read_text()!=data: out.write_text(data)
print(len(used),'templates,',len(blocks),'nodes,',len(table),'profiles,',len(runs)*4+len(indices)*2,'geometry bytes,',len(entries),'treasure entries')
