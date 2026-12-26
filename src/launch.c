#include "launch.h"
#include "log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

char *launch_bundle_executable(const char *path)
{
    size_t length = strlen(path);
    while (length > 1 && path[length - 1] == '/') --length;
    if (length < 4 || strncmp(path + length - 4, ".app", 4)) return NULL;
    char *bundle_path = strndup(path, length);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)bundle_path,
                                                           (CFIndex)length, true);
    CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
    char *result = NULL;
    if (bundle) {
        CFStringRef name = CFBundleGetValueForInfoDictionaryKey(bundle, kCFBundleExecutableKey);
        char executable[PATH_MAX];
        if (name && CFGetTypeID(name) == CFStringGetTypeID() &&
            CFStringGetCString(name, executable, sizeof(executable), kCFStringEncodingUTF8)) {
            char candidate[PATH_MAX];
            snprintf(candidate, sizeof(candidate), "%s/Contents/MacOS/%s", bundle_path, executable);
            result = strdup(candidate);
        } else {
            const char *base = strrchr(bundle_path, '/');
            base = base ? base + 1 : bundle_path;
            char candidate[PATH_MAX];
            snprintf(candidate, sizeof(candidate), "%s/Contents/MacOS/%.*s", bundle_path, (int)strlen(base) - 4, base);
            if (access(candidate, F_OK) == 0) result = strdup(candidate);
        }
        CFRelease(bundle);
    }
    if (url) CFRelease(url);
    free(bundle_path);
    return result;
}

static char *info_path(CFDictionaryRef info, CFStringRef key, const char *contents)
{
    CFStringRef value = CFDictionaryGetValue(info, key);
    char relative[PATH_MAX];
    if (!value || CFGetTypeID(value) != CFStringGetTypeID() ||
        !CFStringGetCString(value, relative, sizeof(relative), kCFStringEncodingUTF8))
        return NULL;
    char *path = NULL;
    if (asprintf(&path, "%s/%s", contents, relative) < 0) return NULL;
    return path;
}

static void apply_environment(CFDictionaryRef info, const char *contents)
{
    CFDictionaryRef environment = CFDictionaryGetValue(info, CFSTR("S32Environment"));
    if (!environment || CFGetTypeID(environment) != CFDictionaryGetTypeID()) return;
    CFIndex count = CFDictionaryGetCount(environment);
    const void **keys = calloc((size_t)count, sizeof(void *)), **values = calloc((size_t)count, sizeof(void *));
    CFDictionaryGetKeysAndValues(environment, keys, values);
    for (CFIndex k = 0; k < count; ++k) {
        char name[256], value[PATH_MAX];
        if (CFGetTypeID(keys[k]) != CFStringGetTypeID() || CFGetTypeID(values[k]) != CFStringGetTypeID() ||
            !CFStringGetCString(keys[k], name, sizeof(name), kCFStringEncodingUTF8) ||
            !CFStringGetCString(values[k], value, sizeof(value), kCFStringEncodingUTF8))
            continue;
        char expanded[PATH_MAX * 2] = "";
        const char *rest = value;
        for (const char *token; (token = strstr(rest, "@contents"));) {
            strncat(expanded, rest, (size_t)(token - rest));
            strncat(expanded, contents, sizeof(expanded) - strlen(expanded) - 1);
            rest = token + 9;
        }
        strncat(expanded, rest, sizeof(expanded) - strlen(expanded) - 1);
        setenv(name, expanded, 0);
    }
    free(keys);
    free(values);
}

static void bundle_title(CFDictionaryRef info, char *title, size_t size)
{
    CFStringRef name = info ? CFDictionaryGetValue(info, kCFBundleNameKey) : NULL;
    snprintf(title, size, "32Silicon");
    if (name && CFGetTypeID(name) == CFStringGetTypeID()) CFStringGetCString(name, title, (CFIndex)size, kCFStringEncodingUTF8);
    for (char *p = title; *p; ++p)
        if (*p == '/') *p = '-';
}

static CFStringRef wrapped_image(CFDictionaryRef info, char *name, size_t size)
{
    CFDictionaryRef images = info ? CFDictionaryGetValue(info, CFSTR("S32GuestImages")) : NULL;
    if (!images || CFGetTypeID(images) != CFDictionaryGetTypeID()) return NULL;
    char executable[PATH_MAX];
    uint32_t length = sizeof(executable);
    if (_NSGetExecutablePath(executable, &length) != 0) return NULL;
    const char *base = strrchr(executable, '/');
    snprintf(name, size, "%s", base ? base + 1 : executable);
    CFStringRef key = CFStringCreateWithFileSystemRepresentation(NULL, name);
    CFStringRef image = key ? CFDictionaryGetValue(images, key) : NULL;
    if (key) CFRelease(key);
    return image && CFGetTypeID(image) == CFStringGetTypeID() ? image : NULL;
}

/* An exported app that brought files along sits inside another .app, and programs that cut their own path at the first
   ".app" would look for those files beside the outer one. A link gives it a path with only its own. */
