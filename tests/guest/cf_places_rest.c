// sdk: 10.6
#include "cf_show.h"

#include <CoreServices/CoreServices.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

extern CFURLRef CFCopyHomeDirectoryURLForUser(CFStringRef user);

static char root[300];

static CFURLRef file(const char *name, Boolean folder)
{
    char path[500];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), folder);
}

static void put(const char *name, const char *contents)
{
    char path[500];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    for (char *p = path + strlen(root) + 1; (p = strchr(p, '/')); ++p) {
        *p = 0;
        mkdir(path, 0755);
        *p = '/';
    }
    FILE *f = fopen(path, "w");
    fputs(contents, f);
    fclose(f);
}

/* the part of a path or URL below this program's own folder */
static const char *tail(CFTypeRef value)
{
    const char *text = show(value), *at = strstr(text, "s32places");
    return at && strchr(at, '/') ? strchr(at, '/') + 1 : at ? "." : text;
}

static const char *failure(CFErrorRef error)
{
    static char out[200];
    if (!error) return "no error";
    snprintf(out, sizeof(out), "%s %ld", show(CFErrorGetDomain(error)), (long)CFErrorGetCode(error));
    return out;
}

static void urls(void)
{
    const char *texts[] = {"http://user:pw@www.example.com:8080/a/b;p?q=1#f", "mailto:someone@example.com", "relative/path", "file:///tmp/x%20y"};
    for (int k = 0; k < 4; ++k) {
        CFURLRef u = CFURLCreateWithString(NULL, str(texts[k]), NULL);
        printf("%s%s decomposable %d", k ? "; " : "", texts[k], CFURLCanBeDecomposed(u));
    }
    printf("\n");
    CFURLRef base = CFURLCreateWithString(NULL, CFSTR("http://www.example.com/one/two/three"), NULL);
    const char *relative[] = {"../four", "./five?x", "/six", "#seven", "../../../eight", "http://other/nine", ""};
    for (int k = 0; k < 7; ++k) {
        CFURLRef strict = CFURLCreateAbsoluteURLWithBytes(NULL, (const UInt8 *)relative[k], (CFIndex)strlen(relative[k]), kCFStringEncodingUTF8, base, false);
        CFURLRef compatible = CFURLCreateAbsoluteURLWithBytes(NULL, (const UInt8 *)relative[k], (CFIndex)strlen(relative[k]), kCFStringEncodingUTF8, base, true);
        printf("%s'%s' %s %s", k ? "; " : "", relative[k], show(strict), show(compatible));
    }
    CFURLRef folder = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/tmp/base", 9, true);
    CFURLRef below = CFURLCreateFromFileSystemRepresentationRelativeToBase(NULL, (const UInt8 *)"in side/file", 12, false, folder);
    printf("\nrelative to base '%s' %s", show(below), show(CFURLCopyAbsoluteURL(below)));
    below = CFURLCreateFromFileSystemRepresentationRelativeToBase(NULL, (const UInt8 *)"/etc", 4, true, folder);
    printf(" full path '%s' %s\n", show(below), show(CFURLCopyAbsoluteURL(below)));
}

