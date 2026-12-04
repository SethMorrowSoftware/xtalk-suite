#!/usr/bin/env python3
"""Fixture for build-game-art.py: a block carries back what went in, a file
changed by one byte and a file left out are both seen, and a name the script
could not carry is refused."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NS = {'__name__': 'build_game_art', '__file__': os.path.join(HERE, 'build-game-art.py')}
exec(compile(open(NS['__file__'], encoding='utf-8').read(), NS['__file__'], 'exec'), NS)
items = {'ui/a.png': bytes(range(256)) * 9, 'font/b.ttf': b'\1\0' * 700}
text = NS['block'](items)
try:
    NS['block']({'ui/a "b".png': b'x'})
    refused = False
except SystemExit:
    refused = True
checks = [('carries back', NS['carried'](text) == items),
          ('a changed byte is seen', NS['carried'](NS['block']({'ui/a.png': items['ui/a.png'][:-1] + b'\0', 'font/b.ttf': items['font/b.ttf']})) != items),
          ('a missing file is seen', NS['carried'](NS['block']({'ui/a.png': items['ui/a.png']})) != items),
          ('a name with a quote in it is refused', refused)]
for name, ok in checks:
    print(('PASS ' if ok else 'FAIL ') + name)
sys.exit(0 if all(ok for _, ok in checks) else 1)
