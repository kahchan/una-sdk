#!/usr/bin/env python3
"""Holds the drawn screens against the design: compare.py <drawn folder> <design/screens> <sheet.png>. Needs Pillow."""
import glob, os, sys
from PIL import Image
drawn, design, sheet = sys.argv[1:4]
names = sorted(os.path.basename(f)[:-4] for f in glob.glob(drawn + '/*.ppm'))
rows = [n for n in names if os.path.exists(f'{design}/{n}.png')]
worst = []
for n in rows:
    a = Image.open(f'{drawn}/{n}.ppm').convert('RGB').tobytes(); b = Image.open(f'{design}/{n}.png').convert('RGB').tobytes()
    d = [max(abs(a[i + k] - b[i + k]) for k in range(3)) for i in range(0, len(a), 3)]
    worst.append((sum(x > 85 for x in d), sum(x > 0 for x in d), n))
for far, any_, n in sorted(worst, reverse=True):
    print(f'{n:12} {any_:6} pixels differ, {far:5} by more than one step')
c = 7
s = Image.new('RGB', (c * 244, -(-len(names) // c) * 244), (90, 90, 90))
for i, n in enumerate(names):
    s.paste(Image.open(f'{drawn}/{n}.ppm'), (i % c * 244, i // c * 244))
s.save(sheet)
