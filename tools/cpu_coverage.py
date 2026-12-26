#!/usr/bin/env python3
"""Which x86 instruction forms do the recorded real-CPU checks exercise?

The forms come from the interpreter itself, not from a list: `32silicon
--selftest forms` decodes and runs every opcode in the one-byte, 0F, 0F 38 and
0F 3A maps with every ModRM reg (for group opcodes), register and memory
operand, and 66/F2/F3/LOCK prefix combination, keeps the encodings it does not
reject with #UD, and merges a prefixed encoding into a shorter one when they
behave the same on 24 machine states (66 on a short jcc, F3 on a non-string
instruction, 66 F3 on an SSE op). LOCK forms count separately for the
instructions the SDM lets it lock. Register forms of x87 and 0F 01 count per
ModRM byte where the r/m field picks the operation.

Each recorded check is then decoded into those forms:
  fuzz  every case of every run in tests/reference/fuzz.json, replayed on the
        interpreter and on the JIT (generated with `--selftest fuzz SEED COUNT code`)
  sse   every encoding tests/unit/sse_test.c checks against sse.digest (interpreter only)
  x87   every case tests/unit/x87_test.c replays from x87.rec.xz (interpreter only)

  python3 tools/cpu_coverage.py              summary and the forms no check reaches
  python3 tools/cpu_coverage.py --all        every form with the checks that reach it
  python3 tools/cpu_coverage.py --check      also exit 1 if a form is uncovered
  python3 tools/cpu_coverage.py --extra 21:50000:rare   count an unrecorded fuzz run too
"""
import argparse
import collections
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ARM = os.path.join(ROOT, 'build', 'arm64', '32silicon')
MANIFEST = os.path.join(ROOT, 'tests', 'reference', 'fuzz.json')
SSE_TEST = os.path.join(ROOT, 'build', 'tests', 'sse_test_arm64')
X87_TEST = os.path.join(ROOT, 'tests', 'unit', 'build', 'x87_test_arm64')
X87_REC = os.path.join(ROOT, 'tests', 'reference', 'x87.rec.xz')

PREFIX = r'^(?:lock )?(?:66 )?(?:f[23] )?'
EXCLUDED = [
    (PREFIX + r'(?:06|07|0e|16|17|1e|1f|8c .*|8e .*|0f a0|0f a1|0f a8|0f a9)$',
     'segment register: selector values are host-defined and loading arbitrary ones faults'),
    (PREFIX + r'0f a2$', 'cpuid: the interpreter reports its own processor, not the host\'s'),
    (PREFIX + r'(?:8f /[1-7]|c6 /[1-7]|c7 /[1-7]) [rm]$',
     'reserved encoding: the interpreter ignores ModRM reg here, a real CPU raises #UD'),
    (r'^66 (?:e8|e9|0f 8[0-9a-f])$', 'operand-size prefix on a near branch truncates EIP to 16 bits'),
    (r'^(?:d6|0f 18 /[02-7] r|0f 18 /[4-7] m|0f 19 [rm]|0f 1c [rm]|0f 1d [rm]|0f 1e [rm]|0f 1f r|0f 0d /[3-7] m)$',
     'salc or a reserved hint NOP: Rosetta raises #UD, so it cannot be recorded'),
    (r'^(?:d9 /3 r|dc /[23] r|dd /1 r|de /2 r|df /[0-3] r|db e4)$',
     'undocumented x87 alias: Rosetta raises #UD (x87_test runs it against the documented encoding live)'),
    (r'^66 (?:d9 /[46]|dd /[46]) m$',
     '16-bit x87 environment layout: Rosetta ignores the operand-size prefix (x87_test checks it against the 32-bit layout)'),
]
STATUS_REASON = {
    'trap': 'raises an exception on every input (int3, int n, hlt, syscall, sysenter)',
    'nondet': 'nondeterministic result (rdtsc)',
}


def run(command, env=None, stdin=None):
    environment = dict(os.environ, S32_MUTE='1')
    environment.pop('S32_FUZZ', None)
    environment.update(env or {})
    result = subprocess.run(command, input=stdin, capture_output=True, text=True, env=environment)
    if result.returncode != 0:
        sys.stderr.write(result.stderr[-2000:])
        raise SystemExit('%s exited with %d' % (os.path.basename(command[0]), result.returncode))
    return result.stdout


def forms():
    table = collections.OrderedDict()
    for line in run([ARM, '--selftest', 'forms']).splitlines():
        key, status, code = line.split('\t')
        table[key] = (status, code)
    return table


def decode(lines):
    unique = sorted(set(lines))
    out = run([ARM, '--selftest', 'forms', 'decode'], stdin=''.join(x + '\n' for x in unique)).splitlines()
    if len(out) != len(unique):
        raise SystemExit('forms decode returned %d lines for %d' % (len(out), len(unique)))
    keys = dict(zip(unique, out))
    counts = collections.Counter()
    for line in lines:
        for key in keys[line].split(','):
            if key:
                counts[key] += 1
    return counts


