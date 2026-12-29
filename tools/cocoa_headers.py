"""The Objective-C classes, protocols and methods an SDK's public headers declare, as clang reads them.

Nothing here looks at a library or asks a running system: the headers are the only source.
"""
import collections
import concurrent.futures
import glob
import os
import re
import subprocess
import tempfile

I386, X86_64 = 'i386-apple-macosx10.6', 'x86_64-apple-macosx10.6'
LAST_I386, LAST_X86_64 = 'i386-apple-macosx10.14', 'x86_64-apple-macosx10.14'  # the last system that ran 32-bit programs
NOT_ALONE = {'JavaFrameEmbedding', 'JavaVM', 'RubyCocoa'}  # these need Java's or Ruby's own headers
# current headers use these everywhere and declare them for 64-bit programs only
HIDDEN = """#import <Foundation/Foundation.h>
#if !__LP64__
@class UTType;
@interface NSExtensionContext : NSObject
@end
@interface NSItemProvider : NSObject
@end
@interface NSUserActivity : NSObject
@end
@interface AUAudioUnit : NSObject
@end
typedef NSInteger AVSpeechSynthesisVoiceGender, NSItemProviderRepresentationVisibility;
#endif
"""
Interface = collections.namedtuple('Interface', 'name protocol super methods framework')  # methods: (sign, selector) -> [result, arguments...]
FLAGS = ['-w', '-fblocks', '-ferror-limit=0', '-fno-color-diagnostics', '-x', 'objective-c']
LINE = re.compile(r'^([| `-]*)((?:super )?\w+)(.*)$')
QUOTED = re.compile(r"'((?:[^'])*)'(?::'((?:[^'])*)')?")


def clang(sdk, target, source, *extra):
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, 'headers.m')
        with open(path, 'w') as f:
            f.write((HIDDEN if target == LAST_I386 else '') + source)
        return subprocess.run(['clang', '-target', target, '-isysroot', sdk, *FLAGS, *extra, path], capture_output=True, text=True, errors='replace')


def frameworks(sdk):
    """Each framework with a class or protocol in its headers, and the imports that bring them all in."""
    out = {}
    for path in sorted(glob.glob(sdk + '/System/Library/Frameworks/*.framework')):
        name = os.path.basename(path)[:-len('.framework')]
        if name in NOT_ALONE:
            continue
        headers = sorted(set(glob.glob(path + '/Headers/*.h') + glob.glob(path + '/Frameworks/*.framework/Headers/*.h')))
        headers = [h for h in headers if os.path.exists(h) and re.search(r'^\s*@(interface|protocol)\b', open(h, errors='replace').read(), re.M)]
        if not headers:
            continue
        umbrella = '%s/Headers/%s.h' % (path, name)
        lines = ['#import <Cocoa/Cocoa.h>'] + (['#import <%s/%s.h>' % (name, name)] if os.path.exists(umbrella) else [])
        out[name] = '\n'.join(lines + ['#import "%s"' % h for h in headers]) + '\n'
    return out


class Nothing(dict):
    """The methods of a class that came too late for any 32-bit program."""
    def __setitem__(self, key, value):
        pass


def too_new(rest):
    m = re.search(r" macos (\d+)(?:\.(\d+))?", rest)
    return bool(m) and (int(m.group(1)), int(m.group(2) or 0)) > (10, 14)


def parse(dump, framework):
    out, current, method, words = [], None, None, None
    for line in dump.splitlines():
        m = LINE.match(line)
        if not m:
            continue
        indent, kind, rest = len(m.group(1)), m.group(2), m.group(3)
        if current is not None and indent <= level:
            current = method = None
        if kind in ('ObjCInterfaceDecl', 'ObjCCategoryDecl', 'ObjCProtocolDecl'):
            current, method, level = [rest.split()[-1] if kind != 'ObjCCategoryDecl' else None, kind == 'ObjCProtocolDecl', None, {}, framework], None, indent
            out.append(current)
        elif current is None:
            continue
        elif indent == level + 2:
            method = None
            if kind == 'super ObjCInterface':
                current[2] = QUOTED.search(rest).group(1)
            elif kind == 'ObjCInterface':
                current[0] = current[0] or QUOTED.search(rest).group(1)
            elif kind == 'AvailabilityAttr' and too_new(rest):
                current[3] = Nothing()
            elif kind == 'ObjCMethodDecl':
                words = re.search(r" ([-+]) (\S+) '", rest)
                method = current[3][words.groups()] = [QUOTED.search(rest, words.end() - 1).group(1)]
        elif method is not None and indent == level + 4 and kind == 'ParmVarDecl':
            method.append(QUOTED.search(rest).group(1))
        elif method is not None and indent == level + 4 and kind == 'AvailabilityAttr' and too_new(rest):
            current[3].pop(words.groups(), None)
            method = None
    for c in out:
        for (sign, selector), method in c[3].items():
            assert len(method) == 1 + selector.count(':'), (c[0], selector, method)
    return [Interface(*c) for c in out if c[0]]


