#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *text(CFTypeRef value)
{
    static char ring[8][900];
    static int turn;
    char *out = ring[turn++ & 7];
    if (!value) return "(null)";
    CFStringRef s = CFGetTypeID(value) == CFStringGetTypeID() ? CFRetain(value)
                    : CFGetTypeID(value) == CFURLGetTypeID() ? CFURLCopyFileSystemPath(value, kCFURLPOSIXPathStyle) : CFCopyDescription(value);
    if (!CFStringGetCString(s, out, 900, kCFStringEncodingUTF8)) strcpy(out, "(too long)");
    CFRelease(s);
    return out;
}

static const char *list(CFArrayRef array)
{
    static char ring[4][900];
    static int turn;
    char *out = ring[turn++ & 3];
    if (!array) return "(null)";
    out[0] = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(array); ++k) {
        if (k) strlcat(out, ",", 900);
        strlcat(out, text(CFArrayGetValueAtIndex(array, k)), 900);
    }
    return out;
}

static CFArrayRef strings(const char *a, const char *b, const char *c)
{
    const char *all[] = {a, b, c};
    CFMutableArrayRef array = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int k = 0; k < 3; ++k)
        if (all[k]) CFArrayAppendValue(array, CFStringCreateWithCString(NULL, all[k], kCFStringEncodingUTF8));
    return array;
}

static void put(const char *root, const char *name, const char *contents)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    for (char *p = path + strlen(root) + 1; (p = strchr(p, '/')); ++p) {
        *p = 0;
        CFURLRef unused = NULL;
        (void)unused;
        mkdir(path, 0755);
        *p = '/';
    }
    FILE *f = fopen(path, "w");
    fputs(contents, f);
    fclose(f);
}

static int notes;
static void on_note(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef info)
{
    (void)center;
    ++notes;
    printf("note %s observer %ld object %s info %ld\n", text(name), (long)observer, text(object), info ? CFDictionaryGetCount(info) : -1L);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    char root[] = "/tmp/s32bundle.XXXXXX", command[200], app[200];
    mkdtemp(root);
    snprintf(app, sizeof(app), "%s/Test.app", root);
    mkdir(app, 0755);
    put(app, "Contents/Info.plist", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict><key>CFBundleIdentifier</key><string>org.s32.test</string>"
        "<key>CFBundleExecutable</key><string>Test</string><key>CFBundleDevelopmentRegion</key><string>English</string><key>CFBundleVersion</key><string>1.2.3b4</string>"
        "<key>CFBundlePackageType</key><string>APPL</string><key>CFBundleSignature</key><string>tst1</string><key>CFBundleName</key><string>Plain</string></dict></plist>\n");
    put(app, "Contents/MacOS/Test", "not a program");
    put(app, "Contents/MacOS/helper", "not a program either");
    put(app, "Contents/Resources/a.txt", "a");
    put(app, "Contents/Resources/sub/b.txt", "b");
    put(app, "Contents/Resources/English.lproj/c.txt", "c");
    put(app, "Contents/Resources/English.lproj/InfoPlist.strings", "CFBundleName = \"English Name\";\n");
    put(app, "Contents/Resources/fr.lproj/c.txt", "c");
    put(app, "Contents/Resources/de.lproj/c.txt", "c");
    put(app, "Contents/Resources/English.lproj/Localizable.strings", "\"hello\" = \"Hello there\";\n");
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)app, (CFIndex)strlen(app), true);
    CFBundleRef bundle = CFBundleCreate(NULL, url);
    printf("bundle %d id %s", bundle != NULL, text(CFBundleGetIdentifier(bundle)));
    UInt32 type = 0, creator = 0;
    CFBundleGetPackageInfo(bundle, &type, &creator);
    printf(" type %x %x version %x region %s\n", (unsigned)type, (unsigned)creator, (unsigned)CFBundleGetVersionNumber(bundle), text(CFBundleGetDevelopmentRegion(bundle)));
