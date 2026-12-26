#!/usr/bin/env python3
"""Differential CPU fuzzing of the interpreter against real i386 execution.

By default the native arm64 interpreter is checked against a recorded
reference in tests/reference (no Rosetta needed): each case's full result line
from `32silicon --selftest fuzz SEED COUNT dump` was hashed when it ran on the
compat32 backend, which executes the code on the real CPU (Rosetta on Apple
silicon, the processor itself on an Intel Mac). Every case runs twice: once on
the interpreter (S32_JIT=0) and once translated by the arm64 block JIT, which
then translates every block the first time it runs (S32_JIT_THRESHOLD=0).

  --live    compare against compat32 now (needs an Intel Mac or Rosetta)
  --record  rewrite the reference from compat32 (same requirement)
  --record-seed N  record only that run of RUNS, keeping the other runs and their known deviations
"""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X86 = os.path.join(ROOT, 'build', 'x86_64', '32silicon')
ARM = os.path.join(ROOT, 'build', 'arm64', '32silicon')
REFERENCE = os.path.join(ROOT, 'tests', 'reference')
MANIFEST = os.path.join(REFERENCE, 'fuzz.json')
NAMES = ['eax', 'ecx', 'edx', 'ebx', 'esp', 'ebp', 'esi', 'edi', 'eflags', 'memory']

RUNS = [
    {'seed': 1, 'count': 100000, 'families': ''},
    {'seed': 2, 'count': 100000, 'families': ''},
    {'seed': 3, 'count': 100000, 'families': ''},
    {'seed': 4, 'count': 100000, 'families': ''},
    {'seed': 11, 'count': 50000, 'families': 'int'},
    {'seed': 12, 'count': 50000, 'families': 'sse'},
    {'seed': 13, 'count': 50000, 'families': 'x87'},
    {'seed': 14, 'count': 50000, 'families': 'mmx'},
    {'seed': 21, 'count': 100000, 'families': 'rare'},
    {'seed': 22, 'count': 100000, 'families': 'sse4'},
    {'seed': 23, 'count': 100000, 'families': 'mxcsr'},
]


MODES = [('arm64/interp', {'S32_JIT': '0'}), ('arm64/jit', {'S32_JIT': '1', 'S32_JIT_THRESHOLD': '0'})]


def run(command, families='', extra=None):
    env = dict(os.environ, S32_FLAGS_ABI='0')
    env.update(extra or {})
    if families:
        env['S32_FUZZ'] = families
    else:
        env.pop('S32_FUZZ', None)
    result = subprocess.run(command, capture_output=True, text=True, timeout=1800, env=env)
    if result.returncode != 0:
        sys.stderr.write(result.stderr[-4000:])
        raise SystemExit('%s exited with %d' % (' '.join(command[:4]), result.returncode))
    return result.stdout.splitlines()


def fuzz_args(seed, count):
    return ['--selftest', 'fuzz', str(seed), str(count), 'dump']


def reference_lines(seed, count, families):
    return run(['arch', '-x86_64', X86, '--cpu=compat32'] + fuzz_args(seed, count), families)


def line_hash(line):
    h = 2166136261
    for byte in line.encode():
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def disassemble(code):
    tool = shutil.which('cstool')
    if not tool:
        return code
    result = subprocess.run([tool, 'x32', code], capture_output=True, text=True)
    lines = [' '.join(line.split()[1:]) for line in result.stdout.splitlines() if line.strip()]
    return '; '.join(lines) or code


def describe(label, got, ref=None):
    g = got.split()
    code = g[11].split('=')[1]
    if ref is None:
        print('%s case %s differs from the recorded reference  [%s]' % (label, g[0], disassemble(code)))
        print('    in:  %s' % g[12].split('=')[1])
        print('    got: %s' % ' '.join(g[1:11]))
        return
    r = ref.split()
    fields = [NAMES[i] for i in range(10) if r[1 + i] != g[1 + i]]
    print('%s case %s: %s differ  [%s]' % (label, r[0], ','.join(fields), disassemble(code)))
    print('    in:  %s' % r[12].split('=')[1])
    print('    ref: %s' % ' '.join(r[1:11]))
    print('    got: %s' % ' '.join(g[1:11]))


