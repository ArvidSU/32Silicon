#!/usr/bin/env python3
"""rune_table.py RECORDED: write src/bridge/rune_table.h from the character classes a program printed on Lion.

Each recorded line is "first-code-point type to-upper to-lower width" for a run of characters in a UTF-8 locale.
"""
import os
import sys

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'bridge', 'rune_table.h')
rows = []
for line in open(sys.argv[1]):
    fields = line.split()
    if len(fields) != 5:
        continue
    first, kind, up, low = int(fields[0], 16), int(fields[1], 16), int(fields[2]), int(fields[3])
    if first < 0x100:
        carry = (0x100, kind, up, low)
        continue
    if not rows and first > 0x100:
        rows.append(carry)
    rows.append((first, kind, up, low))
with open(out, 'w') as f:
    f.write('/* made by tools/lion/rune_table.py from what Mac OS X 10.7.5 answers */\n')
    f.write('static const struct rune_run { uint32_t first, type; int32_t up, low; } rune_runs[] = {\n')
    for k in range(0, len(rows), 4):
        f.write('    ' + ' '.join('{0x%x, 0x%x, %d, %d},' % r for r in rows[k:k + 4]) + '\n')
    f.write('};\n')
print(len(rows), 'runs')
