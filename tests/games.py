#!/usr/bin/env python3
"""Boot each game bundle in build/games and report where it stops.

Runs with HOME pointed at a scratch directory so a run cannot touch the real
user's saves, and reports the first unimplemented function or crash for each
game, plus how many guest instructions/bridge calls it got through.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAMES = os.path.join(ROOT, 'build', 'games')
BACKENDS = {
    'arm64': [os.path.join(ROOT, 'build', 'arm64', '32silicon')],
    'compat32': ['arch', '-x86_64', os.path.join(ROOT, 'build', 'x86_64', '32silicon'), '--cpu=compat32'],
}


def summarize(stderr):
    for line in stderr.splitlines():
        if 'unimplemented function' in line:
            return re.sub(r'^32silicon: error: unimplemented function ', 'missing ', line)
        if 'guest crash' in line or 'fatal' in line or 'abort' in line or 'terminate' in line:
            lines = stderr.splitlines()
            index = lines.index(line)
            return ' | '.join(l.strip() for l in lines[index:index + 3])
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('games', nargs='*')
    parser.add_argument('--backend', default='arm64', choices=sorted(BACKENDS))
    parser.add_argument('--timeout', type=float, default=60)
    parser.add_argument('-v', '--verbose', action='store_true')
    options = parser.parse_args()
    home = tempfile.mkdtemp(prefix='s32-home-')
    env = dict(os.environ, HOME=home, S32_HEADLESS='1', S32_MUTE='1', S32_NO_NETWORK='1', TMPDIR=home + '/')
    for name in sorted(os.listdir(GAMES)):
        if not name.endswith('.app') or (options.games and not any(g in name for g in options.games)):
            continue
        bundle = os.path.join(GAMES, name)
        start = time.time()
        try:
            result = subprocess.run(BACKENDS[options.backend] + [bundle], capture_output=True, text=True,
                                    timeout=options.timeout, env=env, cwd=home)
            stderr, code = result.stderr, result.returncode
        except subprocess.TimeoutExpired as error:
            stderr = error.stderr.decode(errors='replace') if error.stderr else ''
            code = 'timeout'
        elapsed = time.time() - start
        status = summarize(stderr) or 'exit %s' % code
        print('%-22s %5.1fs  %s' % (name[:-4], elapsed, status[:200]))
        if options.verbose:
            print('\n'.join('    ' + l for l in stderr.splitlines()[-25:]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