def fuzz_runs(extra):
    with open(MANIFEST) as handle:
        runs = [dict(r) for r in json.load(handle)['runs']]
    for spec in extra:
        seed, count, families = (spec.split(':') + ['', ''])[:3]
        runs.append({'seed': int(seed), 'count': int(count), 'families': families})
    return runs


def fuzz_coverage(runs):
    total = collections.Counter()
    for spec in runs:
        env = {'S32_FUZZ': spec['families']} if spec['families'] else {}
        out = run([ARM, '--selftest', 'fuzz', str(spec['seed']), str(spec['count']), 'code'], env)
        total.update(decode([line.split(' ')[1] for line in out.splitlines() if ' ' in line]))
    return total


def sse_coverage():
    subprocess.run(['make', '-s', '-f', 'tests/unit/sse.mk', 'build/tests/sse_test_arm64'], cwd=ROOT, check=True)
    return decode(run([SSE_TEST, '--list-forms']).split())


def x87_coverage():
    subprocess.run(['make', '-s', '-C', 'tests/unit', 'build/x87_test_arm64'], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    path = os.path.join(ROOT, 'build', 'tests', 'x87_forms.txt')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    xz = subprocess.Popen(['xz', '-dc', X87_REC], stdout=subprocess.PIPE)
    result = subprocess.run([X87_TEST, '--replay', '-', '--forms', path], stdin=xz.stdout, capture_output=True)
    xz.wait()
    if result.returncode != 0:
        raise SystemExit('x87_test --replay failed')
    with open(path) as handle:
        lines = handle.read().split()
    os.remove(path)
    return decode(lines)


def mnemonic_for():
    try:
        import capstone
        engine = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    except Exception:
        return lambda code: ''

    def describe(code):
        for insn in engine.disasm(bytes.fromhex(code), 0):
            return ('%s %s' % (insn.mnemonic, insn.op_str)).strip()
        return '(capstone: invalid)'
    return describe


def exclusion(key, status):
    if status in STATUS_REASON:
        return STATUS_REASON[status]
    for pattern, reason in EXCLUDED:
        if re.match(pattern, key):
            return reason
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--all', action='store_true', help='list every form with the checks that reach it')
    parser.add_argument('--check', action='store_true', help='exit 1 if any form is uncovered')
    parser.add_argument('--extra', action='append', default=[], metavar='SEED:COUNT[:FAMILIES]',
                        help='also count a fuzz run that is not recorded yet')
    parser.add_argument('--json', metavar='FILE', help='write the per-form result as JSON')
    options = parser.parse_args()
    if not os.path.exists(ARM):
        raise SystemExit('build/arm64/32silicon is missing: run make arm64')

    table = forms()
    sources = {'fuzz': fuzz_coverage(fuzz_runs(options.extra)), 'sse': sse_coverage(), 'x87': x87_coverage()}
    describe = mnemonic_for()
    rows = []
    for key, (status, code) in table.items():
        hits = {name: counts.get(key, 0) for name, counts in sources.items()}
        rows.append({'form': key, 'status': status, 'code': code, 'asm': describe(code),
                     'excluded': exclusion(key, status), **hits})
    unknown = collections.Counter()
    for counts in sources.values():
        for key, n in counts.items():
            if key not in table:
                unknown[key] += n

    counted = [r for r in rows if not r['excluded']]
    both = [r for r in counted if r['fuzz']]
    interp_only = [r for r in counted if not r['fuzz'] and (r['sse'] or r['x87'])]
    uncovered = [r for r in counted if not r['fuzz'] and not r['sse'] and not r['x87']]
    print('%d forms the interpreter accepts, %d excluded with a reason, %d to check' %
          (len(rows), len(rows) - len(counted), len(counted)))
    print('  %4d checked on the interpreter and the JIT (fuzz)' % len(both))
    print('  %4d checked on the interpreter only (sse_test / x87_test)' % len(interp_only))
    print('  %4d not checked against the real CPU' % len(uncovered))
    reasons = collections.Counter(r['excluded'] for r in rows if r['excluded'])
    for reason, n in sorted(reasons.items(), key=lambda item: -item[1]):
        print('  excluded %3d: %s' % (n, reason))
    if unknown:
        print('  encodings in the checks that the interpreter rejects (expected #UD cases): %d' % sum(unknown.values()))

    def show(r):
        where = ','.join(name for name in ('fuzz', 'sse', 'x87') if r[name]) or '-'
        print('  %-22s %-8s %-40s %s' % (r['form'], where, r['asm'][:40], r['excluded'] or ''))

    if options.all:
        print('\nevery form:')
        for r in rows:
            show(r)
    else:
        for title, listed in (('checked on the interpreter only', interp_only),
                              ('not checked against the real CPU', uncovered)):
            if listed:
                print('\n%s:' % title)
                for r in listed:
                    show(r)
    if options.json:
        with open(options.json, 'w') as handle:
            json.dump(rows, handle, indent=1)
            handle.write('\n')
    return 1 if options.check and uncovered else 0


if __name__ == '__main__':
    sys.exit(main())
