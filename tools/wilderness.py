#!/usr/bin/env python3
# Mineclonia ARMv5, modified 2026-12-18.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bake SDW2 scenery and chest pools from the supplied Mineclonia 0.124.1.

Only read MTS v4 and literal loot entries. Never run Lua or native code
from a world. Identical vertical profiles share one list of runs so that
a streaming column can read just the part of a building it intersects.
"""
import json
from pathlib import Path
import re
import struct
import sys
import zlib

root = Path(__file__).resolve().parents[1]
game = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('mineclonia')
mods = game / 'mods'
ids = json.loads((root / 'third_party/Mineclonia/ids.json').read_text())
trees = 'oak_classic oak_balloon oak_large_1 oak_large_2 oak_swamp birch birch_tall spruce_1 spruce_2 spruce_3 spruce_4 spruce_5 spruce_tall acacia_1'.split()
cherry = ['cherry_blossom_tree_' + str(i) for i in range(1, 4)]
village = 'house_1_bed house_2_bed house_3_bed house_4_bed well blacksmith toolsmith library farm_small_1 farm_small_2'.split()
sites = 'desert_temple jungle_temple igloo_top igloo_basement ruined_portal_3 ruined_portal_5 shipwreck_full_normal pillager_outpost'.split()
names = trees + cherry + village + sites


def source(name):
    if name in trees:
        return mods / 'ITEMS/mcl_core/schematics' / ('mcl_core_' + name + '.mts')
    if name in cherry:
        return mods / 'ITEMS/mcl_cherry_blossom/schematics' / ('mcl_' + name + '.mts')
    if name in village:
        return mods / 'MAPGEN/mcl_villages/schematics/new_villages' / (name + '.mts')
    return mods / 'MAPGEN/mcl_structures/schematics' / ('mcl_structures_' + name + '.mts')


def read(name):
    data = source(name).read_bytes()
    magic, version, sx, sy, sz = struct.unpack_from('>4s4H', data)
    assert magic == b'MTSM' and version == 4 and 0 < sy < 32
    i = 12 + sy  # per-height probabilities
    count = struct.unpack_from('>H', data, i)[0]
    i += 2
    nodes = []
    for _ in range(count):
        n = struct.unpack_from('>H', data, i)[0]
        i += 2
        nodes.append(data[i:i+n].decode())
        i += n
    raw = zlib.decompress(data[i:])
    n = sx * sy * sz
    assert len(raw) == 4 * n
    cells = {}
    for i, k in enumerate(struct.unpack_from('>' + str(n) + 'H', raw)):
        cells[i % sx, i // sx % sy, i // (sx * sy)] = (nodes[k], raw[2*n+i] & 127, raw[3*n+i])
    return cells, sx, sy, sz


def loot(name):
    # The village file declares a named pool per workshop. The other
    # files group one or more pools by the chest or archaeology marker.
    if name.startswith('village_'):
        text = (mods / 'MAPGEN/mcl_villages/schemgen.lua').read_text()
        text = text.split('local ' + name + ' =', 1)[1].split('\nlocal ', 1)[0]
    else:
        text = (mods / 'MAPGEN/mcl_structures' / (name + '.lua')).read_text()
        text = text.split('loot = {', 1)[1].split('["SUS"]')[0].split('\n})')[0]
    text = re.sub(r'--[^\n]*', '', text)
    for part in re.split(r'\bstacks_min\s*=\s*', text)[1:]:
        low = int(re.match(r'\d+', part)[0])
        high = int(re.search(r'stacks_max\s*=\s*(\d+)', part)[1])
        draw = []
        for match in re.finditer(r'itemstring\s*=\s*"([\w:]*)"([^}]*)', part):
            key, spec = match.groups()
            bonus = int('func' in spec)
            if bonus:
                key = key.removesuffix('_enchanted')
            fields = dict(re.findall(r'(\w+)\s*=\s*(\d+)', spec))
            entry = (ids[key] if key else 0, int(fields.get('weight', 1)),
                     int(fields.get('amount_min', 1)), int(fields.get('amount_max', 1)), bonus)
            assert 0 <= entry[2] <= entry[3] <= 64 and 0 < entry[1] <= 255
            draw.append(entry)
        assert draw and 0 <= low <= high <= 27
        yield low, high, draw


def stock():
    prizes, pools, ranges = [], [], {}
    for name, count in [('village_armorer', 1), ('village_toolsmith', 1),
                        ('village_plains_house', 1), ('desert_temple', 2),
                        ('jungle_temple', 1), ('igloo', 2), ('ruined_portal', 1),
                        ('shipwrecks', 3), ('pillager_outpost', 4)]:
        start = len(pools)
        for low, high, draw in loot(name):
            pools.append((len(prizes), len(draw), low, high, sum(x[1] for x in draw)))
            prizes.extend(draw)
        assert len(pools) == start + count and sum(p[3] for p in pools[start:]) <= 27
        ranges[name] = start, count
    assert len(prizes) < 256
    tables = {'blacksmith': 'village_armorer', 'toolsmith': 'village_toolsmith',
              'house_4_bed': 'village_plains_house', 'igloo_basement': 'igloo',
              'ruined_portal_3': 'ruined_portal', 'ruined_portal_5': 'ruined_portal',
              'shipwreck_full_normal': 'shipwrecks'}
    return prizes, pools, {s: ranges.get(tables.get(s, s), (0, 0)) for s in names}


def node(k, probability, turn, is_tree):
    if not probability or (is_tree and k == 'air') or k in ('ignore', 'mcl_villages:no_paths'):
        return 0, 0, 0  # preserve the original ground
    if k == 'mcl_villages:path_endpoint':
        k = 'mcl_core:grass_path'
    if k.startswith('mcl_villages:crop_'):
        # Resolve village markers to real, harvestable mature plants.
        crop = {'root_1': 'carrot', 'root_2': 'potato', 'root_3': 'beetroot'}
        k = 'mcl_farming:' + crop.get(k.split('crop_')[-1], 'wheat')
    assert not k.startswith('mcl_villages:')
    orient = k.startswith(('mcl_stairs:stair_', 'mcl_chests:', 'mcl_beds:',
                           'mcl_doors:door_', 'mcl_doors:trapdoor_'))
    rot = 0
    if orient:
        assert turn < 4 or 20 <= turn <= 23
        rot = turn if turn < 4 else ((-turn) & 3) | 4
        # Start with closed doors and retain both halves' matching headings.
        if k.startswith('mcl_doors:door_') and k.endswith('_2'):
            k = k[:-1] + '1'
    return ids[k] | (rot << 12), int(orient), probability


def bake():
    prizes, pools, targets = stock()
    palette = [(0, 0, 0)]
    runs, addresses, columns, plans = [], {}, [], []
    for name in names:
        n, sx, sy, sz = read(name)
        tree = name in trees or name in cherry
        if tree:
            assert sx <= 15 and sz <= 15 and 'tree_' in n[sx//2, 0, sz//2][0]
        plans.append((len(columns), sx, sy, sz, *targets[name]))
        for z in range(sz):
            for x in range(sx):
                column = []
                for y in range(sy):
                    key, prob, turn = n[x, y, z]
                    if key.startswith('mcl_chests:'):
                        assert targets[name][1], name
                    if key.startswith('mcl_beds:') and key.endswith('_bottom'):
                        other = (x + (0, 1, 0, -1)[turn], y, z + (1, 0, -1, 0)[turn])
                        assert n[other][0] == key.removesuffix('_bottom') + '_top', name
                    t = node(key, prob, turn, tree)
                    if t not in palette:
                        palette.append(t)
                    a = palette.index(t)
                    if column and column[-1] >> 5 == a:
                        column[-1] += 1
                    else:
                        column.append((a << 5) | (y + 1))
                if not column[-1] >> 5:
                    column.pop()
                if not column:
                    columns.append(0)
                    continue
                column[-1] |= 32768
                key = tuple(column)
                if key not in addresses:
                    addresses[key] = len(runs) + 1
                    runs.extend(column)
                columns.append(addresses[key])
    assert len(names) < 256 and len(palette) < 1024 and max(len(runs), len(columns)) < 65536
    out = ['/* SDW2 Mineclonia 0.124.1. Generated with tools/wilderness.py. */', 'enum {']
    out.extend('    WL_' + name.upper() + ',' for name in names)
    out.append('    WL_PLANS\n};')
    def array(t, name, rows, width):
        out.append('static const ' + t + ' ' + name + '[]={')
        for i in range(0, len(rows), width):
            def render(row):
                return '{' + ','.join(map(str, row)) + '}' if isinstance(row, tuple) else str(row)
            out.append('    ' + ','.join(map(render, rows[i:i+width])) + ',')
        out.append('};')
    array('WildPlan', 'wild_plans', plans, 3)
    array('WildNode', 'wild_nodes', palette, 6)
    array('uint16_t', 'wild_profiles', columns, 20)
    array('uint16_t', 'wild_runs', runs, 16)
    array('WildPrize', 'wild_prizes', prizes, 5)
    array('WildPool', 'wild_pools', pools, 4)
    (root / 'src/game/wild_plans.inc').write_text('\n'.join(out) + '\n')
    print(len(names), 'plans,', len(columns), 'columns,', len(addresses), 'distinct profiles,',
          len(runs), 'runs,', len(pools), 'loot pools and', len(prizes), 'weighted entries')


if __name__ == '__main__':
    bake()
