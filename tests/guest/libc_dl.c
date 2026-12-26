#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

int exported_value = 7;
static int hidden(void) { return 1; }
int exported(void) { return hidden(); }

static const char *leaf(const char *path)
{
    if (!path) return "(none)";
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void *try_open(const char *path, int mode)
{
    void *h = dlopen(path, mode);
    const char *error = dlerror();
    printf("open %s %s", path, h ? "yes" : "no");
    if (!h) printf(": %s", error ? error : "(no error)");
    printf("\n");
    return h;
}

static void look(const char *where, void *handle, const char *name)
{
    void *p = dlsym(handle, name);
    const char *error = dlerror();
    printf("sym %s %s %s", where, name, p ? "yes" : "no");
    if (!p) printf(" %d", error && strstr(error, "symbol not found") != NULL);
    printf(" again %d\n", dlerror() != NULL);
}

int main(void)
{
    printf("no error yet %d\n", dlerror() == NULL);
    void *z = try_open("/usr/lib/libz.dylib", RTLD_NOW);
    void *z2 = try_open("/usr/lib/libz.1.dylib", RTLD_LAZY);
    printf("same handle %d\n", z == z2);
    printf("leaf handle %d\n", try_open("libz.dylib", RTLD_NOW) == z);
    try_open("/usr/lib/libnope.dylib", RTLD_NOW);
    try_open("libnope.dylib", RTLD_NOW);
    try_open("/System/Library/Frameworks/Nope.framework/Nope", RTLD_NOW);
    try_open("/System/Library/Frameworks/OpenGL.framework", RTLD_NOW);
    void *gl = try_open("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_NOW);
    printf("versioned handle %d\n", try_open("/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL", RTLD_NOW) == gl);
    printf("partial handle %d\n", try_open("OpenGL.framework/OpenGL", RTLD_NOW) == gl);
    printf("moved handle %d\n", try_open("/nowhere/OpenGL.framework/OpenGL", RTLD_NOW) == gl);
    try_open("/System/Library/Frameworks/OpenGL.framework/Libraries/libGL.dylib", RTLD_NOW);
    try_open("/System/Library/Frameworks/QuickTime.framework/QuickTime", RTLD_NOW);
    try_open("/System/Library/Frameworks/Carbon.framework/Carbon", RTLD_NOW);
    try_open("/System/Library/PrivateFrameworks/MultitouchSupport.framework/MultitouchSupport", RTLD_NOW);
    try_open("/System/Library/PrivateFrameworks/Nope.framework/Nope", RTLD_NOW);
    try_open("/usr/lib/libcrypto.0.9.7.dylib", RTLD_NOW);
    try_open("/usr/lib/libobjc.A.dylib", RTLD_NOW);
    try_open("/usr/lib/libstdc++.6.dylib", RTLD_NOW);
    try_open("/usr/lib/libSystem.B.dylib", RTLD_NOW);
    try_open("/etc/hosts", RTLD_NOW);
    char text[8192];
    const uint32_t starts[][4] = {{0x64636261, 0x68676665}, {0xfeedface, 7}, {0xfeedfacf, 0x1000007, 3, 6}, {0xfeedface, 18, 0, 6}, {0xbebafeca, 0x01000000, 0x12000000, 0}};
    char spot[] = "/tmp/s32-dl-XXXXXX";
    mkdtemp(spot);
    chdir(spot);
    for (int k = 0; k < 5; ++k) {
        memset(text, 0, sizeof(text));
        memcpy(text, starts[k], 16);
        char name[32];
        snprintf(name, sizeof(name), "odd%d.dylib", k);
        FILE *f = fopen(name, "w");
        fwrite(text, 1, sizeof(text), f);
        fclose(f);
        if (k != 1) try_open(name, RTLD_NOW);
        unlink(name);
    }
    chdir("/");
    rmdir(spot);
    printf("noload %d %d\n", dlopen("/usr/lib/libz.dylib", RTLD_NOLOAD) == z, dlopen("/usr/lib/libexpat.1.dylib", RTLD_NOLOAD) != NULL);
    printf("preflight %d %d\n", dlopen_preflight("/usr/lib/libexpat.1.dylib"), dlopen_preflight("/usr/lib/libnope.dylib"));

    look("z", z, "inflate");
    look("z", z, "glClear");
    look("z", z, "malloc");
    look("gl", gl, "glClear");
    look("gl", gl, "inflate");
    look("default", RTLD_DEFAULT, "glClear");
    look("default", RTLD_DEFAULT, "exported");
    look("default", RTLD_DEFAULT, "hidden");
    look("default", RTLD_DEFAULT, "malloc");
    look("default", RTLD_DEFAULT, "no_such_function_anywhere");
    look("self", RTLD_SELF, "exported");
    look("next", RTLD_NEXT, "exported");
    look("next", RTLD_NEXT, "malloc");
    look("main", RTLD_MAIN_ONLY, "exported_value");
    look("main", RTLD_MAIN_ONLY, "malloc");
    void *program = dlopen(NULL, RTLD_NOW);
    look("program", program, "exported");
    look("program", program, "printf");
    look("bad", (void *)0x1234, "printf");
    printf("value %d call %d\n", *(int *)dlsym(program, "exported_value"), ((int (*)(void))dlsym(program, "exported"))());

    Dl_info info;
    memset(&info, 0, sizeof(info));
    int found = dladdr((char *)(void *)exported + 1, &info);
    printf("addr %d symbol %s start %d base %d\n", found, info.dli_sname ? info.dli_sname : "(none)", info.dli_saddr == (void *)exported, info.dli_fbase != NULL);
    found = dladdr(dlsym(z, "inflate"), &info);
    printf("addr %d symbol %s file %s\n", found, info.dli_sname, leaf(info.dli_fname));
    found = dladdr(dlsym(RTLD_DEFAULT, "sin"), &info);
    printf("addr %d symbol %s\n", found, info.dli_sname);
    found = dladdr((void *)4, &info);
    printf("addr nothing %d\n", found);
    int close1 = dlclose(z), close2 = dlclose(program);
    printf("close %d %d bad %d\n", close1, close2, dlclose((void *)0x1234) != 0);
    printf("close error %s\n", dlerror());
    dlsym(RTLD_DEFAULT, "nope_one");
    printf("%s\n", dlerror());
    dlsym(RTLD_NEXT, "nope_two");
    printf("%s\n", dlerror());
    dlsym(RTLD_SELF, "nope_three");
    printf("%s\n", dlerror());
    dlsym(RTLD_MAIN_ONLY, "nope_four");
    printf("%s\n", dlerror());
    dlsym((void *)0x1234, "nope_five");
    printf("%s\n", dlerror());
    dlsym(gl, "nope_six");
    printf("%s\n", strrchr(dlerror(), ','));
    dlopen_preflight("/usr/lib/libnope.dylib");
    printf("%s\n", dlerror());
    return 0;
}
