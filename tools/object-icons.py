# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Project supplied OBJ meshes onto a small indexed hotbar tile.
Sample 16 texel centers per line with integer edge equations. This also
handles upside-down UV islands, hollow shapes and sloped pieces.
"""
from decimal import Decimal
from PIL import Image

def badge(path,atlas,size=16,cube=False):
    p=[];uv=[];faces=[]
    for line in path.read_text().splitlines():
        row=line.split()
        if not row:continue
        if row[0]=='v':
            x,y,z=(int(round(Decimal(n)*4096)) for n in row[1:])
            # Match the block inventory's two 8-pixel-wide side faces.
            # The previous tall projection gave a unit cube a width of
            # only ten pixels within the 16-pixel slot.
            if cube:p.append((2*(x+z),x-2*y-z,2*(x+y-z)))
            else:p.append((3*x+2*z,x-5*y-(z*3//2),2*x+2*y-3*z))
        if row[0]=='vt':
            u,v=(int(round(Decimal(n)*65536)) for n in row[1:3])
            uv.append((u,65536-v))
        if row[0]=='f':
            ix=[tuple(int(n)-1 for n in t.split('/')[:2]) for t in row[1:]]
            for k in range(2,len(ix)):faces.append([ix[0],ix[k-1],ix[k]])
    low=list(map(min,zip(*p)));high=list(map(max,zip(*p)))
    scale=max(high[i]-low[i] for i in (0,1))
    w,h=atlas.size
    pix=Image.new('RGBA',(size,size));zbuf=[-2**30]*(size*size)
    def edge(a,b,x,y):return (b[0]-a[0])*(y-a[1])-(b[1]-a[1])*(x-a[0])
    def projected(x,y,z):
        return (((2*x-high[0]-low[0])*size*128)//scale+size*128,
                ((2*y-high[1]-low[1])*size*128)//scale+size*128,z)
    for face in faces:
        a,b,c=[projected(*p[i]) for i,j in face]
        d=edge(a,b,*c[:2])
        if not d:continue
        s=1 if d>0 else -1
        d=abs(d)
        tex=[uv[j] for i,j in face]
        # Pick a flat face shade in projected space using the UV-independent
        # plane gradients. Upward surfaces receive the most light.
        gu=(c[1]-a[1])*(b[2]-a[2])-(b[1]-a[1])*(c[2]-a[2])
        gv=(b[0]-a[0])*(c[2]-a[2])-(c[0]-a[0])*(b[2]-a[2])
        light=128 if gv*s*128*size>d*scale else 87 if gu*s*128*size<-(d*scale)//2 else 112
        for j in range(max(0,min(a[1],b[1],c[1])>>8),min(size,1+(max(a[1],b[1],c[1])>>8))):
            for i in range(max(0,min(a[0],b[0],c[0])>>8),min(size,1+(max(a[0],b[0],c[0])>>8))):
                x,y=i*256+128,j*256+128
                r,t=edge(b,c,x,y)*s,edge(c,a,x,y)*s
                q=d-r-t
                if min(r,t,q)<0:continue
                depth=(a[2]*r+b[2]*t+c[2]*q)//d
                if depth<=zbuf[j*size+i]:continue
                u,v=(max(0,min(dim-1,(r*tex[0][k]+t*tex[1][k]+q*tex[2][k])*dim//(d*65536)))
                     for k,dim in enumerate((w,h)))
                col=atlas.getpixel((u,v))
                if col[3]<48:continue
                pix.putpixel((i,j),tuple((x*light)>>7 for x in col[:3])+(255,))
                zbuf[j*size+i]=depth
    return pix

def prepare(src,out,reg,items,ids,load,register,icons):
    directory=src/'mods/ITEMS'
    for suffix in ('','_with_book'):
        k=ids['mcl_lectern:lectern'+suffix]
        path=directory/'mcl_lectern/models'/('mcl_lectern_lectern'+suffix+'.obj')
        icons[k]=register(badge(path,load('mcl_lectern_lectern.png')))


def orthogonal(path,atlas,double=False):
    """Sample the six closed model faces at the same UV addresses as terrain.
    Both halves of a double chest are projected together, including the latch.
    The double OBJ's origin is the center of its right block.
    """
    p=[];uv=[];tri=[]
    width=32 if double else 16
    for line in path.read_text().splitlines():
        t=line.split()
        if not t:continue
        if t[0]=='v':
            x,y,z=(int(round(Decimal(n)*16)) for n in t[1:4])
            p.append((x+width-8,y+8,z+8))
        if t[0]=='vt':
            u,v=(int(round(Decimal(n)*65536)) for n in t[1:3])
            uv.append((u,65536-v))
        if t[0]=='f':
            ix=[tuple(int(n)-1 for n in s.split('/')[:2]) for s in t[1:]]
            for j in range(2,len(ix)):tri.append((ix[0],ix[j-1],ix[j]))
    def edge(a,b,x,y):return (b[0]-a[0])*(y-a[1])-(b[1]-a[1])*(x-a[0])
    images=[]
    for side in range(6):
        axis=side//2
        def project(v):
            x,y,z=v
            return (2*(z if axis==0 else x),2*(z if axis==1 else 16-y),v[axis]*(1 if side&1 else -1))
        w=16 if not axis else width
        img=Image.new('RGBA',(w,16))
        depth=[-999]*(16*w)
        for f in tri:
            a,b,c=[project(p[v]) for v,j in f]
            d=edge(a,b,*c[:2])
            if not d:continue
            sign=1 if d>0 else -1
            d=abs(d);tex=[uv[j] for i,j in f]
            for y in range(16):
                for x in range(w):
                    i=2*x+1;j=2*y+1
                    r=sign*edge(b,c,i,j);s=sign*edge(c,a,i,j);t=d-r-s
                    if min(r,s,t)<0:continue
                    z=(r*a[2]+s*b[2]+t*c[2])//d
                    if z<=depth[y*w+x]:continue
                    u,v=[max(0,min(n-1,n*(r*tex[0][l]+s*tex[1][l]+t*tex[2][l])//(d*65536))) for l,n in enumerate(atlas.size)]
                    col=atlas.getpixel((u,v))
                    if col[3]<48:continue
                    img.putpixel((x,y),col);depth[y*w+x]=z
        # Repeat the border in the unused margin. A UV rounded onto an
        # edge should sample wood and never a hole in an opaque chest.
        raw=img.copy()
        for y in range(16):
            for x in range(w):
                if img.getpixel((x,y))[3]:continue
                for r in range(1,5):
                    valid=[(i,j) for i in range(max(0,x-r),min(w,x+r+1))
                           for j in range(max(0,y-r),min(16,y+r+1)) if raw.getpixel((i,j))[3]]
                    if not valid:continue
                    i,j=min(valid,key=lambda p:(p[0]-x)**2+(p[1]-y)**2)
                    img.putpixel((x,y),raw.getpixel((i,j)));break
        images.append(img)
    return [[im.crop((d if im.width>16 else 0,0,d+16 if im.width>16 else 16,16))
             for im in images] for d in range(0,width,16)]

def containers(src,items,ids,load,register,faces,icons):
    models=src/'mods/ITEMS/mcl_chests/models'
    cache={}
    for name,i in ids.items():
        if not name.startswith('mcl_chests:'):continue
        if 'shulker_box' in name:
            key=name.removesuffix('_small')
            skin=items[key]['tiles'][0]
            obj='shulker'
            part=0
        else:
            obj='chest'
            part=1 if name.endswith('_left') else 2 if name.endswith('_right') else 0
            family='ender' if 'ender' in name else 'trapped' if 'trapped' in name else 'normal'
            skin='mcl_chests_'+family+('_double' if part else '')+'.png'
            if part:obj+='_double_static'
        if skin not in cache:
            path=models/('mcl_chests_'+obj+'.obj')
            atlas=load(skin)
            sheets=orthogonal(path,atlas,bool(part))
            cache[skin]=([[register(im) for im in row] for row in sheets],register(badge(path,atlas,cube=obj=='shulker')))
        sheets,icon=cache[skin]
        faces[i]=sheets[1 if part==2 else 0]
        icons[i]=icon
