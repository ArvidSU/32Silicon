#!/usr/bin/env python3
"""Measure 32Silicon's performance and compare runs.

  bench.py run [--games [LIST]] [--seconds S] [--window S] [--repeat N] [--game-repeat N] [--out FILE]
  bench.py compare BEFORE.json AFTER.json [--chart FILE.png]

`run` builds tests/bench/*.c and *.m into build/bench/ the way tests/build_guest.py builds
the guest tests and runs each under build/arm64/32silicon, headless and muted with a scratch
HOME. A plain benchmark is scored by the process's CPU time; one that prints `NAME: X ns/call`
lines is scored per line. The lowest of --repeat runs is kept.

Each game of --games (a tools/harness.py list; tests/bench/games.txt when no list is named,
with paths relative to the repository) then runs alone for --seconds, --game-repeat times, with
no input unless its settings give an S32_INPUT_SCRIPT. The run record's one-second timeline
gives the in-play scores over the last --window seconds: frames per second, host CPU and host
instructions per frame and the share of that CPU time spent on performance cores, plus the time
at which the game first reached 90% of that frame rate (full speed). Instructions per frame do
not depend on which kind of core macOS picked, so the run with the fewest is kept, with its
totals over the whole run, its time and CPU time to the first frame and its memory use (physical footprint and resident size at the
first frame and 30 s after launch). BENCH_PLAY=0 in a game's settings drops the in-play scores
of a game that only redraws what changes. Host CPU per frame is the main game score: lower is
faster, and it still means something for games that cap their own frame rate.

`compare` prints the change of every score and can draw it as a bar chart.
"""
import argparse
import datetime
import json
import os
import re
import resource
import subprocess
import sys
import types

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tests'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import build_guest  # noqa: E402
import harness  # noqa: E402

BENCH = os.path.join(ROOT, 'tests', 'bench')
OUT = os.path.join(ROOT, 'build', 'bench')
RUNTIME = os.path.join(ROOT, 'build', 'arm64', '32silicon')
LINE = re.compile(r'^(.+): ([0-9.]+) ns/call$')
SCALE = {'cpubench': '8', 'fpbench': '16', 'intbench': '4', 'bridgebench': '2', 'objcbench': '2', 'simdbench': '32',
         'eventbench': '20', 'callbench': '2', 'ftzbench': '16', 'simdftzbench': '32'}


def build():
    programs = {}
    for name in sorted(os.listdir(BENCH)):
        base, ext = os.path.splitext(name)
        if ext not in ('.c', '.m'):
            continue
        objects = build_guest.compile_sources([os.path.join(BENCH, name)], os.path.join(OUT, 'obj', base), [])
        output = os.path.join(OUT, base)
        build_guest.link(objects, output, 'classic')
        programs[base] = output
    return programs


def timed(command, env):
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=env, cwd=OUT, text=True)
    output = process.stdout.read()
    _, status, usage = os.wait4(process.pid, 0)
    if status:
        sys.exit(f'bench: {" ".join(command)} failed ({status})')
    return usage.ru_utime + usage.ru_stime, output


def micro(programs, repeat):
    home = os.path.join('/tmp', 's32bench-home')
    os.makedirs(home, exist_ok=True)
    env = dict(os.environ, HOME=home, TMPDIR=home + '/', S32_HEADLESS='1', S32_MUTE='1', S32_NO_LOG_FILE='1')
    scores = {}
    for name, path in programs.items():
        best = {}
        for _ in range(repeat):
            cpu, output = timed([RUNTIME, path] + ([SCALE[name]] if name in SCALE else []), env)
            lines = {m.group(1): float(m.group(2)) for m in map(LINE.match, output.splitlines()) if m}
            values = {f'{name} {k} (ns/call)': v for k, v in lines.items()} if lines else {f'{name} (CPU s)': cpu}
            for key, value in values.items():
                best[key] = min(best.get(key, value), value)
        for key, value in best.items():
            scores[key] = round(value, 4)
            print(f'{key:60} {value:10.4f}', flush=True)
    return scores


def play_scores(timeline, seconds, window):
    points = [p for p in timeline if p[0] <= seconds + 0.5]
    start = next((p for p in points if p[0] >= seconds - window), None)
    if not start or points[-1][0] - start[0] < window / 2 or points[-1][1] <= start[1]:
        return {}
    end = points[-1]
    fps = (end[1] - start[1]) / (end[0] - start[0])
    scores = {'play fps': round(fps, 2), 'play cpu ms/frame': round((end[2] - start[2]) * 1000 / (end[1] - start[1]), 3)}
    if len(start) >= 5 and len(end) >= 5:
        scores['play Minstr/frame'] = round((end[3] - start[3]) / (end[1] - start[1]), 3)
        if end[2] > start[2]:
            scores['play p-core share'] = round((end[4] - start[4]) / (end[2] - start[2]), 2)
    for a, b in zip(points, points[2:]):
        if (b[1] - a[1]) / (b[0] - a[0]) >= 0.9 * fps:
            scores['full speed s'] = round(a[0], 1)
            break
    return scores


