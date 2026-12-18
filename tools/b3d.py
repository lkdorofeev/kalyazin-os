# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build-time reader for the upstream Mineclonia BB3D meshes.

Decode little-endian binary32 vertex words directly to 16.16. Mesh bind
positions, UVs, material indices and dominant bone names are the only
fields needed for the articulated native renderer. Never used in game.
"""
from dataclasses import dataclass,field
import struct

ONE=65536

def fixed(bits):
    sign=bits>>31
    power=bits>>23&255
    if not power:return 0
    if power==255:raise ValueError("non-finite mesh value")
    v=0x800000|(bits&0x7fffff)
    shift=power-134
    v=v<<shift if shift>=0 else (v+(1<<(-shift-1)))>>(-shift)
    return -v if sign else v

def records(data,offset=0):
    while offset<len(data):
        kind,n=struct.unpack_from('<4sI',data,offset)
        offset+=8
        if offset+n>len(data):raise ValueError("truncated mesh")
        yield kind.decode(),data[offset:offset+n]
        offset+=n

@dataclass
class Mesh:
    name:str
    trs:tuple
    skin:int
    points:list=field(default_factory=list)
    uv:list=field(default_factory=list)
    faces:list=field(default_factory=list)
    joints:dict=field(default_factory=dict)
    def bind(self,name,src):
        for ix,value in struct.iter_unpack('<II',src):
            if ix not in self.joints or self.joints[ix][1]<value:
                self.joints[ix]=(name,value)

def load(path):
    meshes=[]
    def visit(data,offset,current):
        for tag,chunk in records(data,offset):
            if tag=='NODE':
                j=chunk.index(0)
                name=chunk[:j].decode(errors='replace')
                trs=tuple(map(fixed,struct.unpack_from('<10I',chunk,j+1)))
                for part,src in records(chunk,j+41):
                    if part=='MESH':
                        current=Mesh(name,trs,struct.unpack_from('<i',src)[0])
                        meshes.append(current)
                        for k,s in records(src,4):
                            if k=='VRTS':
                                flags,tc,size=struct.unpack_from('<3I',s)
                                skip=3+(3 if flags&1 else 0)+(4 if flags&2 else 0)
                                for v in struct.iter_unpack('<'+'I'*(skip+tc*size),s[12:]):
                                    current.points.append(tuple(map(fixed,v[:3])))
                                    uv=v[skip:skip+2] if tc and size>=2 else (0,0)
                                    current.uv.append(tuple(map(fixed,uv)))
                            elif k=='TRIS':
                                mat=struct.unpack_from('<i',s)[0]
                                current.faces.extend((mat if mat>=0 else current.skin,tri)
                                                     for tri in struct.iter_unpack('<III',s[4:]))
                    elif part=='BONE' and current:
                        current.bind(name,src)
                visit(chunk,j+41,current)
            elif tag=='BB3D':visit(chunk,4,current)
    visit(path.read_bytes(),0,None)
    return meshes
