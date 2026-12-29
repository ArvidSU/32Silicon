#!/usr/bin/env python3
"""Build the guest runtime: i386 libgcc_s/libunwind, libc++abi, libc++, libstdc++, OpenSSL 0.9.7 and 0.9.8, Python 2.3,
and the start program for Team Fortress 2.

The sources are Apple's, LLVM's, OpenSSL's and Python's open-source releases (fetched into vendor/ by
tools/fetch_runtime_sources.py). Each library is compiled with clang for
i386-apple-macos10.7 and linked by tools/i386ld.py into build/runtime/i386/ if anything in it changed,
where the loader picks them up in place of the system libraries of the same
name. Python's standard library goes beside them as python23.zip.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import zipfile

from changed import Record, together

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(ROOT, 'vendor')
SHIMS = os.path.join(ROOT, 'runtime', 'include')
OUT = os.path.join(ROOT, 'build', 'runtime')
LINKER = os.path.join(ROOT, 'tools', 'i386ld.py')
record = Record(os.path.join(OUT, 'made.json'))

TARGET = ['-target', 'i386-apple-macos10.7']
COMMON = ['-O2', '-fexceptions', '-femit-dwarf-unwind=always', '-D_FORTIFY_SOURCE=0',
          '-DNDEBUG', '-fno-stack-protector', '-Wno-everything', '-ffile-prefix-map=%s/=' % ROOT]


def sdk():
    return subprocess.run(['xcrun', '--show-sdk-path'], capture_output=True, text=True,
                          check=True).stdout.strip()


PYTHON = os.path.join(VENDOR, 'Python')
PYTHON_CORE = {
    'Parser': 'acceler bitset firstsets grammar grammar1 listnode metagrammar myreadline node parser parsetok pgen '
              'printgrammar tokenizer',
    'Objects': 'abstract boolobject bufferobject cellobject classobject cobject complexobject descrobject dictobject '
               'enumobject fileobject floatobject frameobject funcobject intobject iterobject listobject longobject '
               'methodobject moduleobject object obmalloc rangeobject sliceobject stringobject structseq tupleobject '
               'typeobject unicodectype unicodeobject weakrefobject',
    'Python': 'bltinmodule ceval codecs compile dynload_next errors exceptions frozen frozenmain future getargs '
              'getcompiler getcopyright getmtime getopt getplatform getversion graminit import importdl marshal '
              'modsupport mysnprintf mystrtoul pyfpe pystate pythonrun structmember symtable sysmodule thread '
              'traceback',
    'Modules': '_codecsmodule _sre errnomodule gcmodule getbuildinfo main posixmodule signalmodule symtablemodule '
               'threadmodule xxsubtype zipimport',
}
PYTHON_MODULES = {
    'Modules': '_csv _hotshot _localemodule _randommodule _weakref arraymodule audioop binascii bz2module cPickle '
               'cStringIO cmathmodule cryptmodule datetimemodule dlmodule fcntlmodule grpmodule imageop '
               'itertoolsmodule mathmodule md5c md5module mmapmodule operator parsermodule pcremodule pwdmodule '
               'pyexpat pypcre regexmodule regexpr resource rgbimgmodule rotormodule selectmodule shamodule '
               'socketmodule stropmodule structmodule syslogmodule termios timemodule unicodedata '
               'xreadlinesmodule zlibmodule',
    'Modules/expat': 'xmlparse xmlrole xmltok',
    'Mac/Modules': 'macosmodule',
}
PYTHON_FLAGS = ['-std=gnu89', '-fno-strict-aliasing', '-fwrapv', '-DPy_BUILD_CORE', '-DPLATFORM="darwin"', '-DXML_NS=1',
                '-DXML_DTD=1', '-DBYTEORDER=1234', '-DXML_CONTEXT_BYTES=1024', '-DHAVE_MEMMOVE=1',
                '-I' + os.path.join(ROOT, 'runtime', 'python')]


def python_sources(folders):
    return [os.path.join(PYTHON, folder, name + '.c') for folder, names in folders.items() for name in names.split()]


def python_library(folder):
    """The standard library, without tests, IDLE, Tk, bsddb, curses, the parts for other systems, a Windows installer and
    the two modules whose licence is not an open one."""
    top = os.path.join(PYTHON, 'Lib')
    left_out = re.compile(r'(bsddb|curses|lib-old|lib-tk|idlelib|tests?|site-packages|plat-.*|bdist_wininst\.py|profile\.py|pstats\.py)$')
    files = [(os.path.join(top, 'plat-darwin', 'IN.py'), 'IN.py'), (os.path.join(top, 'plat-mac', 'plistlib.py'), 'plistlib.py')]
    for path, folders, names in os.walk(top):
        folders[:] = [f for f in folders if not left_out.match(f)]
        files += [(os.path.join(path, name), os.path.relpath(os.path.join(path, name), top))
                  for name in names if name.endswith('.py') and not left_out.match(name)]
    with zipfile.ZipFile(os.path.join(folder, 'python23.zip'), 'w', zipfile.ZIP_DEFLATED) as archive:
        for path, name in sorted(files, key=lambda f: f[1]):
            info = zipfile.ZipInfo(name, (2005, 2, 8, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            with open(path, 'rb') as f:
                archive.writestr(info, f.read())
    print('  python23.zip (%d files)' % len(files))


def python_licence(folder):
    notices = []
    for source in python_sources(PYTHON_CORE) + python_sources(PYTHON_MODULES):
        with open(source, encoding='latin-1') as f:
            comments = re.findall(r'/\*.*?\*/', f.read(), re.S)
        notices += ['%s:\n\n%s\n' % (os.path.relpath(source, PYTHON), c) for c in comments
                    if re.search('copyright .*[0-9]{4}|copyright .c. corp|permission is', c, re.I)]
    texts = []
    for path in (os.path.join(PYTHON, 'LICENSE'), os.path.join(ROOT, 'runtime', 'python', 'expat-licence.txt')):
        with open(path, encoding='latin-1') as f:
            texts.append(f.read())
    with open(os.path.join(folder, 'Python2.3-licence.txt'), 'w', encoding='utf-8') as f:
        f.write(('\n' + '-' * 78 + '\n\n').join(texts + notices))


OPENSSL_VERSIONS = {'0.9.7': [], '0.9.8': ['-DOPENSSL_NO_HW', '-DL_ENDIAN']}
OPENSSL_CONFIG = os.path.join(ROOT, 'runtime', 'openssl')
OPENSSL_LEFT_OUT = ('camellia', 'capieng', 'cms', 'idea', 'jpake')


def openssl_folder(version):
    return os.path.join(VENDOR, 'OpenSSL-' + version)


def openssl_makefile(path, variable):
    with open(os.path.join(path, 'Makefile'), encoding='latin-1') as f:
        found = re.search(r'^%s\s*=(.*)$' % variable, f.read().replace('\\\n', ' '), re.M)
    return [os.path.join(path, name) for name in found.group(1).split() if '$' not in name] if found else []


def openssl_parts(version, part):
    return sorted(folder for folder, _, names in os.walk(os.path.join(openssl_folder(version), part)) if 'Makefile' in names)


def openssl_sources(version, part):
    sources = [s for folder in openssl_parts(version, part) if os.path.basename(folder) not in OPENSSL_LEFT_OUT
               for s in openssl_makefile(folder, 'LIBSRC') if os.path.basename(s) != 'ec2_smpt.c']
    if (version, part) == ('0.9.7', 'crypto'):
        sources = [s for s in sources if os.path.basename(s) != 'c_alld.c'] + [os.path.join(OPENSSL_CONFIG, 'add_digests_097.c')]
    return sources


def openssl_headers(version):
    """The folder that OpenSSL's own build fills with links to its public headers."""
    include = os.path.join(OUT, 'obj', 'openssl-' + version)
    if not os.path.isdir(openssl_folder(version)):
        return include
    shutil.rmtree(include, ignore_errors=True)
    os.makedirs(os.path.join(include, 'openssl'))
    top = openssl_folder(version)
    headers = [os.path.join(top, 'e_os2.h'), os.path.join(OPENSSL_CONFIG, 'opensslconf.h')]
    for folder in [f for part in ('crypto', 'fips-1.0', 'ssl') for f in openssl_parts(version, part)]:
        headers += [h for h in openssl_makefile(folder, 'EXHEADER') if os.path.basename(h) != 'opensslconf.h']
    for header in headers:
        shutil.copy2(header, os.path.join(include, 'openssl'))
    return include


