#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bake trial chamber terrain, encounter pools and vault rewards without Lua."""
import subprocess,re,collections,json,pathlib
import sys
home=pathlib.Path(sys.argv[1]) if len(sys.argv)>1 else pathlib.Path('mineclonia')
root=pathlib.Path(__file__).resolve().parents[1]
ids=json.loads((root/'third_party/Mineclonia/ids.json').read_text())
def read(template):
    raw=subprocess.check_output(['zstd','-dc',home/'mods/MAPGEN/mcl_levelgen/templates'/('trial_chambers_'+template+'.dat')]).decode()
    names={int(k):v for k,v in re.findall(r'\[(\d+)\]="([\w:]+)"',re.search(r'names=\{([^}]*)\}',raw)[1])}
    X,Y,Z=[int(re.search(r'\b'+key+'=(\d+)',raw)[1]) for key in ('width','height','length')]
    cells=[int(n) for n in re.search(r'nodes=\{([0-9,]+)\}',raw)[1].split(',') if n]
    assert len(cells)==X*Y*Z
    nodes={(i//(Y*Z),i//Z%Y,i%Z):(names[(n>>8)&65535],n&255,n>>24) for i,n in enumerate(cells)}
    return nodes,X,Y,Z,raw

# The template format is a Lua table literal with interned strings. Never
# evaluate Lua or run callbacks from the data. Only read this small grammar.
string_re = re.compile(r'"(?:\\.|[^"\\])*"')
def quoted(raw):
    def unquote(m):
        return chr(int(m[1])) if m[1].isdigit() else {'n':'\n','t':'\t','r':'\r'}.get(m[1],m[1])
    return re.sub(r'\\(\d{1,3}|.)',unquote,raw[1:-1])
def table(raw,marker='return '):
    refs={}
    i=len('local _={};') if raw.startswith('local _={};') else 0
    while raw.startswith('_[',i):
        key,i=raw.index(']',i),i+2
        num=int(raw[i:key])
        i=key+2
        val=string_re.match(raw,i)
        if not val: break
        refs[num]=quoted(val[0])
        i=val.end()+1
    i=raw.index(marker,i)+len(marker)
    def take():
        nonlocal i
        if raw.startswith('_[',i):
            end=raw.index(']',i)
            val=refs[int(raw[i+2:end])]
            i=end+1
            return val
        if raw[i]=='"':
            match=string_re.match(raw,i)
            i=match.end()
            return quoted(match[0])
        if raw[i]=='{':
            d={}
            n=1
            i+=1
            while raw[i]!='}':
                if raw[i]=='[':
                    i+=1
                    key=take()
                    assert raw[i:i+2]==']='
                    i+=2
                    d[key]=take()
                else:
                    key=take()
                    if raw[i]=='=':
                        i+=1
                        d[key]=take()
                    else:
                        d[n]=key
                        n+=1
                if raw[i]==',': i+=1
            i+=1
            return d
        match=re.compile(r'[\w.-]+').match(raw,i)
        assert match,raw[max(0,i-24):i+50]
        i=match.end()
        return match[0]
    return take()
def fields(raw):
    data=table(raw,'metadata=')
    for val in data.values():
        for key,entry in list(val['fields'].items()):
            if key.startswith('mcl_levelgen:structure_'):
                val['fields']=table(entry)
    return {m:v['fields'] for m,v in data.items()}

# Keep all 15 connections, including the balconies. Fill one type pool
# per socket from world seed at runtime. The original 3x2x3 patterns have
# air in the eight places around the cage, never overwrite a decoration.
def generate_rooms(write):
    palette=[]
    runs=[]
    positions=[]
    spawns=[]
    boxes=[]
    vaults=[]
    def encode(cell):
        if cell not in palette: palette.append(cell)
        return palette.index(cell)
    for i,name in enumerate(['corridor_entrance_1','corridor_atrium_1','corridor_chamber_2']):
        n,X,Y,Z,raw=read(name)
        assert (X,Z)==(19,19)
        meta=fields(raw)
        def offset(x,y,z):
            return [(x-9,y+7,z),(x-9,y+3,z+19),(16-x,y+6,56-z)][i]
        for z in range(Z):
            for x in range(X):
                positions.append(len(runs))
                start=len(runs)
                for y in range(Y):
                    key,q,m=n[x,y,z]
                    loc=offset(x,y,z)
                    if key=='mcl_levelgen:jigsaw_block':
                        marker=meta[m]
                        pool=marker['target_pool'].split('trial_chambers_')[-1]
                        if pool.endswith('_spawners'):
                            for dx in [-1,0,1]:
                                for dz in [-1,0,1]:
                                    assert n[x+dx,y+1,z+dz][0]=='air'
                            spawns.append((*loc,{'melee_spawners':0,'small_melee_spawners':1,'ranged_spawners':2}[pool]))
                        key,q=marker['turns_into'],0
                    if key=='mcl_levelgen:structure_block_data':
                        loot=meta[m]['param1'].split('trial_chambers_')[-1].removesuffix('_loot')
                        assert n[x,y-1,z][0].startswith(('mcl_chests:','mcl_barrels:'))
                        boxes.append((*offset(x,y-1,z),'TAKE_'+loot.upper()))
                        key='air'
                    if i==2 and key=='mcl_chests:chest_small':
                        boxes.append((*loc,'TAKE_CHEST_SUPPLY'))
                    turn=0
                    if key.startswith(('mcl_stairs:stair_','mcl_beds:','mcl_chests:','mcl_copper:door_','mcl_copper:trapdoor_','mcl_vaults:')):
                        # Only facedir orientations used by these schematics.
                        # The purple bed's head is north of the foot.
                        turn=(-q if q>=20 else q)&3
                        if key.startswith('mcl_beds:'):turn^=2
                        if i==2:turn^=2
                        if q>=20:turn|=4
                    if key.startswith('mcl_vaults:'):
                        key+='_on'
                        vaults.append((*loc,ids[key]))
                    p=encode(ids[key]|(turn<<12))
                    if len(runs)>start and runs[-1]>>5==p:runs[-1]+=1
                    else:runs.append((p<<5)+1)
    positions.append(len(runs))
    assert len(palette)<2048 and len(runs)<65536
    def array(t,key,data):
        write('static const '+t+' '+key+'[]={')
        for i in range(0,len(data),22):write('    '+','.join(map(str,data[i:i+22]))+',')
        write('};')
    def coord(key,arr):
        write('static const Site '+key+'[]={')
        for row in arr:write('    {'+','.join(map(str,row))+'},')
        write('};')
    array('uint16_t','room_palette',palette)
    array('uint16_t','column_at',positions)
    array('uint16_t','heights',runs)
    coord('cages',spawns)
    coord('treasures',boxes)
    coord('vaults',vaults)
    write('static const Breed breeds[]={')
    for name in 'zombie husk spider slime silverfish baby_zombie cave_spider stray skeleton'.split():
        n,X,Y,Z,raw=read('spawner_'+name)
        assert (X,Y,Z)==(3,2,3)
        mt=fields(raw)
        cfg=mt[n[1,1,1][2]]
        creature=cfg['mob'].split(':')[1]
        mob=creature.upper() if creature in ['zombie','spider','skeleton'] else 'BEAST_'+creature.upper()
        if name=='baby_zombie':mob='ZOMBIE'
        frame=[]
        for dz in range(3):
            for dx in range(3):
                k,_,m=n[dx,0,dz]
                if m:k=mt[m]['turns_into']
                frame.append(ids[k])
        write('    {{'+','.join(map(str,frame))+'},'+','.join([mob,str(int(name=='baby_zombie')),cfg['base_total_mobs'],cfg['base_simultaneous_mobs'],cfg['spawn_interval']])+'},')
    write('};')
    print('Rooms',len(palette),'oriented blocks',len(runs),'vertical runs',len(vaults),'vaults',len(spawns),'spawners',len(boxes),'caches')

def generate_loot(write):
    choices=[]
    sections=[]
    packs=[]
    books=[]
    def read_lua(module):
        return (home/'mods/ITEMS'/module/'init.lua').read_text()
    def deck(label,text,expected):
        piles=re.findall(r'stacks_min\s*=\s*(\d+),\s*stacks_max\s*=\s*(\d+),\s*items\s*=\s*\{(.*?)\n\s*},?\s*\n\s*}',text,re.S)
        assert len(piles)==expected,(label,len(piles))
        packs.append(('TAKE_'+label,len(sections)))
        for lo,hi,body in piles:
            body=re.sub(r'--[^\n]*','',body).strip()
            fields=re.split(r'\{\s*(?=itemstring\s*=|nothing\s*=)',body)[1:]
            assert len(fields)==body.count('weight')
            total=0
            start=len(choices)
            for prop in fields:
                d=dict(re.findall(r'(\w+)\s*=\s*"?([:\w]+)',prop))
                k=ids[d['itemstring']] if 'itemstring' in d else 0
                weight=int(d['weight'])
                total+=weight
                tag='PLAIN'
                arg=count=0
                if 'set_bad_omen_level' in prop or 'enchant_randomly' in prop:
                    tag='BOTTLE_RANK' if 'set_bad_omen_level' in prop else 'EQUIPMENT'
                    arg,count=map(int,re.search(r'pr:next\((\d+), (\d+)\)',prop).groups())
                elif 'wear_min' in d:
                    assert (d['wear_min'],d['wear_max'])==('5000','60000')
                    tag='USED_SHIELD'
                elif 'enchant_random_level' in prop:
                    tag='SPELLBOOK'
                    arg=len(books)
                    books.extend('EN_'+it.upper() for it in re.findall('"([a-z_]+)"',prop))
                    count=len(books)-arg
                elif 'wind_burst' in prop:tag='BURST_BOOK'
                elif 'set_potency' in prop:
                    tag='ARROW_DOSE'
                    arg=int(re.search('set_potency\\(stack, (\\d+)\\)',prop)[1])
                elif 'soul_speed' in prop:
                    # This entry is defined for axes, which do not support
                    # Soul Speed. Use the ordinary, valid axe.
                    pass
                else:assert 'func' not in d,prop
                choices.append([k,weight,d.get('amount_min',1),d.get('amount_max',d.get('amount_min',1)),tag,arg,count])
            sections.append([start,len(choices),total,lo,hi])
    for label,part in zip(('VAULT','OMINOUS'),read_lua('mcl_vaults').split('mcl_vaults.register_vault(')[1:]):
        deck(label,part,3)
    rewards=read_lua('mcl_trial_spawners')
    for label in ['standard','ominous']:
        deck('BONUS_'+label.upper(),rewards.split('local '+label+'_loot_table = ')[1].split('\nlocal ')[0],1)
    bins=(home/'mods/MAPGEN/mcl_levelgen/trial_chambers.lua').read_text()
    for name in ['barrel_intersection','barrel_corridor','chest_entrance','chest_supply']:
        deck(name.upper(),bins.split('trial_chambers_'+name+'_loot", ')[1].split('})\n')[0],1)
    write('enum { '+','.join('%s=%s'%p for p in packs)+' };')
    write('static const uint8_t book_pool[]={'+','.join(books)+'};')
    for kind,key,arr in [('Roll','piles',sections),('Chance','options',choices)]:
        write('static const '+kind+' '+key+'[]={')
        for v in arr:write('    {'+','.join(map(str,v))+'},')
        write('};')
    print('Loot',len(choices),'weighted entries',len(sections),'pools',len(books),'book enchantments')

if __name__=='__main__':
    dest=root/'src/game/trial_rooms.inc'
    lines=['/* Generated by tools/trial-rooms.py from the supplied Mineclonia data. */']
    generate_loot(lines.append)
    generate_rooms(lines.append)
    dest.write_text('\n'.join(lines)+'\n')
