#!/usr/bin/env python3
"""Run test programs on a real Mac OS X 10.7.5 and record what they print in tests/lion.

The Mac is a virtual one, reached with ssh through $S32_LION/ssh/config; without that variable,
a VirtualIntelMac folder is looked for next to this repository and next to its parent folder.
It must be running, with its user logged in. tests/check_lion.py then lists the differences.

usage: python3 tools/lion/ask.py [--no-build] [--no-record] NAME... | --all
"""
import argparse
import base64
import collections
import concurrent.futures
import io
import json
import multiprocessing
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(ROOT, 'tests')]
import build_guest
import link

GUEST, BUILT, OUT = os.path.join(ROOT, 'tests', 'guest'), os.path.join(ROOT, 'build', 'guest'), os.path.join(ROOT, 'build', 'lion')
FRONT = ('app_', 'carbon_', 'alert_', 'panel_', 'ns', 'objc', 'headless_', 'qtkit_', 'qtmovieview', 'qt_movie_view',
         'printing_dialogs', 'printing_classic', 'cg_more', 'speech_recognition', 'sound_input')


def lion_folder():
    for path in (os.environ.get('S32_LION'), os.path.join(ROOT, '..', 'VirtualIntelMac'), os.path.join(ROOT, '..', '..', 'VirtualIntelMac')):
        if path and os.path.exists(path + '/ssh/config'):
            return os.path.abspath(path)
    sys.exit('ask.py: set S32_LION to the folder that holds the virtual Mac and ssh/config')


LION = lion_folder()
SSH = ['ssh', '-F', LION + '/ssh/config', 'lion']


def remote(command, data=None):
    for attempt in range(6):
        done = subprocess.run(SSH + [command], input=data, stdout=subprocess.PIPE)
        if done.returncode != 255:
            break
        time.sleep(1 + attempt)
    done.check_returncode()
    return done.stdout


class Symbols:
    def __init__(self):
        self.cache = LION + '/pack/lion-has.json'
        self.known = json.load(open(self.cache)) if os.path.exists(self.cache) else {}

    def fetch(self, names):
        names = [n for n in names if n not in self.known]
        if not names:
            return
        remote('cat > s32-symbols.py', open(HERE + '/symbols.py', 'rb').read())
        out = remote('VERSIONER_PYTHON_PREFER_32_BIT=yes arch -i386 /usr/bin/python s32-symbols.py 2>/dev/null', '\n'.join(names).encode())
        self.known.update(json.loads(out.decode().rsplit('\n', 1)[1]))
        with open(self.cache + '.%d' % os.getpid(), 'w') as f:
            json.dump(self.known, f)
        os.replace(self.cache + '.%d' % os.getpid(), self.cache)

    def __call__(self, name):
        return self.known.get(name, '')


def undefined(objects):
    out = subprocess.run(['xcrun', 'nm', '-u'] + objects, capture_output=True, text=True).stdout
    return {line.strip() for line in out.splitlines() if line.strip().startswith('_')}


def objects_of(*parts):
    folder = os.path.join(BUILT, 'obj', *parts)
    return sorted(os.path.join(folder, f) for f in os.listdir(folder) if f.endswith('.o')) if os.path.isdir(folder) else []


def settings(name):
    path = os.path.join(GUEST, name + '.env')
    return dict(l.rstrip('\n').split('=', 1) for l in open(path) if '=' in l) if os.path.exists(path) else {}


PACK = None


def place(name):
    """Link one program into build/lion/pack; returns its path there and what it calls that 10.7 lacks."""
    pack = os.path.join(OUT, 'pack')
    if os.path.isdir(os.path.join(BUILT, name + '.app')):
        bundle, libraries = '%s/%s.app/Contents' % (pack, name), []
        shutil.copytree(os.path.join(BUILT, name + '.app'), '%s/%s.app' % (pack, name), symlinks=True)
        for framework in sorted(os.listdir(bundle + '/Frameworks')) if os.path.isdir(bundle + '/Frameworks') else []:
            short = framework[:-len('.framework')]
            path = '%s/Frameworks/%s/Versions/A/%s' % (bundle, framework, short)
            PACK.link(objects_of(name, short), path, ['-dylib', '-install_name', '@executable_path/../Frameworks/%s/Versions/A/%s' % (framework, short)])
            libraries.append(path)
        path = '%s.app/Contents/MacOS/%s' % (name, name)
        return path, PACK.link(objects_of(name), pack + '/' + path, dylibs=libraries)
    return name, PACK.link(objects_of(name), pack + '/' + name, dylibs=[pack + '/libdemo.dylib'] if name.startswith('uses_') else [])