static char *path_beside_companions(char *program)
{
    const char *home = getenv("HOME"), *name = strrchr(program, '/');
    if (!home || !name) return program;
    char folder[PATH_MAX], link_path[PATH_MAX], now[PATH_MAX];
    snprintf(folder, sizeof(folder), "%.*s", (int)(name - program), program);
    DIR *directory = opendir(folder);
    int others = 0;
    for (struct dirent *e; directory && (e = readdir(directory));) others += e->d_name[0] != '.' && strcmp(e->d_name, name + 1);
    if (directory) closedir(directory);
    if (!others) return program;
    uint32_t hash = 2166136261u;
    for (const char *p = folder; *p; ++p) hash = (hash ^ (uint8_t)*p) * 16777619u;
    const char *parts[] = {"/Library", "/Library/Application Support", "/Library/Application Support/32Silicon",
                           "/Library/Application Support/32Silicon/Apps"};
    for (size_t k = 0; k < sizeof(parts) / sizeof(parts[0]); ++k) {
        snprintf(link_path, sizeof(link_path), "%s%s", home, parts[k]);
        mkdir(link_path, 0755);
    }
    size_t used = strlen(link_path);
    snprintf(link_path + used, sizeof(link_path) - used, "/%08x", hash);
    ssize_t n = readlink(link_path, now, sizeof(now) - 1);
    if (n >= 0) now[n] = '\0';
    if (n < 0 || strcmp(now, folder)) {
        if (n >= 0) unlink(link_path);
        if (symlink(folder, link_path) != 0) return program;
    }
    char *result = NULL;
    return asprintf(&result, "%s%s", link_path, name) < 0 ? program : result;
}

/* -1 when the runtime is not inside an app that was made to start another program */
int launch_from_bundle(struct launch *out)
{
    CFBundleRef main_bundle = CFBundleGetMainBundle();
    CFDictionaryRef info = main_bundle ? CFBundleGetInfoDictionary(main_bundle) : NULL;
    char wrapped_name[PATH_MAX];
    CFStringRef wrapped = wrapped_image(info, wrapped_name, sizeof(wrapped_name));
    int patched = wrapped || (info && (CFDictionaryContainsKey(info, CFSTR("S32GuestImage")) ||
                                       CFDictionaryContainsKey(info, CFSTR("S32GuestApp"))));
    if (!patched) return -1;
    if (!wrapped && launch_bare(out)) return 1;
    CFURLRef url = CFBundleCopyBundleURL(main_bundle);
    char bundle[PATH_MAX];
    int ok = url && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)bundle, sizeof(bundle));
    if (url) CFRelease(url);
    if (!ok) return 0;
    char contents[PATH_MAX];
    snprintf(contents, sizeof(contents), "%s/Contents", bundle);
    char title[256];
    bundle_title(info, title, sizeof(title));
    out->helper = wrapped || strstr(bundle, ".app/Contents/");
    launch_log_to_file(title, out->helper);
    apply_environment(info, contents);
    s32_log_init();
    launch_default_record(title);
    if (wrapped) {
        char relative[PATH_MAX];
        if (!CFStringGetFileSystemRepresentation(wrapped, relative, sizeof(relative)) ||
            asprintf(&out->program, "%s/%s", contents, relative) < 0 ||
            asprintf(&out->logical, "%s/MacOS/%s", contents, wrapped_name) < 0)
            return 0;
        out->bundle = strdup(bundle);
        return 1;
    }
    out->program = info_path(info, CFSTR("S32GuestImage"), contents);
    if (out->program) {
        CFStringRef executable = CFDictionaryGetValue(info, kCFBundleExecutableKey);
        char name[PATH_MAX];
        if (!executable || CFGetTypeID(executable) != CFStringGetTypeID() ||
            !CFStringGetCString(executable, name, sizeof(name), kCFStringEncodingUTF8))
            return 0;
        if (asprintf(&out->logical, "%s/MacOS/%s", contents, name) < 0) return 0;
        out->bundle = strdup(bundle);
    } else {
        out->program = info_path(info, CFSTR("S32GuestApp"), contents);
        if (out->program) out->program = path_beside_companions(out->program);
    }
    return out->program != NULL;
}

int launch_script_prepared(const char *bundle)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)bundle, (CFIndex)strlen(bundle), true);
    CFDictionaryRef info = url ? CFBundleCopyInfoDictionaryInDirectory(url) : NULL;
    if (url) CFRelease(url);
    int prepared = info && CFDictionaryContainsKey(info, CFSTR("S32GuestImages"));
    if (info) CFRelease(info);
    return prepared;
}

void launch_bundle_info(const char *bundle, char *identifier, size_t identifier_size, char *version, size_t version_size)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)bundle, (CFIndex)strlen(bundle), true);
    CFBundleRef b = url ? CFBundleCreate(NULL, url) : NULL;
    if (url) CFRelease(url);
    if (!b) return;
    CFStringRef id = CFBundleGetIdentifier(b);
    if (id) CFStringGetCString(id, identifier, (CFIndex)identifier_size, kCFStringEncodingUTF8);
    CFTypeRef text = CFBundleGetValueForInfoDictionaryKey(b, CFSTR("CFBundleShortVersionString"));
    if (!text || CFGetTypeID(text) != CFStringGetTypeID()) text = CFBundleGetValueForInfoDictionaryKey(b, kCFBundleVersionKey);
    if (text && CFGetTypeID(text) == CFStringGetTypeID())
        CFStringGetCString(text, version, (CFIndex)version_size, kCFStringEncodingUTF8);
    CFRelease(b);
}
