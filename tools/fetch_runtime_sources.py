#!/usr/bin/env python3
"""Fetch the open-source Apple projects that make up the guest C++ runtime.

They are built for i386 by tools/build_runtime.py and loaded as guest code in
place of the system's libstdc++, libc++abi and libgcc_s/libunwind. The sources
are not part of this repository (each keeps its own licence); they are cloned
into vendor/ at fixed tags.
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(ROOT, 'vendor')
PROJECTS = [
    ('libstdcxx', 'libstdcxx-104.1'),
    ('libcppabi', 'libcppabi-26'),
    ('libunwind', 'libunwind-35.4'),
]


def main():
    os.makedirs(VENDOR, exist_ok=True)
    for name, tag in PROJECTS:
        target = os.path.join(VENDOR, name)
        if os.path.isdir(os.path.join(target, '.git')):
            continue
        url = 'https://github.com/apple-oss-distributions/%s.git' % name
        print('fetching %s (%s)' % (name, tag))
        subprocess.run(['git', 'clone', '-q', '-c', 'advice.detachedHead=false', '--depth', '1',
                        '--branch', tag, url, target], check=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
