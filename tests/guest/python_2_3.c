// sdk: 10.6
// link: $SDK/System/Library/Frameworks/Python.framework/Versions/2.3/Python
/* A game with Python 2.3 inside: its own modules, scripts that use the standard library, calls both ways, threads. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>

typedef struct _object { int refs; struct _typeobject *type; } PyObject;
typedef PyObject *(*PyCFunction)(PyObject *, PyObject *);
typedef struct { const char *name; PyCFunction call; int flags; const char *doc; } PyMethodDef;
typedef struct _ts PyThreadState;

extern PyObject _Py_NoneStruct, *PyExc_ValueError, *PyExc_ImportError;
extern int PyImport_AppendInittab(char *, void (*)(void)), Py_IsInitialized(void), PyRun_SimpleString(const char *);
extern int PyArg_ParseTuple(PyObject *, const char *, ...), PyModule_AddObject(PyObject *, char *, PyObject *);
extern int PyErr_ExceptionMatches(PyObject *), PyGILState_Ensure(void), PyDict_SetItemString(PyObject *, const char *, PyObject *);
extern void Py_Initialize(void), Py_Finalize(void), PyErr_Clear(void), PyErr_SetString(PyObject *, const char *), PyErr_Fetch(PyObject **, PyObject **, PyObject **);
extern void PyEval_InitThreads(void), PyEval_RestoreThread(PyThreadState *), PyGILState_Release(int), PySys_SetArgv(int, char **);
extern void Py_SetProgramName(char *), Py_EndInterpreter(PyThreadState *);
extern PyThreadState *PyEval_SaveThread(void), *Py_NewInterpreter(void), *PyThreadState_Swap(PyThreadState *);
extern PyObject *Py_InitModule4(char *, PyMethodDef *, const char *, PyObject *, int), *PyErr_Occurred(void);
extern PyObject *PyImport_ImportModule(char *), *PyImport_AddModule(char *), *PyModule_GetDict(PyObject *);
extern PyObject *PyObject_GetAttrString(PyObject *, char *), *PyObject_CallFunction(PyObject *, char *, ...);
extern PyObject *PyObject_CallMethod(PyObject *, char *, char *, ...), *PyRun_String(const char *, int, PyObject *, PyObject *);
extern PyObject *Py_BuildValue(char *, ...), *PyInt_FromLong(long), *PyFloat_FromDouble(double), *PyObject_Str(PyObject *);
extern long PyInt_AsLong(PyObject *);
extern double PyFloat_AsDouble(PyObject *);
extern char *PyString_AsString(PyObject *);
extern const char *Py_GetVersion(void);

static PyObject *listener;
static long total;

static PyObject *game_damage(PyObject *self, PyObject *args)
{
    int strength;
    double modifier;
    const char *unit;
    (void)self;
    if (!PyArg_ParseTuple(args, "sid", &unit, &strength, &modifier)) return NULL;
    if (strength < 0) {
        PyErr_SetString(PyExc_ValueError, "negative strength");
        return NULL;
    }
    return Py_BuildValue("(sd)", unit, strength * modifier);
}

static PyObject *game_listen(PyObject *self, PyObject *args)
{
    (void)self;
    if (!PyArg_ParseTuple(args, "O", &listener)) return NULL;
    ++listener->refs;
    ++_Py_NoneStruct.refs;
    return &_Py_NoneStruct;
}

static PyMethodDef methods[] = {
    {"damage", game_damage, 1, "damage(unit, strength, modifier)"},
    {"listen", game_listen, 1, NULL},
    {NULL, NULL, 0, NULL},
};

static void init_game(void)
{
    PyObject *module = Py_InitModule4("game", methods, "the game", NULL, 1012);
    PyModule_AddObject(module, "TURNS", PyInt_FromLong(500));
}

static void *worker(void *number)
{
    for (int k = 0; k < 50; ++k) {
        int state = PyGILState_Ensure();
        PyObject *result = PyObject_CallFunction(listener, "ii", (int)(long)number, k);
        if (result) total += PyInt_AsLong(result);
        PyGILState_Release(state);
    }
    return NULL;
}

static void failure(const char *what)
{
    PyObject *type, *value, *trace;
    printf("%s: value error %d import error %d", what, PyErr_ExceptionMatches(PyExc_ValueError), PyErr_ExceptionMatches(PyExc_ImportError));
    PyErr_Fetch(&type, &value, &trace);
    printf(", %s\n", PyString_AsString(PyObject_Str(value)));
}

static const char library[] =
    "import sys, os, re, string, types, copy, pickle, cPickle, StringIO, cStringIO, struct, math, cmath, random, time, datetime\n"
    "import array, itertools, operator, weakref, gc, traceback, warnings, codecs, unicodedata, locale, ConfigParser, csv, sets\n"
    "import heapq, bisect, Queue, threading, thread, urllib, urlparse, base64, binascii, md5, sha, zlib, gzip, bz2, zipfile, tempfile\n"
    "import shutil, glob, fnmatch, getopt, optparse, logging, email, gettext, socket, select, httplib, xmlrpclib, xml.dom.minidom\n"
    "import xml.sax, htmllib, HTMLParser, textwrap, pprint, calendar, inspect, unittest, plistlib, platform, tarfile, shelve, stat\n"
    "print 'version', sys.version[:5], sys.platform, os.name, sys.byteorder\n"
    "print 'prefix', sys.prefix\n"
    "print 'library', os.path.basename(os.path.dirname(os.__file__))\n"
    "print 'arguments', sys.argv\n"
    "import gestalt; print 'system', platform.mac_ver()[0][:4], hex(gestalt.gestalt('sysv') >> 4)\n"
    "print re.sub(r'(\\w+) (\\w+)', r'\\2 \\1', 'hello world'), string.join(['a', 'b'], '+')\n"
    "class Unit:\n"
    "    def __init__(self, name, moves): self.name, self.moves = name, moves\n"
    "    def __cmp__(self, other): return cmp(self.moves, other.moves)\n"
    "units = [Unit('tank', 3), Unit('scout', 5), Unit('settler', 2)]\n"
    "units.sort()\n"
    "print [u.name for u in units], [u.name for u in cPickle.loads(cPickle.dumps(units, 2))], len(pickle.dumps(units))\n"
    "print struct.pack('<ihd', 1, 2, 0.5).encode('hex'), struct.unpack('>I', '\\x00\\x01\\x02\\x03'), struct.calcsize('ildqP')\n"
    "print math.sqrt(2), cmath.sqrt(-1), 7 / 2, -7 // 2, 7 % -3, 2 ** 100, 0.1 + 0.2, repr(1e100), 1 / 3.0, int('ff', 16)\n"
    "random.seed(4); print [random.randrange(100) for i in range(8)], '%.12f' % random.gauss(0, 1)\n"
    "print time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(1111111111)), datetime.datetime(2005, 10, 25) + datetime.timedelta(days=100)\n"
    "print md5.new('civ').hexdigest(), sha.new('civ').hexdigest(), '%08x' % (zlib.crc32('civ') & 0xffffffffL)\n"
    "print zlib.decompress(zlib.compress('x' * 1000)) == 'x' * 1000, bz2.decompress(bz2.compress('y' * 1000)) == 'y' * 1000\n"
    "print repr(u'\\u20ac\\xe9'.encode('utf-8')), repr('\\x80\\xe9'.decode('cp1252')), unicodedata.name(u'\\xe9'), len(u'\\U00010000')\n"
    "document = xml.dom.minidom.parseString('<units><unit id=\"1\">Tank</unit><unit id=\"2\">\\xc3\\xa9</unit></units>')\n"
    "print [(u.getAttribute('id'), u.firstChild.data) for u in document.getElementsByTagName('unit')]\n"
    "config = ConfigParser.ConfigParser(); config.readfp(StringIO.StringIO('[game]\\nturns = 500\\n')); print config.getint('game', 'turns')\n"
    "print list(csv.reader(['a,\"b,c\",d'])), sets.Set([1, 2, 2, 3]), list(itertools.islice(itertools.count(5), 3)), array.array('h', [1, -2])\n"
    "print urllib.quote('a b&c'), urlparse.urlparse('http://a.b/c;d?e#f'), base64.encodestring('32Silicon').strip()\n"
    "folder = tempfile.mkdtemp(); path = os.path.join(folder, 'unit.py')\n"
    "open(path, 'w').write('def name():\\n    return \"from a file\"\\n')\n"
    "sys.path.insert(0, folder); import unit; print unit.name(), os.listdir(folder)\n"
    "store = shelve.open(os.path.join(folder, 'save')); store['turn'] = [1, 2]; store.close(); print shelve.open(os.path.join(folder, 'save'))['turn']\n"
    "sys.path.pop(0); shutil.rmtree(folder); print os.path.exists(folder)\n"
    "queue, out = Queue.Queue(), []\n"
    "def work():\n"
    "    while 1:\n"
    "        item = queue.get()\n"
    "        if item is None: return\n"
    "        out.append(item * item)\n"
    "threads = [threading.Thread(target=work) for i in range(4)]\n"
    "for t in threads: t.start()\n"
    "for i in range(100) + [None] * 4: queue.put(i)\n"
    "for t in threads: t.join()\n"
    "print 'threads', sum(out), len(out)\n"
    "def deep(n): return deep(n + 1)\n"
    "try: deep(0)\n"
    "except RuntimeError, error: print error\n"
    "import game\n"
    "print game.TURNS, game.damage('tank', 10, 1.5), game.__doc__\n"
    "try: game.damage('tank', -1, 1)\n"
    "except ValueError, error: print 'refused:', error\n"
    "seen = {}\n"
    "def listener(thread, k):\n"
    "    seen.setdefault(thread, []).append(k)\n"
    "    return thread * k\n"
    "game.listen(listener)\n"
    "sys.stdout.flush()\n";

int main(void)
{
    char *arguments[] = {"civ", "mod=none"};
    pthread_t threads[4];
    setvbuf(stdout, NULL, _IONBF, 0);
    Py_SetProgramName("civ");
    printf("append %d initialized %d\n", PyImport_AppendInittab("game", init_game), Py_IsInitialized());
    Py_Initialize();
    printf("initialized %d error %d version %.5s\n", Py_IsInitialized(), PyErr_Occurred() != NULL, Py_GetVersion());
    PySys_SetArgv(2, arguments);
    printf("script %d\n", PyRun_SimpleString(library));

    PyEval_InitThreads();
    PyThreadState *state = PyEval_SaveThread();
    for (long k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, worker, (void *)(k + 1));
    for (int k = 0; k < 4; ++k) pthread_join(threads[k], NULL);
    PyEval_RestoreThread(state);
    printf("calls from threads %ld\n", total);
    PyRun_SimpleString("print [(k, seen[k] == range(50)) for k in seen]");

    PyObject *globals = PyModule_GetDict(PyImport_AddModule("__main__"));
    PyObject *text = PyImport_ImportModule("string");
    PyObject *upper = PyObject_CallMethod(text, "upper", "s", "called from c");
    printf("%s\n", PyString_AsString(upper));
    PyDict_SetItemString(globals, "speed", PyFloat_FromDouble(2.5));
    printf("%.3f\n", PyFloat_AsDouble(PyRun_String("speed * len(units)", 258, globals, globals)));
    PyObject *missing = PyImport_ImportModule("no_such_module");
    printf("missing %d\n", missing == NULL);
    failure("import");
    PyRun_String("int('x')", 258, globals, globals);
    failure("value");

    PyThreadState *main_state = PyThreadState_Swap(NULL);
    PyThreadState_Swap(main_state);
    PyThreadState *second = Py_NewInterpreter();
    printf("second interpreter %d: %d\n", second != NULL, PyRun_SimpleString("import game, sys; print game.TURNS, 'units' in dir()"));
    Py_EndInterpreter(second);
    PyThreadState_Swap(main_state);

    Py_Finalize();
    printf("initialized %d\n", Py_IsInitialized());
    Py_Initialize();
    PyRun_SimpleString("import re, game\nprint 'again', re.match('a+', 'aab').group(), game.TURNS");
    Py_Finalize();
    return 0;
}