def openssl_libraries():
    result = []
    for version, flags in OPENSSL_VERSIONS.items():
        top, include = openssl_folder(version), openssl_headers(version)
        for part in ('crypto', 'ssl'):
            result.append({
                'name': 'lib%s.%s.dylib' % (part, version),
                'install': '/usr/lib/lib%s.%s.dylib' % (part, version),
                'sources': openssl_sources(version, part),
                'flags': flags + ['-fno-strict-aliasing', '-fwrapv', '-include', os.path.join(OPENSSL_CONFIG, 'opensslconf.h'),
                                  '-I' + include, '-I' + OPENSSL_CONFIG, '-I' + top,
                                  '-I' + os.path.join(top, 'crypto')],
                'cxxflags': [],
                'links': ['libcrypto.%s.dylib' % version] if part == 'ssl' else [],
            })
    return result


def openssl_licence(folder):
    with open(os.path.join(openssl_folder('0.9.8'), 'LICENSE'), encoding='latin-1') as source:
        with open(os.path.join(folder, 'OpenSSL-licence.txt'), 'w', encoding='utf-8') as f:
            f.write(source.read().strip() + '\n')


def libraries():
    unwind = os.path.join(VENDOR, 'libunwind')
    cxx = os.path.join(VENDOR, 'llvm', 'libcxx')
    abi = os.path.join(VENDOR, 'llvm', 'libcxxabi')
    llvm = ['-nostdinc++', '-std=c++14', '-fvisibility-inlines-hidden', '-I' + os.path.join(cxx, 'include'),
            '-I' + os.path.join(abi, 'include'), '-D_LIBCPP_BUILDING_LIBRARY']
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
            'sources': [os.path.join(abi, 'src', f + '.cpp') for f in
                        ('abort_message', 'cxa_aux_runtime', 'cxa_default_handlers', 'cxa_demangle',
                         'cxa_exception', 'cxa_exception_storage', 'cxa_guard', 'cxa_handlers', 'cxa_personality',
                         'cxa_unexpected', 'cxa_vector', 'cxa_virtual', 'fallback_malloc',
                         'private_typeinfo', 'stdlib_exception', 'stdlib_new_delete', 'stdlib_stdexcept',
                         'stdlib_typeinfo')],
            'flags': [],
            'cxxflags': llvm + ['-D_LIBCXXABI_BUILDING_LIBRARY'],
            'links': ['libgcc_s.1.dylib'],
        },
        {
            'name': 'libc++.1.dylib',
            'install': '/usr/lib/libc++.1.dylib',
            'sources': sorted(glob.glob(os.path.join(cxx, 'src', '*.cpp')) +
                              glob.glob(os.path.join(cxx, 'src', 'filesystem', '*.cpp'))),
            'flags': [],
            'cxxflags': llvm + ['-I' + os.path.join(cxx, 'src'), '-DLIBCXX_BUILDING_LIBCXXABI'],
            'links': ['libc++abi.dylib', 'libgcc_s.1.dylib'],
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
        *openssl_libraries(),
        {
            'name': 'source-start',
            'sources': [os.path.join(ROOT, 'runtime', 'source_start', 'main.c')],
            'flags': [],
            'cxxflags': [],
            'links': [],
        },
        {
            'name': 'Python2.3',
            'install': '/System/Library/Frameworks/Python.framework/Versions/2.3/Python',
            'sources': python_sources(PYTHON_CORE) + sorted(glob.glob(os.path.join(ROOT, 'runtime', 'python', '*.c'))),
            'hidden': python_sources(PYTHON_MODULES),
            'flags': PYTHON_FLAGS + ['-I' + os.path.join(PYTHON, folder)
                                     for folder in ('', 'Include', 'Modules', 'Modules/expat', 'Mac/Include')],
            'cxxflags': [],
            'links': [],
        },
    ]


