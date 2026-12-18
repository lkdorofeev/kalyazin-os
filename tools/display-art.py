# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the upstream stand and wearable OBJ meshes into indexed 3D quads.
This script is called from game-art.py so the model uses the terrain palette.
No models, filesystem reads or image conversions in the ARM frame loop.
"""
from decimal import Decimal
from hashlib import sha256
from functools import lru_cache
from pathlib import Path
import re
from PIL import Image
def prepare(src,out,reg,items,ids,load,register,idx):
    directory=src/'mods/ITEMS/mcl_armor_stand/models'
    sums=[]
    metal=['leather','copper','chain','iron','gold','diamond','netherite']
    slot=['helmet','chestplate','leggings','boots']
    codes={ids[f'mcl_armor:{s}_{m}']:mi for s in slot for mi,m in enumerate(metal,1)}
    codes[ids['mcl_armor:elytra']]=8
    spells=(Path(__file__).resolve().parents[1]/'src/game/spells.inc').read_text()
    names=sorted(ids,key=ids.get)
    templates=[names[int(t)].split(':')[1] for t in re.search(r'\btemplates\[TEMPLATE_COUNT\]=\{([\d,]+)\}',spells).group(1).split(',')]
    colors=[bytes.fromhex(v) for v in re.findall(r'RGB\(0x(\w{6})\)',spells.split('trim_colors[MINERAL_COUNT]')[1].split('}')[0])]
    assert len(templates)==15 and len(colors)==11
    @lru_cache(None)
    def image(file):return load(file)
    @lru_cache(None)
    def uv_pixels(size,coords):
        # Round sampling to pixel centers and clamp the tiny UV overshoots
        # on OBJ seams. Faces need not be square or axis-aligned.
        points=[]
        for v in range(1,32,2):
            for u in range(1,32,2):
                w=((32-u)*(32-v),u*(32-v),u*v,(32-u)*v)
                points.append(tuple(max(0,min(size[d]-1,(sum(coords[i][d]*w[i] for i in range(4))*size[d])>>30)) for d in range(2)))
        return points
    @lru_cache(None)
    def map_face(file,coords,mode=0):
        a=image(file);points=uv_pixels(a.size,coords)
        pixels=[a.getpixel(p) for p in points]
        if not any(p[3]>=48 for p in pixels):return 0
        if mode:
            raw=bytes((1+(p[1]*6>>8) if p[3]>=48 else 0) for p in pixels)
            return masks.setdefault(raw,len(masks)+1)
        b=Image.new('RGBA',(16,16));b.putdata(pixels);return register(b)
    def vec(l):return '{'+','.join(map(str,l))+'}'
    points=[];masks={};faces=[]
    for mesh in ('3d_armor_stand','3d_armor_entity'):
        path=directory/(mesh+'.obj')
        sums.append(sha256(path.read_bytes()).hexdigest()+'  '+str(path.relative_to(src)))
        stand=mesh.endswith('_stand')
        bias=len(points);uv=[];m=''
        for line in path.read_text().splitlines():
            a=line.split()
            if not a:continue
            if a[0]=='v':
                xyz=[int(round(Decimal(n)*256/(1 if stand else 10))) for n in a[1:]]
                xyz[1]+=128
                points.append(xyz)
            if a[0]=='vt':
                u,v=[int(round(Decimal(n)*(1<<20))) for n in a[1:3]]
                uv.append((u,(1<<20)-v))
            if a[0]=='usemtl':m=a[1]
            if a[0]!='f' or m=='Material':continue
            c=[list(map(int,q.split('/')[:2])) for q in a[1:]]
            assert len(c)==4
            indices=[bias+i-1 for i,t in c]
            coords=tuple(uv[t-1] for i,t in c)
            p,q,r=[points[i] for i in indices[:3]]
            u=[b-a for a,b in zip(p,q)];v=[b-a for a,b in zip(p,r)]
            normal=[u[i-2]*v[i-1]-v[i-2]*u[i-1] for i in range(3)]
            n=max(map(abs,normal))
            if n==0:continue
            normal=[(t*120+n//2)//n for t in normal]
            shade=0 if normal[1]>85 else 3 if normal[1]<-85 else 1 if abs(normal[2])>70 else 2
            def add(piece,art,patterns):
                faces.append('{'+','.join([vec(indices),vec(normal),str(shade),str(piece),vec(art),vec(patterns)])+'}')
            if stand:
                albedo=map_face('default_wood.png' if m=='Stand' else 'mcl_stairs_stone_slab_top.png',coords)
                add(0,[albedo],[0])
            else:
                for piece,s in enumerate(slot,1):
                    art=[map_face(f'mcl_armor_{a}_{b}.png',coords) for a,b in [(s,t) for t in metal]]
                    art.append(map_face('mcl_armor_elytra.png',coords) if piece==2 else 0)
                    if not any(art):continue
                    patterns=[map_face(t+'_'+s+'.png',coords,1) for t in templates]
                    add(piece,art,patterns)
    # The two lectern OBJs share a common base and have independent UVs.
    # Compile sub-pixel page geometry at 1/4096 rather than 1/256.
    maps=[]
    for suffix in ('','_with_book'):
        path=src/'mods/ITEMS/mcl_lectern/models'/('mcl_lectern_lectern'+suffix+'.obj')
        sums.append(sha256(path.read_bytes()).hexdigest()+'  '+str(path.relative_to(src)))
        uv=[];q=[];desk=[]
        for line in path.read_text().splitlines():
            a=line.split()
            if not a:continue
            if a[0]=='v':
                x,y,z=(int(round(Decimal(n)*4096)) for n in a[1:])
                q.append([x,2048+y,z])
            if a[0]=='vt':
                u,v=(int(round(Decimal(n)*(1<<20))) for n in a[1:3])
                uv.append((u,(1<<20)-v))
            if a[0]!='f':continue
            c=[list(map(int,p.split('/')[:2])) for p in a[1:]]
            assert len(c)==4
            ix=[i-1 for i,t in c]
            p,b,d=(q[i] for i in ix[:3])
            u=[j-i for i,j in zip(p,b)];v=[j-i for i,j in zip(p,d)]
            normal=[u[i-2]*v[i-1]-v[i-2]*u[i-1] for i in range(3)]
            n=max(map(abs,normal))
            if n==0:continue
            normal=[(t*120+n//2)//n for t in normal]
            shade=0 if normal[1]>85 else 3 if normal[1]<-85 else 1 if abs(normal[2])>70 else 2
            mat=map_face('mcl_lectern_lectern.png',tuple(uv[t-1] for i,t in c))
            if mat:desk.append('{'+','.join([vec(ix),vec(normal),str(shade),str(mat)])+'}')
        maps.append((q,desk))
    assert maps[1][0][:len(maps[0][0])]==maps[0][0]
    assert maps[1][1][:len(maps[0][1])]==maps[0][1]
    with (out/'lectern.inc').open('w') as f:
        print('/* Supplied Mineclonia lectern, common base plus open book. */',file=f)
        print('enum { EMPTY_FACES=%d };'%len(maps[0][1]),file=f)
        print('static const int16_t desk_points[][3]={'+','.join(map(vec,maps[1][0]))+'};',file=f)
        print('static const DeskFace desk_faces[]={'+',\n'.join(maps[1][1])+'};',file=f)
    print(len(maps[1][0]),'lectern points',len(maps[1][1]),'quads')
    assert len(points)<256
    with (out/'mannequin.inc').open('w') as f:
        def emit(a):print(a,file=f)
        emit('/* Generated from the upstream mcl_armor_stand meshes and mcl_armor wearables. */')
        emit('static const int16_t rack_points[][3]={')
        for q in points:emit(vec(q)+',')
        emit('};\nstatic const RackFace rack_faces[]={')
        for q in faces:emit(q+',')
        emit('};\nstatic const uint8_t rack_mask[][256]={{0},')
        for q in masks:emit(vec(q)+',')
        emit('};\nstatic const uint8_t rack_metal[ITEMS]={')
        for k,v in sorted(codes.items()):emit('[%d]=%d,'%(k,v))
        emit('};\nstatic const uint8_t rack_paint[MINERAL_COUNT][7]={')
        for rgb in colors:
            emit(vec([0]+[idx(tuple(min(255,p*scale//128) for p in rgb)+(255,)) for scale in [72,94,118,139,163,190]])+',')
        emit('};')
    (reg/'stand-models.sha256').write_text('\n'.join(sums)+'\n')
    print(len(points),'rack vertices',len(faces),'quads',len(masks),'trim faces',len(codes),'wearable models')