def games(listing, seconds, repeat, window):
    out = os.path.join('/tmp', 's32bench-games')
    options = types.SimpleNamespace(seconds=seconds, settle=20, every=100000, env=[], out=out)
    scores = {}
    for app, extra in harness.read_list([listing]):
        app = os.path.join(ROOT, app)
        play = extra.pop('BENCH_PLAY', '1') != '0'
        extra.setdefault('S32_INPUT_SCRIPT', '')
        best = None
        for _ in range(repeat):
            before = resource.getrusage(resource.RUSAGE_CHILDREN)
            result = harness.run_one(app, extra, options)
            after = resource.getrusage(resource.RUSAGE_CHILDREN)
            record = result['record'] or {}
            cpu = record.get('cpu', (after.ru_utime - before.ru_utime) + (after.ru_stime - before.ru_stime))
            frames, first = record.get('frames', 0), record.get('first_frame', -1)
            duration = record.get('duration', seconds)
            if frames <= 0 or first < 0:
                print(f'{result["name"]:20} no frames', flush=True)
                continue
            score = {'cpu ms/frame': round(cpu * 1000 / frames, 3), 'fps': round(frames / max(duration - first, 1e-3), 2),
                     'first frame s': round(first, 2), 'frames': frames, 'cpu s': round(cpu, 2)}
            if play:
                score.update(play_scores(record.get('timeline', []), seconds, window))
            if record.get('first_frame_cpu', -1) >= 0:
                score['first frame cpu s'] = round(record['first_frame_cpu'], 3)
            for key, name in (('first_frame_memory', 'first frame'), ('memory_30s', '30 s')):
                if key in record:
                    score[f'{name} footprint MB'] = record[key]['footprint_mb']
                    score[f'{name} rss MB'] = record[key]['rss_mb']
            if record.get('peak_footprint_mb', -1) >= 0:
                score['peak footprint MB'] = record['peak_footprint_mb']
            key = 'play Minstr/frame' if 'play Minstr/frame' in score else 'play cpu ms/frame' if 'play cpu ms/frame' in score else 'cpu ms/frame'
            if best is None or score.get(key, score['cpu ms/frame']) < best.get(key, best['cpu ms/frame']):
                best = score
        if best:
            scores[harness.slug(app)] = best
            print(f'{harness.slug(app):20} ' + '  '.join(f'{k} {v}' for k, v in best.items()), flush=True)
    return scores


def run(options):
    programs = build()
    commit = subprocess.run(['git', 'rev-parse', '--short', 'HEAD'], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    report = {'commit': commit, 'date': datetime.datetime.now().isoformat(timespec='seconds'),
              'micro': micro(programs, options.repeat)}
    if options.games:
        report['games'] = games(options.games, options.seconds, options.game_repeat, options.window)
    with open(options.out, 'w') as handle:
        json.dump(report, handle, indent=1)
    print(f'wrote {options.out}')


def flatten(report):
    values = dict(report.get('micro', {}))
    for game, score in report.get('games', {}).items():
        values[f'{game} (cpu ms/frame)'] = score['cpu ms/frame']
        values[f'{game} (first frame s)'] = score['first frame s']
        for key in ('play cpu ms/frame', 'play Minstr/frame', 'full speed s', 'first frame cpu s', 'first frame footprint MB', '30 s footprint MB'):
            if key in score:
                values[f'{game} ({key})'] = score[key]
    return values


def compare(options):
    before, after = (json.load(open(path)) for path in (options.before, options.after))
    a, b = flatten(before), flatten(after)
    rows = []
    for key in a:
        if key in b and a[key] > 0:
            rows.append((key, a[key], b[key], a[key] / b[key] if b[key] > 0 else float('inf')))
    for key, old, new, speedup in rows:
        print(f'{key:60} {old:10.3f} -> {new:10.3f}   x{speedup:.2f}')
    if options.chart:
        chart(rows, before.get('commit', 'before'), after.get('commit', 'after'), options.chart)


def chart(rows, before, after, path):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    rows = [r for r in rows if r[3] != float('inf')]
    labels = [r[0] for r in rows]
    speedups = [r[3] for r in rows]
    fig, ax = plt.subplots(figsize=(10, 0.32 * len(rows) + 1.5))
    ax.barh(range(len(rows)), speedups, color=['#2f7ed8' if s >= 1 else '#d8572f' for s in speedups])
    ax.axvline(1.0, color='#555555', linewidth=0.8)
    ax.set_yticks(range(len(rows)))
    ax.set_yticklabels(labels, fontsize=8)
    ax.invert_yaxis()
    ax.set_xlabel(f'speed-up, {before} to {after} (higher is better)')
    for i, s in enumerate(speedups):
        ax.text(s, i, f' x{s:.2f}', va='center', fontsize=7)
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    print(f'wrote {path}')


def main(argv):
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest='command', required=True)
    r = sub.add_parser('run')
    r.add_argument('--games', nargs='?', const=os.path.join(BENCH, 'games.txt'))
    r.add_argument('--seconds', type=float, default=40)
    r.add_argument('--window', type=float, default=15)
    r.add_argument('--repeat', type=int, default=3)
    r.add_argument('--game-repeat', type=int, default=1)
    r.add_argument('--out', default=os.path.join(OUT, 'results.json'))
    c = sub.add_parser('compare')
    c.add_argument('before')
    c.add_argument('after')
    c.add_argument('--chart')
    options = parser.parse_args(argv[1:])
    (run if options.command == 'run' else compare)(options)


if __name__ == '__main__':
    main(sys.argv)
