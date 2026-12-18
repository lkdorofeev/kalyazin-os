# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack the user-supplied mobs_mc and player skins. Face order within each
bank is head/front, side, cap, rear, torso/front, side, top, leg, arm, accent,
trim and torso/rear. A 16x16 microtile keeps the renderer identical to terrain.
The source faces are smaller than (or equal to) a tile. Only nearest sampling.
"""
from pathlib import Path
from PIL import Image
from functools import lru_cache
import re
root=Path(__file__).resolve().parents[1]
folder=root/'third_party/Mineclonia/mobs'
tiles=[]
def cut(s,x,y,w,h,turn=0):
    a=s.crop((x,y,x+w,y+h))
    if turn:a=a.transpose(Image.Transpose.ROTATE_90)
    return a.resize((16,16),Image.Resampling.NEAREST)
def face(x,y,w,h,turn=0):return cut(s,x,y,w,h,turn)

# The 64x64 upstream skin uses distinct left/right limbs. Keep its
# original UVs for the inventory and sleeve, and map the world model to
# the same twelve tile budget as the other players.
player=Image.open(folder/'mcl_skins_character_1.png').convert('RGBA')
if player.size==(64,32):
    original = player
    player=Image.new('RGBA',(64,64))
    player.paste(original)
    for x,dst in [(0,16),(40,32)]:
        player.paste(original.crop((x,16,x+16,32)),(dst,48))
if player.size!=(64,64):raise ValueError('The character texture must be a 64x64 skin')
parts=[]
for x,y,w,h,d,ox,oy in [
    (0,0,8,8,8,32,0), (16,16,8,12,4,16,32),
    (0,16,4,12,4,0,32), (16,48,4,12,4,0,48),
    (40,16,4,12,4,40,32), (32,48,4,12,4,48,48)]:
    player.alpha_composite(player.crop((ox,oy,ox+2*(w+d),oy+d+h)),(x,y))
    parts.append([(x+d,y+d,w,h),(x+2*d+w,y+d,w,h),(x,y+d,d,h),
                  (x+d+w,y+d,d,h),(x+d,y,w,d),(x+d+w,y,w,d)])
for kind in ['pig','cow','sheep','chicken','zombie','skeleton','friend','sheared']:
    if kind=='friend':
        tiles.extend([None]*12)
        continue
    path='mobs_mc_'+('sheep' if kind=='sheared' else kind)
    s=Image.open(folder/(path+'.png')).convert('RGBA')
    if kind=='pig':
        banks=[(8,8,8,8),(0,8,8,8),(8,0,8,8),(24,8,8,8),
            (36,8,10,8),(28,16,8,16,1),(36,16,10,16),
            (4,20,4,6),(4,20,4,6),(17,17,4,3),(4,25,4,1),(46,8,10,8)]
    elif kind=='cow':
        banks=[(6,6,8,8),(0,6,6,8),(6,0,8,6),(20,6,8,8),
            (28,4,12,10),(18,14,10,18,1),(40,14,12,18),
            (4,20,4,12),(4,20,4,12),(6,11,8,3),(23,1,2,2),(40,4,12,10)]
    elif kind in ('sheep','sheared'):
        f=Image.open(folder/'mobs_mc_sheep_fur.png').convert('RGBA')
        if kind=='sheep':
            s.alpha_composite(f.crop((28,8,56,30)),(28,8))
            s.alpha_composite(f.crop((0,16,16,26)),(0,16))
        banks=[(8,8,6,6),(0,8,8,6),(8,0,6,8),(22,8,6,6),
            (34,8,8,6),(28,14,6,16,1),(42,14,6,16),
            (4,20,4,12),(4,20,4,12),(8,11,6,3),(42,14,6,16,1),(42,8,8,6)]
    elif kind=='chicken':
        banks=[(3,3,4,6),(0,3,3,6),(3,0,4,3),(10,3,4,6),
            (6,9,6,6),(0,15,6,8,1),(6,15,6,8),
            (36,3,1,5),(24,19,6,4),(16,2,4,2),(16,6,2,2),(12,9,6,6)]
    else:
        slim=kind=='skeleton'
        banks=[(8,8,8,8),(0,8,8,8),(8,0,8,8),(24,8,8,8),
            (20,20,8,12),(16,20,4,12),(20,16,8,4),
            (2,18,2,12) if slim else (4,20,4,12),(42,18,2,12) if slim else (44,20,4,12),
            (44,28,4,4),(8,12,8,4),(32,20,8,12)]
    for bank in banks:tiles.append(face(*bank))
# Use original supplied artwork for new residents, hostile mobs and rides.
# Bank 7 remains the sheared sheep.
def actor(name):
    return Image.open(folder/('mobs_mc_'+name+'.png')).convert('RGBA')
def pack(banks):
    assert len(banks)==12
    for b in banks:tiles.append(face(*b))
s=actor('villager')
s.alpha_composite(actor('villager_plains'))
pack([(8,8,8,10),(0,8,8,10),(8,0,8,8),(24,8,8,10),
      (6,46,8,16),(0,46,6,16),(22,20,8,6),(4,26,4,12),(44,26,4,8),
      (26,2,2,4),(44,42,8,4),(20,46,8,16)])
s=actor('iron_golem')
pack([(8,8,8,10),(0,8,8,10),(8,0,8,8),(24,8,8,10),
      (11,51,18,12),(0,51,11,12),(11,40,18,11),(42,5,6,16),(66,27,4,30),
      (26,2,2,4),(6,76,9,5),(40,51,18,12)])
s=actor('creeper')
pack([(8,8,8,8),(0,8,8,8),(8,0,8,8),(24,8,8,8),
      (20,20,8,12),(16,20,4,12),(20,16,8,4),(4,20,4,6),(4,20,4,6),
      (20,20,8,5),(0,20,4,6),(32,20,8,12)])
s=actor('enderman')
s.alpha_composite(actor('enderman_eyes'))
pack([(8,8,8,6),(0,8,8,7),(8,0,8,8),(24,8,8,7),
      (36,20,8,12),(32,20,4,12),(36,16,8,4),(58,2,2,30),(58,2,2,30),
      (8,14,8,1),(8,12,8,2),(48,20,8,12)])
s=Image.open(folder/'mcl_minecarts_minecart.png').convert('RGBA')
pack([(2,3,16,7),(2,12,20,16),(20,3,16,1),(2,3,16,7),
      (2,3,16,7),(2,12,20,16),(26,14,16,12),(5,11,4,2),(20,3,16,7),
      (2,14,4,5),(2,12,16,2),(2,3,16,7)])
s=Image.open(folder/'mcl_boats_texture_oak_boat.png').convert('RGBA')
pack([(4,4,14,14),(4,4,12,12),(3,1,14,2),(7,5,12,10),
      (4,5,24,11),(4,5,24,11),(5,4,24,12),(4,5,6,8),(8,5,14,4),
      (7,4,15,6),(8,4,14,3),(6,4,19,12)])
# Accent materials on the professions share the base villager skin.
s=actor('villager_profession_farmer')
tiles.extend([face(40,0,8,8),face(40,8,8,4)])
s=actor('villager')
s.alpha_composite(actor('villager_plains'))
s.alpha_composite(actor('villager_profession_toolsmith'))
tiles.extend([face(6,46,8,16),face(20,46,8,16)])
# Tiny procedural accents for XP, particle sparks, and in-flight items.
for color in [(149,230,45),(243,226,82),(103,70,48),(228,239,220),
              (206,101,239),(46,27,58),(221,234,237),(96,86,68)]:
    a=Image.new('RGBA',(16,16))
    a.putdata([tuple(max(0,min(255,c+((x*19+y*7+x*y)%31-15))) for c in color)+(255,)
               for y in range(16) for x in range(16)])
    tiles.append(a)
assert len(tiles)==180
# The Nether roster, spiders and End encounter occupy indices 180..239.
# The renderer addresses each skin through one unsigned byte.
s=Image.open(folder/'extra_mobs_piglin.png').convert('RGBA')
pack([(8,8,10,7),(0,8,8,7),(8,0,10,8),(26,8,10,7),
      (20,20,8,12),(16,20,4,12),(20,16,8,4),(4,20,4,12),(44,20,4,12),
      (32,2,4,3),(39,8,3,5),(32,20,8,12)])
s=actor('blaze')
pack([(8,8,8,8),(0,8,8,8),(8,0,8,8),(24,8,8,8),
      (2,18,2,8),(4,18,2,8),(2,16,2,2),(2,18,2,8),(4,18,2,8),
      (3,21,1,5),(2,18,2,8),(6,18,2,8)])
s=actor('spider')
s.alpha_composite(actor('spider_eyes'))
pack([(40,12,8,8),(32,12,8,8),(40,4,8,8),(56,12,8,8),
      (12,24,10,8),(0,24,12,8),(12,12,10,12),(18,2,14,2),(2,2,14,2),
      (30,24,8,8),(6,6,6,6),(34,24,10,8)])
s=actor('dragon')
pack([(120,46,16,16),(104,46,16,16),(120,30,16,16),(152,46,16,16),
      (16,16,24,24),(0,16,16,24),(16,0,24,16),(88,58,8,16),(8,65,8,14),
      (188,60,12,5),(112,90,12,4),(40,16,24,24)])
# The wing membranes retain their transparent outline. The two sides use
# independent pivots in actors.c and share the mirrored texture coordinates.
tiles.extend([face(0,88,56,56),face(0,144,56,56),face(56,88,56,56),
              face(56,144,56,56),face(4,65,23,12),face(65,15,34,28)])
s=Image.open(folder/'mcl_end_crystal.png').convert('RGBA')
tiles.extend([face(80,0,16,16),face(16,0,16,16),face(24,32,16,16)])
s=actor('dragon_fireball')
tiles.append(face(0,0,s.width,s.height))
for color in [(255,118,24),(214,23,21)]:
    a=Image.new('RGBA',(16,16))
    a.putdata([tuple(max(0,min(255,c+((x*7-y*21+x*y)%49-24))) for c in color)+(255,)
               for y in range(16) for x in range(16)])
    tiles.append(a)
assert len(tiles)==240
# All animal pixels share the same RGB565 palette as terrain, including fog.
text=(root/'src/game/classic.inc').read_text()
palette=[int(x) for x in text.split('indexed_palette[256]={')[1].split('}')[0].split(',')]
base=(root/'src/engine/atlas.c').read_text().split('base[64]={')[1].split('}')[0]
small=[int(n,16) for n in re.findall('0x[0-9a-f]+',base)]
def unpack(n):return ((n>>8)&248,(n>>3)&252,(n<<3)&248)
def closest(rgb,colors):
    def score(i):
        r,g,b=unpack(colors[i])
        return 3*(r-rgb[0])**2+4*(g-rgb[1])**2+2*(b-rgb[2])**2
    return min(range(1,len(colors)),key=score)
def values(seq):return ','.join(map(str,seq))
# Match each supplied surface against the existing world palette and
# per-face lighting. A single shade adjustment applies to the entire face,
# chosen offline over daylight, dusk and night. Penalise shifts in hue.
@lru_cache(None)
def player_index(rgb,shade,delta):
    def error(i):
        score=0
        for light,weight in [(6,5),(4,2),(2,1)]:
            a=8-min(6,6-light+shade)
            b=8-min(6,6-light+shade+delta)
            r,g,z=[(p-t)*b-(q-t)*a for p,q,t in zip(unpack(palette[i]),rgb,(8,4,24))]
            score+=weight*(3*r*r+4*g*g+2*z*z+2*((r-g)**2+(g-z)**2+(z-r)**2))
        return score
    i=min(range(1,len(palette)),key=error)
    return error(i),i

# Head and torso keep their six surfaces in four tiles each. Each limb
# fits in one tile, with the two 4x4 caps below the four 4x12 sides.
world_skin=[[0]*256 for _ in range(12)]
world_uv=[]
for part,faces in enumerate(parts):
    slots=[0,3,1,1,2,2] if part==0 else [4,11,5,5,6,6]
    for face,(x,y,w,h) in enumerate(faces):
        slot=slots[face] if part<2 else [7,9,8,10][part-2]
        u,v=0,0
        if part<2:u=8 if face in (3,5) else 0
        else:u,v=(4*face,0) if face<4 else (4*(face-4),12)
        colors=list(player.crop((x,y,x+w,y+h)).getdata())
        shade=[1,1,2,2,0,3][face]
        def cost(delta):
            return sum(player_index(c,shade,delta)[0] for c in colors)
        delta=min([0,1,-1] if shade else [0,1],key=cost)
        world_uv.append((slot,u,v,delta))
        # Preserve contrasts lost when several nearby shades collapse to
        # one palette entry. Limit the correction to twelve channel steps.
        clusters={}
        for c in colors:clusters.setdefault(player_index(c,shade,delta)[1],[]).append(c)
        centres={k:[sum(channel)//len(group) for channel in zip(*group)]
                 for k,group in clusters.items()}
        for j,c in enumerate(colors):
            at=(v+j//w)*16+u+j%w
            assert world_skin[slot][at]==0
            near=centres[player_index(c,shade,delta)[1]]
            adjusted=tuple(t+max(-12,min(12,t-mean)) for t,mean in zip(c,near))
            world_skin[slot][at]=player_index(adjusted,shade,delta)[1]
indexed={}
with (root/'src/game/actors.inc').open('w') as f:
    print('/* Packed from third_party/Mineclonia and the upstream tools/player.png. */',file=f)
    print('static const uint8_t actors[][256]={',file=f)
    for i,im in enumerate(tiles):
        if im is None:
            print('{'+values(world_skin[i-72])+'},',file=f)
            continue
        idx=[]
        for v in im.getdata():
            if v[3]<64:idx.append(0);continue
            if v not in indexed:indexed[v]=closest(v,palette)
            idx.append(indexed[v])
        print('{'+values(idx)+'},',file=f)
    print('};',file=f)
    print('static const uint8_t actor_low[256]={'+values([0]+[closest(unpack(p),small) for p in palette[1:]])+'};',file=f)
print('Skin banks',len(tiles),'tiles,',len(indexed),'input colors')

# Native face sizes total only 1,632 opaque texels. The menu and hand
# are composited directly in RGB565, independent of the terrain palette.
def rgb565(box):
    x,y,w,h=box
    return [(r>>3)<<11|(g>>2)<<5|(b>>3)
            for r,g,b,a in player.crop((x,y,x+w,y+h)).getdata()]
with (root/'src/game/player_skin.inc').open('w') as f:
    print('/* Generated by tools/actor-art.py from the upstream tools/player.png. */',file=f)
    print('#ifdef PLAYER_SLEEVE\nstatic const Pixel player_sleeve[2][48]={',file=f)
    for i in [0,3]:print('{'+values(rgb565(parts[4][i]))+'},',file=f)
    print('};\n#else\nstatic const struct {uint16_t offset;uint8_t w,h;} player_uv[36]={',file=f)
    pixels=[]
    for part in parts:
        for rect in part:
            print('{%d,%d,%d},'%(len(pixels),rect[2],rect[3]),file=f)
            pixels+=rgb565(rect)
    assert len(pixels)==1632
    print('};\nstatic const Pixel player_texel[1632]={',file=f)
    for i in range(0,len(pixels),16):print(values(pixels[i:i+16])+',',file=f)
    print('};\nstatic const struct {uint8_t tile,u,v;int8_t shade;} player_world[36]={',file=f)
    for uv in world_uv:print('{%d,%d,%d,%d},'%uv,file=f)
    print('};\n#endif',file=f)
