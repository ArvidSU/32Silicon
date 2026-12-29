/* Takes the place of Python's Modules/getpath.c: the standard library is the archive beside this library. */
#include "Python.h"
#include "osdefs.h"
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>

#define TEXT(x) #x
#define NUMBER(x) TEXT(x)
#define VERSION NUMBER(PY_MAJOR_VERSION) "." NUMBER(PY_MINOR_VERSION)
#define ARCHIVE "python" NUMBER(PY_MAJOR_VERSION) NUMBER(PY_MINOR_VERSION) ".zip"
#define FRAMEWORK "/System/Library/Frameworks/Python.framework/Versions/" VERSION

static char prefix[MAXPATHLEN + 1];
static char exec_prefix[MAXPATHLEN + 1];
static char program[MAXPATHLEN + 1];
static char *search_path;

static int is_program(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0111);
}

static void find_program(void)
{
    const char *name = Py_GetProgramName(), *path = getenv("PATH");
    uint32_t size = sizeof(program);
    char directory[MAXPATHLEN + 1];
    if (strchr(name, '/')) {
        if (name[0] == '/' || !getcwd(directory, sizeof(directory))) snprintf(program, sizeof(program), "%s", name);
        else snprintf(program, sizeof(program), "%s/%s", directory, name[0] == '.' && name[1] == '/' ? name + 2 : name);
        return;
    }
    if (_NSGetExecutablePath(program, &size) == 0 && program[0] == '/') return;
    while (path && *path) {
        size_t length = strcspn(path, ":");
        snprintf(program, sizeof(program), "%.*s/%s", (int)length, path, name);
        if (is_program(program)) return;
        path += length + (path[length] == ':');
    }
    program[0] = '\0';
}

static void find_paths(void)
{
    const char *home = Py_GetPythonHome(), *first = Py_GETENV("PYTHONPATH");
    char archive[MAXPATHLEN + 1] = "";
    Dl_info info;
    if (search_path) return;
    find_program();
    snprintf(prefix, sizeof(prefix), "%s", home ? home : FRAMEWORK);
    char *colon = home ? strchr(prefix, ':') : NULL;
    if (colon) *colon = '\0';
    snprintf(exec_prefix, sizeof(exec_prefix), "%s", colon ? colon + 1 : prefix);
    if (dladdr((void *)Py_GetPath, &info) && info.dli_fname) {
        const char *slash = strrchr(info.dli_fname, '/');
        snprintf(archive, sizeof(archive), "%.*s" ARCHIVE, slash ? (int)(slash - info.dli_fname + 1) : 0, info.dli_fname);
    }
    size_t size = (first ? strlen(first) : 0) + strlen(archive) + 4 * sizeof(prefix) + 128;
    search_path = malloc(size);
    if (!search_path) Py_FatalError("no memory for the module search path");
    int used = snprintf(search_path, size, "%s%s", first ? first : "", first ? ":" : "");
    if (home) used += snprintf(search_path + used, size - used, "%s/lib/" ARCHIVE ":", prefix);
    else used += snprintf(search_path + used, size - used, "%s:", archive);
    used += snprintf(search_path + used, size - used, "%s/lib/python" VERSION ":%s/lib/python" VERSION "/lib-dynload", prefix, exec_prefix);
    if (home) snprintf(search_path + used, size - used, ":%s", archive);
}

char *Py_GetPath(void)
{
    find_paths();
    return search_path;
}

char *Py_GetPrefix(void)
{
    find_paths();
    return prefix;
}

char *Py_GetExecPrefix(void)
{
    find_paths();
    return exec_prefix;
}

char *Py_GetProgramFullPath(void)
{
    find_paths();
    return program;
}
