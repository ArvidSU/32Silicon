"""Link the test programs' objects for real macOS 10.6 and 10.7.

tools/i386ld.py binds every import to libSystem, which 32Silicon accepts and dyld does not.
Here each import is bound to the library that exports it, start.c is linked in, and every call
to macOS goes through a stub that records it, so that start.c can skip a call that crashes or
waits for a person and the rest of the program still runs.
"""
import concurrent.futures
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import i386ld

FIRST = ['libSystem.B', 'libobjc.A', 'CoreFoundation', 'Foundation', 'AppKit', 'CoreServices', 'ApplicationServices',
         'Carbon', 'IOKit', 'CoreAudio', 'AudioToolbox', 'AudioUnit', 'OpenGL', 'AGL', 'GLUT', 'QuickTime', 'QTKit',
         'QuartzCore', 'CoreVideo', 'Security', 'SystemConfiguration', 'libstdc++.6', 'libgcc_s.1']
SKIP = ('_debug', '_profile', 'libwx', 'libsvn', 'libmx_', 'libgmalloc', 'libMallocDebug', 'libmpi', 'libopen-', 'libmca')
LATER = {n: '/System/Library/Frameworks/%s.framework/Versions/A/%s' % (n, n)
         for n in ('Accelerate', 'CoreMedia', 'Security', 'OpenGL')}


def exports(path):
    out = subprocess.run(['xcrun', 'nm', '-arch', 'i386', '-gU', path], capture_output=True, text=True).stdout
    return [line.split(' ', 2)[2] for line in out.splitlines() if len(line.split(' ', 2)) == 3]


def sdk_exports(sdk, cache):
    if os.path.exists(cache):
        with open(cache) as f:
            return json.load(f)
    libraries = {}
    for framework in sorted(glob.glob(sdk + '/System/Library/Frameworks/*.framework')):
        name = os.path.basename(framework)[:-10]
        main = os.path.realpath(framework + '/' + name)
        if name in ('Kernel', 'System') or not os.path.exists(main):
            continue
        parts = {main}
        for inner in glob.glob(framework + '/Versions/Current/Frameworks/*.framework') + glob.glob(framework + '/Frameworks/*.framework'):
            parts.add(os.path.realpath(inner + '/' + os.path.basename(inner)[:-10]))
        if name == 'OpenGL':
            parts |= {os.path.realpath(d) for d in glob.glob(framework + '/Versions/Current/Libraries/*.dylib')}
        libraries[name] = (main, [p for p in parts if os.path.exists(p)])
    for path in sorted(glob.glob(sdk + '/usr/lib/lib*.dylib')):
        if not os.path.islink(path) and not any(s in path for s in SKIP):
            libraries[os.path.basename(path)[:-6]] = (path, [path])
    index = {'install': {}, 'symbols': {}}
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for name, found in zip(libraries, pool.map(lambda n: [s for p in libraries[n][1] for s in exports(p)], libraries)):
            index['symbols'][name] = sorted(set(found))
    for name in [n for n in FIRST if n in libraries] + [n for n in libraries if n not in FIRST]:
        out = subprocess.run(['xcrun', 'otool', '-arch', 'i386', '-D', libraries[name][0]], capture_output=True, text=True).stdout
        if len(out.split('\n')) > 1 and out.split('\n')[1].startswith('/'):
            index['install'][name] = out.split('\n')[1]
    with open(cache + '.new', 'w') as f:
        json.dump(index, f)
    os.replace(cache + '.new', cache)
    return index


def sdk_versions(sdk, cache):
    """the versions programs linked with the 10.6 SDK carry; macOS picks old behaviour for lower ones"""
    if os.path.exists(cache):
        with open(cache) as f:
            return json.load(f)
    paths = [os.path.realpath(f + '/' + os.path.basename(f)[:-10]) for f in glob.glob(sdk + '/System/Library/Frameworks/*.framework')]
    paths += [f for f in glob.glob(sdk + '/usr/lib/lib*.dylib') if not os.path.islink(f)]
    out = subprocess.run(['xcrun', 'otool', '-arch', 'i386', '-l'] + sorted(p for p in paths if os.path.exists(p)), capture_output=True, text=True).stdout
    number = lambda text: sum(int(n) << shift for n, shift in zip(text.split('.'), (16, 8, 0)))
    versions = {name: (number(current), number(compat)) for name, current, compat in re.findall(
        r'cmd LC_ID_DYLIB\n.*\n\s+name (\S+) .*\n.*\n\s+current version (\S+)\ncompatibility version (\S+)', out)}
    with open(cache + '.new', 'w') as f:
        json.dump(versions, f)
    os.replace(cache + '.new', cache)
    return versions


OPENSSL_097 = ('/usr/lib/libcrypto.0.9.7.dylib', '/usr/lib/libssl.0.9.7.dylib')


