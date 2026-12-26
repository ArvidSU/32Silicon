#!/usr/bin/env python3
"""class_sizes.py RECORDED SDK: write src/bridge/class_sizes.h, the instance sizes 32-bit programs see for Apple's classes.

RECORDED holds "name size" lines a program printed on Lion; only classes the SDK's headers declare are kept.
"""
import glob
import os
import re
import sys

declared = set()
for path in glob.glob(sys.argv[2] + '/System/Library/Frameworks/**/Headers/*.h', recursive=True):
    if not os.path.exists(path):
        continue
    declared |= set(re.findall(r'^\s*@interface\s+(\w+)', open(path, errors='replace').read(), re.M))
rows = sorted(line.split() for line in open(sys.argv[1]) if line.count(' ') == 1)
rows = [(name, int(size)) for name, size in rows if name in declared]
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'bridge', 'class_sizes.h')
with open(out, 'w') as f:
    f.write('/* made by tools/lion/class_sizes.py from what Mac OS X 10.7.5 answers */\n')
    f.write('static const struct class_size { const char *name; uint32_t size; } class_sizes[] = {\n')
    for k in range(0, len(rows), 4):
        f.write('    ' + ' '.join('{"%s", %d},' % r for r in rows[k:k + 4]) + '\n')
    f.write('};\n')
print(len(rows), 'classes')
