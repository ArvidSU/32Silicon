#!/usr/bin/env python3
"""Smoke-test a corpus of 32-bit apps and group the failures.

  harness.py [--jobs N] [--seconds S] [--out DIR] [--env NAME=VALUE ...] APP_OR_LIST...

Each app runs headless and muted under 32Silicon with a scratch HOME, inside a sandbox
that denies network access and every file write outside its scratch folder. An explorer
input script clicks around the screen and presses Return, Space, Escape and the arrow
keys. The run's record (S32_RECORD) and the last rendered frame are kept in OUT/<name>/;
OUT/summary.json and the printed table rank the failure buckets by how many apps they
affect. A list file holds one app path per line, optionally followed by a tab and
tab-separated NAME=VALUE environment settings for that app. An app whose settings include
SteamAppId gets the user's Steam folder linked into its scratch HOME, so Steam's DRM loader
is found, and may connect to localhost, where the Steam client answers the DRM's handshake.
Keep OUT short: some games keep paths under HOME in fixed 260-byte buffers.
"""
import argparse
import concurrent.futures
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNTIME = os.path.join(ROOT, 'build', 'arm64', '32silicon')
KEYS = [36, 49, 53, 123, 124, 125, 126]


def explorer(name, seconds, settle):
    rng = random.Random(name)
    steps, t = [], settle
    while t < seconds - 2:
        if rng.random() < 0.65:
            steps.append(f'{t:.1f}:click:{rng.randint(40, 760)},{rng.randint(40, 560)}')
        else:
            steps.append(f'{t:.1f}:key:{rng.choice(KEYS)}')
        t += rng.uniform(1.2, 2.5)
    return ';'.join(steps)


def sandbox_profile(scratch, steam=False):
    local = '(allow network* (remote ip "localhost:*"))\n' if steam else ''
    return f'''(version 1)
(allow default)
(deny network*)
(allow network* (local unix))
{local}(deny file-write*)
(allow file-write* (subpath "{scratch}") (subpath "/private/var/folders") (subpath "/dev"))
'''


def read_list(items):
    apps = []
    for item in items:
        if os.path.isfile(item) and not item.endswith('.app'):
            for line in open(item):
                line = line.rstrip('\n')
                if not line.strip() or line.startswith('#'):
                    continue
                path, *settings = line.split('\t')
                apps.append((path, dict(e.split('=', 1) for e in settings if '=' in e)))
        else:
            apps.append((item, {}))
    return apps


def slug(path):
    inside = re.search(r'([^/]+\.app[^/]*)/Contents/MacOS/', path)
    base = inside.group(1) if inside else os.path.basename(path.rstrip('/'))
    return re.sub(r'[^A-Za-z0-9]+', '-', base.replace('.app', '')).strip('-')


def run_one(app, extra_env, options):
    name = slug(app)
    out = os.path.join(options.out, name)
    if os.path.exists(out):
        shutil.rmtree(out)
    home = os.path.join(out, 'home')
    frames = os.path.join(out, 'frames')
    os.makedirs(home)
    os.makedirs(frames)
    steam = os.path.expanduser('~/Library/Application Support/Steam')
    if 'SteamAppId' in extra_env and os.path.isdir(steam):
        os.makedirs(os.path.join(home, 'Library', 'Application Support'))
        os.symlink(steam, os.path.join(home, 'Library', 'Application Support', 'Steam'))
    profile = os.path.join(out, 'sandbox.sb')
    with open(profile, 'w') as f:
        f.write(sandbox_profile(os.path.realpath(out), 'SteamAppId' in extra_env))
    record = os.path.join(out, 'record.json')
    env = dict(os.environ, HOME=home, TMPDIR=home + '/', S32_HEADLESS='1', S32_MUTE='1', S32_NO_NETWORK='1',
               S32_RECORD=record, S32_GL_DUMP=os.path.join(frames, 'f'), S32_GL_DUMP_EVERY=str(options.every),
               S32_INPUT_SCRIPT=explorer(name, options.seconds, options.settle), S32_NO_LOG_FILE='1')
    for setting in options.env:
        key, _, value = setting.partition('=')
        env[key] = value
    env.update(extra_env)
    command = ['nice', '-n', '10', 'sandbox-exec', '-f', profile, 'timeout', '-k', '10', str(options.seconds), RUNTIME, app]
    started = time.time()
    with open(os.path.join(out, 'log'), 'w') as log:
        code = subprocess.run(command, env=env, cwd=home, stdout=log, stderr=subprocess.STDOUT).returncode
    result = {'app': app, 'name': name, 'code': code, 'wall': round(time.time() - started, 1)}
    try:
        result['record'] = json.load(open(record))
    except (OSError, ValueError):
        result['record'] = None
    images = sorted(os.listdir(frames))
    result['last_frame'] = os.path.join(frames, images[-1]) if images else None
    for image in images[:-1]:
        os.remove(os.path.join(frames, image))
    shutil.rmtree(home, ignore_errors=True)
    return result


