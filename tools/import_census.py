#!/usr/bin/env python3
import argparse
import collections
import ctypes
import json
import os
import pathlib
import struct
import subprocess
import sys

CPU_I386 = 7
CPU_X86_64 = 0x01000007
CPU_PPC = 18
CPU_PPC64 = 0x01000012
CPU_ARM64 = 0x0100000C
CPU_NAMES = {CPU_I386: 'i386', CPU_X86_64: 'x86_64', CPU_PPC: 'ppc',
             CPU_PPC64: 'ppc64', CPU_ARM64: 'arm64'}

MH_MAGIC = 0xFEEDFACE
MH_MAGIC_64 = 0xFEEDFACF
FAT_MAGIC = 0xCAFEBABE
FAT_MAGIC_64 = 0xCAFEBABF
MH_TWOLEVEL = 0x80
FILE_TYPES = {2: 'executable', 6: 'dylib', 8: 'bundle'}

LC_SYMTAB = 0x2
DYLIB_COMMANDS = {0xC, 0x80000018, 0x8000001F, 0x20, 0x80000023}

SELF_ORDINAL = 0
DYNAMIC_LOOKUP_ORDINAL = 0xFE
EXECUTABLE_ORDINAL = 0xFF

OBJC_CLASS_PREFIX = '.objc_class_name_'
LOADER_SYMBOLS = {'dyld_stub_binder', '__cthread_init_routine', '_mach_init_routine'}
ROOT = pathlib.Path(__file__).resolve().parent.parent


def architectures(data):
    if len(data) < 8:
        return []
    magic_be = struct.unpack_from('>I', data)[0]
    if magic_be in (FAT_MAGIC, FAT_MAGIC_64):
        count = struct.unpack_from('>I', data, 4)[0]
        if count > 32:
            return []
        slices = []
        entry_size = 20 if magic_be == FAT_MAGIC else 32
        for index in range(count):
            base = 8 + index * entry_size
            if magic_be == FAT_MAGIC:
                cpu, _, offset, size, _ = struct.unpack_from('>iiIII', data, base)
            else:
                cpu, _, offset, size, _, _ = struct.unpack_from('>iiQQII', data, base)
            slices.append((cpu & 0xFFFFFFFF, offset, size))
        return slices
    magic_le = struct.unpack_from('<I', data)[0]
    if magic_le in (MH_MAGIC, MH_MAGIC_64):
        cpu = struct.unpack_from('<i', data, 4)[0] & 0xFFFFFFFF
        return [(cpu, 0, len(data))]
    return []


def read_cstring(data, offset):
    end = data.find(b'\0', offset)
    if end < 0:
        end = len(data)
    return data[offset:end].decode('utf-8', 'replace')


def parse_i386(data):
    magic, _, _, filetype, ncmds, _, flags = struct.unpack_from('<IiiIIII', data)
    if magic != MH_MAGIC:
        return None
    offset = 28
    libraries = []
    symtab = None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', data, offset)
        if size < 8:
            break
        if cmd in DYLIB_COMMANDS:
            name_offset = struct.unpack_from('<I', data, offset + 8)[0]
            libraries.append(read_cstring(data, offset + name_offset))
        elif cmd == LC_SYMTAB:
            symtab = struct.unpack_from('<IIII', data, offset + 8)
        offset += size

    imports = []
    if symtab:
        symoff, nsyms, stroff, _ = symtab
        for index in range(nsyms):
            base = symoff + index * 12
            if base + 12 > len(data):
                break
            strx, n_type, _, n_desc, n_value = struct.unpack_from('<IBBhI', data, base)
            if n_type & 0xE0 or not n_type & 0x01 or n_type & 0x0E != 0 or n_value:
                continue
            name = read_cstring(data, stroff + strx)
            imports.append((name, (n_desc >> 8) & 0xFF))
    return {
        'filetype': FILE_TYPES.get(filetype, f'type {filetype}'),
        'twolevel': bool(flags & MH_TWOLEVEL),
        'libraries': libraries,
        'imports': imports,
    }


