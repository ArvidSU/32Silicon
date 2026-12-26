#!/usr/bin/env python3
"""Generate src/bridge/qt_selectors.h: the typed component calls of the QuickTime headers.

  gen_qt_selectors.py [--sdk PATH] [--output FILE]

A typed call is a function declared in a QuickTime header whose name has a matching
k<Name>Select enumerator, for example GraphicsImportSetGWorld and
kGraphicsImportSetGWorldSelect, or a matching k<Name> enumerator in an enum of selectors
(kRTPRssmClearCachedPackets). Each becomes one line

  QT_CALL(Name, selector, words, result)

where words is the number of 4-byte i386 stack words its arguments after the instance
occupy, and result is v (void), i (32-bit), q (64-bit integer) or d (float or double).
Sizes come from clang compiling the headers for i386 against the 10.6 SDK. The callback
constructors and destructors of the same headers (New...UPP, Dispose...UPP) become
QT_UPP(Name) and QT_UPP_DISPOSE(Name) lines; on Mac OS X a UPP is the routine itself.
Their Invoke...UPP functions become QT_INVOKE(Name, words), words being the stack words
of the arguments before the UPP. UPP_HEADERS contribute only their UPP functions.
"""
import argparse
import os
import re
import subprocess
import sys

HEADERS = ['QuickTimeComponents.h', 'ImageCompression.h', 'ImageCodec.h', 'MediaHandlers.h', 'Movies.h',
           'QuickTimeMusic.h', 'QTSMovie.h', 'QTStreamingComponents.h']
UPP_HEADERS = ['QuickTimeVR.h', 'QuickTimeStreaming.h', 'QTML.h']
DECL = re.compile(r'\bextern\s+([A-Za-z_][\w\s\*]*?)\s*\b([A-Za-z_]\w*)\s*\(([^;{}]*?)\)\s*(?:AVAILABLE_\w+|DEPRECATED_\w+)?\s*;')
SELECT = re.compile(r'\bk(\w+)Select\s*=\s*(0x[0-9A-Fa-f]+|-?\d+)')
ENUM = re.compile(r'\benum\s*\{([^}]*)\}')
UNSUFFIXED = re.compile(r'\bk(\w+)\s*=\s*(0x[0-9A-Fa-f]+|-?\d+)')


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', ' ', text)


def param_type(param):
    param = ' '.join(param.split())
    if param in ('', 'void'):
        return None
    m = re.match(r'^(.*?[\s\*])([A-Za-z_]\w*)$', param)
    if m and m.group(1).strip() not in ('', 'const', 'unsigned', 'signed', 'struct'):
        return m.group(1).strip()
    return param


def sizes(sdk, types, decay=False):
    probe = '#include <QuickTime/QuickTime.h>\nenum {\n'
    form = 's32_size_{k} = sizeof((0, *({t} *)0)),\n' if decay else 's32_size_{k} = sizeof({t}),\n'
    probe += ''.join(form.format(k=k, t=t) for k, t in enumerate(types)) + '};\n'
    command = ['xcrun', 'clang', '-target', 'i386-apple-macos10.6', '-isysroot', sdk, '-fsyntax-only', '-x', 'c', '-',
               '-Xclang', '-ast-dump', '-Wno-everything']
    out = subprocess.run(command, input=probe, capture_output=True, text=True, errors='replace').stdout
    result = {}
    current = None
    for line in out.splitlines():
        m = re.search(r'EnumConstantDecl .* s32_size_(\d+) ', line)
        if m:
            current = int(m.group(1))
            continue
        m = re.search(r'value: Int (\d+)', line)
        if m and current is not None and current not in result:
            result[current] = int(m.group(1))
    return {types[k]: v for k, v in result.items()}


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('--sdk', default=os.environ.get('S32_SDK_10_6'))
    parser.add_argument('--output', default=os.path.join(os.path.dirname(__file__), '..', 'src', 'bridge',
                                                         'qt_selectors.h'))
    options = parser.parse_args(argv[1:])
    if not options.sdk:
        parser.error('give --sdk or set S32_SDK_10_6')
    headers = os.path.join(options.sdk, 'System', 'Library', 'Frameworks', 'QuickTime.framework', 'Headers')
    selectors = {}
    unsuffixed = {}
    declarations = {}
    for name in HEADERS + UPP_HEADERS:
        text = strip_comments(open(os.path.join(headers, name), encoding='latin-1').read())
        for m in SELECT.finditer(text):
            if name in HEADERS:
                selectors.setdefault(m.group(1), int(m.group(2), 0))
        for block in ENUM.finditer(text):
            if name in HEADERS and SELECT.search(block.group(1)):
                for m in UNSUFFIXED.finditer(block.group(1)):
                    if not m.group(1).endswith('Select'):
                        unsuffixed.setdefault(m.group(1), int(m.group(2), 0))
        for m in DECL.finditer(text):
            result, function, params = m.group(1), m.group(2), m.group(3)
            if function in declarations:
                continue
            if name in UPP_HEADERS and not re.fullmatch(r'(New|Dispose|Invoke)\w+UPP', function):
                continue
            declarations[function] = (' '.join(result.split()), [param_type(p) for p in params.split(',')])
    for function, selector in unsuffixed.items():
        if function in declarations:
            selectors.setdefault(function, selector)
    calls = []
    for function, (result, params) in sorted(declarations.items()):
        if function not in selectors or not params or params[0] is None:
            continue
        calls.append((function, selectors[function], result, [p for p in params[1:] if p]))
    invokes = [(f, [p for p in ps[:-1] if p]) for f, (r, ps) in sorted(declarations.items())
               if re.fullmatch(r'Invoke\w+UPP', f) and ps and ps[-1] and ps[-1].endswith('UPP')]
    types = sorted({t for _, _, r, ps in calls for t in ps} | {t for _, ps in invokes for t in ps})
    results = sorted({r for _, _, r, _ in calls if r != 'void'})
    known = sizes(options.sdk, types, decay=True)
    returned = sizes(options.sdk, results)
    missing = [t for t in types if t not in known] + [t for t in results if t not in returned]
    if missing:
        sys.exit('gen_qt_selectors: no size for ' + ', '.join(missing))
    lines = ['/* Generated by tools/gen_qt_selectors.py from the MacOSX10.6.sdk QuickTime headers. */']
    for function, selector, result, params in calls:
        words = sum((known[t] + 3) // 4 for t in params)
        if result == 'void':
            kind = 'v'
        elif re.search(r'\b(float|double|Float32|Float64)\b', result):
            kind = 'd'
        elif returned[result] > 4:
            kind = 'q'
        else:
            kind = 'i'
        lines.append(f'QT_CALL({function}, {selector:#06x}, {words}, {kind})' if selector >= 0 else
                     f'QT_CALL({function}, {selector}, {words}, {kind})')
    for function, (result, params) in sorted(declarations.items()):
        if re.fullmatch(r'New\w+UPP', function) and result.endswith('UPP') and len(params) == 1:
            lines.append(f'QT_UPP({function})')
        elif re.fullmatch(r'Dispose\w+UPP', function) and result == 'void' and len(params) == 1:
            lines.append(f'QT_UPP_DISPOSE({function})')
    for function, params in invokes:
        lines.append(f'QT_INVOKE({function}, {sum((known[t] + 3) // 4 for t in params)})')
    with open(options.output, 'w') as handle:
        handle.write('\n'.join(lines) + '\n')
    print(f'gen_qt_selectors: {len(calls)} typed calls')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
