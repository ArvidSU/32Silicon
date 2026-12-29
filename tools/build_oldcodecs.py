#!/usr/bin/env python3
"""Build liboldcodecs.dylib: FFmpeg's Sorenson Video and QDesign Music decoders behind src/oldcodecs/oldcodecs.c.

FFmpeg is not part of this repository. It is fetched into vendor/ at a fixed
release, patched with src/oldcodecs/*.patch and built with nothing but these
decoders, which leaves it under the LGPL 2.1. Its licence goes next to the
library, and the library stays a separate file so that anyone can replace it
with a build of their own.
"""
import concurrent.futures
import glob
import os
import shutil
import subprocess
import sys
import tempfile

from changed import Record, state

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, 'vendor', 'FFmpeg')
SHIM = os.path.join(ROOT, 'src', 'oldcodecs')
OUT = os.path.join(ROOT, 'build', 'runtime', 'i386')
TAG = 'n9.1'
COMMIT = '74e4393595cf2b5857f0da925c4e0dd74ea306e5'
ARCHS = {'arm64': '11.0', 'x86_64': '10.15'}
OPTIONS = ['--enable-cross-compile', '--target-os=darwin', '--disable-everything', '--disable-autodetect', '--disable-programs',
           '--disable-doc', '--disable-network', '--disable-asm', '--disable-debug', '--disable-avdevice', '--disable-avformat',
           '--disable-avfilter', '--disable-swscale', '--disable-swresample', '--enable-zlib', '--enable-pic',
           '--enable-decoder=svq1,svq3,qdm2,qdmc']


def fetch():
    if not os.path.isdir(os.path.join(SOURCE, '.git')):
        print('fetching FFmpeg (%s)' % TAG)
        os.makedirs(os.path.dirname(SOURCE), exist_ok=True)
        subprocess.run(['git', 'clone', '-q', '-c', 'advice.detachedHead=false', '--depth', '1', '--branch', TAG,
                        'https://github.com/FFmpeg/FFmpeg.git', SOURCE], check=True)
    head = subprocess.run(['git', '-C', SOURCE, 'rev-parse', 'HEAD'], capture_output=True, text=True, check=True).stdout.strip()
    if head != COMMIT:
        sys.exit('vendor/FFmpeg is %s, not %s (%s)' % (head, COMMIT, TAG))
    subprocess.run(['git', '-C', SOURCE, 'checkout', '-q', '--', '.'], check=True)
    for patch in sorted(glob.glob(os.path.join(SHIM, '*.patch'))):
        subprocess.run(['git', '-C', SOURCE, 'apply', patch], check=True)


def build(arch, work):
    """FFmpeg's configure refuses paths with spaces, so WORK holds a link to the source and the objects."""
    folder, source = os.path.join(work, arch), os.path.join(work, 'source')
    os.makedirs(folder)
    cc = ['clang', '-arch', arch, '-mmacosx-version-min=' + ARCHS[arch]]
    library = os.path.join(folder, 'liboldcodecs.dylib')
    for command in ([os.path.join(source, 'configure'), '--arch=' + arch, '--cc=' + ' '.join(cc)] + OPTIONS,
                    ['make', '-j4'],
                    cc + ['-O2', '-Wall', '-Wextra', '-Werror', '-fvisibility=hidden', '-dynamiclib', '-install_name',
                          '@rpath/liboldcodecs.dylib', '-I' + source, '-I' + folder, os.path.join(SHIM, 'oldcodecs.c'),
                          'libavcodec/libavcodec.a', 'libavutil/libavutil.a', '-Wl,-dead_strip',
                          '-Wl,-exported_symbols_list,' + os.path.join(SHIM, 'exports.txt'),
                          '-lz', '-framework', 'CoreFoundation', '-o', library]):
        result = subprocess.run(command, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if result.returncode:
            sys.exit('%s: %s failed\n%s' % (arch, os.path.basename(command[0]), result.stdout[-3000:]))
    return library


def main():
    record = Record(os.path.join(ROOT, 'build', 'runtime', 'oldcodecs.json'))
    target = os.path.join(OUT, 'liboldcodecs.dylib')
    inputs = state([os.path.abspath(__file__)] + sorted(glob.glob(os.path.join(SHIM, '*'))))
    if record.fresh(target, COMMIT) and record.made[target][2] == inputs:
        return
    fetch()
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='oldcodecs', dir='/private/tmp') as work:
        os.symlink(SOURCE, os.path.join(work, 'source'))
        with concurrent.futures.ThreadPoolExecutor() as pool:
            slices = list(pool.map(lambda arch: build(arch, work), ARCHS))
        subprocess.run(['lipo', '-create', *slices, '-output', target + '.new'], check=True)
    subprocess.run(['codesign', '--force', '--sign', '-', target + '.new'], check=True, capture_output=True)
    os.replace(target + '.new', target)
    shutil.copy2(os.path.join(SOURCE, 'COPYING.LGPLv2.1'), os.path.join(OUT, 'liboldcodecs-licence.txt'))
    record.note(target, COMMIT, inputs)
    record.save()
    print(os.path.relpath(target, ROOT))


if __name__ == '__main__':
    main()
