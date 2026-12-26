#!/usr/bin/env python3
"""Map the 32-bit C API and how much of it 32Silicon provides.

  api_map.py [--i386-sdk PATH] [--runtime PATH] [--json FILE] [--top N] [--exports]

Every C function an i386 SDK declares for the frameworks below is put in one bucket:
  bridged      32Silicon provides it (hand-written, generated, or in its guest libraries)
  host         the host still exports it, so a bridge can call it (tier 1)
  32-bit only  the host has no such function: it needs a reimplementation (tier 2)
The default SDK is MacOSX13.3.sdk, whose headers no longer declare QuickTime's C API or
most of QuickDraw; an older SDK (MacOSX10.6.sdk) completes the map.

--exports maps what the SDK's i386 stub libraries export instead of what its headers
declare (MacOSX10.6.sdk has them): every function, data symbol and Objective-C class,
including those no header mentions. Classes count as provided when the host has them,
since 32Silicon forwards Objective-C to the host's classes.
"""
import argparse
import collections
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_c_bridges import owner, parse  # noqa: E402
from import_census import bridged_names  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FRAMEWORKS = ['Carbon', 'CoreServices', 'ApplicationServices', 'AudioToolbox', 'AudioUnit', 'CoreAudio', 'CoreMIDI',
              'IOKit', 'Security', 'SystemConfiguration', 'OpenGL', 'AGL', 'CoreVideo', 'ImageIO', 'CoreText',
              'DiskArbitration', 'ForceFeedback', 'OpenAL', 'QuickTime', 'CoreFoundation', 'CoreGraphics']
EXTRA_HEADERS = ['IOKit/hid/IOHIDLib.h', 'IOKit/pwr_mgt/IOPMLib.h', 'OpenGL/gl.h', 'OpenGL/glu.h', 'OpenAL/al.h',
                 'OpenAL/alc.h', 'CommonCrypto/CommonCrypto.h', 'QuickTime/QuickTime.h']
LIBSYSTEM = ['stdlib.h', 'stdio.h', 'string.h', 'strings.h', 'wchar.h', 'locale.h', 'time.h', 'math.h', 'pthread.h',
             'unistd.h', 'fcntl.h', 'dirent.h', 'dlfcn.h', 'signal.h', 'setjmp.h', 'sys/stat.h', 'sys/mman.h',
             'sys/socket.h', 'sys/sysctl.h', 'sys/time.h', 'sys/mount.h', 'netdb.h', 'mach/mach.h',
             'mach/mach_time.h', 'libkern/OSAtomic.h', 'dispatch/dispatch.h', 'zlib.h', 'uuid/uuid.h']
HELPER = r'''
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv)
{
    for (int k = 1; k < argc; ++k) dlopen(argv[k], RTLD_LAZY | RTLD_GLOBAL);
    char line[512];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\n")] = 0;
        int found = !strncmp(line, "class:", 6) ? objc_getClass(line + 6) != NULL : dlsym(RTLD_DEFAULT, line) != NULL;
        if (found) puts(line);
    }
    return 0;
}
'''


def header_exists(sdk, header):
    if '/' not in header or header.split('/')[0] in ('sys', 'mach', 'libkern', 'dispatch', 'uuid'):
        return os.path.exists(os.path.join(sdk, 'usr', 'include', header))
    framework, rest = header.split('/', 1)
    return os.path.exists(os.path.join(sdk, 'System', 'Library', 'Frameworks', framework + '.framework', 'Headers', rest))


def source(sdk):
    headers = [f'{f}/{f}.h' for f in FRAMEWORKS] + EXTRA_HEADERS + LIBSYSTEM
    return ''.join(f'#include <{h}>\n' for h in headers if header_exists(sdk, h))


def declarations(target, sdk):
    command = ['xcrun', 'clang', '-target', target, '-isysroot', sdk, '-fsyntax-only', '-x', 'c', '-',
               '-Xclang', '-ast-dump', '-Wno-everything']
    out = subprocess.run(command, input=source(sdk), capture_output=True, text=True).stdout
    return parse(out)[0]


def helper_path():
    helper = os.path.join(ROOT, 'build', 'api_map_lookup')
    if not os.path.exists(helper):
        os.makedirs(os.path.dirname(helper), exist_ok=True)
        subprocess.run(['xcrun', 'clang', '-O1', '-x', 'c', '-', '-lobjc', '-o', helper], input=HELPER, text=True,
                       check=True)
    return helper


def host_exports(names, libraries=None):
    if libraries is None:
        libraries = [f'/System/Library/Frameworks/{f}.framework/{f}' for f in FRAMEWORKS] + ['/usr/lib/libz.dylib']
    result = subprocess.run([helper_path()] + libraries, input='\n'.join(names), capture_output=True, text=True)
    return set(result.stdout.split()) if result.returncode == 0 else None


def stub_libraries(sdk):
    for top in ('System/Library/Frameworks', 'usr/lib'):
        for directory, _, files in os.walk(os.path.join(sdk, top)):
            for name in files:
                path = os.path.join(directory, name)
                if os.path.islink(path) or name.endswith(('.h', '.a', '.plist', '.o', '.tbd')):
                    continue
                with open(path, 'rb') as f:
                    head = f.read(4096)
                if head[:4] == bytes.fromhex('cafebabe'):
                    count = int.from_bytes(head[4:8], 'big')
                    cpus = [int.from_bytes(head[8 + 20 * k:12 + 20 * k], 'big') for k in range(min(count, 8))]
                    if 7 in cpus:
                        yield path
                elif head[:4] == bytes.fromhex('cefaedfe') and int.from_bytes(head[4:8], 'little') == 7:
                    yield path


