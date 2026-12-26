# Runs in the virtual Mac's desktop session, under its Python 2.7:
#   runner.py serve              start the jobs that ask.py leaves in the queue
#   runner.py run FOLDER         run FOLDER/tests.json, results in FOLDER/results.json
import base64, fcntl, json, os, shutil, signal, subprocess, sys, tempfile, threading, time

HOME = '/Users/' + os.environ['USER']
QUEUE = HOME + '/s32-queue'
WORKERS, LIMIT, WAIT = 4, 30, '3'


def serve():
    lock = open(QUEUE + '/lock', 'w')
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except IOError:
        return
    jobs = []
    while True:
        for name in sorted(os.listdir(QUEUE)):
            if name.endswith('.job'):
                folder = open(QUEUE + '/' + name).read().strip()
                os.remove(QUEUE + '/' + name)
                jobs.append(subprocess.Popen([sys.executable, folder + '/runner.py', 'run', folder],
                                             stdout=open(folder + '/log', 'w'), stderr=subprocess.STDOUT))
        jobs = [j for j in jobs if j.poll() is None]
        time.sleep(0.2)


def run(folder, test):
    home = tempfile.mkdtemp(prefix='s32-test-home-')
    path = os.path.join(folder, test['path'])
    env = dict(os.environ, TMPDIR=home + '/', HOME=home, CFFIXED_USER_HOME=home, S32_MUTE='1', S32_SKIP_WAITS=WAIT)
    if test['front']:
        env['S32_FRONT'] = '1'
    env.update(test['env'])
    for d in ('Preferences', 'Caches', 'Application Support', 'Keychains'):
        os.makedirs(home + '/Library/' + d)
    out, err = open(home + '/.out', 'w+b'), open(home + '/.err', 'w+b')
    result, start = {}, time.time()
    p = subprocess.Popen([path], stdin=open(os.devnull), stdout=out, stderr=err, cwd=os.path.dirname(path), env=env, preexec_fn=os.setsid)
    while p.poll() is None and time.time() - start < LIMIT:
        time.sleep(0.02)
    if p.poll() is None:
        result['timeout'] = True
        os.killpg(p.pid, signal.SIGKILL)
    result['exit'] = p.wait()
    result['secs'] = round(time.time() - start, 2)
    for key, f in (('out', out), ('err', err)):
        f.seek(0)
        result[key] = base64.b64encode(f.read()[:4000000].replace(home, '~').replace(HOME, '/Users/someone').replace('(' + os.environ['USER'] + '|', '(someone|'))
    shutil.rmtree(home, True)
    return result


def work(folder):
    tests = json.load(open(folder + '/tests.json'))
    guard, results = threading.Lock(), {}

    def worker(queue, front):
        while True:
            with guard:
                if not queue:
                    return
                test = queue.pop(0)
            screen = open(QUEUE + '/screen', 'w')
            if front:
                fcntl.flock(screen, fcntl.LOCK_EX)
            try:
                result = run(folder, test)
            finally:
                screen.close()
            with guard:
                results[test['name']] = result

    groups = [([t for t in tests if t['front']], 1), ([t for t in tests if not t['front']], WORKERS)]
    threads = [threading.Thread(target=worker, args=(q, n == 1)) for q, n in groups for _ in range(n)]
    [t.start() for t in threads]
    [t.join() for t in threads]
    json.dump(results, open(folder + '/results.new', 'w'))
    os.rename(folder + '/results.new', folder + '/results.json')


if sys.argv[1] == 'serve':
    serve()
else:
    work(sys.argv[2])