def verdict(result):
    r = result['record']
    if not r:
        return 'no record', None
    if r.get('crash'):
        where = re.sub(r'\+0x[0-9a-f]+', '', r['crash'])
        return 'crash', where
    if r.get('fatal'):
        return 'fatal', re.sub(r'0x[0-9a-f]+', '…', r['fatal'])
    if r.get('exit') not in ('signal', 'running'):
        return 'exited', f"{r.get('exit')} {r.get('status')}"
    if r.get('windows', 0) == 0 and r.get('frames', 0) == 0:
        return 'no window', None
    if r.get('frames', 0) == 0:
        return 'no frames', 'a window but nothing rendered with OpenGL'
    return 'ok', None


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('apps', nargs='+')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--seconds', type=float, default=90)
    parser.add_argument('--settle', type=float, default=20)
    parser.add_argument('--every', type=int, default=120)
    parser.add_argument('--out', default=os.path.join(ROOT, 'build', 'harness'))
    parser.add_argument('--env', action='append', default=[])
    options = parser.parse_args(argv[1:])
    options.out = os.path.realpath(options.out)
    os.makedirs(options.out, exist_ok=True)
    apps = read_list(options.apps)
    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=options.jobs) as pool:
        futures = {pool.submit(run_one, app, env, options): app for app, env in apps}
        for future in concurrent.futures.as_completed(futures):
            result = future.result()
            result['verdict'], result['detail'] = verdict(result)
            results.append(result)
            r = result['record'] or {}
            print(f"{result['verdict']:9} {result['name']:34} first frame {r.get('first_frame', -1):6.1f}s  "
                  f"frames {r.get('frames', 0):6}  missing {len(r.get('missing', {})):3}  {result['detail'] or ''}",
                  flush=True)
    buckets = {}
    for result in results:
        r = result['record'] or {}
        if result['verdict'] != 'ok':
            buckets.setdefault(f"{result['verdict']}: {result['detail'] or ''}".strip(), []).append(result['name'])
        for name in r.get('missing', {}):
            buckets.setdefault(f'unimplemented {name}', []).append(result['name'])
        for alert in r.get('alerts', []):
            buckets.setdefault(f'alert: {alert[:120]}', []).append(result['name'])
    ranked = sorted(buckets.items(), key=lambda item: (-len(item[1]), item[0]))
    ok = sum(1 for r in results if r['verdict'] == 'ok')
    print(f'\n{ok} of {len(results)} apps ran to the time limit and rendered frames\n')
    for bucket, names in ranked[:40]:
        print(f'{len(names):3}  {bucket}  ({", ".join(sorted(names)[:6])}{"…" if len(names) > 6 else ""})')
    with open(os.path.join(options.out, 'summary.json'), 'w') as f:
        json.dump({'results': results, 'buckets': ranked}, f, indent=1)


if __name__ == '__main__':
    main(sys.argv)
