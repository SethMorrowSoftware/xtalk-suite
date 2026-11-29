#!/usr/bin/env python3
"""Fixture for build-game-sounds.py: a block carries back what went in, a
sound changed by one byte and a sound left out are both seen."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NS = {'__name__': 'build_game_sounds', '__file__': os.path.join(HERE, 'build-game-sounds.py')}
exec(compile(open(NS['__file__'], encoding='utf-8').read(), NS['__file__'], 'exec'), NS)
items = {'a': bytes(range(256)) * 9, 'b': b'\1\0' * 700}
text = NS['block'](items)
checks = [('carries back', NS['carried'](text) == items),
          ('a changed byte is seen', NS['carried'](NS['block']({'a': items['a'][:-1] + b'\0', 'b': items['b']})) != items),
          ('a missing sound is seen', NS['carried'](NS['block']({'a': items['a']})) != items)]
for name, ok in checks:
    print(('PASS ' if ok else 'FAIL ') + name)
sys.exit(0 if all(ok for _, ok in checks) else 1)
