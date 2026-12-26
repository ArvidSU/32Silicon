/* Python 2.3 opened by path. A later version must not get it. */
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#define VERSIONS "/System/Library/Frameworks/Python.framework/Versions/"

int main(void)
{
    void *python = dlopen(VERSIONS "2.3/Python", RTLD_NOW);
    printf("2.3 %d, libpython2.3 %d\n", python != NULL, python == dlopen("/usr/lib/libpython2.3.dylib", RTLD_NOW));
    printf("image %d\n", NSAddImage(VERSIONS "2.3/Python", NSADDIMAGE_OPTION_RETURN_ON_ERROR) != NULL);
    if (!python) return 1;
    const char *(*version)(void) = (const char *(*)(void))dlsym(python, "Py_GetVersion");
    void (*start)(void) = (void (*)(void))dlsym(python, "Py_Initialize");
    int (*run)(const char *) = (int (*)(const char *))dlsym(python, "PyRun_SimpleString");
    printf("version %.5s\n", version());
    fflush(stdout);
    start();
    printf("run %d\n", run("import sys, string\nprint string.upper('from the archive')\nsys.stdout.flush()"));
    void *later = dlopen(VERSIONS "2.5/Python", RTLD_NOW);
    void *function = later ? dlsym(later, "Py_GetVersion") : NULL;
    printf("2.5 is 2.3: %d\n", later == python || (function && function == (void *)version));
    return 0;
}