def record(seeds=None):
    manifest = {'note': 'compat32 results hashed per case (FNV-1a 32 of the dump line)', 'runs': [], 'known': []}
    if seeds:
        with open(MANIFEST) as handle:
            manifest = json.load(handle)
        manifest['runs'] = [r for r in manifest['runs'] if r['seed'] not in seeds]
        manifest['known'] = [k for k in manifest['known'] if k['seed'] not in seeds]
    for spec in RUNS:
        if seeds and spec['seed'] not in seeds:
            continue
        lines = reference_lines(spec['seed'], spec['count'], spec['families'])
        name = 'fuzz-%d.bin' % spec['seed']
        with open(os.path.join(REFERENCE, name), 'wb') as handle:
            handle.write(b''.join(struct.pack('<I', line_hash(line)) for line in lines))
        mine = run([ARM] + fuzz_args(spec['seed'], spec['count']), spec['families'], MODES[0][1])
        for index, (ref, got) in enumerate(zip(lines, mine)):
            if ref != got:
                describe('arm64/interp', got, ref)
                manifest['known'].append({'seed': spec['seed'], 'index': index,
                                          'note': 'differs from the real CPU when recorded; check before accepting'})
        manifest['runs'].append(dict(spec, file=name))
        print('recorded seed %d: %d cases' % (spec['seed'], len(lines)))
    order = [spec['seed'] for spec in RUNS]
    manifest['runs'].sort(key=lambda r: order.index(r['seed']) if r['seed'] in order else len(order))
    manifest['known'].sort(key=lambda k: (order.index(k['seed']) if k['seed'] in order else len(order), k['index']))
    with open(MANIFEST, 'w') as handle:
        json.dump(manifest, handle, indent=1)
        handle.write('\n')
    print('wrote %s with %d known deviations; give each a reason before committing' % (MANIFEST, len(manifest['known'])))
    return 0


def replay(show):
    with open(MANIFEST) as handle:
        manifest = json.load(handle)
    known = {(entry['seed'], entry['index']): entry['note'] for entry in manifest.get('known', [])}
    status = 0
    for label, extra in MODES:
        total = matched = allowed = 0
        for spec in manifest['runs']:
            with open(os.path.join(REFERENCE, spec['file']), 'rb') as handle:
                data = handle.read()
            want = struct.unpack('<%dI' % (len(data) // 4), data)
            lines = run([ARM] + fuzz_args(spec['seed'], spec['count']), spec['families'], extra)
            if len(lines) != len(want):
                print('%s seed %d: produced %d results, reference has %d' % (label, spec['seed'], len(lines), len(want)))
                status = 1
            shown = 0
            for index, (line, expected) in enumerate(zip(lines, want)):
                total += 1
                if line_hash(line) == expected:
                    matched += 1
                    continue
                if (spec['seed'], index) in known:
                    allowed += 1
                    continue
                status = 1
                if shown < show:
                    describe('%s seed %d' % (label, spec['seed']), line)
                    shown += 1
        print('%s: %d/%d cases match the recorded reference, %d known deviations' % (label, matched, total, allowed))
        if total and matched + allowed < total and matched < total * 0.5:
            print('most cases differ: the fuzz generator probably changed, so the recorded reference no longer applies')
    return status


def live(seed, count, show, families):
    reference = reference_lines(seed, count, families)
    candidates = {
        'x86_64/interp': run(['arch', '-x86_64', X86, '--cpu=interp'] + fuzz_args(seed, count), families),
    }
    for label, extra in MODES:
        candidates[label] = run([ARM] + fuzz_args(seed, count), families, extra)
    status = 0
    for label, lines in candidates.items():
        mismatches = 0
        for ref, got in zip(reference, lines):
            if ref == got:
                continue
            mismatches += 1
            if mismatches <= show:
                describe(label, got, ref)
        if len(lines) != len(reference):
            print('%s: produced %d results, reference %d' % (label, len(lines), len(reference)))
            mismatches += 1
        print('%s: %d/%d cases match the reference' % (label, len(reference) - mismatches, len(reference)))
        if mismatches:
            status = 1
    return status


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--live', action='store_true')
    parser.add_argument('--record', action='store_true')
    parser.add_argument('--record-seed', type=int, action='append')
    parser.add_argument('--families', default='', help='S32_FUZZ for --live (int, sse, x87, mmx, rare, sse4, mxcsr)')
    parser.add_argument('--seed', type=int, default=1)
    parser.add_argument('--count', type=int, default=20000)
    parser.add_argument('--show', type=int, default=12)
    options = parser.parse_args()
    if options.record or options.record_seed:
        return record(options.record_seed)
    if options.live:
        return live(options.seed, options.count, options.show, options.families)
    return replay(options.show)


if __name__ == '__main__':
    sys.exit(main())
