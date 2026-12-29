// sdk: 10.6
// link: $SDK/System/Library/Frameworks/Python.framework/Versions/2.6/Python
/* A program that starts Python the way Civilization IV does and asks for one of the versions after 2.3. */
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>

typedef struct _object { int refs; struct _typeobject *type; } PyObject;
typedef PyObject *(*PyCFunction)(PyObject *, PyObject *);
typedef struct { const char *name; PyCFunction call; int flags; const char *doc; } PyMethodDef;
typedef struct _ts PyThreadState;

extern PyObject *PyExc_ValueError;
extern int PyImport_AppendInittab(char *, void (*)(void)), Py_IsInitialized(void), PyRun_SimpleStringFlags(const char *, void *);
extern int PyArg_ParseTuple(PyObject *, const char *, ...), PyModule_AddObject(PyObject *, char *, PyObject *), PyGILState_Ensure(void);
extern void Py_Initialize(void), Py_Finalize(void), PyErr_SetString(PyObject *, const char *), PyGILState_Release(int);
extern void PyEval_InitThreads(void), PyEval_RestoreThread(PyThreadState *), PySys_SetArgv(int, char **), Py_SetProgramName(char *);
extern PyThreadState *PyEval_SaveThread(void);
extern PyObject *Py_InitModule4(char *, PyMethodDef *, const char *, PyObject *, int), *PyErr_Occurred(void);
extern PyObject *PyImport_AddModule(char *), *PyObject_CallMethod(PyObject *, char *, char *, ...);
extern PyObject *Py_BuildValue(char *, ...), *PyInt_FromLong(long);
extern long PyInt_AsLong(PyObject *);
extern const char *Py_GetVersion(void);

#define VERSIONS "/System/Library/Frameworks/Python.framework/Versions/"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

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

static PyMethodDef methods[] = {{"damage", game_damage, 1, "damage(unit, strength, modifier)"}, {NULL, NULL, 0, NULL}};

static void init_game(void)
{
    PyModule_AddObject(Py_InitModule4("game", methods, "the game", NULL, 1013), "TURNS", PyInt_FromLong(500));
}

static void *worker(void *number)
{
    for (int k = 0; k < 50; ++k) {
        int state = PyGILState_Ensure();
        PyObject *result = PyObject_CallMethod(PyImport_AddModule("__main__"), "listener", "ii", (int)(long)number, k);
        if (result) total += PyInt_AsLong(result);
        PyGILState_Release(state);
    }
    return NULL;
}