def compile_one(job):
    library, source, extra, sysroot = job
    cxx = source.endswith(('.cc', '.cxx', '.cpp'))
    obj = os.path.join(OUT, 'obj', library['name'], os.path.basename(source) + '.o')
    command = (['clang'] + TARGET + ['-isysroot', sysroot] + COMMON + ['-I' + SHIMS, '-I' + os.path.dirname(source)] +
               library['flags'] + (['-x', 'c++'] + library['cxxflags'] * (not extra) if cxx else []) + extra +
               ['-MMD', '-MF', obj + '.d', '-c', source, '-o', obj])
    record.make(command, obj, [source], obj + '.d')
    return obj


def link(library, objects):
    output = os.path.join(OUT, 'i386', library['name'])
    command = [sys.executable, LINKER, '--format', 'compressed'] + objects
    if 'install' in library:
        command += ['-dylib', '-install_name', library['install']]
    dependencies = [os.path.join(OUT, 'i386', name) for name in library['links']]
    for path in dependencies:
        command += ['-dylib_file', '/usr/lib/%s=%s' % (os.path.basename(path), path)]
    if record.make(command + ['-o', output], output, [LINKER] + objects + dependencies):
        print('  %s (%d objects)' % (os.path.relpath(output, ROOT), len(objects)))
        return True
    return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 4)
    parser.add_argument('-v', '--verbose', action='store_true')
    parser.add_argument('only', nargs='*')
    options = parser.parse_args()
    if not all(os.path.isdir(os.path.join(VENDOR, name)) for name in ('libstdcxx', 'Python', 'OpenSSL-0.9.7', 'OpenSSL-0.9.8')):
        subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'fetch_runtime_sources.py')], check=True)
    record.verbose = options.verbose
    sysroot = os.path.realpath(sdk())
    chosen = [l for l in libraries() if not options.only or l['name'] in options.only]
    jobs = [(l, s, extra, sysroot) for l in chosen
            for sources, extra in ((l['sources'], []), (l.get('hidden', ()), ['-fvisibility=hidden'])) for s in sources]
    folder = os.path.join(OUT, 'i386')
    os.makedirs(folder, exist_ok=True)
    try:
        objects = {}
        for job, obj in zip(jobs, together(compile_one, jobs, options.jobs)):
            objects.setdefault(job[0]['name'], []).append(obj)
        for library in chosen:
            new = link(library, objects[library['name']])
            if library['name'] == 'Python2.3' and (new or not os.path.exists(os.path.join(folder, 'python23.zip'))):
                python_library(folder)
                python_licence(folder)
            if library['name'].startswith('libcrypto') and (new or not os.path.exists(os.path.join(folder, 'OpenSSL-licence.txt'))):
                openssl_licence(folder)
    finally:
        record.save()
    return 0


if __name__ == '__main__':
    sys.exit(main())
