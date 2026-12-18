# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the native articulated animals and color variants.
The four additional rigs use procedural coats, with no resource pack."""
import functools
from pathlib import Path

game=Path(__file__).resolve().parents[1]/'src/game'
def face_rects(x, y, w, h, d):
    """Side, front, side, back, top and bottom of a Java cuboid."""
    return ((x,y+d,d,h), (x+d,y+d,w,h), (x+d+w,y+d,d,h),
            (x+2*d+w,y+d,w,h), (x+d,y,w,d), (x+d+w,y,w,d))


def palette(path):
    text=path.read_text()
    values=[int(v) for v in text.split('indexed_palette[256]={')[1].split('}')[0].split(',')]
    if len(values)!=256 or any(n<0 or n>65535 for n in values):
        raise ValueError('Expected 256 RGB565 entries')
    return values


def encode(tex):
    cols=[0]+[i for i in range(1,16) if tex[i::16]!=tex[i-1::16]]
    rows=[0]+[i for i in range(1,16) if tex[i*16:i*16+16]!=tex[i*16-16:i*16]]
    values=bytes(tex[16*y+x] for y in rows for x in cols)
    decoded=bytes(tex[max(j for j in rows if j<=y)*16+max(i for i in cols if i<=x)]
                  for y in range(16) for x in range(16))
    assert decoded==tex and len(tex)==256
    return sum(1<<i for i in cols),sum(1<<i for i in rows),values

def arr(f,ctype,name,items):
    print('static const %s %s[]={'%(ctype,name),file=f)
    for i in range(0,len(items),24):
        print(','.join(str(n) for n in items[i:i+24])+',',file=f)
    print('};',file=f)

def fixed(n):
    return int(n*16)

def triple(seq):
    return tuple(map(fixed,seq))

# +Z points forward. The front face starts at the animal's right as seen
# from behind. Emit exactly the same winding as actors.c::box.
corners=((2,1,5,6),(1,0,4,5),(0,3,7,4),(3,2,6,7),(2,3,0,1),(5,4,7,6))
signs=((-1,1,1),(1,1,1),(1,1,-1),(-1,1,-1),(-1,-1,1),(1,-1,1),(1,-1,-1),(-1,-1,-1))

def rotate(a,b,cs,sn):
    return (a*cs-b*sn+128)//256,(a*sn+b*cs+128)//256

class Mesh:
    def __init__(self,name,sheets):
        self.name=name
        self.sheets=sheets
        self.pivots={}
        self.verts=[]
        self.faces=[]
        self.textures=[]
    def joint(self,group,x,y,z):
        assert group not in self.pivots
        self.pivots[group]=triple((x,y,z))
    def cuboid(self,loc,size,uv,joint=0,tilt=(256,0),turn=(256,0),omit=(),two=False,patch=None):
        cx,cy,cz=triple(loc)
        w,h,d=triple(size)
        assert 0<=joint<=9 and (not joint or joint in self.pivots)
        base=len(self.verts)
        for a,b,c in signs:
            x,y,z=a*w//2,b*h//2,c*d//2
            y,z=rotate(y,z,*tilt)
            x,z=rotate(x,z,*turn)
            self.verts.append((cx+x,cy+y,cz+z,joint))
        rects=face_rects(*uv)
        shades=(2,1,2,1,0,3) if abs(tilt[0])>=abs(tilt[1]) else (2,3,2,0,1,1)
        for i,(rx,ry,rw,rh) in enumerate(rects):
            if i in omit:continue
            if patch is not None:rx,ry,rw,rh=patch
            if not two:
                # The native rig culls by signed area. Check all six
                # normals here, including ends of a rotated torso.
                a,b,c=(self.verts[base+j][:3] for j in corners[i][:3])
                u=[r-l for l,r in zip(a,b)]
                v=[r-l for l,r in zip(a,c)]
                n=[u[j-2]*v[j-1]-u[j-1]*v[j-2] for j in range(3)]
                assert sum(t*(p-q) for t,p,q in zip(n,a,(cx,cy,cz)))>0,(self.name,uv,i)

            faces=[fur(self.name, v, i, joint, size) for v in self.sheets]
            if not any(map(any,faces)):continue
            self.faces.append(tuple(base+j for j in corners[i])+(shades[i]|(4 if two else 0),))
            self.textures.append(faces)
    def feet(self,xz,height,width,uv,depth=None):
        for i,(x,z) in enumerate(xz,1):
            self.joint(i,x,height,z)
            self.cuboid((x,height/2,z),(width,height,depth or width),uv[i-1],i,omit=(4,))

def vulpine(mesh,kit,asleep):
    # Back, legs, plume, head, ears and projecting nose. The curled
    # sleeping pose rests its head on the near end of its own tail.
    m=mesh
    lift=3.125 if asleep else 8
    if kit:
        sizes=[(0,0,6,5,5),(0,10,5,4,6),(0,20,3,3,6),(18,20,2,2,2)]
        ears=[(22,8,2,2,1),(22,11,2,2,1)]
        legs=[(22,0,2,2,2),(22,4,2,2,2)]*2
    else:
        sizes=[(1,5,8,6,6),(24,15,6,11,6),(30,0,4,9,5),(6,18,4,2,3)]
        ears=[(8,1,2,2,1),(15,1,2,2,1)]
        legs=[(4,24,2,6,2),(13,24,2,6,2)]*2
    m.cuboid((0,lift,0),(6,11,6),sizes[1],tilt=(0,256))
    if not asleep:
        m.feet([(-2,3),(2,3),(-2,-3.75),(2,-3.75)],6,2,legs)
        m.joint(6,0,9,-4.75)
        if kit:m.cuboid((0,7,-8.5),(4,4,9),sizes[2],6,tilt=(226,-120))
        else:m.cuboid((0,7,-8.5),(4,9,4.5),sizes[2],6,tilt=(120,226))
    else:
        if kit:m.cuboid((3.75,2,-1),(4,4,10),sizes[2])
        else:m.cuboid((3.75,2,-1),(4,10,4),sizes[2],tilt=(0,-256))
    y=3.625 if asleep else 9.5
    hx=-0.75 if asleep else 0
    z=6.25
    m.joint(5,hx,y-1,4.25)
    m.cuboid((hx,y,z),(9 if kit else 8,7 if kit else 6,6),sizes[0],5)
    for side in (-1,1):
        m.cuboid((hx+side*(3.25 if kit else 3),y+(4.5 if kit else 4),z-2),
                 (2.5 if kit else 2,2.25,1.125),ears[side>0],5,omit=(5,))
    m.cuboid((hx,y-1.875,z+4.375),(3.25 if kit else 4,2,3),sizes[3],5,omit=(3,))

def caprine(m,kid):
    # A fringed mantle over a solid torso leaves daylight between
    # separate haunches. Head, ears, beard and horn pair tilt as a unit.
    if kid:
        m.cuboid((0,12,0),(10,16,9),(0,24,5,4,8),tilt=(0,256))
        m.cuboid((0,12.5,3),(11,10,12),(0,10,6,5,9),omit=(5,))
        legs=[(21,5,2,5,2),(29,5,2,5,2),(21,12,2,5,2),(29,12,2,5,2)]
    else:
        m.cuboid((0,12.5,0),(9,16,10.5),(1,1,9,11,16),tilt=(0,256))
        m.cuboid((0,12,3),(11,14,11),(0,28,11,14,11),omit=(5,))
        legs=[(36,29,3,6,3),(49,29,3,6,3),(35,2,3,10,3),(49,2,3,10,3)]
    m.feet([(-3,6),(3,6),(-3,-6),(3,-6)],9,3,legs)
    m.joint(5,0,17,6)
    m.cuboid((0,18,10),(6.25 if kid else 5,7,10),(0,0,4,4,6) if kid else (34,46,5,7,10),5)
    for side in (-1,1):
        m.cuboid((side*3.75,20.625,7),(3,2,1),(0,10,2,1,1) if kid else (2,61,3,2,1),5)
        if not kid:m.cuboid((side*1.625,24.375,7.375),(1.75,6.5,2),(12,55,2,7,2),5,tilt=(250,-54),omit=(5,))
    if not kid:
        m.cuboid((0,11.625,12.5),(5,6,0),(23,57,5,6,0),5,omit=(0,1,2,4,5),two=True)

def bamboo_bear(m,cub):
    m.cuboid((0,14,0),(14,22,14),(0,11,9,7,11) if cub else (0,25,19,26,13),tilt=(0,256))
    legs=[(0,29,3,2,3),(12,29,3,2,3),(0,34,3,2,3),(12,34,3,2,3)] if cub else [(40,0,6,9,6)]*4
    m.feet([(-4,6),(4,6),(-4,-7),(4,-7)],9,5.875,legs)
    m.joint(5,0,15,8)
    m.cuboid((0,16,12),(14 if cub else 13,11 if cub else 10,9),(0,0,7,6,5) if cub else (0,6,13,10,9),5)
    m.cuboid((0,14,17.5),(7,5,2.25),(24,6,4,2,1) if cub else (45,16,7,5,2),5,omit=(3,))
    for side in (-1,1):
        uv=(24 if side<0 else 33,0,3,3,1) if cub else (52,25,5,4,1)
        m.cuboid((side*5.75,21.75,10.5),(4.5,4,1.5),uv,5)

def pollinator(m,young):
    # Body, paired wings, two feelers and three foot pairs in two poses. Each thin patch draws on either side.
    m.cuboid((0,5.5,0),(7,7,10),(0,0,4,4,5) if young else (0,0,7,7,10))
    for side in (-1,1):
        joint=7+(side<0)
        m.joint(joint,side*1,9,1)
        wing=(6 if side>0 else 0,9,3,3) if young else (15,24,7,6) if side>0 else (8,18,7,6)
        m.cuboid((side*4.5,9.5,-.5),(7,0,6),(0,0,1,1,1),joint,tilt=(225,122),omit=(0,1,2,3,5),two=True,
                 patch=wing)
        feeler=(6 if side>0 else 3,14,2,2) if young else (6 if side>0 else 2,6 if side>0 else 3,3,2)
        m.cuboid((side*2,9.875,4.875),(2.5,2.5,0),(0,0,1,1,1),
                 tilt=(245,-74),omit=(0,2,3,4,5),two=True,patch=feeler)
    m.joint(6,0,2,0)
    for pos in (-3,0,3):
        m.cuboid((0,1.25,pos),(6,2,0),(0,0,1,1,1),6,omit=(0,2,3,4,5),
                 two=True,patch=(13,0,3,4) if young else (27,1,5,6))
    m.cuboid((0,4.25,-6),(2,2,2),(0,0,1,1,1),omit=(0,1,2,3,5),
             two=True,patch=(11,15,1,1) if young else (26,9,2,1))


tones=[((n>>11)*255//31,((n>>5)&63)*255//63,(n&31)*255//31) for n in palette(game/'classic.inc')]
@functools.lru_cache(None)
def index(color):
    r,g,b,a=color
    if a<128:return 0
    def distance(i):
        x,y,z=tones[i]
        return 3*(r-x)**2+5*(g-y)**2+2*(b-z)**2
    return min(range(1,256),key=distance)


@functools.lru_cache(None)
def fur(name, variant, face, joint, size):
    animal=name.split('_')[0]
    dark=(46,36,32)
    white=(239,233,213)
    face_front=face==1
    grid=[]
    for v in range(8):
        for u in range(8):
            ink=white
            if animal=='fox':
                ink=white if variant else (188,81,32)
                if joint in (1,2,3,4) and v>4:ink=dark
                if joint==6 and v>=5:ink=white
                if joint==5 and face_front and v>4:ink=white
                if joint==5 and (size[0]<3 or (size[1]<=2 and face_front and u in (3,4))):ink=dark
            elif animal=='goat':
                ink=(215,205,177) if size[0]>3 else (98,82,69)
                if joint in (1,2,3,4) and v>5:ink=dark
                if joint==5 and face_front and v>5:ink=(144,128,115)
            elif animal=='panda':
                patch=(108,74,48) if variant else dark
                if joint in (1,2,3,4) or (joint==5 and size[1]<=4):ink=patch
                if not joint and u in (0,1,2):ink=patch
                if joint==5 and face_front and 2<=v<=4 and u in (1,2,5,6):ink=patch
            elif animal=='bee':
                ink=(235,165,35)
                if joint:ink=dark
                if joint in (7,8):
                    if u+v<2 or u+v>12:
                        grid.append(0)
                        continue
                    ink=(185,214,228)
                if not joint and face in (0,2,4,5) and u in (2,3,6):ink=dark
                if not joint and variant and v>4:ink=(255,218,47)
                if face_front and not joint and u in (1,2,5,6) and 2<=v<=4:
                    ink=(184,39,18) if 'angry' in name else dark
            if joint==5 and face_front and size[1]>4:
                if u in (1,6) and (v==3 or (v==4 and 'sleep' not in name)):ink=(24,21,19)
                if u in (3,4) and v==5:ink=dark
            delta=((u*73+v*47+u*v*5)%19)-9
            grid.append(index(tuple(max(0,min(255,a+delta)) for a in ink)+(255,)))
    return bytes(grid[(v//2)*8+u//2] for v in range(16) for u in range(16))

def main():
    dest=game
    rigs=[]
    def make(name,draw,*params):
        m=Mesh(name,[0,1] if draw!=caprine else [0])
        draw(m,*params)
        assert len(m.verts)<256 and len(m.pivots)<=9
        rigs.append(m)
    for asleep in (False,True):
        for young in (False,True):
            make('fox'+('_sleep' if asleep else '')+('_baby' if young else ''),vulpine,young,asleep)
    for young in (False,True):
        suffix='_baby' if young else ''
        make('goat'+suffix,caprine,young)
        make('panda'+suffix,bamboo_bear,young)
    for mood in ('','_angry'):
        for young in (False,True):
            make('bee'+mood+('_baby' if young else ''),pollinator,young)
    start=8192
    unique={}
    metadata=[]
    blob=bytearray()
    def tile(tex):
        if tex not in unique:
            x,y,data=encode(tex)
            unique[tex]=start+len(unique)
            metadata.append((len(blob),x,y))
            blob.extend(data)
        return unique[tex]
    def list_c(seq):return '{'+','.join(map(str,seq))+'}'
    verts=[]; faces=[]; models=[]; alternate=[]
    for rig in rigs:
        n=len(rig.verts);f=len(rig.faces)
        pivots=','.join(list_c(rig.pivots.get(i,(0,0,0))) for i in range(1,10))
        models.append(list_c((len(verts),n,len(faces),f,n,f,'{'+pivots+'}')))
        verts.extend(rig.verts)
        for (a,b,c,d,shade),tiles in zip(rig.faces,rig.textures):
            faces.append((a,b,c,d,tile(tiles[0]),shade))
            alternate.append(tile(tiles[-1]))
    assert len(blob)<65536 and len(unique)<16384
    with (dest/'field_art.inc').open('w') as f:
        print('/* tools/field-art.py, procedural coat tables. */',file=f)
        print('enum {',file=f)
        for i,rig in enumerate(rigs):
            print('    RIG_%s=%d,'%(rig.name.upper(),i),file=f)
        print('    FIELD_START=%d,FIELD_TILES=%d\n};'%(start,len(unique)),file=f)
        for key,ctype,data in (('field_rigs','Model',models),('field_joints','ModelPoint',verts),('field_faces','ModelFace',faces),
                ('field_slice','CoatSlice',metadata)):
            print('static const '+ctype+' '+key+'[]={',file=f)
            for v in data:print((v if isinstance(v,str) else list_c(v))+',',file=f)
            print('};',file=f)
        arr(f,'uint16_t','field_alt',alternate)
        arr(f,'uint8_t','field_pixels',blob)
def rows(path):
    return [bytes(map(int,row.strip('{},').split(',')))
            for row in path.read_text().splitlines() if row.startswith('{')]


def model_data(path):
    text=path.read_text()
    def array(key):
        return text.split(key,1)[1].split('};',1)[0]
    def lines(key):
        return [tuple(map(int,row.strip('{},').split(',')))
                for row in array(key).splitlines() if row]
    return (array('points[]={'),array('model[]={'),lines('surfaces[]={'),
            lines('armor_skin[][5]={'),list(map(int,array('skull_tiles[12]={').split(','))))


def inputs(path):
    full=rows(path/'actors.inc')+rows(path/'animals.inc')
    points,models,surfaces,armor,skulls=model_data(path/'zoo.inc')
    ids={'pig':list(range(12)), 'cow':list(range(12,24)), 'hen':list(range(36,48))}
    for idx,name,expected in ((43,'rabbit',72),(62,'wolf',66)):
        m=models.splitlines()[idx-15+1]
        start,n,first,faces,bare,plain=map(int,m.lstrip('{').split(',')[:6])
        assert faces==expected
        group=surfaces[first:first+faces]
        assert all(shade<16 for *_,shade in group)
        ids[name]=[row[4] for row in group]
    return full,ids,(points,models,[(a,b,c,d,s&15) for a,b,c,d,t,s in surfaces])


def seasonal():
    full,refs,_=inputs(game)
    low=list(map(int,(game/'actors.inc').read_text().split('actor_low[256]={')[1].split('}')[0].split(',')))
    virtual={};existing=[];cache=[];all_tiles={};metadata=[];blobs=bytearray()
    for temp in ('cold','hot'):
        for name,indices in refs.items():
            climate='temperate' if name=='hen' and temp=='hot' else temp
            virtual[climate+'_'+name]=4096+len(cache)
            shift=(215,229,244) if temp=='cold' else (181,90,36)
            for old in indices:
                existing.append(old)
                def tint(n):
                    if not n or max(tones[n])<50:return n
                    return index(tuple((2*a+b)//3 for a,b in zip(tones[n],shift))+(255,))
                tex=bytes(tint(n) for n in full[old])
                if tex==full[old] or (len(all_tiles)>=254 and tex not in all_tiles):
                    cache.append(0)
                    continue
                if tex not in all_tiles:
                    x,y,data=encode(tex)
                    metadata.append((len(blobs),x,y))
                    blobs.extend(data)
                    all_tiles[tex]=len(all_tiles)+1
                cache.append(all_tiles[tex])
    assert len(blobs)<65536 and len(all_tiles)<256
    dest=game
    out=dest/'climate_art.inc'
    with out.open('w') as f:
        print('/* Seasonal variants of the upstream models. */',file=f)
        print('enum {',file=f)
        for key,value in virtual.items():
            print('    COAT_'+key.upper()+'='+str(value)+',',file=f)
        print('    COAT_TILES='+str(len(all_tiles))+'\n};',file=f)
        arr(f,'uint16_t','coat_base',existing)
        arr(f,'uint8_t','coat_index',cache)
        arr(f,'uint8_t','coat_low',low)
        print('static const struct {uint16_t start,cols,rows;} coat_slice[]={',file=f)
        for m in metadata:print('{%d,%d,%d},'%m,file=f)
        print('};',file=f)
        arr(f,'uint8_t','coat_pixels',blobs)

if __name__=='__main__':
    main()
    seasonal()
