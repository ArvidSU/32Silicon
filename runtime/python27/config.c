/* Python 2.7's built-in modules. The ones a Mac keeps in lib-dynload are here too, so that there is one library. */
#include "Python.h"

#define MODULES(M) \
    M(thread) M(signal) M(posix) M(errno) M(_sre) M(_codecs) M(zipimport) M(_symtable) M(xxsubtype) \
    M(_weakref) M(array) M(cmath) M(math) M(strop) M(time) M(datetime) M(itertools) M(future_builtins) \
    M(_random) M(_collections) M(_bisect) M(_heapq) M(operator) M(_functools) M(_json) M(_io) M(_struct) \
    M(_csv) M(fcntl) M(pwd) M(grp) M(select) M(mmap) M(_md5) M(_sha) M(_sha256) M(_sha512) M(cPickle) \
    M(cStringIO) M(binascii) M(unicodedata) M(_locale) M(zlib) M(bz2) M(_socket) M(parser) M(syslog) \
    M(termios) M(resource) M(crypt) M(audioop) M(imageop) M(_hotshot) M(_lsprof) M(pyexpat) M(_elementtree) \
    M(dl) M(gestalt) M(MacOS) M(_scproxy)

#define DECLARE(name) extern void init##name(void);
#define ENTRY(name) {#name, init##name},

MODULES(DECLARE)
extern void PyMarshal_Init(void);
extern void initimp(void);
extern void initgc(void);
extern void init_ast(void);
extern void _PyWarnings_Init(void);

struct _inittab _PyImport_Inittab[] = {
    MODULES(ENTRY)
    {"marshal", PyMarshal_Init},
    {"imp", initimp},
    {"_ast", init_ast},
    {"gc", initgc},
    {"_warnings", _PyWarnings_Init},
    {"__main__", NULL},
    {"__builtin__", NULL},
    {"sys", NULL},
    {"exceptions", NULL},
    {0, 0}
};