def library_name(sdk, path):
    relative = os.path.relpath(path, sdk)
    frameworks = [part[:-10] for part in relative.split('/') if part.endswith('.framework')]
    return frameworks[-1] if frameworks else os.path.basename(path).split('.')[0]


def exports_map(options):
    bridged = bridged_names(options.runtime)
    declared = set(declarations('i386-apple-macos10.6', options.i386_sdk))
    rows = []
    for path in sorted(stub_libraries(options.i386_sdk)):
        listing = subprocess.run(['xcrun', 'nm', '-gU', '-arch', 'i386', path], capture_output=True, text=True).stdout
        symbols = {}
        for line in listing.splitlines():
            parts = line.split()
            if len(parts) < 3:
                continue
            kind, name = parts[-2], parts[-1]
            if name.startswith('.objc_class_name_'):
                symbols['class:' + name[len('.objc_class_name_'):]] = 'class'
            elif name.startswith('_') and kind in 'TtDdSsBbCc':
                symbols[name] = 'function' if kind in 'Tt' else 'data'
        if not symbols:
            continue
        host_path = '/' + os.path.relpath(path, options.i386_sdk)
        queries = [n if n.startswith('class:') else n[1:].split('$', 1)[0] for n in symbols]
        found = host_exports(queries, [host_path])
        library = library_name(options.i386_sdk, path)
        group = 'framework' if '/System/Library/Frameworks/' in path else 'library'
        for name, kind in symbols.items():
            query = name if kind == 'class' else name[1:].split('$', 1)[0]
            if kind != 'class' and name.split('$', 1)[0] in bridged:
                status = 'bridged'
            elif found is None:
                status = 'unknown'
            elif query in found:
                status = 'host'
            else:
                status = '32-bit only'
            if kind != 'class' and name.startswith('__Z'):
                kind = 'c++'
            elif kind == 'function' and group == 'framework':
                kind = 'declared function' if name[1:].split('$', 1)[0] in declared else 'undeclared function'
            rows.append((library, group, kind, name, status))
    seen = {}
    for row in rows:
        seen.setdefault((row[2], row[3]), row)
    rows = list(seen.values())
    statuses = ('bridged', 'host', '32-bit only', 'unknown')

    def line(label, selected):
        counts = collections.Counter(r[4] for r in selected)
        print(f'  {label:34} {sum(counts.values()):7}  ' + '  '.join(f'{s} {counts[s]}' for s in statuses if counts[s]))

    print(f'{len(rows)} symbols exported by the i386 libraries in {os.path.basename(options.i386_sdk)}')
    print(' frameworks')
    for kind in ('declared function', 'undeclared function', 'data', 'class', 'c++'):
        line(kind + ('es' if kind == 'class' else 's'), [r for r in rows if r[1] == 'framework' and r[2] == kind])
    print(' other libraries (/usr/lib)')
    for kind in ('function', 'data', 'c++'):
        line(kind + 's', [r for r in rows if r[1] == 'library' and r[2] == kind])
    print()
    per = collections.defaultdict(list)
    for row in rows:
        if row[2] != 'c++':
            per[(row[1], row[0])].append(row)
    ranked = sorted(per.items(), key=lambda item: -sum(r[4] == '32-bit only' for r in item[1]))
    for (group, library), selected in ranked[:options.top]:
        line(f'{library} ({group})', selected)
    if options.json:
        with open(options.json, 'w') as f:
            json.dump([{'library': l, 'group': g, 'kind': k, 'name': n, 'status': s}
                       for l, g, k, n, s in sorted(rows)], f, indent=0)


def framework_of(function):
    return owner(function) or 'other'


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('--i386-sdk', default='/Library/Developer/CommandLineTools/SDKs/MacOSX13.3.sdk')
    parser.add_argument('--runtime', default=os.path.join(ROOT, 'build', 'arm64', '32silicon'))
    parser.add_argument('--json')
    parser.add_argument('--top', type=int, default=30)
    parser.add_argument('--exports', action='store_true')
    options = parser.parse_args(argv[1:])
    if options.exports:
        return exports_map(options)
    functions = declarations('i386-apple-macos10.6', options.i386_sdk)
    bridged = {n[1:] for n in bridged_names(options.runtime)}
    exported = host_exports(sorted(functions))
    status = {}
    for name in functions:
        status[name] = 'bridged' if name in bridged else 'host' if name in exported else '32-bit only'
    totals = collections.Counter(status.values())
    per = collections.defaultdict(collections.Counter)
    for name, kind in status.items():
        per[framework_of(functions[name])][kind] += 1
    print(f'{len(status)} C functions declared for i386 in {os.path.basename(options.i386_sdk)}')
    for kind in ('bridged', 'host', '32-bit only'):
        print(f'  {kind:12} {totals[kind]:6}  {100.0 * totals[kind] / max(len(status), 1):4.1f}%')
    print()
    for framework, counts in sorted(per.items(), key=lambda item: -sum(item[1].values()))[:options.top]:
        print(f'  {framework:22} {sum(counts.values()):6}  ' +
              '  '.join(f'{kind} {counts[kind]}' for kind in ('bridged', 'host', '32-bit only') if counts[kind]))
    if options.json:
        with open(options.json, 'w') as f:
            json.dump({name: {'status': kind, 'framework': framework_of(functions[name])}
                       for name, kind in sorted(status.items())}, f, indent=0)


if __name__ == '__main__':
    main(sys.argv)
