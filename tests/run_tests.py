#!/usr/bin/env python3
"""Run every built guest program and compare its output with the expected file.

By default only the native arm64 build runs, so no Rosetta is needed;
--all-backends adds the x86_64 build's compat32 and interpreter backends.

Programs come from build/guest (tests/build_guest.py). A program NAME.* is
checked against tests/guest/NAME.expected; the -nopic variants share the
expected output of their PIC twin. Programs always run with S32_MUTE=1, and
each run gets its own S32_AUDIO_CAPTURE file. A program whose
tests/guest/NAME.requires lists bridges the runtime does not have yet is
skipped, not failed. Where a backend or host cannot give the same answer by
design, tests/guest/NAME.VARIANT.expected holds its output and is used instead,
VARIANT being the whole backend label with '-' for '/' (x86_64-compat32), its
architecture (x86_64) or its CPU backend (compat32, interp), in that order.
NAME.rosetta.expected comes before those when the x86_64 build runs on Apple
silicon: it is for what Rosetta cannot do and an Intel Mac can.
tests/guest/NAME.env lists KEY=VALUE lines added to that program's environment,
NAME.rosetta.env those added only under Rosetta.
"""
import argparse
import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUEST = os.path.join(ROOT, 'build', 'guest')
EXPECTED = os.path.join(ROOT, 'tests', 'guest')

ROSETTA = subprocess.run(['sysctl', '-n', 'hw.optional.arm64'], capture_output=True, text=True).stdout.strip() == '1'

BACKENDS = [
    ('x86_64/compat32', [os.path.join(ROOT, 'build', 'x86_64', '32silicon'), '--cpu=compat32']),
    ('x86_64/interp', [os.path.join(ROOT, 'build', 'x86_64', '32silicon'), '--cpu=interp']),
    ('arm64/interp', [os.path.join(ROOT, 'build', 'arm64', '32silicon'), '--cpu=interp']),
]


def programs():
    found = []
    for directory, _, files in os.walk(GUEST):
        if os.path.basename(directory) == 'obj':
            continue
        for name in sorted(files):
            path = os.path.join(directory, name)
            if name.endswith('.dylib') or not os.access(path, os.X_OK):
                continue
            base = name.split('.')[0]
            if base.endswith('-nopic'):
                base = base[:-6]
            expected = os.path.join(EXPECTED, base + '.expected')
            if os.path.exists(expected):
                found.append((os.path.relpath(path, GUEST), path, expected))
    return sorted(found)


def requirements(name):
    base = os.path.basename(name).split('.')[0]
    if base.endswith('-nopic'):
        base = base[:-6]
    path = os.path.join(EXPECTED, base + '.requires')
    if not os.path.exists(path):
        return []
    with open(path) as handle:
        return handle.read().split()


def run(label, command, name, path, expected_path, env, home, options):
    """Run one program; returns whether it passed and what to print."""
    own = tempfile.mkdtemp(prefix='run-', dir=home)
    stem = expected_path[:-len('.expected')]
    names = [label.replace('/', '-'), label.split('/')[0], label.split('/')[-1]]
    if label.startswith('x86_64') and ROSETTA:
        names.insert(0, 'rosetta')
    variants = [stem + '.' + v + '.expected' for v in names]
    with open(next((v for v in variants if os.path.exists(v)), expected_path)) as handle:
        expected = handle.read()
    env = dict(env, HOME=own, TMPDIR=own + '/', S32_AUDIO_CAPTURE=os.path.join(home, os.path.basename(own) + '.wav'))
    for lines in [stem + '.env'] + [stem + '.rosetta.env'] * (names[0] == 'rosetta'):
        if os.path.exists(lines):
            with open(lines) as handle:
                env.update(line.rstrip('\n').split('=', 1) for line in handle if '=' in line)
    try:
        result = subprocess.run(command + [path], capture_output=True, text=True, errors='replace', timeout=60,
                                cwd=os.path.dirname(path), env=env)
        output, code, errors = result.stdout, result.returncode, result.stderr
    except subprocess.TimeoutExpired:
        output, code, errors = '', -1, 'timed out'
    shutil.rmtree(own, ignore_errors=True)
    if options.accept and code == 0 and output != expected and os.path.dirname(name) == '' and name.split('.')[0] + '.classic' == name:
        with open(expected_path, 'w') as handle:
            handle.write(output)
        return True, ['accepted %s' % name]
    if code == 0 and output == expected:
        return True, ['ok   %-16s %s' % (label, name)] if options.verbose else []
    lines = ['FAIL %-16s %s (exit %s)' % (label, name, code)]
    lines += ['    ' + line for line in errors.strip().splitlines()[:12]]
    e_lines, o_lines = expected.splitlines(), output.splitlines()
    for index in range(max(len(e_lines), len(o_lines))):
        e = e_lines[index] if index < len(e_lines) else '<missing>'
        o = o_lines[index] if index < len(o_lines) else '<missing>'
        if e != o:
            lines += ['    line %d: expected %r' % (index + 1, e), '    line %d:   actual %r' % (index + 1, o)]
            if not options.all_lines:
                break
    return False, lines


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('filter', nargs='*')
    parser.add_argument('--backend', action='append')
    parser.add_argument('--all-backends', action='store_true',
                        help='also run the x86_64 build (compat32 needs an Intel Mac or Rosetta)')
    parser.add_argument('-v', '--verbose', action='store_true')
    parser.add_argument('-j', type=int, default=1, help='how many programs to run at once; the variants of one program never overlap')
    parser.add_argument('--all-lines', action='store_true', help='print every differing line, not only the first')
    parser.add_argument('--accept', action='store_true', help='make what NAME.classic prints the expected output')
    options = parser.parse_args()
    failures = 0
    total = 0
    skipped = 0
    home = tempfile.mkdtemp(prefix='s32-test-home-')
    env = dict(os.environ, HOME=home, S32_HEADLESS='1', S32_MUTE='1', S32_NO_NETWORK='1', S32_CAPTURE_TEST_DEVICES='1',
               TMPDIR=home + '/')
    listed = set()
    selected = options.backend or ([label for label, _ in BACKENDS] if options.all_backends else ['arm64/interp'])
    for label, command in BACKENDS:
        if label not in selected:
            continue
        binary = tuple(command[:-1])
        result = subprocess.run(list(binary) + ['--list-bridges'], capture_output=True, text=True, env=env)
        bridged = set(result.stdout.split())
        if binary not in listed and not options.filter:
            listed.add(binary)
            total += 1
            if result.returncode != 0 or '_malloc' not in bridged:
                failures += 1
                print('FAIL %-16s --list-bridges (exit %s)' % (label, result.returncode))
        chosen = []
        for name, path, expected_path in programs():
            if options.filter and not any(f in name for f in options.filter):
                continue
            missing = [symbol for symbol in requirements(name) if symbol not in bridged]
            if missing:
                skipped += 1
                print('skip %-16s %s (needs %s)' % (label, name, ' '.join(missing)))
                continue
            chosen.append((name, path, expected_path))
        groups = {}
        for test in chosen:
            groups.setdefault(test[2], []).append(test)
        with concurrent.futures.ThreadPoolExecutor(options.j) as pool:
            for results in pool.map(lambda g: [run(label, command, *t, env, home, options) for t in g], groups.values()):
                for ok, lines in results:
                    total += 1
                    failures += not ok
                    if lines:
                        print('\n'.join(lines), flush=True)
    shutil.rmtree(home, ignore_errors=True)
    print('%d/%d passed%s' % (total - failures, total, ', %d skipped' % skipped if skipped else ''))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