static const char library[] =
    "import sys, os, re, string, types, copy, pickle, cPickle, StringIO, cStringIO, io, struct, math, cmath, random, time, datetime\n"
    "import array, itertools, operator, functools, collections, weakref, gc, traceback, warnings, codecs, unicodedata, locale, csv\n"
    "import heapq, bisect, Queue, threading, urllib, urllib2, urlparse, base64, binascii, hashlib, md5, sha, zlib, gzip, bz2, zipfile\n"
    "import tempfile, shutil, glob, optparse, argparse, logging, gettext, socket, select, httplib, xmlrpclib, xml.dom.minidom, json\n"
    "import xml.sax, xml.etree.cElementTree, xml.etree.ElementTree, HTMLParser, textwrap, pprint, calendar, inspect, unittest, plistlib\n"
    "import platform, tarfile, shelve, stat, subprocess, decimal, fractions, contextlib, ConfigParser, site, sysconfig, uuid, ast\n"
    "print 'version', sys.version[:3], sys.platform, os.name, sys.byteorder, sys.maxint, hex(sys.api_version)\n"
    "print 'prefix', sys.prefix\n"
    "print 'library', os.path.basename(os.path.dirname(os.__file__))\n"
    "print 'arguments', sys.argv, 'framework', sysconfig.get_config_var('PYTHONFRAMEWORK')\n"
    "import gestalt; print 'system', platform.mac_ver()[0][:4], hex(gestalt.gestalt('sysv') >> 4)\n"
    "class Unit(object):\n"
    "    def __init__(self, name, moves): self.name, self.moves = name, moves\n"
    "units = sorted([Unit('tank', 3), Unit('scout', 5), Unit('settler', 2)], key=operator.attrgetter('moves'))\n"
    "print [u.name for u in units], [u.name for u in cPickle.loads(cPickle.dumps(units, 2))]\n"
    "print struct.pack('<ihd', 1, 2, 0.5).encode('hex'), struct.unpack('>I', '\\x00\\x01\\x02\\x03'), struct.calcsize('ildqP')\n"
    "print math.sqrt(2), cmath.sqrt(-1), 7 / 2, -7 // 2, 7 % -3, 2 ** 100, 0.1 + 0.2, repr(1e100), 1 / 3.0, repr(0.1), round(2.5)\n"
    "random.seed(4); print [random.randrange(100) for i in range(8)], '%.12f' % random.gauss(0, 1)\n"
    "print time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(1111111111)), datetime.datetime(2005, 10, 25) + datetime.timedelta(days=100)\n"
    "print hashlib.md5('civ').hexdigest(), hashlib.sha1('civ').hexdigest(), hashlib.sha256('civ').hexdigest()[:16], zlib.crc32('civ')\n"
    "print zlib.decompress(zlib.compress('x' * 1000)) == 'x' * 1000, bz2.decompress(bz2.compress('y' * 1000)) == 'y' * 1000\n"
    "print repr(u'\\u20ac\\xe9'.encode('utf-8')), repr('\\x80\\xe9'.decode('cp1252')), unicodedata.name(u'\\xe9'), len(u'\\U00010000')\n"
    "for parser in xml.etree.cElementTree, xml.etree.ElementTree:\n"
    "    document = parser.fromstring('<units><unit id=\"1\">Tank</unit><unit id=\"2\">\\xc3\\xa9</unit></units>')\n"
    "    print [(u.get('id'), u.text) for u in document.findall('unit')]\n"
    "print json.dumps({'turns': [1, 2.5, None, u'\\xe9']}), json.loads('{\"a\": [1, true]}'), '{0:>6.2f}|{1!r}'.format(3.14159, 'x')\n"
    "print collections.namedtuple('Point', 'x y')(1, 2), collections.Counter('abca').most_common(1), {k: k * k for k in range(3)}\n"
    "print decimal.Decimal('0.1') + decimal.Decimal('0.2'), fractions.Fraction(6, 4), io.StringIO(u'one\\ntwo').readlines()\n"
    "folder = tempfile.mkdtemp(); path = os.path.join(folder, 'unit.py')\n"
    "with open(path, 'w') as f: f.write('def name():\\n    return \"from a file\"\\n')\n"
    "sys.path.insert(0, folder); import unit; print unit.name(), sorted(os.listdir(folder))\n"
    "sys.path.pop(0); shutil.rmtree(folder); print os.path.exists(folder)\n"
    "queue, out = Queue.Queue(), []\n"
    "def work():\n"
    "    for item in iter(queue.get, None): out.append(item * item)\n"
    "threads = [threading.Thread(target=work) for i in range(4)]\n"
    "for t in threads: t.start()\n"
    "for i in range(100) + [None] * 4: queue.put(i)\n"
    "for t in threads: t.join()\n"
    "print 'threads', sum(out), len(out)\n"
    "import game\n"
    "print game.TURNS, game.damage('tank', 10, 1.5), game.__doc__\n"
    "try: game.damage('tank', -1, 1)\n"
    "except ValueError as error: print 'refused:', error\n"
    "seen = {}\n"
    "def listener(thread, k):\n"
    "    seen.setdefault(thread, []).append(k)\n"
    "    return thread * k\n"
    "sys.stdout.flush()\n";

int main(void)
{
    static const char *const names[] = {VERSIONS "2.5/Python", VERSIONS "2.6/Python", VERSIONS "2.7/Python", VERSIONS "Current/Python",
        "/System/Library/Frameworks/Python.framework/Python", "/usr/lib/libpython2.6.dylib", "/usr/lib/libpython2.7.dylib", VERSIONS "2.4/Python"};
    char *arguments[] = {"civ", "mod=none"};
    pthread_t threads[4];
    setvbuf(stdout, NULL, _IONBF, 0);
    void *python = dlopen(names[2], RTLD_NOW);
    for (unsigned k = 0; k < sizeof(names) / sizeof(*names); ++k) printf("%d", dlopen(names[k], RTLD_NOW) == python);
    printf("\n");
    Py_SetProgramName("civ");
    printf("append %d initialized %d\n", PyImport_AppendInittab("game", init_game), Py_IsInitialized());
    Py_Initialize();
    printf("initialized %d error %d version %.3s\n", Py_IsInitialized(), PyErr_Occurred() != NULL, Py_GetVersion());
    PySys_SetArgv(2, arguments);
    printf("script %d\n", PyRun_SimpleStringFlags(library, NULL));

    PyEval_InitThreads();
    PyThreadState *state = PyEval_SaveThread();
    for (long k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, worker, (void *)(k + 1));
    for (int k = 0; k < 4; ++k) pthread_join(threads[k], NULL);
    PyEval_RestoreThread(state);
    printf("calls from threads %ld\n", total);
    PyRun_SimpleStringFlags("print [(k, seen[k] == range(50)) for k in seen]", NULL);
    Py_Finalize();
    printf("initialized %d\n", Py_IsInitialized());
    Py_Initialize();
    PyRun_SimpleStringFlags("import re, game\nprint 'again', re.match('a+', 'aab').group(), game.TURNS", NULL);
    Py_Finalize();
    return 0;
}