def library_kind(install_name):
    if install_name.startswith(('/usr/lib/libstdc++', '/usr/lib/libgcc_s')):
        return 'cxx'
    if install_name.startswith(('/System/', '/usr/lib/')):
        return 'system'
    if install_name.startswith('@'):
        return 'bundled'
    return 'external'


class Host:
    def __init__(self):
        self.handles = {}
        self.default = ctypes.CDLL(None)
        self.objc = ctypes.CDLL('/usr/lib/libobjc.A.dylib')
        self.objc.objc_getClass.restype = ctypes.c_void_p
        self.objc.objc_getClass.argtypes = [ctypes.c_char_p]

    def library(self, install_name):
        if install_name not in self.handles:
            try:
                self.handles[install_name] = ctypes.CDLL(install_name, mode=os.RTLD_LAZY)
            except OSError:
                self.handles[install_name] = None
        return self.handles[install_name]

    @staticmethod
    def has(handle, name):
        symbol = name[1:] if name.startswith('_') else name
        try:
            getattr(handle, symbol)
            return True
        except AttributeError:
            return False
        except (ValueError, TypeError):
            return False

    def has_symbol(self, install_name, name):
        if install_name:
            handle = self.library(install_name)
            return handle is not None and self.has(handle, name)
        return self.has(self.default, name)

    def has_class(self, name):
        return bool(self.objc.objc_getClass(name.encode()))


def bridged_names(runtime):
    output = subprocess.run([str(runtime), '--list-bridges'], capture_output=True, text=True, check=True)
    names = {line.split('$', 1)[0] for line in output.stdout.split()}
    overlay = pathlib.Path(runtime).resolve().parent.parent / 'runtime' / 'i386'
    for library in sorted(overlay.glob('*.dylib')):
        listing = subprocess.run(['nm', '-gU', '-arch', 'i386', str(library)], capture_output=True, text=True)
        for line in listing.stdout.splitlines():
            parts = line.split()
            if len(parts) == 3:
                names.add(parts[2].split('$', 1)[0])
    return names


def is_app_bundle(path):
    return path.suffix == '.app' and path.is_dir()


def collect_targets(paths):
    targets = []
    for raw in paths:
        path = pathlib.Path(raw).expanduser()
        if is_app_bundle(path) or path.is_file():
            targets.append(path)
        elif path.is_dir():
            for directory, subdirectories, files in os.walk(path):
                here = pathlib.Path(directory)
                bundles = [name for name in subdirectories if name.endswith('.app')]
                for name in bundles:
                    targets.append(here / name)
                subdirectories[:] = [name for name in subdirectories if not name.endswith('.app')]
                targets.extend(here / name for name in files if not (here / name).is_symlink())
        else:
            print(f'import_census: no such path: {path}', file=sys.stderr)
    return targets


def macho_files(target):
    if target.is_file():
        yield target
        return
    for directory, _, files in os.walk(target):
        for name in files:
            path = pathlib.Path(directory) / name
            if not path.is_symlink():
                yield path


