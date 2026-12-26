#!/usr/bin/env python3
"""gen_cocoa_defaults.py [--sdk PATH]: write tests/guest/cocoa_defaults.h, every property of every Cocoa class that can be made with init.

A property is a method without arguments that the 10.6 SDK's headers declare together with a setter;
tests/guest/cocoa_defaults.m prints what each says for a new object. The headers are the only source.
"""
import argparse
import os
import re

import cocoa_headers

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIP = re.compile(r'Panel$|^NSApplication$|^NSStatusBar|^NSHelpManager|^NSDocumentController|^NSThread$|^NSProcessInfo|^NSAutoreleasePool|'
                  r'^NSProxy|^NSPrint|^NSPageLayout|^NSURLDownload|^NSURLConnection|^NSTask|^NSPersistentDocument|^NSPort|^NSMachPort|^NSSocketPort|'
                  r'^NSMessagePort|^NSConnection|^NSStatusItem|^NSSound$|^NSMovie|^NSCoder|^NSKeyed|^NSArchiver|^NSUnarchiver|^NSFont$|^NSColor$|'
                  r'^NSGraphicsContext|^NSOpenGL|^NSStream|InputStream|OutputStream|^NSXMLParser|^NSURLProtocol|^NSBundle|^NSScreen|^NSEvent|^NSDistributed|'
                  r'^NSHTTPCookie|^NSNetService$|^NSURL$|^NSURLAuth|^NSURLCredential|^NSSimpleHor|^NSTextTableBlock|^NSXMLNode$|^NSPersistentStoreCo|^NSDrawer$|'
                  r'^NSScriptObject|^NSScriptSuite|^NSScriptCoercion|^NSClassDescription|^NSManagedObjectContext|^NSManagedObject$|^NSCustomImageRep|^NSCIImageRep')
SKIP_GETTER = {'delegate', 'dataSource', 'target', 'window', 'tag', 'menu', 'cell', 'superview', 'nextResponder', 'accessoryView', 'layer', 'documentView', 'contentView', 'scriptingProperties',
               'AMSymbol', 'PMSymbol', 'voice', 'selectedKeyboardInputSource', 'miniwindowTitle'}


def kind_of(encoded):
    t = encoded.lstrip('rnNoORV')
    m = re.match(r'\{(?:_NS|CG)(Size|Rect|Point|Range)', t)
    return m.group(1)[0].lower().replace('r', 'g' if m.group(1) == 'Range' else 'r').replace('s', 'z') if m else t[:1] if t[:1] in 'cCsSiIlLqQfdB@' else None


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--sdk', default=os.environ.get('S32_SDK_10_6'))
    sdk = p.parse_args().sdk
    if not sdk:
        p.error('give --sdk or set S32_SDK_10_6')
    interfaces = [i for i in cocoa_headers.read(sdk, only={'AppKit', 'Foundation', 'CoreData'}) if not i.protocol]
    names = {i.name for i in interfaces}
    methods, parent = {n: {} for n in names}, {}
    for i in interfaces:
        methods[i.name].update({s: m[0] for (sign, s), m in i.methods.items() if sign == '-'})
        parent[i.name] = parent.get(i.name) or i.super
    is_object = lambda t: t in ('id', 'instancetype') or t.startswith('id<') or t.replace('const ', '').rstrip(' *') in names
    wanted = lambda t: t != 'void' and not is_object(t) and not re.search(r'\(\^|\(\*|^oneway', t)
    encoded = cocoa_headers.encodings(sdk, cocoa_headers.I386, interfaces, wanted)
    rows = set()
    for cls in names:
        chain = [cls]
        while parent.get(chain[-1]):
            chain.append(parent[chain[-1]])
        if SKIP.search(cls) or chain[-1] != 'NSObject' or not cls.startswith('NS'):
            continue
        setters = {s for c in chain for s in methods[c]}
        for owner in chain:
            if owner != cls and (owner == 'NSObject' or not SKIP.search(owner)):
                continue  # its own rows have it
            for name, result in methods[owner].items():
                if ':' in name or name in SKIP_GETTER or name.startswith('_') or (cls, name) == ('NSOperationQueue', 'name'):
                    continue
                stem = name[2:] if re.match(r'is[A-Z]', name) else name
                if 'set%s%s:' % (stem[0].upper(), stem[1:]) not in setters:
                    continue
                kind = '@' if is_object(result) else kind_of(encoded.get(result) or '')
                if kind:
                    rows.add((cls, name, kind))
    with open(ROOT + '/tests/guest/cocoa_defaults.h', 'w') as f:
        f.write('/* made by tools/gen_cocoa_defaults.py from the headers of the Mac OS X 10.6 SDK */\n')
        f.write('static const struct { const char *cls, *getter; char kind; } rows[] = {\n')
        for row in sorted(rows):
            f.write('    {"%s", "%s", \'%s\'},\n' % row)
        f.write('};\n')
    print(len(rows), 'properties of', len({r[0] for r in rows}), 'classes')


if __name__ == '__main__':
    main()
