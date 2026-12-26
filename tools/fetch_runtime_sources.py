#!/usr/bin/env python3
"""Fetch the open-source projects that make up the guest C++ runtime: Apple's and LLVM's.

They are built for i386 by tools/build_runtime.py and loaded as guest code in
place of the system's libstdc++, libc++, libc++abi and libgcc_s/libunwind. The sources
are not part of this repository (each keeps its own licence); they are cloned
into vendor/ at fixed tags.
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(ROOT, 'vendor')
APPLE = 'https://github.com/apple-oss-distributions/%s.git'
PROJECTS = [
    ('libstdcxx', APPLE % 'libstdcxx', 'libstdcxx-104.1', None),
    ('libunwind', APPLE % 'libunwind', 'libunwind-35.4', None),
    ('llvm', 'https://github.com/llvm/llvm-project.git', 'llvmorg-8.0.1', ['libcxx', 'libcxxabi']),
]


def main():
    os.makedirs(VENDOR, exist_ok=True)
    for name, url, tag, folders in PROJECTS:
        target = os.path.join(VENDOR, name)
        if os.path.isdir(os.path.join(target, '.git')):
            continue
        print('fetching %s (%s)' % (name, tag))
        part = ['--filter=blob:none', '--sparse'] if folders else []
        subprocess.run(['git', 'clone', '-q', '-c', 'advice.detachedHead=false', '--depth', '1'] + part +
                       ['--branch', tag, url, target], check=True)
        if folders:
            subprocess.run(['git', '-C', target, 'sparse-checkout', 'set'] + folders, check=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