def scan_target(target, bridged, host):
    report = {
        'name': target.name,
        'path': str(target),
        'images': [],
        'other_architectures': [],
        'counts': collections.Counter(),
        'symbols': {},
        'classes': {},
        'libraries': collections.Counter(),
    }
    for path in macho_files(target):
        try:
            with path.open('rb') as handle:
                head = handle.read(4096)
                if not architectures(head):
                    continue
                data = head + handle.read()
        except OSError:
            continue
        slices = architectures(data)
        i386 = [s for s in slices if s[0] == CPU_I386]
        if not i386:
            report['other_architectures'].append(
                (str(path.relative_to(target) if path != target else path.name),
                 sorted(CPU_NAMES.get(cpu, hex(cpu)) for cpu, _, _ in slices)))
            continue
        _, offset, size = i386[0]
        image = parse_i386(data[offset:offset + size])
        if image is None:
            continue
        relative = str(path.relative_to(target)) if path != target else path.name
        report['images'].append({'path': relative, 'filetype': image['filetype'],
                                 'libraries': image['libraries'],
                                 'others': sorted(CPU_NAMES.get(cpu, hex(cpu))
                                                  for cpu, _, _ in slices if cpu != CPU_I386)})
        for library in image['libraries']:
            report['libraries'][library] += 1
            if library_kind(library) == 'system':
                host.library(library)
        for name, ordinal in image['imports']:
            if name in LOADER_SYMBOLS or name.endswith('.eh'):
                continue
            if name.startswith(OBJC_CLASS_PREFIX):
                class_name = name[len(OBJC_CLASS_PREFIX):]
                if class_name not in report['classes']:
                    report['classes'][class_name] = host.has_class(class_name)
                continue
            install_name = None
            if image['twolevel'] and 0 < ordinal <= len(image['libraries']):
                install_name = image['libraries'][ordinal - 1]
            if ordinal == EXECUTABLE_ORDINAL and image['filetype'] != 'executable':
                kind = 'bundled'
            elif install_name and library_kind(install_name) != 'system':
                kind = library_kind(install_name)
            else:
                base = name.split('$', 1)[0]
                if base in bridged:
                    kind = 'bridged'
                elif host.has_symbol(install_name, base):
                    kind = 'host'
                else:
                    kind = 'missing'
            previous = report['symbols'].get(name)
            if previous is None:
                report['symbols'][name] = {'kind': kind, 'library': install_name or ''}
    for entry in report['symbols'].values():
        report['counts'][entry['kind']] += 1
    return report


LABELS = [('bridged', 'bridged'), ('host', 'host has it'),
          ('missing', '32-bit only'), ('cxx', 'C++ runtime'),
          ('bundled', 'bundled'), ('external', 'external')]


ENGINES = [
    ('SDL', ('SDL',)), ('Mono / Unity', ('libmono', 'Mono.framework', 'UnityEngine', 'unity')),
    ('Cider (Wine)', ('libwine', 'Cider', 'wine')), ('Qt', ('QtCore',)), ('wxWidgets', ('libwx_',)),
    ('REALbasic', ('rbframework', 'REALbasic')), ('Java', ('JavaVM.framework',)), ('Allegro', ('liballeg',)),
    ('Ogre', ('Ogre.framework',)), ('OpenAL', ('OpenAL',)), ('QuickTime', ('QuickTime.framework', 'QTKit')),
    ('Game Center', ('GameKit',)), ('OpenSSL 0.9.8 (system)', ('libcrypto.0.9.8', 'libssl.0.9.8')),
]


def engines(report):
    haystack = ' '.join(list(report['libraries']) + [str(i) for i in report.get('images', [])])
    found = [name for name, needles in ENGINES if any(n in haystack for n in needles)]
    found.append('Cocoa' if report.get('classes') else 'Carbon/C')
    return found


def print_ranking(reports, top):
    blocked = {}
    for report in reports:
        for name, entry in report['symbols'].items():
            if entry['kind'] in ('host', 'missing'):
                blocked.setdefault((name, entry['kind']), []).append(report['name'])
    complete = sum(1 for r in reports if r['images'] and not any(e['kind'] in ('host', 'missing')
                                                                 for e in r['symbols'].values()))
    print(f'\n== statically complete: {complete} of {len(reports)} apps import nothing 32Silicon lacks')
    print(f'== most-needed missing imports ({len(blocked)} in all)')
    for (name, kind), apps in sorted(blocked.items(), key=lambda item: (-len(item[1]), item[0][0]))[:top]:
        print(f'   {len(apps):3}  {name}  [{"host has it" if kind == "host" else "32-bit only"}]  '
              f'{", ".join(sorted(apps)[:4])}{"…" if len(apps) > 4 else ""}')
    print('== engines and runtimes')
    counts = {}
    for report in reports:
        for engine in engines(report):
            counts.setdefault(engine, []).append(report['name'])
    for engine, apps in sorted(counts.items(), key=lambda item: -len(item[1])):
        print(f'   {len(apps):3}  {engine}')