#define TAIL(u) (u ? strstr(text(CFURLCopyAbsoluteURL(u)), "Test.app") : "(null)")
    printf("executable %s", TAIL(CFBundleCopyExecutableURL(bundle)));
    printf(" helper %s", TAIL(CFBundleCopyAuxiliaryExecutableURL(bundle, CFSTR("helper"))));
    printf(" no helper %s\n", TAIL(CFBundleCopyAuxiliaryExecutableURL(bundle, CFSTR("nothing"))));
    printf("frameworks %s shared %s", TAIL(CFBundleCopyPrivateFrameworksURL(bundle)), TAIL(CFBundleCopySharedFrameworksURL(bundle)));
    printf(" support %s plugins %s", TAIL(CFBundleCopySharedSupportURL(bundle)), TAIL(CFBundleCopyBuiltInPlugInsURL(bundle)));
    printf(" files %s\n", TAIL(CFBundleCopySupportFilesDirectoryURL(bundle)));
    printf("resource %s", TAIL(CFBundleCopyResourceURL(bundle, CFSTR("a"), CFSTR("txt"), NULL)));
    printf(" sub %s", TAIL(CFBundleCopyResourceURL(bundle, CFSTR("b"), CFSTR("txt"), CFSTR("sub"))));
    printf(" missing %s", TAIL(CFBundleCopyResourceURL(bundle, CFSTR("b"), CFSTR("txt"), NULL)));
    printf(" french %s", TAIL(CFBundleCopyResourceURLForLocalization(bundle, CFSTR("c"), CFSTR("txt"), NULL, CFSTR("fr"))));
    printf(" italian %s\n", TAIL(CFBundleCopyResourceURLForLocalization(bundle, CFSTR("c"), CFSTR("txt"), NULL, CFSTR("it"))));
    CFMutableArrayRef sorted = CFArrayCreateMutableCopy(NULL, 0, CFBundleCopyBundleLocalizations(bundle));
    CFArraySortValues(sorted, CFRangeMake(0, CFArrayGetCount(sorted)), (CFComparatorFunction)CFStringCompare, NULL);
    printf("localizations %s", list(sorted));
    printf(" for French %s", list(CFBundleCopyLocalizationsForPreferences(sorted, strings("fr-CA", "de", NULL))));
    printf(" for Italian %s", list(CFBundleCopyLocalizationsForPreferences(sorted, strings("it", NULL, NULL))));
    printf(" of three %s", list(CFBundleCopyLocalizationsForPreferences(strings("en", "pt_BR", "zh_TW"), strings("pt", "zh-Hant", NULL))));
    printf(" preferred %s\n", list(CFBundleCopyPreferredLocalizationsFromArray(sorted)));
    printf("string %s missing %s", text(CFBundleCopyLocalizedString(bundle, CFSTR("hello"), CFSTR("none"), NULL)),
           text(CFBundleCopyLocalizedString(bundle, CFSTR("bye"), CFSTR("none"), NULL)));
    printf(" info %s plain %s\n", text(CFBundleGetValueForInfoDictionaryKey(bundle, kCFBundleNameKey)), text(CFDictionaryGetValue(CFBundleGetInfoDictionary(bundle), kCFBundleNameKey)));
    printf("executable key %s\n", text(CFDictionaryGetValue(CFBundleGetInfoDictionary(bundle), kCFBundleExecutableKey)));
    CFErrorRef error = NULL;
    printf("loaded %d preflight %d", CFBundleIsExecutableLoaded(bundle), CFBundlePreflightExecutable(bundle, &error));
    printf(" error %s %ld\n", error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0);
    error = NULL;
    printf("load %d", CFBundleLoadExecutableAndReturnError(bundle, &error));
    printf(" error %s %ld architectures %s\n", error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0, list(CFBundleCopyExecutableArchitectures(bundle)));
    CFBundleUnloadExecutable(bundle);
    printf("function %d\n", CFBundleGetFunctionPointerForName(bundle, CFSTR("x")) != NULL);
    printf("resource map %d", CFBundleOpenBundleResourceMap(bundle));
    SInt16 general = -2, local = -2;
    printf(" files %d", (int)CFBundleOpenBundleResourceFiles(bundle, &general, &local));
    printf(" %d %d\n", general, local);
    CFArrayRef all = CFBundleGetAllBundles();
    printf("listed %d main %d by id %d\n", CFArrayContainsValue(all, CFRangeMake(0, CFArrayGetCount(all)), bundle),
           CFArrayContainsValue(all, CFRangeMake(0, CFArrayGetCount(all)), CFBundleGetMainBundle()), CFBundleGetBundleWithIdentifier(CFSTR("org.s32.test")) == bundle);
    CFDictionaryRef direct = CFBundleCopyInfoDictionaryInDirectory(url);
    printf("direct %s\n", direct ? text(CFDictionaryGetValue(direct, CFSTR("CFBundleSignature"))) : "none");
    snprintf(command, sizeof(command), "/bin/rm -r %s", root);
    system(command);

    CFStringRef keys[] = {CFSTR("a"), CFSTR("b"), CFSTR("c")};
    CFNumberRef same = CFNumberCreate(NULL, kCFNumberIntType, &(int){7});
    const void *values[] = {same, same, CFSTR("x")};
    CFDictionaryRef dictionary = CFDictionaryCreate(NULL, (const void **)keys, values, 3, &kCFCopyStringDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("dictionary key %ld value %ld", CFDictionaryGetCountOfKey(dictionary, CFSTR("a")), CFDictionaryGetCountOfValue(dictionary, same));
    printf(" none %ld copy equal %d\n", CFDictionaryGetCountOfKey(dictionary, CFSTR("z")), CFEqual(dictionary, CFDictionaryCreateCopy(NULL, dictionary)));
    CFSetRef set = CFSetCreate(NULL, (const void *[]){CFSTR("one"), CFSTR("two"), CFSTR("one")}, 3, &kCFCopyStringSetCallBacks);
    printf("set %ld %d %d value %s\n", CFSetGetCount(set), CFSetContainsValue(set, CFSTR("two")), CFSetContainsValue(set, CFSTR("three")), text(CFSetGetValue(set, CFSTR("one"))));

    CFDictionaryRef info = CFDictionaryCreate(NULL, (const void *[]){kCFErrorLocalizedDescriptionKey, kCFErrorLocalizedFailureReasonKey, kCFErrorLocalizedRecoverySuggestionKey},
        (const void *[]){CFSTR("It broke"), CFSTR("a reason"), CFSTR("try again")}, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFErrorRef made = CFErrorCreate(NULL, CFSTR("own.domain"), 12, info);
    printf("error %s | %s | %s\n", text(CFErrorCopyDescription(made)), text(CFErrorCopyFailureReason(made)), text(CFErrorCopyRecoverySuggestion(made)));
    static const CFStringRef *const domains[] = {&kCFErrorDomainPOSIX, &kCFErrorDomainOSStatus, &kCFErrorDomainMach, &kCFErrorDomainCocoa};
    static const long codes[] = {2, -43, 5, 4};
    for (int k = 0; k < 4; ++k) {
        made = CFErrorCreate(NULL, *domains[k], codes[k], NULL);
        printf("%s: %s", text(*domains[k]), text(CFErrorCopyDescription(made)));
        printf(" | %s\n", text(CFErrorCopyFailureReason(made)));
    }
    made = CFErrorCreate(NULL, CFSTR("own.domain"), 12, NULL);
    printf("bare: %s | %s user info %ld\n", text(CFErrorCopyDescription(made)), text(CFErrorCopyFailureReason(made)), CFDictionaryGetCount(CFErrorCopyUserInfo(made)));

    CFNotificationCenterRef center = CFNotificationCenterGetLocalCenter();
    CFNotificationCenterAddObserver(center, (void *)5, on_note, CFSTR("ping"), NULL, 0);
    CFNotificationCenterAddObserver(center, (void *)6, on_note, NULL, CFSTR("thing"), 0);
    CFNotificationCenterPostNotification(center, CFSTR("ping"), CFSTR("other"), info, true);
    CFNotificationCenterPostNotification(center, CFSTR("pong"), CFSTR("thing"), NULL, true);
    CFNotificationCenterRemoveObserver(center, (void *)5, CFSTR("ping"), NULL);
    CFNotificationCenterPostNotification(center, CFSTR("ping"), NULL, NULL, true);
    printf("notes %d distributed %d same %d\n", notes, CFNotificationCenterGetDistributedCenter() != NULL,
           CFNotificationCenterGetDistributedCenter() == CFNotificationCenterGetDistributedCenter());

    CFWriteStreamRef out = CFWriteStreamCreateWithAllocatedBuffers(NULL, NULL);
    CFWriteStreamOpen(out);
    CFStringRef problem = NULL;
    CFIndex wrote = CFPropertyListWriteToStream(info, out, kCFPropertyListBinaryFormat_v1_0, &problem);
    CFDataRef bytes = CFWriteStreamCopyProperty(out, kCFStreamPropertyDataWritten);
    printf("binary list %ld same length %d", wrote > 0 ? 1L : wrote, CFDataGetLength(bytes) == wrote);
    CFReadStreamRef in = CFReadStreamCreateWithBytesNoCopy(NULL, CFDataGetBytePtr(bytes), CFDataGetLength(bytes), kCFAllocatorNull);
    CFReadStreamOpen(in);
    CFPropertyListFormat format = 0;
    error = NULL;
    CFPropertyListRef back = CFPropertyListCreateWithStream(NULL, in, 0, kCFPropertyListImmutable, &format, &error);
    printf(" back %d format %d error %d\n", back && CFEqual(back, info), (int)format, error != NULL);
    out = CFWriteStreamCreateWithAllocatedBuffers(NULL, NULL);
    CFWriteStreamOpen(out);
    wrote = CFPropertyListWrite(dictionary, out, kCFPropertyListXMLFormat_v1_0, 0, &error);
    printf("xml list %ld error %d", wrote, error != NULL);
    in = CFReadStreamCreateWithBytesNoCopy(NULL, (const UInt8 *)"{a = (", 6, kCFAllocatorNull);
    CFReadStreamOpen(in);
    error = NULL;
    back = CFPropertyListCreateWithStream(NULL, in, 0, kCFPropertyListImmutable, &format, &error);
    printf(" broken %d error %s %ld\n", back != NULL, error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0);

    printf("types %s %s %s %s\n", text(CFCopyTypeIDDescription(CFDataGetTypeID())), text(CFCopyTypeIDDescription(CFDateGetTypeID())), text(CFCopyTypeIDDescription(CFBundleGetTypeID())),
           text(CFCopyTypeIDDescription(CFErrorGetTypeID())));
    void *zone = CFAllocatorAllocate(kCFAllocatorMallocZone, 100, 0);
    printf("malloc zone %d preferred %ld\n", zone != NULL, CFAllocatorGetPreferredSizeForSize(kCFAllocatorMallocZone, 100, 0));
    CFAllocatorDeallocate(kCFAllocatorMallocZone, zone);
    CFAllocatorRef placed = CFAllocatorCreate(kCFAllocatorUseContext, &(CFAllocatorContext){0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL});
    printf("use context without allocate %d\n", placed != NULL);
    return 0;
}
