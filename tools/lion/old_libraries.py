#!/usr/bin/env python3
"""old_libraries.py SDK: write src/bridge/old_libraries.h, the names of the 10.6 SDK's frameworks and libraries."""
import os
import sys

frameworks = {d[:-10] for _, dirs, _ in os.walk(sys.argv[1] + '/System/Library/Frameworks') for d in dirs if d.endswith('.framework')}
libraries = {f for f in os.listdir(sys.argv[1] + '/usr/lib') if f.endswith('.dylib')}


def rows(names, width):
    names = sorted(names)
    return ''.join('    ' + ' '.join('"%s",' % n for n in names[k:k + width]) + '\n' for k in range(0, len(names), width)) + '    NULL};\n'


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'bridge', 'old_libraries.h')
with open(out, 'w') as f:
    f.write('/* the frameworks and libraries of the Mac OS X 10.6 SDK; made by tools/lion/old_libraries.py */\n')
    f.write('static const char *const old_frameworks[] = {\n' + rows(frameworks, 6))
    f.write('static const char *const old_dylibs[] = {\n' + rows(libraries, 4))
