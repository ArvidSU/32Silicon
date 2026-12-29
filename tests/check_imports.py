#!/usr/bin/env python3
"""32silicon --check, which the app shows before it patches a program: what the runtime provides must not be called missing."""
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROGRAMS = ['public_constants', 'appkit_constants', 'carbon_string_constants', 'graphics_string_constants', 'qtkit_constants',
            'carbon_pi', 'openal_alut']

wrong = 0
for name in PROGRAMS:
    program = os.path.join(ROOT, 'build', 'guest', name + '.classic')
    if not os.path.exists(program):
        print('%s: not built' % name)
        continue
    out = subprocess.run([os.path.join(ROOT, 'build', 'arm64', '32silicon'), '--check', program], capture_output=True, text=True).stdout
    missing = [m['name'] for m in json.loads(out)['missing']]
    wrong += len(missing)
    if missing:
        print('%s: said to be missing: %s' % (name, ' '.join(missing)))
print('imports: %s' % ('%d wrong' % wrong if wrong else 'right'))
sys.exit(wrong != 0)
