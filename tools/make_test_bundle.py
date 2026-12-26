#!/usr/bin/env python3
"""Assemble an app bundle for testing from an original bundle and an executable.

Everything in the original bundle is symlinked except the main executable,
which is replaced by a copy of the given i386 image (for example a Steam game
whose DRM wrapper has been removed). The result runs like the original:
@executable_path, the bundle's resources and frameworks all resolve.

  make_test_bundle.py ORIGINAL.app EXECUTABLE OUTPUT.app
"""
import os
import plistlib
import shutil
import sys


def main(argv):
    if len(argv) != 4:
        sys.exit(__doc__)
    original, executable, output = (os.path.abspath(a) for a in argv[1:])
    with open(os.path.join(original, 'Contents', 'Info.plist'), 'rb') as handle:
        name = plistlib.load(handle)['CFBundleExecutable']
    if os.path.islink(output) or os.path.isfile(output):
        os.unlink(output)
    elif os.path.isdir(output):
        shutil.rmtree(output)
    contents = os.path.join(output, 'Contents')
    os.makedirs(os.path.join(contents, 'MacOS'))
    for entry in os.listdir(os.path.join(original, 'Contents')):
        if entry in ('MacOS', '_CodeSignature', 'CodeResources'):
            continue
        os.symlink(os.path.join(original, 'Contents', entry), os.path.join(contents, entry))
    for entry in os.listdir(os.path.join(original, 'Contents', 'MacOS')):
        if entry == name:
            continue
        os.symlink(os.path.join(original, 'Contents', 'MacOS', entry), os.path.join(contents, 'MacOS', entry))
    shutil.copyfile(executable, os.path.join(contents, 'MacOS', name))
    os.chmod(os.path.join(contents, 'MacOS', name), 0o755)
    print(output)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
