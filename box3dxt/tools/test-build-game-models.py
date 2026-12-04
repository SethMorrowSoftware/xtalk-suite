#!/usr/bin/env python3
"""Fixture test for tools/build-game-models.py --check (root CLAUDE.md:
fixture before gate). The gate compares what the game UNPACKS, not the
deflate bytes, because zlib builds pack the same text differently (a CI
runner failed the byte comparison on 2026-11-26). Proven here in memory,
on the real block: repacked at another level it still matches, and one
model's text changed by a byte it does not.

And 3.2's BUILT models (a house put together of a kit's walls and roofs):
every piece of the recipe is in the model, the front's door faces +z, the
roof sits on the walls and the chimney's pot clears the ridge; a recipe
with its door turned to an end wall is seen not to.
"""
import base64
import gzip
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NS = {'__name__': 'build_game_models', '__file__': os.path.join(HERE, 'build-game-models.py')}
exec(compile(open(NS['__file__']).read(), NS['__file__'], 'exec'), NS)


def repack(block, change):
    lines, out, data, at = block.split('\n'), [], [], None
    for line in lines:
        t = line.strip()
        if t.startswith('put "') and t.endswith('" after tData'):
            data.append(t[5:-13])
            if at is None:
                at = len(out)
                out.append(None)
            continue
        if data:
            raw = change(gzip.decompress(base64.b64decode(''.join(data))))
            packed = base64.b64encode(gzip.compress(raw, 1, mtime=0)).decode('ascii')
            out[at] = '         put "%s" after tData' % packed
            data, at = [], None
        out.append(line)
    return '\n'.join(out)


def built_faults(name):
    """What is wrong with a BUILT house, as a list of words."""
    pal = NS['kit_palette']('fantasy', {})
    recipe = NS['BUILT'][name]
    whole = NS['pack_triangles']('fantasy', '=' + name, pal)
    parts = [NS['triangles'](os.path.join(NS['SRC'], 'kits', 'fantasy', r[0] + '.glb'), pal) for r in recipe]
    faults = []
    if len(whole) != sum(len(p) for p in parts):
        faults.append('pieces left out')
    at = 0
    floors = max(r[2] for r in recipe if r[0].startswith('wall')) + 1
    ridge = max(p[1] for t in whole for p in t[0])
    for r, part in zip(recipe, parts):
        mine = whole[at:at + len(part)]
        at += len(part)
        zs = [p[2] for t in mine for p in t[0]]
        ys = [p[1] for t in mine for p in t[0]]
        if 'door' in r[0] and min(zs) < 0.3:
            faults.append('a door not on the front')
        if r[0].startswith('roof') and min(ys) < floors - 0.1:
            faults.append('a roof below the walls\' top')
        if r[0] == 'chimney-top' and max(ys) < ridge - 1e-6:
            faults.append('a chimney under the ridge')
    return faults


def main():
    made = NS['block']()
    fails = 0
    for name in sorted(NS['BUILT']):
        faults = built_faults(name)
        if faults:
            print('  FAIL the built model %s: %s' % (name, ', '.join(faults))); fails += 1
    real = NS['BUILT']['cottage']
    NS['BUILT']['cottage'] = [(f, x, y, z, 0 if 'door' in f else turn) for f, x, y, z, turn in real]
    if 'a door not on the front' not in built_faults('cottage'):
        print('  FAIL a house whose door is turned to an end wall was let through'); fails += 1
    NS['BUILT']['cottage'] = real
    other = repack(made, lambda raw: raw)
    if other == made:
        print('  FAIL the fixture did not repack anything'); fails += 1
    if NS['unpacked'](other) != NS['unpacked'](made):
        print('  FAIL the same models packed at another level read as different'); fails += 1
    changed = repack(made, lambda raw: raw + b' ')
    if NS['unpacked'](changed) == NS['unpacked'](made):
        print('  FAIL a model whose text changed reads as the same'); fails += 1
    if fails:
        print('test-build-game-models: FAILED (%d)' % fails)
        return 1
    print('test-build-game-models: OK (repacked models match; a changed model is refused; built houses stand as their recipes say)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
