#!/usr/bin/env python3
"""Fetch glslang and SPIRV-Cross, which translate guest GLSL to Metal for src/mgl.

They are not part of this repository (each keeps its own licence); they are
cloned into vendor/ at a fixed tag, and the two headers glslang's own build
would generate are written next to them.
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(ROOT, 'vendor')
TAG = 'vulkan-sdk-1.4.357.0'
PROJECTS = ['glslang', 'SPIRV-Cross']


def main():
    os.makedirs(VENDOR, exist_ok=True)
    for name in PROJECTS:
        target = os.path.join(VENDOR, name)
        if os.path.isdir(os.path.join(target, '.git')):
            continue
        print('fetching %s (%s)' % (name, TAG))
        subprocess.run(['git', 'clone', '-q', '-c', 'advice.detachedHead=false', '--depth', '1', '--branch', TAG,
                        'https://github.com/KhronosGroup/%s.git' % name, target], check=True)
    glslang = os.path.join(VENDOR, 'glslang')
    generated = os.path.join(VENDOR, 'glslang-generated', 'glslang')
    os.makedirs(generated, exist_ok=True)
    info = os.path.join(generated, 'build_info.h')
    if not os.path.exists(info):
        subprocess.run([sys.executable, '-I', os.path.join(glslang, 'build_info.py'), glslang, '-i',
                        os.path.join(glslang, 'build_info.h.tmpl'), '-o', info], check=True)
    intrinsics = os.path.join(generated, 'glsl_intrinsic_header.h')
    if not os.path.exists(intrinsics):
        subprocess.run([sys.executable, '-I', os.path.join(glslang, 'gen_extension_headers.py'), '-i',
                        os.path.join(glslang, 'glslang', 'ExtensionHeaders'), '-o', intrinsics], check=True)


if __name__ == '__main__':
    main()
