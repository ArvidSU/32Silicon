#include <CoreFoundation/CoreFoundation.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *home;
static char app[128];

/* Real macOS keeps preferences in ~/Library/Preferences, 32Silicon in a folder of its own. */
static const char *find(const char *pattern)
{
    static const char *const folders[] = {"Library/Preferences", "Library/Application Support/32Silicon/Preferences"};
    static char path[1024];
    for (int k = 0; k < 2; ++k) {
        snprintf(path, sizeof(path), "%s/%s/%s", home, folders[k], pattern);
        glob_t found;
        int r = glob(path, 0, NULL, &found);
        if (r == 0) snprintf(path, sizeof(path), "%s", found.gl_pathv[0]);
        globfree(&found);
        if (r == 0) return path;
    }
    return NULL;
}

static int exists(const char *pattern) { return find(pattern) != NULL; }

static int integer(CFPropertyListRef v)
{
    int n = -1;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberIntType, &n);
    return n;
}

int main(int argc, char **argv)
{
    const char *slash = strrchr(argv[0], '/');
    snprintf(app, sizeof(app), "%s", slash ? slash + 1 : argv[0]);
    home = getenv("HOME");
    if (!home || !strstr(home, "s32-test-home")) {
        printf("HOME is not a test home; skipping\n");
        return 1;
    }

    printf("missing: %d\n", CFPreferencesCopyAppValue(CFSTR("Missing"), kCFPreferencesCurrentApplication) == NULL);
    int volume = 75;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &volume);
    CFPreferencesSetAppValue(CFSTR("Volume"), n, kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("Name"), CFSTR("Player One"), kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("Fullscreen"), kCFBooleanTrue, kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("Flag"), CFSTR("YES"), kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("Count"), CFSTR("12"), kCFPreferencesCurrentApplication);
    CFRelease(n);

    CFPropertyListRef v = CFPreferencesCopyAppValue(CFSTR("Volume"), kCFPreferencesCurrentApplication);
    printf("volume: %d\n", integer(v));
    if (v) CFRelease(v);
    Boolean valid = false;
    int i = (int)CFPreferencesGetAppIntegerValue(CFSTR("Volume"), kCFPreferencesCurrentApplication, &valid);
    printf("integer volume: %d valid %d\n", i, valid);
    i = (int)CFPreferencesGetAppIntegerValue(CFSTR("Count"), kCFPreferencesCurrentApplication, &valid);
    printf("integer count: %d valid %d\n", i, valid);
    i = (int)CFPreferencesGetAppIntegerValue(CFSTR("Name"), kCFPreferencesCurrentApplication, &valid);
    printf("integer name: %d valid %d\n", i, valid);
    Boolean b = CFPreferencesGetAppBooleanValue(CFSTR("Fullscreen"), kCFPreferencesCurrentApplication, &valid);
    printf("boolean fullscreen: %d valid %d\n", b, valid);
    b = CFPreferencesGetAppBooleanValue(CFSTR("Flag"), kCFPreferencesCurrentApplication, &valid);
    printf("boolean flag: %d valid %d\n", b, valid);
    b = CFPreferencesGetAppBooleanValue(CFSTR("Name"), kCFPreferencesCurrentApplication, &valid);
    printf("boolean name: %d valid %d\n", b, valid);
    b = CFPreferencesGetAppBooleanValue(CFSTR("Volume"), kCFPreferencesCurrentApplication, &valid);
    printf("boolean volume: %d valid %d\n", b, valid);

    char file[256];
    snprintf(file, sizeof(file), "%s.plist", app);
    printf("file before sync: %d\n", exists(file));
    printf("synchronize: %d\n", CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication));
    printf("file after sync: %d\n", exists(file));

    const char *path = find(file);
    if (!path) return 1;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFDataRef data = NULL;
    SInt32 error = 0;
    CFURLCreateDataAndPropertiesFromResource(NULL, url, &data, NULL, NULL, &error);
    CFPropertyListRef disk = data ? CFPropertyListCreateFromXMLData(NULL, data, kCFPropertyListImmutable, NULL) : NULL;
    printf("on disk: volume %d keys %ld\n", integer(disk ? CFDictionaryGetValue(disk, CFSTR("Volume")) : NULL),
           disk ? (long)CFDictionaryGetCount(disk) : -1L);
    if (disk) CFRelease(disk);
    if (data) CFRelease(data);
    CFRelease(url);

    CFPreferencesSetValue(CFSTR("Shared"), CFSTR("global value"), kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    v = CFPreferencesCopyAppValue(CFSTR("Shared"), kCFPreferencesCurrentApplication);
    char text[64] = "";
    if (v) CFStringGetCString(v, text, sizeof(text), kCFStringEncodingUTF8);
    printf("global fallback: %s\n", text);
    if (v) CFRelease(v);
    printf("global sync: %d file %d\n",
           CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost),
           exists(".GlobalPreferences.plist"));

    CFPreferencesSetValue(CFSTR("Shared"), NULL, kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    v = CFPreferencesCopyAppValue(CFSTR("Shared"), kCFPreferencesCurrentApplication);
    printf("global removed: %d\n", v == NULL);

    CFPreferencesSetValue(CFSTR("Key"), kCFBooleanFalse, CFSTR("com.example.other"), kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
    printf("by host sync: %d file %d\n",
           CFPreferencesSynchronize(CFSTR("com.example.other"), kCFPreferencesCurrentUser, kCFPreferencesCurrentHost),
           exists("ByHost/com.example.other*.plist"));
    v = CFPreferencesCopyValue(CFSTR("Key"), CFSTR("com.example.other"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("any host sees it: %d\n", v != NULL);
    if (v) CFRelease(v);
    v = CFPreferencesCopyValue(CFSTR("Key"), CFSTR("com.example.other"), kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
    printf("current host sees it: %d false %d\n", v != NULL, v == kCFBooleanFalse);
    if (v) CFRelease(v);

    CFStringRef app_name = CFStringCreateWithCString(NULL, app, kCFStringEncodingUTF8);
    CFArrayRef keys = CFPreferencesCopyKeyList(app_name, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("key count: %ld\n", keys ? (long)CFArrayGetCount(keys) : -1L);
    if (keys) CFRelease(keys);
    CFPreferencesSetAppValue(CFSTR("Volume"), NULL, kCFPreferencesCurrentApplication);
    keys = CFPreferencesCopyKeyList(app_name, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("key count after remove: %ld\n", keys ? (long)CFArrayGetCount(keys) : -1L);
    if (keys) CFRelease(keys);
    v = CFPreferencesCopyAppValue(CFSTR("Name"), app_name);
    printf("named domain is current app: %d\n", v != NULL);
    if (v) CFRelease(v);
    CFRelease(app_name);
    CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
    return 0;
}