def main():
    global PACK
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--all', action='store_true')
    parser.add_argument('--no-build', action='store_true', help='use build/guest as it is')
    parser.add_argument('--no-record', action='store_true', help='print the output instead of writing tests/lion')
    parser.add_argument('names', nargs='*')
    arguments = parser.parse_args()
    every = sorted(f[:-9] for f in os.listdir(GUEST) if f.endswith('.expected') and '.' not in f[:-9])
    names = every if arguments.all else arguments.names
    if not names or set(names) - set(every):
        sys.exit('ask.py: no such test: %s' % ' '.join(sorted(set(names) - set(every))) if names else __doc__)
    if not arguments.no_build and build_guest.main([] if arguments.all else names):
        sys.exit(1)
    names = [n for n in names if objects_of(n)]

    shutil.rmtree(OUT + '/pack', ignore_errors=True)
    os.makedirs(OUT + '/pack')
    symbols = Symbols()
    PACK = link.Pack(build_guest.SDK_10_6, LION + '/pack/sdk-exports.json', symbols)
    symbols.fetch(sorted(undefined([o for n in names for o in objects_of(n)] + [PACK.start]) - set(PACK.library)))
    if any(n.startswith('uses_') for n in names):
        PACK.link(objects_of('libdemo'), OUT + '/pack/libdemo.dylib', ['-dylib', '-install_name', '@executable_path/libdemo.dylib'])
    link.i386ld.warn = lambda message: None
    with concurrent.futures.ProcessPoolExecutor(4, multiprocessing.get_context('fork')) as pool:
        placed = dict(zip(names, pool.map(place, names, chunksize=4)))
    for f in os.listdir(BUILT):
        if f.endswith('.nib'):
            shutil.copy2(BUILT + '/' + f, OUT + '/pack/' + f)
    json.dump([{'name': n, 'path': placed[n][0], 'env': settings(n), 'front': n.startswith(FRONT)} for n in names], open(OUT + '/pack/tests.json', 'w'))
    shutil.copy2(HERE + '/runner.py', OUT + '/pack/runner.py')

    folder = 's32-' + os.path.basename(ROOT)
    data = io.BytesIO()
    with tarfile.open(fileobj=data, mode='w', format=tarfile.USTAR_FORMAT) as tar:
        tar.add(OUT + '/pack', folder)
    remote('rm -rf %s && tar xf -' % folder, data.getvalue())
    remote('mkdir -p s32-queue && cp %s/runner.py s32-queue/ && cd s32-queue && '
           '(python -c "import fcntl; fcntl.flock(open(\'lock\', \'w\'), fcntl.LOCK_EX | fcntl.LOCK_NB)" 2>/dev/null && '
           'printf "#!/bin/sh\\nexec python $PWD/runner.py serve\\n" > serve.command && chmod +x serve.command && open serve.command; '
           'echo "$HOME/%s" > %s.new && mv %s.new %s.job)' % ((folder,) * 5))
    limit = time.time() + 60 + 20 * len(names)
    while time.time() < limit:
        out = remote('for i in 1 2 3 4 5 6 7 8 9 10; do [ -e %s/results.json ] && cat %s/results.json && break; sleep 0.5; done' % (folder, folder))
        if out:
            break
    else:
        sys.exit('ask.py: no results; see %s/log on the virtual Mac' % folder)
    results = json.loads(out)
    os.makedirs(ROOT + '/tests/lion', exist_ok=True)
    for name in names:
        r = results[name]
        text = base64.b64decode(r['out']).decode('utf-8', 'replace')
        text = re.sub(r'^\d+\.\d+ \(\w+\|\d+\|(\w+)\)', r'(\1)', text, flags=re.M)
        if arguments.no_record:
            print('=== %s\n%s' % (name, text), end='')
        else:
            with open('%s/tests/lion/%s.out' % (ROOT, name), 'w') as f:
                f.write(text)
        errors = [l for l in base64.b64decode(r['err']).decode('utf-8', 'replace').splitlines() if 'garbage collection' not in l]
        with open(OUT + '/%s.err' % name, 'w') as f:
            f.write('\n'.join(errors) + '\n')
        note = 'timed out' if r.get('timeout') else 'exit %d' % r['exit'] if r['exit'] else ''
        if note or placed[name][1]:
            print('%s: %s%s' % (name, note, ' not in 10.7: ' + ' '.join(placed[name][1]) if placed[name][1] else ''))
    print('%d programs, standard error in %s' % (len(names), OUT))
    return 0


if __name__ == '__main__':
    sys.exit(main())
