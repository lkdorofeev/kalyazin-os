# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Extract the upstream Mineclonia loom patterns and dye colors, offline.
The shield item and loom sample the twenty-by-forty front panel specified
in mcl_shields/init.lua. The loom and grid share the same layer definitions.
"""
import re,json
from pathlib import Path

def prepare(src,out,reg,items,ids,load,idx):
    root=src/'mods/ITEMS'
    raw=(root/'mcl_banners/patterncraft.lua').read_text().split('populate_patterns()')[0]
    patterns=re.findall(r'\["(\w+)"\] = \{(.*?)\n\s*\},',raw,re.S)
    dyeinfo=(root/'mcl_dyes/init.lua').read_text()
    dyes={}
    for dye,row in re.findall(r'\["(\w+)"\] = \{(.*?)\n\s*\}',dyeinfo,re.S):
        match=re.search(r'rgb = "#([0-9a-f]{6})"',row,re.I)
        if match:dyes[dye]=bytes.fromhex(match[1])
    plan=[]
    for name,text in patterns:
        title=re.search(r'name = "([^"]+)"',text)[1]
        sig=re.search(r'signature = "([^"]+)"',text)
        mask=sum(1<<i for i,x in enumerate(re.findall(r'\b([de])\b',text)) if x=='d')
        plate=ids.get('mcl_banners:pattern_'+name,0)
        signature=ids[sig[1]] if sig else 0
        assert bool(plate)==bool(signature) and bool(mask)!=bool(plate)
        alpha=load('mcl_banners_'+name+'.png').getchannel('A').crop((1,1,21,41))
        assert alpha.getbbox()
        plan.append((plate,mask,title,signature,bytes((v*32+127)//255 for v in alpha.getdata())))
    assert len(plan)==42 and sum(bool(p[0]) for p in plan)==10
    assert len({p[1] for p in plan if p[1]})==32
    with (out/'cloth.inc').open('w') as f:
        f.write('/* Generated from the upstream banner mod and dye table. */\n')
        f.write('const DyeColor cloth_colors[16]={\n')
        for i in range(16):
            name=next(key[9:] for key,value in ids.items() if value==1040+i)
            assert ids['mcl_banners:banner_item_'+name]==101+i
            shield=ids['mcl_shields:shield_'+name]
            r,g,b=dyes[name]
            f.write('    {RGB(0x%02x%02x%02x),%d,%d},\n'%(r,g,b,shield,idx((r,g,b,255))))
        f.write('};\nconst Motif motifs[MOTIFS]={\n')
        for plate,mask,title,signature,alpha in sorted(plan):
            f.write('    {%s,%u,%u,%u,{'%(json.dumps(title),plate,signature,mask))
            f.write(','.join(map(str,alpha))+'}},\n')
        f.write('};\n')
    print(len(plan),'loom motifs and',len(dyes),'dye colors')
