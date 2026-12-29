#!/usr/bin/env python3
"""gen_method_types.py [--sdk PATH] [--later-sdk PATH]: write src/bridge/method_types.h, which Cocoa methods take or return real 64-bit values.

A 64-bit method's 'd' is a 32-bit program's CGFloat or its double, and 'q' its NSInteger or its long long. The 10.6 SDK's
headers say which: clang reads them for i386 and for x86_64, and a value that is 64 bits wide in both keeps its width.
Each row is a selector, the class it is for when classes disagree, and one letter for the result and each argument:
w keeps the 64-bit value, a dot narrows it. The headers are the only source.

Methods that came with 10.7 to 10.14, the last system for 32-bit programs, are read the same way from a current SDK.
"""
import argparse
import collections
import os
import re
import subprocess

import cocoa_headers

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def guess_words():
    """objc_msg.m guesses from the words of a selector that is not listed; a listed one it would guess wrong needs a row."""
    text = open(ROOT + '/src/bridge/objc_msg.m').read()
    return [w for body in re.findall(r'(?:double|wide)_words\[\] = \{(.*?)\};', text, re.S) for w in re.findall(r'"(\w+)"', body)]


def guessed(selector, count, words):
    parts = selector.split(':')
    return any(any(w in parts[max(0, k - 1)].lower() for w in words) for k in range(count) if max(0, k - 1) < len(parts))


def declared(sdk, narrow_target, wide_target):
    """selector -> {class: row}; the row of a selector that only protocols declare is under None."""
    interfaces = cocoa_headers.read(sdk, narrow_target)
    classes = {i.name for i in interfaces}
    # an object, a function and a block are pointers to nothing plain
    wanted = lambda t: not re.search(r'\(\^|\(\*|<|^(oneway |const )*(void|id|instancetype|Class|SEL)$', t) and t.replace('const ', '').rstrip(' *') not in classes
    narrow, wide = (cocoa_headers.encodings(sdk, target, interfaces, wanted) for target in (narrow_target, wide_target))
    exact = set()
    for t in sorted(narrow):
        if not narrow[t]:
            print('no encoding for', t)
            continue
        a = cocoa_headers.leaves(narrow[t])
        if ('q' in a or 'd' in a) and (not wide[t] or a == cocoa_headers.leaves(wide[t])):
            exact.add(t)
    print(len(narrow), 'types, 64 bits wide:', ', '.join(sorted(exact)))

    found, protocols = collections.defaultdict(dict), collections.defaultdict(set)
    for i in interfaces:
        for (sign, selector), method in i.methods.items():
            row = ''.join('w' if t in exact else '.' for t in method)
            if i.protocol:
                protocols[selector].add(row)
            elif found[selector].setdefault(i.name, row) != row:
                print('declared twice, differently:', i.name, selector, found[selector][i.name], row)
    for selector, rows in protocols.items():
        if selector not in found and len(rows) == 1:
            found[selector][None] = rows.pop()
    return found


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--sdk', default=os.environ.get('S32_SDK_10_6'))
    p.add_argument('--later-sdk', default=subprocess.run(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], capture_output=True, text=True).stdout.strip())
    args = p.parse_args()
    if not args.sdk:
        p.error('give --sdk or set S32_SDK_10_6')
    found = declared(args.sdk, cocoa_headers.I386, cocoa_headers.X86_64)
    later = declared(args.later_sdk, cocoa_headers.LAST_I386, cocoa_headers.LAST_X86_64)

    words, rows = guess_words(), []
    for selector in sorted(set(found) | set(later)):
        classes = found.get(selector) or later[selector]
        kinds = set(classes.values())
        # a class of 10.6 keeps what 10.6 says; one that came later has a row only where it differs
        extra = {n: row for n, row in later.get(selector, {}).items() if n and n not in classes and kinds != {row}} if selector in found else {}
        timed = any(n in ('NSDate', 'NSTimer', 'NSCalendarDate') for n in classes)
        if len(kinds) > 1:
            rows += [(selector, name, row) for name, row in sorted({**classes, **extra}.items())]
        elif extra or 'w' in min(kinds) or timed or guessed(selector, len(min(kinds)), words):
            rows += [(selector, name, row) for name, row in sorted(extra.items())] + [(selector, None, min(kinds))]
    with open(ROOT + '/src/bridge/method_types.h', 'w') as f:
        f.write('/* made by tools/gen_method_types.py from the headers of the Mac OS X 10.6 SDK and, for later methods, the current one */\n')
        f.write('static const struct method_widths { const char *selector, *cls, *widths; } method_widths[] = {\n')
        for selector, name, row in rows:
            f.write('    {"%s", %s, "%s"},\n' % (selector, '"%s"' % name if name else 'NULL', row))
        f.write('};\n')
    print(len(found), 'selectors declared,', len(set(later) - set(found)), 'later ones,', len(rows), 'rows')


if __name__ == '__main__':
    main()
