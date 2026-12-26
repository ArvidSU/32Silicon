#!/usr/bin/env python3
"""Compare the expected outputs with what Mac OS X 10.7.5 printed for the same programs.

tests/lion/NAME.out    what tests/guest/NAME printed on 10.7.5; a line in brackets marks a
                       call that crashed, waited for a person or does not exist there
tests/lion/reasons.txt why a line of NAME.expected may differ from it:
                           NAME: CODE regular expression
                       The expression is searched in the expected line, and .* covers the
                       whole program. The codes are listed at the top of that file.

usage: python3 tests/check_lion.py [-v] [NAME...]
"""
import argparse
import collections
import difflib
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LION = os.path.join(ROOT, 'tests', 'lion')
MARK = re.compile(r'^\[(crashes in|waits in|gives up in|not in Lion|stops)')


def reasons():
    found = collections.defaultdict(list)
    codes = {}
    with open(os.path.join(LION, 'reasons.txt')) as f:
        for number, line in enumerate(f, 1):
            line = line.rstrip('\n')
            code = re.match(r'# (\w+) +(.+)', line)
            if code:
                codes[code.group(1)] = code.group(2)
            if not line or line.startswith('#'):
                continue
            match = re.match(r'(\w+): (\w+) (.+)$', line)
            if not match or match.group(2) not in codes:
                sys.exit('tests/lion/reasons.txt:%d: not NAME: CODE expression' % number)
            found[match.group(1)].append([match.group(2), re.compile(match.group(3)), number, 0])
    return found, codes


def differences(name):
    with open(os.path.join(ROOT, 'tests', 'guest', name + '.expected')) as f:
        ours = f.read().splitlines()
    with open(os.path.join(LION, name + '.out')) as f:
        lion = [line for line in f.read().splitlines() if not MARK.match(line)]
    matcher = difflib.SequenceMatcher(None, ours, lion, autojunk=False)
    for op, a, b, c, d in matcher.get_opcodes():
        if op == 'equal':
            continue
        for i in range(max(b - a, d - c)):
            yield (ours[a + i] if a + i < b else None), (lion[c + i] if c + i < d else None)
    return


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('-v', action='store_true', help='print the explained differences too')
    parser.add_argument('names', nargs='*')
    arguments = parser.parse_args()
    known, codes = reasons()
    names = arguments.names or sorted(f[:-4] for f in os.listdir(LION) if f.endswith('.out'))
    counts = collections.Counter()
    unexplained = lines = same = 0
    for name in names:
        with open(os.path.join(ROOT, 'tests', 'guest', name + '.expected')) as f:
            total = len(f.read().splitlines())
        lines += total
        differing = 0
        for ours, lion in differences(name):
            differing += ours is not None
            reason = next((r for r in known[name] if r[1].search(ours if ours is not None else lion)), None)
            if reason:
                reason[3] += 1
                counts[reason[0]] += 1
            else:
                unexplained += 1
            if not reason or arguments.v:
                print('%s%s\n    ours %s\n    lion %s' % (name, ' (%s)' % reason[0] if reason else '', ours, lion))
        same += total - differing
    print('%d programs, %d of %d lines the same as 10.7.5 (%.1f%%)' % (len(names), same, lines, 100 * same / max(lines, 1)))
    for code, count in counts.most_common():
        print('%6d  %s: %s' % (count, code, codes[code]))
    unused = [r for name in names for r in known[name] if not r[3]]
    for reason in unused:
        print('tests/lion/reasons.txt:%d: explains nothing' % reason[2])
    if unexplained:
        print('%6d  not explained' % unexplained)
    return 1 if unexplained or unused else 0


if __name__ == '__main__':
    sys.exit(main())
