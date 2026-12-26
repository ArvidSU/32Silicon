/* Python's built-in modules. The ones a Mac keeps in lib-dynload are here too, so that there is one library. */
#include "Python.h"

#define MODULES(M) \
    M(thread) M(signal) M(posix) M(errno) M(_sre) M(_codecs) M(zipimport) M(_symtable) M(xxsubtype) \
    M(_weakref) M(array) M(cmath) M(math) M(strop) M(time) M(datetime) M(itertools) M(_random) M(struct) \
    M(operator) M(_csv) M(fcntl) M(pwd) M(grp) M(select) M(mmap) M(md5) M(sha) M(cPickle) M(cStringIO) \
    M(binascii) M(unicodedata) M(_locale) M(xreadlines) M(zlib) M(bz2) M(_socket) M(parser) M(regex) M(pcre) \
    M(syslog) M(termios) M(resource) M(crypt) M(audioop) M(imageop) M(rgbimg) M(_hotshot) \
    M(rotor) M(pyexpat) M(dl) M(gestalt) M(MacOS)

#define DECLARE(name) extern void init##name(void);
#define ENTRY(name) {#name, init##name},

MODULES(DECLARE)
extern void PyMarshal_Init(void);
extern void initimp(void);
extern void initgc(void);

struct _inittab _PyImport_Inittab[] = {
    MODULES(ENTRY)
    {"marshal", PyMarshal_Init},
    {"imp", initimp},
    {"gc", initgc},
    {"__main__", NULL},
    {"__builtin__", NULL},
    {"sys", NULL},
    {"exceptions", NULL},
    {0, 0}
};