static void properties(void)
{
    put("plain.txt", "twelve bytes");
    put(".hidden", "");
    put("folder/one", "1");
    put("Pack.app/Contents/Info.plist", "<plist version=\"1.0\"><dict/></plist>");
    char link[400], to[400];
    snprintf(link, sizeof(link), "%s/link", root);
    snprintf(to, sizeof(to), "%s/plain.txt", root);
    symlink(to, link);
    const char *names[] = {"plain.txt", "folder", "Pack.app", "link", ".hidden", "missing"};
    const struct { const char *name; CFStringRef key; } keys[] = {{"name", kCFURLNameKey}, {"localized", kCFURLLocalizedNameKey}, {"regular", kCFURLIsRegularFileKey}, {"directory", kCFURLIsDirectoryKey},
        {"link", kCFURLIsSymbolicLinkKey}, {"volume", kCFURLIsVolumeKey}, {"package", kCFURLIsPackageKey}, {"hidden", kCFURLIsHiddenKey}, {"size", kCFURLFileSizeKey}, {"type", kCFURLTypeIdentifierKey},
        {"label", kCFURLLabelNumberKey}, {"links", kCFURLLinkCountKey}, {"locked", kCFURLIsUserImmutableKey}, {"no extension", kCFURLHasHiddenExtensionKey}, {"parent", kCFURLParentDirectoryURLKey}};
    for (int k = 0; k < 6; ++k) {
        CFURLRef u = file(names[k], k == 1 || k == 2);
        CFErrorRef error = NULL;
        Boolean reachable = CFURLResourceIsReachable(u, &error);
        printf("%s reachable %d %s:", names[k], reachable, failure(error));
        for (int j = 0; j < 15; ++j) {
            CFTypeRef value = (CFTypeRef)-1;
            error = NULL;
            Boolean ok = CFURLCopyResourcePropertyForKey(u, keys[j].key, &value, &error);
            printf(" %s ", keys[j].name);
            if (!ok) printf("failed %s", failure(error));
            else if (value == (CFTypeRef)-1) printf("untouched");
            else printf("%s", tail(value));
            if (!ok && k == 5) break;
        }
        printf("\n");
    }
    CFURLRef u = file("plain.txt", false);
    CFTypeRef value = NULL;
    CFErrorRef error = NULL;
    Boolean ok = CFURLCopyResourcePropertyForKey(u, kCFURLContentModificationDateKey, &value, &error);
    printf("modified %d %s", ok, value && CFGetTypeID(value) == CFDateGetTypeID() ? "a date" : "no date");
    ok = CFURLSetResourcePropertyForKey(u, kCFURLContentModificationDateKey, CFDateCreate(NULL, 200000000), &error);
    struct stat info;
    snprintf(to, sizeof(to), "%s/plain.txt", root);
    stat(to, &info);
    printf(" set %d file says %ld", ok, (long)info.st_mtime - 978307200L);
    CFURLClearResourcePropertyCache(u);
    value = NULL;
    CFURLCopyResourcePropertyForKey(u, kCFURLContentModificationDateKey, &value, NULL);
    printf(" reads %s\n", show(value));
    const void *names2[] = {kCFURLLabelNumberKey, kCFURLIsUserImmutableKey}, *values2[] = {num(3), kCFBooleanFalse};
    CFDictionaryRef two = CFDictionaryCreate(NULL, names2, values2, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    ok = CFURLSetResourcePropertiesForKeys(u, two, &error);
    CFURLClearResourcePropertyCacheForKey(u, kCFURLLabelNumberKey);
    value = NULL;
    CFURLCopyResourcePropertyForKey(u, kCFURLLabelNumberKey, &value, NULL);
    printf("two set %d label %s", ok, show(value));
    CFURLSetTemporaryResourcePropertyForKey(u, CFSTR("mine"), CFSTR("a note"));
    value = NULL;
    ok = CFURLCopyResourcePropertyForKey(u, CFSTR("mine"), &value, NULL);
    printf(" temporary %d %s", ok, show(value));
    CFURLClearResourcePropertyCache(u);
    value = NULL;
    ok = CFURLCopyResourcePropertyForKey(u, CFSTR("mine"), &value, NULL);
    printf(" cleared %d %s\n", ok, show(value));
    CFDictionaryRef several = CFURLCopyResourcePropertiesForKeys(u, array_of("none"), &error);
    printf("unknown key alone %s\n", show(several));
    CFURLRef reference = CFURLCreateFileReferenceURL(NULL, u, &error);
    printf("reference %.17s", show(reference));
    CFURLRef path = reference ? CFURLCreateFilePathURL(NULL, reference, &error) : NULL;
    printf(" path %s", tail(path));
    error = NULL;
    reference = CFURLCreateFileReferenceURL(NULL, file("missing", false), &error);
    printf(" of missing %d %s\n", reference != NULL, failure(error));
}

static void bookmarks(void)
{
    CFURLRef u = file("plain.txt", false);
    const void *wanted[] = {kCFURLFileSizeKey, kCFURLNameKey};
    CFArrayRef keys = CFArrayCreate(NULL, wanted, 2, &kCFTypeArrayCallBacks);
    CFErrorRef error = NULL;
    CFDataRef data = CFURLCreateBookmarkData(NULL, u, 0, keys, NULL, &error);
    CFDictionaryRef d = data ? CFURLCreateResourcePropertiesForKeysFromBookmarkData(NULL, keys, data) : NULL;
    printf("bookmark %d name %s size %s", data != NULL, d ? show(CFDictionaryGetValue(d, kCFURLNameKey)) : "-", d ? show(CFDictionaryGetValue(d, kCFURLFileSizeKey)) : "-");
    printf(" one %s", show(data ? CFURLCreateResourcePropertyForKeyFromBookmarkData(NULL, kCFURLNameKey, data) : NULL));
    FSRef ref;
    CFURLGetFSRef(u, &ref);
    AliasHandle alias = NULL;
    FSNewAlias(NULL, &ref, &alias);
    CFDataRef record = CFDataCreate(NULL, (const UInt8 *)*alias, GetHandleSize((Handle)alias));
    CFDataRef from = CFURLCreateBookmarkDataFromAliasRecord(NULL, record);
    Boolean stale = 9;
    CFURLRef back = from ? CFURLCreateByResolvingBookmarkData(NULL, from, kCFBookmarkResolutionWithoutUIMask, NULL, NULL, &stale, &error) : NULL;
    printf(" from an alias %d resolves to %s stale %d\n", from != NULL, tail(back), stale);
}

static void enumerators(void)
{
    put("walk/a", "");
    put("walk/b/c", "");
    put("walk/b/d", "");
    put("walk/e/f", "");
    for (int skip = 0; skip < 2; ++skip) {
        CFURLEnumeratorRef e = CFURLEnumeratorCreateForDirectoryURL(NULL, file("walk", true), kCFURLEnumeratorDescendRecursively, NULL);
        CFMutableArrayRef seen = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFURLRef u;
        CFErrorRef error = NULL;
        CFURLEnumeratorResult result;
        while ((result = CFURLEnumeratorGetNextURL(e, &u, &error)) == kCFURLEnumeratorSuccess) {
            CFArrayAppendValue(seen, str(tail(u)));
            if (skip && CFStringHasSuffix(CFURLGetString(u), CFSTR("walk/b/"))) CFURLEnumeratorSkipDescendents(e);
        }
        CFArraySortValues(seen, CFRangeMake(0, CFArrayGetCount(seen)), (CFComparatorFunction)CFStringCompare, NULL);
        printf("walk %s ends %ld\n", show(seen), (long)result);
    }
    CFURLEnumeratorRef e = CFURLEnumeratorCreateForMountedVolumes(NULL, 0, NULL);
    CFURLRef u;
    int start = 0;
    while (CFURLEnumeratorGetNextURL(e, &u, NULL) == kCFURLEnumeratorSuccess) start += CFEqual(CFURLGetString(u), CFSTR("file://localhost/")) || CFEqual(CFURLGetString(u), CFSTR("file:///"));
    printf("start volume found %d\n", start);
}

static void bundles(void)
{
    put("Game.app/Contents/Info.plist", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict><key>CFBundleIdentifier</key><string>org.s32.places</string>"
        "<key>CFBundleExecutable</key><string>Game</string><key>CFBundleDevelopmentRegion</key><string>English</string><key>CFBundlePackageType</key><string>APPL</string>"
        "<key>CFBundleSignature</key><string>s32p</string><key>CFBundleInfoDictionaryVersion</key><string>6.0</string></dict></plist>\n");
    put("Game.app/Contents/PkgInfo", "APPLs32p");
    put("Game.app/Contents/Resources/English.lproj/InfoPlist.strings", "CFBundleName = \"English Name\";\n");
    put("Game.app/Contents/Resources/fr.lproj/x.txt", "x");
    put("Game.app/Contents/Resources/deep/picture.png", "x");
    CFURLRef u = file("Game.app", true);
    CFDictionaryRef info = CFBundleCopyInfoDictionaryForURL(u);
    printf("info for URL %s", info ? show(CFDictionaryGetValue(info, kCFBundleIdentifierKey)) : "none");
    CFMutableArrayRef languages = CFArrayCreateMutableCopy(NULL, 0, CFBundleCopyLocalizationsForURL(u));
    CFArraySortValues(languages, CFRangeMake(0, CFArrayGetCount(languages)), (CFComparatorFunction)CFStringCompare, NULL);
    printf(" languages %s", show(languages));
    UInt32 type = 0, creator = 0;
    Boolean ok = CFBundleGetPackageInfoInDirectory(u, &type, &creator);
    printf(" package %d %.4s %.4s", ok, (const char *)&(UInt32){CFSwapInt32HostToBig(type)}, (const char *)&(UInt32){CFSwapInt32HostToBig(creator)});
    type = creator = 0;
    ok = CFBundleGetPackageInfoInDirectory(file("folder", true), &type, &creator);
    printf(" of a folder %d %x %x\n", ok, (unsigned)type, (unsigned)creator);
    CFURLRef picture = CFBundleCopyResourceURLInDirectory(u, CFSTR("picture"), CFSTR("png"), CFSTR("deep"));
    printf("picture %s", tail(picture ? CFURLCopyAbsoluteURL(picture) : NULL));
    CFBundleRef bundle = CFBundleCreate(NULL, u);
    CFDictionaryRef local = CFBundleGetLocalInfoDictionary(bundle);
    printf(" local name %s", local ? show(CFDictionaryGetValue(local, CFSTR("CFBundleName"))) : "none");
    printf(" region key %s version key %s localizations key %s", show(kCFBundleDevelopmentRegionKey), show(kCFBundleInfoDictionaryVersionKey), show(kCFBundleLocalizationsKey));
    printf(" plug-in %d\n", CFBundleGetPlugIn(bundle) != NULL);
    CFBundleRef carbon = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.CoreFoundation"));
    if (!carbon) {
        printf("no framework bundle\n");
        return;
    }
    const void *wanted[] = {CFSTR("CFStringGetLength"), CFSTR("NoSuchFunction"), CFSTR("CFArrayGetCount")}, *found[3] = {0};
    CFArrayRef names = CFArrayCreate(NULL, wanted, 3, &kCFTypeArrayCallBacks);
    CFBundleGetFunctionPointersForNames(carbon, names, (void **)found);
    CFIndex (*length)(CFStringRef) = (CFIndex (*)(CFStringRef))found[0];
    printf("functions %d %d %d length %ld", found[0] != 0, found[1] != 0, found[2] != 0, length ? (long)length(CFSTR("seven77")) : -1L);
    CFStringRef *name = CFBundleGetDataPointerForName(carbon, CFSTR("kCFBundleIdentifierKey"));
    printf(" data %s", name ? show(*name) : "none");
    const void *constants[] = {CFSTR("kCFBundleNameKey"), CFSTR("kNoSuchKey")};
    void *data[2] = {(void *)1, (void *)1};
    CFBundleGetDataPointersForNames(carbon, CFArrayCreate(NULL, constants, 2, &kCFTypeArrayCallBacks), data);
    printf(" several %s %d\n", data[0] ? show(*(CFStringRef *)data[0]) : "none", data[1] != NULL);
}

static void homes(void)
{
    CFURLRef mine = CFCopyHomeDirectoryURLForUser(NULL);
    char path[400] = "";
    CFURLGetFileSystemRepresentation(mine, true, (UInt8 *)path, sizeof(path));
    printf("home %d\n", !strcmp(path, getenv("HOME")));
}

static void preferences(void)
{
    CFStringRef app = CFSTR("org.s32.places"), suite = CFSTR("org.s32.places.suite");
    CFPreferencesSetAppValue(CFSTR("only here"), CFSTR("app"), app);
    CFPreferencesSetAppValue(CFSTR("both"), CFSTR("app"), app);
    CFPreferencesSetAppValue(CFSTR("both"), CFSTR("suite"), suite);
    CFPreferencesSetAppValue(CFSTR("in suite"), CFSTR("suite"), suite);
    printf("before %s", show(CFPreferencesCopyAppValue(CFSTR("in suite"), app)));
    CFPreferencesAddSuitePreferencesToApp(app, suite);
    printf(" added %s both %s", show(CFPreferencesCopyAppValue(CFSTR("in suite"), app)), show(CFPreferencesCopyAppValue(CFSTR("both"), app)));
    CFPreferencesRemoveSuitePreferencesFromApp(app, suite);
    printf(" removed %s forced %d\n", show(CFPreferencesCopyAppValue(CFSTR("in suite"), app)), CFPreferencesAppValueIsForced(CFSTR("both"), app));
    const void *keys[] = {CFSTR("x"), CFSTR("y")}, *values[] = {num(1), CFSTR("why")};
    CFDictionaryRef set = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFPreferencesSetMultiple(set, array_of("both"), app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("set several: %s", show(CFPreferencesCopyMultiple(array_of("x y both none"), app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)));
    printf(" all: %s\n", show(CFPreferencesCopyMultiple(NULL, app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)));
    Boolean ok = CFPreferencesAppSynchronize(app);
    CFArrayRef list = CFPreferencesCopyApplicationList(kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("saved %d list %d\n", ok, list && CFGetTypeID(list) == CFArrayGetTypeID());
    CFPreferencesSetMultiple(NULL, array_of("x y both"), app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetAppValue(CFSTR("only here"), NULL, app);
    CFPreferencesSetAppValue(CFSTR("both"), NULL, suite);
    CFPreferencesSetAppValue(CFSTR("in suite"), NULL, suite);
    CFPreferencesAppSynchronize(app);
    CFPreferencesAppSynchronize(suite);
    printf("removed: %s\n", show(CFPreferencesCopyKeyList(app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost)));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    char made[] = "/tmp/s32places.XXXXXX";
    mkdtemp(made);
    realpath(made, root);
    urls();
    properties();
    bookmarks();
    enumerators();
    bundles();
    homes();
    preferences();
    char command[400];
    snprintf(command, sizeof(command), "rm -rf '%s'", root);
    system(command);
    return 0;
}
