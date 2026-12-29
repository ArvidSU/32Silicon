// Calls that read the CF objects in an array, given arrays made with no callbacks. Expected output is the same program built natively.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <CoreServices/CoreServices.h>
#include <CoreVideo/CoreVideo.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdio.h>
#include <string.h>

static CFArrayRef pair(const void *a, const void *b)
{
    const void *values[] = {a, b};
    return CFArrayCreate(NULL, values, b ? 2 : 1, NULL);
}

static void first(const char *what, CFArrayRef a)
{
    char text[100] = "none";
    if (a && CFArrayGetCount(a)) CFStringGetCString(CFArrayGetValueAtIndex(a, 0), text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s: %d, first %s\n", what, a ? (int)CFArrayGetCount(a) : -1, text);
    if (a) CFRelease(a);
}

static void changed(ConstFSEventStreamRef stream, void *info, size_t n, void *paths, const FSEventStreamEventFlags *flags, const FSEventStreamEventId *ids) {}

static void streams(void)
{
    CFArrayRef paths = pair(CFSTR("/private/tmp"), CFSTR("/private/var/tmp"));
    FSEventStreamRef s = FSEventStreamCreate(NULL, changed, NULL, paths, kFSEventStreamEventIdSinceNow, 1, kFSEventStreamCreateFlagNone);
    printf("stream %d\n", s != NULL);
    if (s) {
        first("watched", FSEventStreamCopyPathsBeingWatched(s));
        CFArrayRef out = pair(CFSTR("/private/tmp/left-out"), NULL);
        printf("excluded %d\n", FSEventStreamSetExclusionPaths(s, out));
        CFRelease(out);
        FSEventStreamRelease(s);
    }
    CFRelease(paths);
    paths = pair(CFSTR("private/tmp"), NULL);
    s = FSEventStreamCreateRelativeToDevice(NULL, changed, NULL, 1, paths, kFSEventStreamEventIdSinceNow, 1, kFSEventStreamCreateFlagNone);
    printf("stream on a device %d\n", s != NULL);
    if (s) FSEventStreamRelease(s);
    CFRelease(paths);
}

static void gradient(void)
{
    static const CGFloat red[] = {1, 0, 0, 1}, blue[] = {0, 0, 1, 1};
    unsigned char p[8 * 4] = {0};
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGColorRef a = CGColorCreate(space, red), b = CGColorCreate(space, blue);
    CFArrayRef colors = pair(a, b);
    CGGradientRef g = CGGradientCreateWithColors(space, colors, NULL);
    CGContextRef c = CGBitmapContextCreate(p, 8, 1, 8, 32, space, kCGImageAlphaPremultipliedLast);
    if (g) CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(8, 0), 0);
    printf("gradient %d, red to blue %d %d\n", g != NULL, p[0] > 200 && p[2] < 60, p[28] < 60 && p[30] > 200);
    CGGradientRelease(g);
    CGContextRelease(c);
    CFRelease(colors);
    CGColorRelease(a);
    CGColorRelease(b);
    CGColorSpaceRelease(space);
}

static void bundles(void)
{
    CFArrayRef offered = pair(CFSTR("en"), CFSTR("de")), wanted = pair(CFSTR("de"), NULL);
    first("for preferences", CFBundleCopyLocalizationsForPreferences(offered, wanted));
    CFArrayRef a = CFBundleCopyPreferredLocalizationsFromArray(wanted);
    printf("preferred %d\n", a ? (int)CFArrayGetCount(a) : -1);
    if (a) CFRelease(a);
    CFArrayRef names = pair(CFSTR("CFRetain"), CFSTR("no such function"));
    void *found[2] = {0};
    CFBundleGetFunctionPointersForNames(CFBundleGetBundleWithIdentifier(CFSTR("com.apple.CoreFoundation")), names, found);
    printf("functions %d %d\n", found[0] != NULL, found[1] != NULL);
    CFRelease(names);
    CFRelease(offered);
    CFRelease(wanted);
}

static void others(void)
{
    CFStringRef key = CFSTR("S32PlainArrayKey");
    CFPreferencesSetAppValue(key, CFSTR("kept"), kCFPreferencesCurrentApplication);
    CFArrayRef keys = pair(key, NULL);
    CFDictionaryRef d = CFPreferencesCopyMultiple(keys, kCFPreferencesCurrentApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("preferences %d\n", d ? (int)CFDictionaryGetCount(d) : -1);
    CFRelease(d);
    CFRelease(keys);
    CFPreferencesSetAppValue(key, NULL, kCFPreferencesCurrentApplication);
    FSRef ref;
    keys = pair(kLSItemDisplayName, NULL);
    d = NULL;
    FSPathMakeRef((const UInt8 *)"/Applications", &ref, NULL);
    OSStatus err = LSCopyItemAttributes(&ref, kLSRolesAll, keys, &d);
    printf("item attributes %d, %d\n", (int)err, d ? (int)CFDictionaryGetCount(d) : -1);
    if (d) CFRelease(d);
    CFRelease(keys);
}

static CFDictionaryRef one(CFStringRef key, int value)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &value);
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)&key, (const void **)&n, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(n);
    return d;
}

static void generated(void)
{
    CTFontDescriptorRef font = CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica"), 12);
    CFArrayRef a = pair(font, NULL);
    CTFontCollectionRef fonts = CTFontCollectionCreateWithFontDescriptors(a, NULL);
    CFArrayRef found = fonts ? CTFontCollectionCreateMatchingFontDescriptors(fonts) : NULL;
    printf("fonts %d\n", found && CFArrayGetCount(found) > 0);
    if (found) CFRelease(found);
    if (fonts) CFRelease(fonts);
    CFRelease(a);
    CFRelease(font);

    CFDictionaryRef w = one(kCVPixelBufferWidthKey, 64), h = one(kCVPixelBufferHeightKey, 32), both = NULL;
    a = pair(w, h);
    int width = 0, height = 0;
    CVReturn err = CVPixelBufferCreateResolvedAttributesDictionary(NULL, a, &both);
    CFNumberRef n = both ? CFDictionaryGetValue(both, kCVPixelBufferWidthKey) : NULL;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &width);
    n = both ? CFDictionaryGetValue(both, kCVPixelBufferHeightKey) : NULL;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &height);
    printf("pixel buffer %d, %d by %d\n", (int)err, width, height);
    if (both) CFRelease(both);
    CFRelease(a);
    CFRelease(w);
    CFRelease(h);

    a = pair(CFSTR("Setup:/System"), CFSTR("no such key"));
    CFDictionaryRef values = SCDynamicStoreCopyMultiple(NULL, a, NULL);
    printf("dynamic store %d\n", values ? (int)CFDictionaryGetCount(values) : -1);
    if (values) CFRelease(values);
    CFRelease(a);

    // Window numbers, not objects.
    a = pair((const void *)1, (const void *)0x7ffffff0);
    found = CGWindowListCreateDescriptionFromArray(a);
    printf("window numbers %d\n", found != NULL);
    if (found) CFRelease(found);
    CFRelease(a);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    streams();
    gradient();
    bundles();
    others();
    generated();
    return 0;
}
