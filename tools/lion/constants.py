#!/usr/bin/env python3
"""constants.py ASKED LION OURS: write src/bridge/constants.h, public constants whose value 10.7.5 knows and this Mac does not.

ASKED holds the "name kind size" lines given to tools/lion/constants.m, LION and OURS what it printed on Lion and in
32Silicon. Numbers are all listed, because a 64-bit system's CGFloat constants have another size. QuickTime's strings
are written as TEXT_name macros for our own QuickTime, whose constants they are.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# true of the running system, or given to a function of this Mac that knows only its own value
OURS_STAYS = re.compile(r'VersionNumber|mach_task_self_|bootstrap_port|^timezone$|^daylight$|^kCIFormat|^LINES$|^COLS$|^getdate_err$'
                        r'|^opt(ind|opt|err|reset)$|^kLSSharedFileListItem|^kMIDI|^sys_nerr$|^h_errno$|^_FE_|^kCFAllocatorUseContext')
OBJECTS = re.compile(r'MergePolicy$|Marker$|^kDADiskDescription(Match|Watch)|^kSCNetworkInterfaceIPv4$')
MIDI = re.compile(r'^kMIDI')


def read(path):
    return dict(line.rstrip('\n').split(' ', 1) for line in open(path, errors='replace') if ' ' in line)


def main():
    asked, lion, ours = [line.split() for line in open(sys.argv[1])], read(sys.argv[2]), read(sys.argv[3])
    rows, texts = [], []
    for name, kind, size in sorted(asked):
        value = lion.get(name, 'absent')
        if value.startswith('"') and re.match(r'QT|kQTVisual', name):
            texts.append('#define TEXT_%s %s\n' % (name, value))
        if kind == 'o' and ours.get(name) == 'absent' and (OBJECTS.search(name) or MIDI.search(name)):
            rows.append((name, 'h', ''))
        if value == 'absent' or OURS_STAYS.search(name):
            continue
        if kind == 'o' and value.startswith('"') and ours.get(name) == 'absent' and not name.startswith('QT'):
            rows.append((name, 's', value.strip('"')))
        elif kind in 'fdi':
            rows.append((name, kind, value))
        elif kind == 'r' and int(size) != 4:
            rows.append((name, 'x', value))
    rows += [('kJSClassDefinitionEmpty', 'x', '00' * 64), ('kODSessionDefault', 'h', ''), ('kCLDistanceFilterNone', 'd', '-1'),
             ('kCFStreamErrorDomainWinSock', 'i', '7')]
    with open(ROOT + '/src/bridge/constants.h', 'w') as f:
        f.write('/* made by tools/lion/constants.py from what Mac OS X 10.7.5 answered */\n')
        f.write('static const struct recorded_constant {\n    const char *name;\n    char kind;\n    const char *value;\n} recorded_constants[] = {\n')
        for row in sorted(rows):
            f.write('    {"%s", \'%s\', "%s"},\n' % row)
        f.write('};\n')
    with open(ROOT + '/src/bridge/qt_texts.h', 'w') as f:
        f.write('/* made by tools/lion/constants.py from what Mac OS X 10.7.5 answered */\n#pragma once\n\n')
        f.writelines(texts)


main()
