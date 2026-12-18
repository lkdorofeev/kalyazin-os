#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the controller's indexed item, node and HUD graphics from the
supplied Mineclonia files. No runtime texture pack, image decoder or scaler."""
import gzip,json,re,sys,collections,hashlib,os,runpy
from pathlib import Path
from PIL import Image
from functools import lru_cache
root=Path(__file__).resolve().parents[1]
src=Path(sys.argv[1]) if len(sys.argv)>1 else Path('mineclonia')
reg=root/'third_party/Mineclonia'
game=root/'src/game'
out=Path(os.environ.get('KZ_MCL_OUTPUT',str(game)))
out.mkdir(parents=True,exist_ok=True)
report=out if out!=game else reg
items={q['name']:q for q in map(json.loads,gzip.open(reg/'smart-items.jsonl.gz'))}
ids=json.loads((reg/'ids.json').read_text())
names=sorted(ids,key=ids.get)
png={f.name:f for f in sorted((src/'mods').rglob('*.png'))}
png['header.png']=src/'menu/header.png'
used=set()
pal=(game/'classic.inc').read_text().split('indexed_palette[256]={')[1].split('}')[0]
palette=[int(x) for x in pal.split(',')]
def rgb(c):return ((c>>8)&248,(c>>3)&252,(c<<3)&248)
colors=[rgb(c) for c in palette]
def rgb565(p):
    r,g,b,a=p
    return max(1,((r&248)<<8)|((g&252)<<3)|(b>>3)) if a>=32 else 0
@lru_cache(None)
def idx(p):
    if p[3]<48:return 0
    r,g,b=p[:3]
    return min(range(1,256),key=lambda i:3*(colors[i][0]-r)**2+4*(colors[i][1]-g)**2+2*(colors[i][2]-b)**2)
def values(seq):return ','.join(map(str,seq))
def load(name):
    used.add(name)
    with Image.open(png[name]) as a:return a.convert('RGBA')
def resize(a,w,h):return a.resize((w,h),Image.Resampling.NEAREST)
def pigment(a,mul):
    w,h=a.size
    out=Image.new('RGBA',(w,h))
    out.putdata([tuple(min(255,p[i]*mul[i]>>7) for i in range(3))+(p[3],) for p in a.getdata()])
    return out
@lru_cache(None)
def texture(spec,tint):
    if not spec:return None
    out=None
    for layer in spec.split('^'):
        m=re.search(r'[A-Za-z0-9_-]+\.png',layer)
        if not m:
            if out and 'transform' in layer:
                op=layer.split('transform')[-1].replace('46','R180')
                for key,trans in [('FX','FLIP_LEFT_RIGHT'),('FY','FLIP_TOP_BOTTOM'),('R90','ROTATE_90'),('R180','ROTATE_180'),('R270','ROTATE_270')]:
                    if key in op:out=out.transpose(getattr(Image.Transpose,trans))
            continue
        name=m.group(0)
        if name not in png or name in ('blank.png','ignore.png'):continue
        a=load(name)
        w,h=a.size
        if name=='mcl_chests_normal.png' and w==64 and h>=44:
            b=Image.new('RGBA',(14,14));b.paste(a.crop((14,14,28,19)),(0,0));b.paste(a.crop((14,33,28,42)),(0,5));b.paste(a.crop((1,1,3,5)),(6,3));a=b
        elif name.startswith('mcl_beds_bed_') and w==64:a=a.crop((6,6,22,22))
        elif h>w and h%w==0:a=a.crop((0,0,w,w))
        elif w*h>16384 or max(w,h)>128:continue
        a=resize(a,16,16)
        if out is None:out=a
        else:out.alpha_composite(a)
    if out and out.getbbox():
        if tint:out=pigment(out,tint)
        index=idx
        return bytes(index(p) for p in out.getdata())
    return None
unique={}
def tile(spec,tint=None):
    if not isinstance(spec,str):return 0
    p=texture(spec,tint)
    if p is None or not any(p):return 0
    if p not in unique:unique[p]=len(unique)+129
    return unique[p]
# Use the Mineclonia atlas for every named face.
def tint_for(name,d):
    if (d.get('groups') or {}).get('leaves') and 'cherry' not in name:
        return (58,116,91) if 'spruce' in name else (89,133,47)
    if 'tallgrass' in name or 'double_grass' in name or name.endswith('fern'):return (86,132,53)
    if name.startswith('mcl_redstone:wire_'):return (160,29,22)
    return None
def node(name,d):
    if d.get('kind')!='node':return [0]*6
    t=d.get('tiles') or []
    if name.startswith('mcl_chests:chest'):t=['mcl_chests_normal.png']
    if name.startswith('mcl_doors:door_') and name.endswith('_2') and len(t)==6:t=[t[0],t[1],t[4],t[5],t[2],t[3]]
    if not t:return [0]*6
    tint=tint_for(name,d)
    # Definition order in Luanti is +y -y +x -x +z -z.
    return [tile(t[min(i,len(t)-1)],tint) for i in (3,2,1,0,5,4)]
faces=[];icons=[]
for name in names:
    d=items[name]
    faces.append(node(name,d))
    icon=tile(d.get('icon') or d.get('image') or '')
    icons.append(icon)
# All sixteen stained-glass blocks and matching panes share one original
# alpha motif. Preserve the RGB directly in 565 instead of quantizing
# sixteen solid tints into the indexed atlas a second time.
filters=[]
glass_alpha=None
for i in range(16):
    node_key=names[705+i]
    assert node_key.startswith('mcl_core:glass_')
    art=load(items[node_key]['tiles'][0])
    pixels=list(art.getdata())
    alpha=bytes((a*32+127)//255 for r,g,b,a in pixels)
    assert art.size==(16,16) and len({p[:3] for p in pixels})==1
    if glass_alpha is None:glass_alpha=alpha
    assert alpha==glass_alpha
    filters.append(rgb565(pixels[0]))
    panel=names[1956+2*i+(2 if i>=9 else 0)]
    assert panel=='mcl_panes:pane_'+node_key.split('glass_')[1]
assert len(set(filters))==16
(out/'glass.inc').write_text('/* RGB565 and Q5 alpha, supplied mcl_core_glass_* tiles. */\n'+
    'static const uint16_t filter[16]={'+values(filters)+'};\n'+
    'static const uint8_t coverage[256]={'+values(glass_alpha)+'};\n')
# Resolve Luanti inventory modifiers on the host. Processing a bracketed
# sub-layer separately keeps dye off the glass, egg shell or arrow shaft.
# Freeze the world atlas first so terrain retains its exact texture handles.
def apply_modifier(img,op):
    if op.startswith('makealpha:'):
        key=tuple(map(int,op.split(':')[1].split(',')))
        img.putdata([p[:3]+(0,) if p[:3]==key else p for p in img.getdata()])
    elif op.startswith(('colorize:', 'multiply:')):
        from PIL import ImageColor
        parts=op.split(':')
        c=ImageColor.getrgb(parts[1])
        if parts[0]=='multiply':
            img.putdata([tuple((p[i]*c[i]+127)//255 for i in range(3))+(p[3],) for p in img.getdata()])
        else:
            n=int(parts[2]) if len(parts)>2 and parts[2].isnumeric() else 255
            img.putdata([tuple((p[i]*(255-n)+c[i]*n+127)//255 for i in range(3))+(p[3],) for p in img.getdata()])
    return img
def inventory(spec):
    img=Image.new('RGBA',(16,16))
    for layer in re.findall(r'\([^()]*\)|[^()^]+',spec):
        if layer.startswith('('):img.alpha_composite(inventory(layer[1:-1]))
        elif layer.startswith('['):img=apply_modifier(img,layer[1:])
        elif layer in png:
            part=load(layer)
            if part.height>part.width and not part.height%part.width:part=part.crop((0,0,part.width,part.width))
            img.alpha_composite(resize(part,16,16))
    return img
replaced=0
for i,name in enumerate(names):
    d=items[name]
    spec=d.get('icon') or d.get('image') or ''
    if not isinstance(spec,str) or not any('['+op in spec for op in ('colorize:','multiply:','makealpha:')):continue
    if name.endswith('_enchanted'):continue  # native glint over the original gear
    data=bytes(idx(p) for p in inventory(spec).getdata())
    if not any(data):continue
    if data not in unique:unique[data]=len(unique)+129
    if unique[data]!=icons[i]:replaced+=1
    icons[i]=unique[data]
print(replaced,'inventory recolors')
# Rail curves, power traces, rotated repeater tops and signal colors are
# immutable 16x16 sprites. Compile every variant on the build host.
def register(im):
    data=bytes(idx(p) for p in im.getdata())
    if data not in unique:unique[data]=len(unique)+129
    return unique[data]
wire=[]
for state in range(4):
    tint=[(76,10,5),(145,14,7),(216,24,12),(255,58,22)][state]
    dot=resize(load('redstone_redstone_dust_dot.png'),16,16)
    strip=resize(load('redstone_redstone_dust_line0.png'),16,16)
    wire.append([])
    for mask in range(16):
        top=dot.copy()
        for bit,crop in enumerate([(0,0,8,16),(8,0,16,16),(0,0,16,8),(0,8,16,16)]):
            if mask>>bit&1:
                line=strip.transpose(Image.Transpose.ROTATE_90) if bit<2 else strip
                top.alpha_composite(line.crop(crop),crop[:2])
        wire[-1].append(register(pigment(top,tint)))
# The supplied meshes divide each 64 px bed texture into two 16x16
# tops. Keep the pillow at the head, the legs at the far ends and the
# mattress edge between y=3 and y=9. UVs are from mcl_beds_bed_*.obj.
def bedding(img,head):
    y=6 if head else 28
    def edge(strip,end):
        side=Image.new('RGBA',(16,16))
        side.paste(strip,(0,7))
        leg=img.crop((53,9,56,12))
        if end or not head:side.paste(leg,(0,13))
        if end or head:side.paste(leg,(13,13))
        return register(side)
    top=img.crop((6,y,22,y+16)).transpose(Image.Transpose.ROTATE_180)
    base=img.crop((28,y,44,y+16))
    l=img.crop((22,y,28,y+16)).transpose(Image.Transpose.ROTATE_270)
    r=img.crop((0,y,6,y+16)).transpose(Image.Transpose.TRANSVERSE)
    end=img.crop((6,0,22,6) if head else (22,22,38,28)).transpose(Image.Transpose.ROTATE_180)
    curtain=edge(end,True)
    return [edge(l,False),edge(r,False),register(base),register(top),curtain,curtain]
for i,name in enumerate(names):
    if name.startswith('mcl_beds:bed_') and name.endswith(('_top','_bottom')):
        faces[i]=bedding(load(items[name]['tiles'][0]),name.endswith('_top'))
    if ((name.startswith('mcl_doors:iron_door') or name.startswith('mcl_copper:door')) and name.endswith('_2')):
        row=faces[i];faces[i]=row[4:6]+row[2:4]+row[0:2]
import runpy
runpy.run_path(str(root/'tools/object-icons.py'))['containers'](src,items,ids,load,register,faces,icons)
rotations={}
mirrors={}
for i,name in enumerate(names):
    if name.startswith('mcl_minecarts:') and 'rail' in name:which=[0,1,2,3]
    elif name.startswith(('mcl_chests:chest','mcl_chests:ender','mcl_chests:trapped','mcl_beds:bed_', 'mcl_doors:', 'mcl_copper:door', 'mcl_copper:trapdoor')):
        for side in [0,1,4,5]:
            handle=faces[i][side]
            if not handle or handle in mirrors:continue
            im=Image.new('P',(16,16));im.putdata(list(unique)[handle-129])
            data=im.transpose(Image.Transpose.FLIP_LEFT_RIGHT).tobytes()
            if data not in unique:unique[data]=len(unique)+129
            mirrors[handle]=unique[data]
        which=[2,3]
    elif name.split(':')[0] in ('mcl_repeaters','mcl_comparators','mcl_observers','mcl_pistons','mcl_dispensers'):which=[2,3]
    else:continue
    for side in which:
        handle=faces[i][side]
        if not handle or handle in rotations:continue
        tiledata=list(unique)[handle-129]
        im=Image.new('P',(16,16));im.putdata(tiledata)
        cells=[handle]
        for n in range(3):
            im=im.transpose(Image.Transpose.ROTATE_270)
            data=im.tobytes()
            if data not in unique:unique[data]=len(unique)+129
            cells.append(unique[data])
        rotations[handle]=cells
runpy.run_path(str(root/'tools/cloth.py'))['prepare'](src,out,reg,items,ids,load,idx)
def protect(register,protected):
    """Keep independently emitted rack and desk references fixed."""
    def record(image):
        handle=register(image)
        protected.add(handle)
        return handle
    return record


def compact(ids,unique,protected,faces,icons,mirrors,rotations,wire,*tables):
    """Reclaim unused handles after all replacements and sprite rotations.

    Tile numbers below 129 belong to the classic palette. External model
    tables have already been emitted by display-art.py and keep their
    original indices. Only the high tail is moved into unreferenced holes.
    """
    cross=set()
    straight=set()
    other=set()
    for name,i in ids.items():
        row=faces[i]
        if name.startswith('mcl_minecarts:') and 'rail' in name:
            cross.add(row[0])
            straight.add(row[3])
            other.update(row[1:3])
        else:
            other.update(row)
    # mesh.c track() maps 16 link masks to four rail textures. A four-way
    # crossing is never rotated and straight rails use turns 0 and 1 only.
    for handle in cross-other-straight:
        rotations.pop(handle,None)
    for handle in straight-other-cross:
        if handle in rotations:
            row=rotations[handle]
            row[2:]=row[:2]
    lists=faces+wire+[icons]+list(tables)
    used=set(protected)
    for row in lists:used.update(row)
    for key,row in rotations.items():
        used.add(key)
        used.update(row)
    used.update(mirrors)
    used.update(mirrors.values())
    used={t for t in used if t>128}
    last=128+len(unique)
    if not used<=set(range(129,last+1)):raise ValueError('Tile referenced outside the compiled atlas')
    final=max(128+len(used),max(protected,default=0))
    holes=iter(i for i in range(129,final+1) if i not in used)
    remap={t:next(holes) for t in sorted(used) if t>final}
    def move(t):return remap.get(t,t)
    assert all(move(t)==t for t in protected)
    data=list(unique)
    for old,new in remap.items():data[new-129]=data[old-129]
    unique.clear()
    unique.update((value,t) for t,value in enumerate(data[:final-128],129))
    assert len(unique)==final-128
    for row in lists:row[:]=[move(t) for t in row]
    for mapping in (mirrors,rotations):
        entries=list(mapping.items())
        mapping.clear()
        for old,q in entries:
            mapping[move(old)]=[move(v) for v in q] if isinstance(q,list) else move(q)
    print('Reclaimed',last-final,'unused or unreachable tile handles')

protected=set()
runpy.run_path(str(root/'tools/display-art.py'))['prepare'](src,out,report,items,ids,load,protect(register,protected),idx)
runpy.run_path(str(root/'tools/object-icons.py'))['prepare'](src,out,reg,items,ids,load,register,icons)
# Planks have separate end grain and board textures for all 12 wood sets.
# The Sign forms refer to them directly. No per-frame desaturation or tint.
woods=['acacia','bamboo','birch','cherry_blossom','crimson','dark_oak','jungle','mangrove','oak','pale_oak','spruce','warped']
for name in names:
    if not name.startswith('mcl_signs:'):continue
    wood=next(t for t in sorted(woods,key=len,reverse=True) if name.endswith('_'+t))
    faces[ids[name]]=list(faces[ids['mcl_trees:wood_'+wood]])
frame=load('mcl_itemframes_itemframe_background.png')
for key,style in [('frame',0),('glow_frame',1)]:
    board=frame.copy()
    if style:board.alpha_composite(load('mcl_itemframes_glow_item_frame_border.png'))
    faces[ids['mcl_itemframes:'+key]]=[register(board)]*6
dye_text=(src/'mods/ITEMS/mcl_dyes/init.lua').read_text()
dyes=[]
for name in names:
    if name.startswith('mcl_dyes:'):
        prop=dye_text.split('["'+name.split(':')[1]+'"] = {')[1].split('rgb = "#')[1][:6]
        dyes.append(tuple(bytes.fromhex(prop))+(255,))
assert len(dyes)==16
glow=[tuple(min(255,c*3//2+43) for c in rgb[:3])+(255,) for rgb in dyes]
glow[0]=(245,245,234,255)
with (out/'lettering.inc').open('w') as f:
    for code,cells in [('ink',dyes),('bright',glow)]:
        print('static const uint8_t %s_index[16]={'%code+values(idx(p) for p in cells)+'};',file=f)
        print('static const uint16_t %s_rgb[16]={'%code+values(rgb565(p) for p in cells)+'};',file=f)
# Bookshelves use rectangular overlays in Mineclonia, including seams
# between adjacent spines. Resolve them offline instead of parsing texture
# expressions, one generated tile for each of the 64 occupancy masks.
for bits in range(64):
    base=load('mcl_books_chiseled_bookshelf_empty.png')
    for slot in range(6):
        if bits>>slot&1:
            base.alpha_composite(load('mcl_books_book_%d.png'%slot),(1+5*(slot%3),1+8*(slot//3)))
    face=register(base)
    row=faces[ids['mcl_books:chiseled_bookshelf']+bits]
    for side in (0,1,4,5):row[side]=face
# Paintings are a separate, cold tile pool. Only the chosen faces touch
# the shared 4 KiB-page atlas in the game. Texture sizes are taken from
# the upstream Luanti registrations, including non-square paintings.
def gallery():
    import struct
    parent=src/'mods/ENTITIES/mcl_paintings'
    paintings=[]
    for chunk in (parent/'registrations.lua').read_text().split('mcl_paintings.register_painting("')[1:]:
        def attr(key):return re.search(r'\b'+key+r' = "?([^",\n]+)',chunk)[1]
        title=attr('title');f=attr('texture')
        width=int(attr('width'));height=int(attr('height'))
        art=load(f)
        assert art.size==(16*width,16*height)
        paintings.append((title,art,1))
    assert len(paintings)==26
    # Reduce the hand-coded winter wallpaper to one 5x3 mural.
    # Rebuild straight from the game asset in RGB565. Framing and display
    # shadows are excluded and every input pixel contributes to the result.
    cells=[]
    for count,value in struct.iter_unpack('<HH',(root/'assets/rt64.rle').read_bytes()):
        cells.extend([rgb(value)]*count)
    assert len(cells)==800*480
    scene=Image.new('RGBA',(160,96))
    # Keep the narrow feed and cables by accentuating local contrasts
    # around the dish before quantization, at two texels per usual pixel.
    grid=[]
    for y in range(96):
        grid.append([])
        for x in range(160):
            area=[cells[(5*y+j)*800+5*x+i] for j in range(5) for i in range(5)]
            av=[sum(c)//25 for c in zip(*area)]
            if 69<x<103 and 10<y<46 and max(av)<160:
                brightest=max(area,key=sum)
                av=[(4*q+z)//5 for q,z in zip(av,brightest)]
            grid[-1].append(av)
    for y in range(96):
        for x in range(160):
            avg=grid[y][x]
            if 66<x<122 and 8<y<53:
                near=[grid[y+a][x+b] for a,b in ((-1,0),(1,0),(0,-1),(0,1))]
                avg=[q+((q-sum(c)//4)*2//3) for q,c in zip(avg,zip(*near))]
            scene.putpixel((x,y),tuple(max(0,min(255,q)) for q in avg)+(255,))
    paintings.append(('Kalyazin RT-64',scene,2))
    tiles=[];spec=[]
    for title,image,density in paintings:
        w,h=(v//16 for v in image.size)
        spec.append('{'+json.dumps(title)+',%d,%d,%d,%d},'%(w//density,h//density,len(tiles),density))
        for y in range(h):
            for x in range(w):
                block=image.crop((16*x,16*y,16*x+16,16*y+16))
                tiles.append(bytes(idx(p) for p in block.getdata()))
    with (out/'gallery.inc').open('w') as f:
        print('/* From supplied mcl_paintings and art/kalyazin.c. Order is part of MCL5. */',file=f)
        print('const Picture collection[]={',file=f)
        print('\n'.join(spec),file=f)
        print('};\nconst uint8_t canvas_tiles[][256]={',file=f)
        for tile_data in tiles:print('{'+values(tile_data)+'},',file=f)
        print('};',file=f)
    print(len(paintings),'paintings',len(tiles),'cold tiles')
gallery()
# Shards use the registered overlaid face in all four directions. Collapse
# them here to a single opaque tile so there is no second polygon or z-fight.
pots=[(i,k.split(':')[1]) for k,i in ids.items() if k.startswith('mcl_pottery_sherds:') and k!='mcl_pottery_sherds:pot']
pots.sort()
assert [i for i,k in pots]==[n for n in range(2181,2205) if n!=2198]
side=load('mcl_pottery_sherds_pot_side.png')
sherds=[register(side)]
for i,k in pots:
    layer=load('mcl_pottery_sherds_pattern_'+k+'.png')
    combined=side.copy()
    combined.alpha_composite(layer)
    sherds.append(register(combined))
assert len(set(sherds))==24
# Sample the original terracotta OBJ just once. Geometry for a potted
# plant stays a single 6x6 base and a cutout at the original voxel center.
obj=runpy.run_path(str(root/'tools/object-icons.py'))
planter=src/'mods/ITEMS/mcl_flowerpots/models/flower_pot.obj'
skin=load('mcl_flowerpots_flowerpot.png')
base=[register(a) for a in obj['orthogonal'](planter,skin)[0]]
assert ids['mcl_flowerpots:flower_pot']==1225
faces[1225]=base
flowers=[0]
sprigs=[0]
for i in range(1226,1262):
    name=names[i];assert ids[name]==i
    f=items[name]
    plant=f['drop'][1][0]
    flowers.append(ids[plant])
    faces[i]=base
    leaf=Image.new('RGBA',(16,16))
    if len(f['tiles'])==1:
        atlas=load(f['tiles'][0])
        if plant=='mcl_core:cactus':
            leaf.paste(atlas.crop((0,20,4,31)),(6,0))
        else:
            branch=atlas.crop((6,17,13,24))
            leaf.paste(atlas.crop((5,18,7,28)),(7,1))
            leaf.alpha_composite(branch,(5,0))
    else:
        image=load(f['tiles'][1])
        if image.height>image.width:image=image.crop((0,0,image.width,image.width))
        color=tint_for(plant,items[plant])
        if color:image=pigment(image,color)
        bounds=image.getbbox()
        image=image.crop(bounds)
        scale=max(1,*image.size)
        w,h=[max(1,(v*11+scale//2)//scale) for v in image.size]
        leaf.paste(resize(image,w,h),((16-w)//2,11-h))
    sprigs.append(register(leaf))
assert len(set(flowers))==37
paper=load('mcl_books_book_bg.png')
assert paper.size==(73,90)
(out/'reading.inc').write_text('/* Supplied Mineclonia book page, 73 x 90. */\nstatic const Pixel sheet[]={'+
    values(rgb565(p) for p in paper.getdata())+'};\n')
# The supplied beacon.b3d draws three concentric boxes with distinct
# UV rectangles. The actor path stretches each rectangle to its surface.
beacon=load('beacon_UV.png')
assert beacon.size==(32,32)
parts=[(0,16,16,32),(3,3,13,13),(19,19,29,29),(2,13,14,16),(18,2,30,14)]
lantern=[register(resize(beacon.crop(c),16,16)) for c in parts]
faces[131]=[lantern[0]]*6
icons[131]=register(load('beacon_achievement_icon.png'))
beams=[]
for tint in [(214,252,255,255)]+dyes:
    # Bright center with two dimmer bands. Stained glass changes hue all
    # the way to the next filter. The whole beam is one strip per color.
    a=Image.new('RGBA',(16,16))
    for x in range(16):
        t=(8-abs(x*2-15)//2)
        col=tuple((v*(14-t)+t*255)//14 for v in tint[:3])+(255,)
        for y in range(16):a.putpixel((x,y),col)
    beams.append(register(a))
# The spiral supplied with mcl_potions has only two tones. Pre-tint it
# once on the host. Emit small in-world quads in place of opaque cubes.
swirl=load('mcl_particles_effect.png')
wisps=[register(resize(pigment(swirl,tint),16,16)) for tint in
       [(174,59,176),(81,147,193),(145,166,61),(182,73,69),(187,185,163),(44,173,173)]]
for color in ['orange','blue']:
    sheet=load('trialspawner_'+color+'_bar_particles.1.png')
    for frame in range(8):
        wisps.append(register(resize(sheet.crop((0,frame*8,8,(frame+1)*8)),16,16)))
compact(ids,unique,protected,faces,icons,mirrors,rotations,wire,lantern,beams,wisps,sprigs,sherds)
print('Atlas handles',128+len(unique))
assert len(unique)+128<=3561
with (out/'items.inc').open('w') as f:
    print('/* Supplied Mineclonia node and inventory images. Generated offline. */',file=f)
    print('const uint16_t beacon_tiles[5]={'+values(lantern)+'},beacon_glow[17]={'+values(beams)+'};',file=f)
    print('const uint16_t wisps[22]={'+values(wisps)+'};',file=f)
    print('const Kind potted[37]={'+values(flowers)+'};',file=f)
    print('static const uint16_t blooms[37]={'+values(sprigs)+'};',file=f)
    print('static const uint16_t clay_tiles[24]={'+values(sherds)+'};',file=f)
    print('static const uint16_t node_art[ITEMS][6]={',file=f)
    for row in faces:print('{'+values(row)+'},',file=f)
    print('};\nstatic const uint16_t item_art[ITEMS]={'+values(icons)+'};',file=f)
    print('static const uint16_t power_trace[4][16]={',file=f)
    for row in wire:print('{'+values(row)+'},',file=f)
    print('};',file=f)
    print('static const uint16_t mirrored[][2]={',file=f)
    for a,b in sorted(mirrors.items()):
        if a!=b:print('{%d,%d},'%(a,b),file=f)
    print('};',file=f)
    # Index just the small rotating subset, keeping the load-time table cold.
    print('static const uint16_t turned[][5]={',file=f)
    for k,row in rotations.items():print('{'+str(k)+','+values(row)+'},',file=f)
    print('};',file=f)
    print('static const uint8_t game_images[][256]={',file=f)
    for p in unique:print('{'+values(p)+'},',file=f)
    print('};',file=f)
with (out/'hud.inc').open('w') as f:
    print('/* Original Mineclonia logo and HUD. */',file=f)
    # Every dye uses the same mesh and UVs. Factor all sixteen RGB565
    # images by the tuple of colors under each texel. No nearest-color
    # lookup against the world palette, no hue substitutions on ARM.
    boxes=sorted((i,k) for k,i in ids.items() if k.startswith('mcl_chests:') and k.endswith('_shulker_box'))
    assert len(boxes)==16
    shape=src/'mods/ITEMS/mcl_chests/models/mcl_chests_shulker.obj'
    shots=[]
    for idx_box,k in boxes:
        img=obj['badge'](shape,load(items[k]['tiles'][0]),cube=True)
        shots.append(tuple(map(rgb565,img.getdata())))
    lookup={}
    code=[lookup.setdefault(row,len(lookup)) for row in zip(*shots)]
    assert len(code)==256 and len(lookup)<=256
    hues=list(zip(*lookup))
    print('enum { PARCEL_FIRST=%d };'%boxes[0][0],file=f)
    print('static const uint8_t parcel_mask[256]={'+values(code)+'};',file=f)
    print('static const uint8_t parcel_row[]={'+','.join('[%d]=%d'%(num-boxes[0][0],j) for j,(num,k) in enumerate(boxes))+'};',file=f)
    print('static const Pixel parcel_hues[16][%d]={'%len(lookup),file=f)
    for j,row in enumerate(hues):
        assert tuple(row[z] for z in code)==shots[j]
        print('{'+values(row)+'},',file=f)
    print('};',file=f)
    print('Lossless box icons',len(lookup),'groups',len(code)+32*len(lookup)+boxes[-1][0]-boxes[0][0]+1,'bytes')
    effects=re.findall(r'\bEF_([A-Z_]+)',(game/'rules.h').read_text())[1:-1]
    aliases={'regeneration':'regenerating','fire_resistance':'fire_proof','poison':'poisoned',
             'strength':'strong','weakness':'weak','invisibility':'invisible',
             'slowness':'slow','swiftness':'swift'}
    print('static const uint16_t gui_effects[EF_COUNT+2][144]={',file=f)
    print('    [EF_COUNT]={'+values(rgb565(p) for p in resize(load('mcl_potions_effect_haste.png'),12,12).getdata())+'},',file=f)
    lift=None
    if lift is None:lift=load('mcl_potions_effect_levitation.png')
    print('    [EF_COUNT+1]={'+values(rgb565(p) for p in resize(lift,12,12).getdata())+'},',file=f)
    # Slot zero is reserved for the player's non-potion swimming effect.
    icon=None
    if icon is None:icon=load('hudbars_icon_breath.png')
    print('    [0]={'+values(rgb565(p) for p in resize(icon,12,12).getdata())+'},',file=f)
    for key in effects:
        file='mcl_potions_effect_'+aliases.get(key.lower(),key.lower())+'.png'
        a=None
        if a is None:
            if file not in png:continue
            a=load(file)
        a=resize(a,12,12)
        print('    [EF_'+key+']={'+values(rgb565(p) for p in a.getdata())+'},',file=f)
    print('};',file=f)
    for part in ('helmet','chestplate','leggings','boots'):
        a=resize(load(part+'_trim.png'),16,16)
        print('static const uint16_t gui_'+part+'_trim[]={'+values(rgb565(p) for p in a.getdata())+'};',file=f)
    for name,file in [('air','hudbars_icon_breath'),('air_off','hudbars_bgicon_breath'),('logo','header')]:
        a=load(file+'.png')
        if name=='logo':a=resize(a.crop(a.getbbox()),252,35)
        else:a=resize(a,9,9)
        print('static const uint16_t gui_'+name+'[]={'+values(rgb565(p) for p in a.getdata())+'};',file=f)
manifest=report/'used-images.sha256'
manifest.write_text(''.join(hashlib.sha256(png[k].read_bytes()).hexdigest()+'  '+str(png[k].relative_to(src))+'\n' for k in sorted(used)))
print(len(unique),'unique tiles',len(unique)*256,'bytes',sum(bool(q) for q in icons),'icons',sum(any(q) for q in faces),'node definitions',len(used),'source images')
