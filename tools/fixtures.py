# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regenerate the seven optional legacy map fixtures from new Luanti worlds.

Only block IDs and structural orientations are exported. No saved games, player metadata or running
Smartbook instance are used. Luanti is a build-host dependency only.
"""
import argparse
import hashlib
import itertools
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
SEEDS = {'marsh':64, 'frost':8942, 'birch':1212, 'savanna':32, 'forest':8505,
         'nether':184, 'end':184}
NAMES = {json.loads(line)['name'] for line in (ROOT/'data/items.jsonl').read_text().splitlines()}
IDS = {name:i for i,name in enumerate(['air'] + sorted(NAMES - {'', 'air'}))}
CATALOG = int(hashlib.sha256('\n'.join(IDS).encode()).hexdigest()[:8],16)

def pack(folder, name):
    meta = json.loads((folder/'smart-map.json').read_text())
    dims = [int(meta['p2'][k]-meta['p1'][k])+1 for k in 'xyz']
    if any(n < 8 or n > 256 or n%8 for n in dims) or int(meta['seed']) != SEEDS[name]:
        raise ValueError('Unexpected fixture geometry or seed')
    if 'ignore' in meta['names'].values():
        raise ValueError('Unloaded blocks in region')
    mapping = {int(k):IDS[v] for k,v in meta['names'].items()}
    palette = sorted(set(mapping.values()))
    if not 0 < len(palette) < 256:
        raise ValueError('Invalid material count')
    index = {k:palette.index(v) for k,v in mapping.items()}
    raw = (folder/'smart-map.bin').read_bytes()
    if len(raw) != 2*dims[0]*dims[1]*dims[2]:
        raise ValueError('Incomplete block export')
    data = bytearray()
    for key,group in itertools.groupby(struct.iter_unpack('<H',raw)):
        data.append(index[key[0]])
        length=sum(1 for _ in group)
        while length >= 128:
            data.append(128 | (length & 127))
            length >>= 7
        data.append(length)
    # Luanti may vary the decoration order between exports of the same seed.
    # Keep each map's directions with its own RLE rather than keying on a
    # previous world checksum. The MCM2 CRC covers both sections.
    directions = {}
    with (folder/'smart-facing.tsv').open() as source:
        for line in source:
            offset, node, turn = line.split()
            if not node.startswith(('mcl_beds:bed_', 'mcl_doors:', 'mcl_stairs:stair_', 'mcl_fences:')):
                continue
            pos, t = int(offset), int(turn)
            if t not in (1,2,3,20,21,22,23) or not 0 <= pos < len(raw)//2:
                raise ValueError('Unsupported structural orientation')
            if mapping[struct.unpack_from('<H',raw,2*pos)[0]] != IDS[node]:
                raise ValueError('Orientation does not match the exported block')
            r = 4+((-t)&3) if t>=20 else t
            if t>=20 and node.endswith(('_inner','_outer')):
                r = 4+((r+1)&3)
            directions[pos] = r
    for pos, r in sorted(directions.items()):
        data.extend(struct.pack('<I',(pos<<4)|r))
    print(name, len(directions), 'orientations', flush=True)
    header = struct.pack('<8I',0x324d434d,CATALOG,*dims,len(palette),SEEDS[name],zlib.crc32(data))
    return header+struct.pack('<%dH'%len(palette),*palette)+data

def generate(executable, game, name, tmp):
    # Keep mod security enabled. Bind the temporary, unlisted build process
    # to loopback and shut it down from the exporter's completion callback.
    (tmp/'.minetest/games').mkdir(parents=True)
    (tmp/'.minetest/games/mineclonia').symlink_to(game,target_is_directory=True)
    world=tmp/'world'
    shutil.copytree(ROOT/'tools/smart_export',world/'worldmods/smart_export')
    (world/'world.mt').write_text('gameid = mineclonia\nbackend = sqlite3\nplayer_backend = sqlite3\n'
                                  'auth_backend = sqlite3\nmod_storage_backend = sqlite3\n')
    config=tmp/'luanti.conf'
    realm = name if name in ('nether','end') else 'overworld'
    config.write_text('bind_address = 127.0.0.1\nport = 31982\nserver_announce = false\n'
                      'enable_ipv6 = false\nenable_mod_security = true\nmax_users = 0\n'
                      'mg_name = v7\nnum_emerge_threads = 1\n'
                      f'fixed_map_seed = {SEEDS[name]}\nsmart_realm = {realm}\n')
    env=dict(os.environ,HOME=str(tmp),XDG_CONFIG_HOME=str(tmp/'config'),XDG_DATA_HOME=str(tmp/'data'))
    cmd=[executable,'--config',str(config),'--world',str(world),'--logfile','']
    result=subprocess.run(cmd,cwd=tmp,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                          timeout=500,text=True)
    if result.returncode or 'SMARTBOOK export complete' not in result.stdout:
        raise RuntimeError(result.stdout[-1600:])
    return pack(world,name)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game',type=Path)
    parser.add_argument('--out',type=Path,default=ROOT/'out/fixtures')
    parser.add_argument('--luanti',default=shutil.which('luantiserver') or '/usr/games/luantiserver')
    parser.add_argument('--only',choices=SEEDS)
    args=parser.parse_args()
    game=args.game.resolve()
    if 'Version: 0.124.1' not in (game/'README.md').read_text():
        parser.error('Expected Mineclonia 0.124.1')
    if CATALOG!=1067360869:
        parser.error('Registry IDs do not match the game')
    args.out.mkdir(exist_ok=True,parents=True)
    for name in ([args.only] if args.only else SEEDS):
        dest=args.out/(name+'.mcm')
        if dest.exists():
            print('Keeping existing',dest)
            continue
        with tempfile.TemporaryDirectory(prefix='kalyazin-fixture-') as folder:
            blob=generate(args.luanti,game,name,Path(folder))
        with dest.open('xb') as target:
            target.write(blob)
        print(name, SEEDS[name], len(blob), 'bytes',flush=True)

if __name__=='__main__':
    main()