def read(sdk, target=I386, only=None):
    """Every declaration, once per framework that brings it in."""
    sources = {n: s for n, s in frameworks(sdk).items() if not only or n in only}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        runs = pool.map(lambda s: clang(sdk, target, s, '-fsyntax-only', '-Xclang', '-ast-dump'), sources.values())
        out = []
        for name, run in zip(sources, runs):
            errors = [l for l in run.stderr.splitlines() if 'error:' in l]
            if errors:
                print('%s: %d errors, first: %s' % (name, len(errors), errors[0][-160:]))
            out += parse(run.stdout, name)
    return out


def encode(sdk, target, imports, types):
    left, out = list(types), dict.fromkeys(types)
    while left:
        source = imports + 'const char *const encoded[] = {\n' + ''.join('@encode(%s),\n' % t for t in left) + '0};\n'
        first = imports.count('\n') + 2 + (HIDDEN.count('\n') if target == LAST_I386 else 0)
        run = clang(sdk, target, source, '-S', '-emit-llvm', '-o', '-')
        bad = {int(n) - first for n in re.findall(r'headers\.m:(\d+):\d+: error:', run.stderr)}
        if not bad:
            break
        left = [t for k, t in enumerate(left) if k not in bad]
    if not left:
        return out
    if run.returncode:
        print('not read for', target + ':', next(l for l in run.stderr.splitlines() if 'error:' in l)[-160:])
        return out
    strings = dict(re.findall(r'^(@[\w.]+) = .*?\[\d+ x i8\] (?:c"(.*?)\\00"|zeroinitializer)', run.stdout, re.M))
    table = re.search(r'^@encoded = .*$', run.stdout, re.M).group(0)
    names = [n for n in re.findall(r'@[\w.]+', table.split('=', 1)[1]) if n in strings]
    assert len(names) == len(left), (len(names), len(left))
    out.update((t, strings[n].replace('\\22', '"')) for t, n in zip(left, names))
    return out


def encodings(sdk, target, interfaces, wanted):
    """@encode of each type the methods use, read with the headers of the framework that uses it; None if this target lacks it."""
    types = collections.defaultdict(set)
    for i in interfaces:
        types[i.framework] |= {t for method in i.methods.values() for t in method if wanted(t)}
    sources, out = frameworks(sdk), {}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for one in pool.map(lambda n: encode(sdk, target, sources[n], sorted(types[n])), types):
            for t, e in one.items():
                out[t] = out.get(t) or e
    return out


def skip(t, i):
    while t[i:i + 1] and t[i] in 'rnNoORVA':
        i += 1
    c = t[i]
    if c == '^':
        return skip(t, i + 1)
    if c == '@':
        return i + 2 if t[i + 1:i + 2] == '?' else i + 1
    if c == '[':
        i += 1
        while t[i].isdigit():
            i += 1
        return skip(t, i) + 1
    if c in '{(':
        depth = 0
        while True:
            depth += (t[i] in '{(') - (t[i] in '})')
            i += 1
            if not depth:
                return i
    i += 1
    while c == 'b' and t[i:i + 1].isdigit():
        i += 1
    return i


def leaves(t):
    """The plain values an encoded type is made of, a pointer followed by what it points at."""
    t = t.lstrip('rnNoORVA')
    if not t:
        return []  # a vector has no encoding
    if t[0] == '{':
        body, out, i = t[1:-1].partition('=')[2], [], 0
        while i < len(body):
            j = skip(body, i)
            out += leaves(body[i:j])
            i = j
        return out
    if t[0] == '[':
        count, inner = re.match(r'\[(\d+)(.*)\]$', t).groups()
        return leaves(inner) * int(count)
    if t[0] == '^':
        return ['^'] + (leaves(t[1:]) if t[1:2] not in ('v', '?', '(', '^', '') else [])
    return [{'l': 'i', 'L': 'i', 'I': 'i', 'Q': 'q', 'B': 'c'}.get(t[0], t[0])]