class Linker(i386ld.Linker):
    stubs_object = current = None
    versions = {}

    def __init__(self, options):
        super().__init__(options)
        for dylib in self.dylibs:
            dylib.current, dylib.compat = self.versions.get(dylib.install_name, (dylib.current, dylib.compat))

    def add_dylib(self, dylib):
        dylib.current, dylib.compat = self.versions.get(dylib.install_name, (dylib.current, dylib.compat))
        if dylib.install_name in OPENSSL_097:
            dylib.current = dylib.compat = 0x907
        super().add_dylib(dylib)

    def relocate(self, chunk):
        self.current = getattr(chunk, 'obj', None)
        super().relocate(chunk)

    def stub_addr(self, g):
        stub = self.globals.get('__s32t' + g.name)
        if stub is None or stub.kind != 'def' or self.current is None or self.current.path == self.stubs_object:
            return super().stub_addr(g)
        return self.map_obj(stub.obj, stub.sym.value)


class Pack:
    def __init__(self, sdk, cache, ask):
        self.index = sdk_exports(sdk, cache)
        Linker.versions = sdk_versions(sdk, os.path.join(os.path.dirname(cache), 'versions.json'))
        self.ask = ask
        self.library = {}
        for name in self.index['install']:
            for symbol in self.index['symbols'][name]:
                self.library.setdefault(symbol, name)
        self.start = os.path.join(HERE, '..', '..', 'build', 'lion', 'start.o')
        os.makedirs(os.path.dirname(self.start), exist_ok=True)
        source = os.path.join(HERE, 'start.c')
        if not os.path.exists(self.start) or os.path.getmtime(self.start) < os.path.getmtime(source):
            subprocess.run(['clang', '-target', 'i386-apple-macos10.6', '-isysroot', sdk, '-mdynamic-no-pic',
                            '-fno-stack-protector', '-fno-builtin', '-O1', '-c', source, '-o', self.start], check=True)

    def imports(self, objects, extra, provided):
        linker = Linker(i386ld.parse_args(['--format', 'classic'] + extra + objects + ['-o', '/dev/null']))
        linker.load_inputs()
        linker.resolve_symbols()
        linker.scan_references()
        found = [g for g in linker.globals.values() if g.imported and g.used and g.name not in provided]
        classes = [n for n, g in linker.globals.items() if n.startswith('.objc_class_name_') and g.kind != 'def' and n not in provided]
        return [g.name for g in found], [g.name for g in found if g.needs_stub], classes

    def where(self, symbol):
        if symbol in self.library:
            return self.library[symbol]
        path = self.ask(symbol)
        if path.startswith('/usr/lib/system/'):
            return 'libSystem.B'
        return next((n for n in LATER if '/%s.framework/' % n in path), None)

    def stubs(self, calls, missing, folder):
        text, names = ['.text'], []
        for i, symbol in enumerate(calls):
            names.append('L%d: .asciz "%s"' % (i, symbol[1:]))
            text.append('.private_extern "__s32t%s"\n.globl "__s32t%s"\n"__s32t%s":' % (symbol, symbol, symbol))
            if symbol in missing:
                text.append('subl $12, %%esp\npushl $L%d\ncall _s32_missing\naddl $16, %%esp\nret' % i)
            else:
                text.append('pushl $L%d\ncall _s32_record\nleal 4(%%esp), %%esp\njmp "%s"' % (i, symbol))
        with open(folder + '/stubs.s', 'w') as f:
            f.write('\n'.join(text) + '\n.cstring\n' + '\n'.join(names) + '\n')
        subprocess.run(['clang', '-target', 'i386-apple-macos10.6', '-c', folder + '/stubs.s', '-o', folder + '/stubs.o'], check=True)
        return folder + '/stubs.o'

    def link(self, objects, output, extra=(), dylibs=()):
        extra, program = list(extra), '-dylib' not in extra
        objects = list(objects) + ([self.start] if program else [])
        provided = {s for d in dylibs for s in i386ld.load_dylib(d).exports or ()}
        used, calls, classes = self.imports(objects, extra, provided)
        need, missing = {}, set()
        for name in classes:
            if name in self.library:
                need.setdefault(self.library[name], [])
        for symbol in used:
            library = self.where(symbol)
            if library is None:
                missing.add(symbol)
            elif library != 'libSystem.B':
                need.setdefault(library, []).append(symbol)
        with tempfile.TemporaryDirectory(prefix='s32-link-') as folder:
            flags = []
            for name in list(self.index['install']) + [n for n in LATER if n not in self.index['install']]:
                if name in need:
                    with open('%s/%s' % (folder, name), 'w') as f:
                        f.write('\n'.join(self.index['symbols'].get(name, []) + need[name]) + '\n')
                    flags += ['-dylib_file', '%s=%s/%s' % (self.index['install'].get(name) or LATER[name], folder, name)]
            stubs = [self.stubs(calls, missing, folder)] if program else []
            linker = Linker(i386ld.parse_args(['--format', 'classic'] + extra + flags + objects + list(dylibs) + stubs + ['-o', output]))
            linker.stubs_object = stubs[0] if stubs else None
            linker.link()
        return sorted(missing)