def print_report(reports, top):
    for report in reports:
        if not report['images']:
            continue
        counts = report['counts']
        system = counts['bridged'] + counts['host'] + counts['missing']
        share = 100.0 * counts['bridged'] / system if system else 100.0
        rosetta = any('x86_64' in image['others'] for image in report['images']
                      if image['filetype'] == 'executable')
        print(f"== {report['name']}  ({len(report['images'])} i386 image"
              f"{'s' if len(report['images']) != 1 else ''}, {system} system imports, "
              f"{share:.0f}% bridged)"
              + ('  [also x86_64: Rosetta runs it today]' if rosetta else ''))
        print('   ' + '  '.join(f'{label} {counts[key]}' for key, label in LABELS))
        for image in report['images']:
            others = f" (+{', '.join(image['others'])})" if image['others'] else ''
            print(f"   {image['filetype']:<10} {image['path']}{others}")
        classes = report['classes']
        if classes:
            missing = sorted(name for name, present in classes.items() if not present)
            print(f"   ObjC classes referenced: {len(classes)}"
                  + (f"; not on this host: {', '.join(missing)}" if missing else ''))
        for key, label in (('missing', '32-bit only'), ('host', 'host has it')):
            names = sorted(name for name, entry in report['symbols'].items() if entry['kind'] == key)
            if names:
                shown = ', '.join(names[:top]) + (f', … (+{len(names) - top})' if len(names) > top else '')
                print(f'   {label}: {shown}')
        print()

    scanned = [r for r in reports if r['images']]
    if len(scanned) < 2:
        return
    print(f'== corpus: {len(scanned)} apps with i386 code')
    complete = [r['name'] for r in scanned if not r['counts']['host'] and not r['counts']['missing']]
    print(f'   every system import bridged: {len(complete)}/{len(scanned)}')
    only32 = [r['name'] for r in scanned
              if not any('x86_64' in image['others'] for image in r['images']
                         if image['filetype'] == 'executable')]
    print(f'   32-bit only (nothing else runs them): {len(only32)}/{len(scanned)}')
    need = collections.Counter()
    for report in scanned:
        for name, entry in report['symbols'].items():
            if entry['kind'] in ('host', 'missing'):
                need[(name, entry['kind'], entry['library'])] += 1
    if need:
        print('   most-needed unbridged imports (apps, kind, library):')
        for (name, kind, library), count in need.most_common(top):
            print(f"     {count:>3}  {name:<40} {dict(LABELS)[kind]:<12} {pathlib.Path(library).name or '?'}")
    frameworks = collections.Counter()
    for report in scanned:
        for library in report['libraries']:
            frameworks[pathlib.Path(library).name] += 1
    print('   libraries by number of apps:')
    for name, count in frameworks.most_common(top):
        print(f'     {count:>3}  {name}')
    others = [(r['name'], path, archs) for r in reports for path, archs in r['other_architectures']]
    if others:
        print(f'   Mach-O files without i386 code: {len(others)}')


def main():
    parser = argparse.ArgumentParser(
        description='List what 32-bit Intel Mac apps import from macOS, and how much of it '
                    'the 32Silicon runtime already bridges (as reported by 32silicon --list-bridges).')
    parser.add_argument('paths', nargs='+', help='.app bundles, Mach-O files, or folders to search')
    parser.add_argument('--top', type=int, default=15, help='how many names to list (default 15)')
    parser.add_argument('--json', type=pathlib.Path, help='also write the full results here')
    parser.add_argument('--runtime', type=pathlib.Path, default=ROOT / 'build/arm64/32silicon',
                        help='the 32silicon binary to ask for its bridged names')
    arguments = parser.parse_args()

    bridged = bridged_names(arguments.runtime)
    host = Host()
    reports = [scan_target(target, bridged, host) for target in collect_targets(arguments.paths)]
    reports = [r for r in reports if r['images'] or r['other_architectures']]
    print_report(reports, arguments.top)
    print_ranking(reports, max(arguments.top, 25))
    if arguments.json:
        serialisable = []
        for report in reports:
            item = dict(report)
            item['counts'] = dict(report['counts'])
            item['libraries'] = dict(report['libraries'])
            item['engines'] = engines(report)
            serialisable.append(item)
        arguments.json.write_text(json.dumps(serialisable, indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
