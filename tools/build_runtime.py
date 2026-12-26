#!/usr/bin/env python3
"""Build the guest C++ runtime: i386 libgcc_s/libunwind, libc++abi and libstdc++.

The sources are Apple's open-source releases (fetched into vendor/ by
tools/fetch_runtime_sources.py). Each library is compiled with clang for
i386-apple-macos10.7 and linked by tools/i386ld.py into build/runtime/i386/,
where the loader picks them up in place of the system libraries of the same
name.
"""
import argparse
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(ROOT, 'vendor')
SHIMS = os.path.join(ROOT, 'runtime', 'include')
OUT = os.path.join(ROOT, 'build', 'runtime')
LINKER = os.path.join(ROOT, 'tools', 'i386ld.py')

TARGET = ['-target', 'i386-apple-macos10.7']
COMMON = ['-O2', '-fexceptions', '-femit-dwarf-unwind=always', '-D_FORTIFY_SOURCE=0',
          '-DNDEBUG', '-fno-stack-protector', '-Wno-everything']


def sdk():
    return subprocess.run(['xcrun', '--show-sdk-path'], capture_output=True, text=True,
                          check=True).stdout.strip()


def libraries():
    unwind = os.path.join(VENDOR, 'libunwind')
    abi = os.path.join(VENDOR, 'libcppabi')
    stdcxx = os.path.join(VENDOR, 'libstdcxx')
    support = os.path.join(ROOT, 'runtime', 'libs32')
    return [
        {
            'name': 'libs32.dylib',
            'install': '/usr/lib/libs32.dylib',
            'sources': sorted(glob.glob(os.path.join(support, '*.c')) + glob.glob(os.path.join(support, '*.S'))),
            'flags': [],
            'cxxflags': [],
            'links': [],
        },
        {
            'name': 'libgcc_s.1.dylib',
            'install': '/usr/lib/libgcc_s.1.dylib',
            'sources': [os.path.join(unwind, 'src', f) for f in
                        ('UnwindLevel1.c', 'UnwindLevel1-gcc-ext.c', 'libuwind.cxx',
                         'Registers.s', 'unw_getcontext.s')],
            'flags': ['-I' + os.path.join(unwind, 'include'), '-I' + os.path.join(unwind, 'src')],
            'cxxflags': ['-std=gnu++98', '-fno-rtti'],
            'links': [],
        },
        {
            'name': 'libc++abi.dylib',
            'install': '/usr/lib/libc++abi.dylib',
            'sources': [os.path.join(abi, 'src', f) for f in
                        ('abort_message.c', 'cxa_apple.cxx', 'cxa_demangle.cpp', 'cxa_guard.cxx',
                         'cxa_pure_virtual.cxx', 'eh_alloc.cc', 'eh_call.cc', 'eh_catch.cc',
                         'eh_extensions.cc', 'eh_globals.cc', 'eh_personality.cc', 'eh_throw.cc',
                         'eh_type.cc', 'tinfo.cc', 'tinfo2.cc', 'vec.cc')],
            'flags': ['-I' + os.path.join(abi, 'include'), '-DNO_EMERGENCY_BUFFER=1'],
            'cxxflags': ['-nostdinc++', '-std=gnu++98'],
            'links': ['libgcc_s.1.dylib'],
        },
        {
            'name': 'libstdc++.6.dylib',
            'install': '/usr/lib/libstdc++.6.dylib',
            'sources': sorted(glob.glob(os.path.join(stdcxx, 'src', '*.cc'))),
            'flags': ['-I' + os.path.join(stdcxx, 'include', 'c++', '4.2.1'),
                      '-I' + os.path.join(stdcxx, 'include', 'c++', '4.2.1', 'backward'),
                      '-idirafter', os.path.join(abi, 'include'),
                      '-DBUILDING_LIBSTDCXX'],
            'cxxflags': ['-nostdinc++', '-std=gnu++98', '-fno-implicit-templates'],
            'links': ['libc++abi.dylib', 'libgcc_s.1.dylib'],
        },
    ]


PATCHES = {
    'eh_call.cc': [
        (r'__cxa_call_terminate\(_Unwind_Exception\* ue_header\)\s*\{',
         '__cxa_call_terminate(void* ue_header_)\n{\n  _Unwind_Exception* ue_header = (_Unwind_Exception*)ue_header_;'),
    ],
    'cxa_demangle.cpp': [
        (r'(?<!")\b__int128\b(?!")', '__s32_int128_node'),
        (r'(?<!")\b__float128\b(?!")', '__s32_float128_node'),
    ],
}


def patched_source(source, objects):
    rules = PATCHES.get(os.path.basename(source))
    if not rules:
        return source
    with open(source, errors='replace') as handle:
        text = handle.read()
    for pattern, replacement in rules:
        text, count = re.subn(pattern, replacement, text)
        if not count:
            raise SystemExit('patch for %s no longer applies: %s' % (source, pattern))
    copy = os.path.join(objects, 'patched-' + os.path.basename(source))
    with open(copy, 'w') as handle:
        handle.write(text)
    return copy


def compile_one(source, objects, flags, cxxflags, sysroot):
    base = os.path.basename(source)
    obj = os.path.join(objects, base + '.o')
    original_dir = os.path.dirname(source)
    source = patched_source(source, objects)
    command = ['clang'] + TARGET + ['-isysroot', sysroot] + COMMON + ['-I' + SHIMS, '-I' + original_dir] + flags
    if source.endswith(('.cc', '.cxx', '.cpp')):
        command += ['-x', 'c++'] + cxxflags
    command += ['-c', source, '-o', obj]
    result = subprocess.run(command, capture_output=True, text=True)
    return source, obj, result.returncode, result.stderr


def build(library, sysroot, jobs, verbose):
    objects = os.path.join(OUT, 'obj', library['name'])
    os.makedirs(objects, exist_ok=True)
    failures = []
    built = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        futures = [pool.submit(compile_one, s, objects, library['flags'], library['cxxflags'], sysroot)
                   for s in library['sources']]
        for future in futures:
            source, obj, code, errors = future.result()
            if code:
                failures.append((source, errors))
            else:
                built.append(obj)
    for source, errors in failures:
        lines = [l for l in errors.splitlines() if 'error' in l]
        print('  %s: %s' % (os.path.basename(source), '; '.join(lines[:3]) if not verbose else errors))
    if failures:
        return False
    output = os.path.join(OUT, 'i386', library['name'])
    os.makedirs(os.path.dirname(output), exist_ok=True)
    command = [sys.executable, LINKER, '--format', 'compressed', '-dylib', '-install_name',
               library['install']] + built
    for dependency in library['links']:
        command += ['-dylib_file', '/usr/lib/%s=%s' % (dependency, os.path.join(OUT, 'i386', dependency))]
    command += ['-o', output]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode:
        print('  link failed: %s' % result.stderr.strip()[-2000:])
        return False
    print('  %s (%d objects)' % (os.path.relpath(output, ROOT), len(built)))
    return True


def vendor_available():
    return os.path.isdir(os.path.join(VENDOR, 'libstdcxx'))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 4)
    parser.add_argument('-v', '--verbose', action='store_true')
    parser.add_argument('only', nargs='*')
    options = parser.parse_args()
    if not os.path.isdir(os.path.join(VENDOR, 'libstdcxx')):
        subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'fetch_runtime_sources.py')], check=True)
    sysroot = sdk()
    ok = True
    for library in libraries():
        if options.only and library['name'] not in options.only:
            continue
        print(library['name'])
        ok = build(library, sysroot, options.jobs, options.verbose) and ok
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
