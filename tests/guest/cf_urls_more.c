#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *text(CFTypeRef value)
{
    static char ring[8][600];
    static int turn;
    char *out = ring[turn++ & 7];
    if (!value) return "(null)";
    CFStringRef s = CFGetTypeID(value) == CFStringGetTypeID() ? CFRetain(value)
                    : CFGetTypeID(value) == CFURLGetTypeID() ? CFRetain(CFURLGetString(value)) : CFCopyDescription(value);
    if (!CFStringGetCString(s, out, 600, kCFStringEncodingUTF8)) strcpy(out, "(too long)");
    CFRelease(s);
    return out;
}

static void hex(CFDataRef data)
{
    if (!data) { printf("(null)\n"); return; }
    for (CFIndex k = 0; k < CFDataGetLength(data); ++k) printf("%c", CFDataGetBytePtr(data)[k]);
    printf(" [%ld]\n", CFDataGetLength(data));
}

static void show(const char *name, CFURLRef url)
{
    if (!url) { printf("%s: (null)\n", name); return; }
    CFURLRef base = CFURLGetBaseURL(url);
    printf("%s: %s base %s dir %d\n", name, text(url), text(base), CFURLHasDirectoryPath(url));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *spec = "http://john:s%20cret@www.example.com:8080/a%20b/c.html;p?q=1#frag";
    CFURLRef url = CFURLCreateWithBytes(NULL, (const UInt8 *)spec, (CFIndex)strlen(spec), kCFStringEncodingUTF8, NULL);
    show("bytes", url);
    printf("user %s", text(CFURLCopyUserName(url)));
    printf(" password %s", text(CFURLCopyPassword(url)));
    printf(" host %s port %d\n", text(CFURLCopyHostName(url)), (int)CFURLGetPortNumber(url));
    printf("scheme %s net %s path %s", text(CFURLCopyScheme(url)), text(CFURLCopyNetLocation(url)), text(CFURLCopyPath(url)));
    printf(" params %s query %s fragment %s\n", text(CFURLCopyParameterString(url, CFSTR(""))), text(CFURLCopyQueryString(url, CFSTR(""))),
           text(CFURLCopyFragment(url, CFSTR(""))));
    printf("specifier %s\n", text(CFURLCopyResourceSpecifier(url)));
    CFURLRef relative = CFURLCreateWithBytes(NULL, (const UInt8 *)"../x/y.txt", 10, kCFStringEncodingUTF8, url);
    show("relative", relative);
    show("absolute", CFURLCopyAbsoluteURL(relative));
    show("bad", CFURLCreateWithBytes(NULL, (const UInt8 *)"a b", 3, kCFStringEncodingUTF8, NULL));
    printf("data plain: "); hex(CFURLCreateData(NULL, url, kCFStringEncodingUTF8, false));
    printf("data escaped: "); hex(CFURLCreateData(NULL, url, kCFStringEncodingUTF8, true));
    CFRange separators, range;
    static const CFURLComponentType parts[] = {kCFURLComponentScheme, kCFURLComponentNetLocation, kCFURLComponentPath,
        kCFURLComponentResourceSpecifier, kCFURLComponentUser, kCFURLComponentPassword, kCFURLComponentUserInfo, kCFURLComponentHost,
        kCFURLComponentPort, kCFURLComponentParameterString, kCFURLComponentQuery, kCFURLComponentFragment};
    for (int k = 0; k < 12; ++k) {
        range = CFURLGetByteRangeForComponent(url, parts[k], &separators);
        printf("%d:%ld,%ld/%ld,%ld ", k, range.location, range.length, separators.location, separators.length);
    }
    printf("\nescapes: ");
    CFStringRef escaped = CFSTR("a%20b%2Fc%C3%A9%41%zz");
    printf("%s | ", text(CFURLCreateStringByReplacingPercentEscapes(NULL, escaped, CFSTR(""))));
    CFStringRef good = CFSTR("a%20b%2Fc%C3%A9%41");
    printf("%s | ", text(CFURLCreateStringByReplacingPercentEscapes(NULL, good, CFSTR(""))));
    printf("%s | ", text(CFURLCreateStringByReplacingPercentEscapes(NULL, good, CFSTR("/ "))));
    printf("%s | ", text(CFURLCreateStringByReplacingPercentEscapesUsingEncoding(NULL, good, CFSTR(""), kCFStringEncodingISOLatin1)));
    printf("%s\n", text(CFURLCreateStringByReplacingPercentEscapesUsingEncoding(NULL, good, NULL, kCFStringEncodingUTF8)));
    printf("add escapes: %s", text(CFURLCreateStringByAddingPercentEscapes(NULL, CFSTR("a b/c?d=e&f\xc3\xa9%"), NULL, NULL, kCFStringEncodingUTF8)));
    printf(" %s", text(CFURLCreateStringByAddingPercentEscapes(NULL, CFSTR("a b/c?d=e&f"), CFSTR(" "), CFSTR("/?&"), kCFStringEncodingUTF8)));
    printf(" %s\n", text(CFURLCreateStringByAddingPercentEscapes(NULL, CFSTR("caf\xc3\xa9"), NULL, NULL, kCFStringEncodingISOLatin1)));

    CFURLRef base = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/base"), kCFURLPOSIXPathStyle, true);
    show("base", base);
    CFURLRef child = CFURLCreateWithFileSystemPathRelativeToBase(NULL, CFSTR("in side/file.txt"), kCFURLPOSIXPathStyle, false, base);
    show("child", child);
    printf("child path %s absolute %s\n", text(CFURLCopyFileSystemPath(child, kCFURLPOSIXPathStyle)),
           text(CFURLCopyFileSystemPath(CFURLCopyAbsoluteURL(child), kCFURLPOSIXPathStyle)));
    show("rooted", CFURLCreateWithFileSystemPathRelativeToBase(NULL, CFSTR("/etc"), kCFURLPOSIXPathStyle, true, base));
    show("no base", CFURLCreateWithFileSystemPathRelativeToBase(NULL, CFSTR("/etc/x"), kCFURLPOSIXPathStyle, false, NULL));
    printf("hfs %s windows %s\n", text(CFURLCopyFileSystemPath(CFURLCopyAbsoluteURL(child), kCFURLHFSPathStyle)) + strlen("Macintosh HD") * 0,
           text(CFURLCopyFileSystemPath(CFURLCopyAbsoluteURL(child), kCFURLWindowsPathStyle)));
    show("append", CFURLCreateCopyAppendingPathComponent(NULL, base, CFSTR("more things"), true));
    show("extension", CFURLCreateCopyAppendingPathExtension(NULL, child, CFSTR("gz")));
    show("no extension", CFURLCreateCopyDeletingPathExtension(NULL, child));
    show("no last", CFURLCreateCopyDeletingLastPathComponent(NULL, child));
    show("folder extension", CFURLCreateCopyAppendingPathExtension(NULL, base, CFSTR("app")));
    show("folder without", CFURLCreateCopyDeletingPathExtension(NULL, base));
    printf("last %s extension %s\n", text(CFURLCopyLastPathComponent(child)), text(CFURLCopyPathExtension(child)));
    printf("folder extension of none %s\n", text(CFURLCopyPathExtension(base)));

    char folder[] = "/tmp/s32urls.XXXXXX", path[200];
    mkdtemp(folder);
    snprintf(path, sizeof(path), "%s/one.txt", folder);
    CFURLRef file = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"hello", 5);
    SInt32 code = 77;
    printf("write %d", CFURLWriteDataAndPropertiesToResource(file, data, NULL, &code));
    printf(" code %d\n", (int)code);
    CFDataRef back = NULL;
    CFDictionaryRef info = NULL;
    const void *names[] = {kCFURLFileExists, kCFURLFileLength};
    CFArrayRef wanted = CFArrayCreate(NULL, names, 2, &kCFTypeArrayCallBacks);
    printf("read %d", CFURLCreateDataAndPropertiesFromResource(NULL, file, &back, &info, wanted, &code));
    printf(" code %d properties %ld exists %d length ", (int)code, info ? CFDictionaryGetCount(info) : -1L,
           info && CFDictionaryGetValue(info, kCFURLFileExists) == kCFBooleanTrue);
    int number = -1;
    if (info && CFDictionaryGetValue(info, kCFURLFileLength)) CFNumberGetValue(CFDictionaryGetValue(info, kCFURLFileLength), kCFNumberIntType, &number);
    printf("%d ", number);
    hex(back);
    FSRef ref;
    memset(&ref, 0, sizeof(ref));
    printf("fsref %d", CFURLGetFSRef(file, &ref));
    CFURLRef from = CFURLCreateFromFSRef(NULL, &ref);
    printf(" same file %d\n", from && !strcmp(strrchr(text(from), '/'), "/one.txt"));
    CFURLRef missing = CFURLCreateCopyAppendingPathExtension(NULL, file, CFSTR("no"));
    printf("fsref of missing %d", CFURLGetFSRef(missing, &ref));
    printf(" web %d\n", CFURLGetFSRef(url, &ref));

    CFErrorRef error = NULL;
    CFDataRef mark = CFURLCreateBookmarkData(NULL, file, 0, NULL, NULL, &error);
    printf("bookmark %d error %d", mark != NULL && CFDataGetLength(mark) > 100, error != NULL);
    Boolean stale = 9;
    CFURLRef found = mark ? CFURLCreateByResolvingBookmarkData(NULL, mark, 0, NULL, NULL, &stale, &error) : NULL;
    printf(" found %d stale %d\n", found && !strcmp(strrchr(text(found), '/'), "/one.txt"), stale);
    char moved[200];
    snprintf(moved, sizeof(moved), "%s/two.txt", folder);
    rename(path, moved);
    found = mark ? CFURLCreateByResolvingBookmarkData(NULL, mark, 0, NULL, NULL, &stale, &error) : NULL;
    printf("moved: %s stale %d\n", found ? strrchr(text(found), '/') : "none", stale);
    unlink(moved);
    error = NULL;
    found = mark ? CFURLCreateByResolvingBookmarkData(NULL, mark, 0, NULL, NULL, &stale, &error) : NULL;
    printf("deleted: %d error %s %ld\n", found != NULL, error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0);
    error = NULL;
    mark = CFURLCreateBookmarkData(NULL, file, 0, NULL, NULL, &error);
    printf("bookmark of missing: %d error %s %ld\n", mark != NULL, error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0);
    error = NULL;
    found = CFURLCreateByResolvingBookmarkData(NULL, data, 0, NULL, NULL, &stale, &error);
    printf("junk bookmark: %d error %s %ld\n", found != NULL, error ? text(CFErrorGetDomain(error)) : "none", error ? CFErrorGetCode(error) : 0);
    CFURLRef dir = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)folder, (CFIndex)strlen(folder), true);
    CFURLRef alias = CFURLCreateCopyAppendingPathComponent(NULL, dir, CFSTR("alias"), false);
    error = NULL;
    mark = CFURLCreateBookmarkData(NULL, dir, kCFURLBookmarkCreationSuitableForBookmarkFile, NULL, NULL, &error);
    printf("file bookmark %d", mark != NULL);
    printf(" written %d", mark && CFURLWriteBookmarkDataToFile(mark, alias, 0, &error));
    CFDataRef read = CFURLCreateBookmarkDataFromFile(NULL, alias, &error);
    printf(" read %d", read != NULL);
    found = read ? CFURLCreateByResolvingBookmarkData(NULL, read, 0, NULL, NULL, &stale, &error) : NULL;
    printf(" found %d\n", found != NULL);
    char aliased[200];
    snprintf(aliased, sizeof(aliased), "%s/alias", folder);
    unlink(aliased);
    printf("destroy missing %d", CFURLDestroyResource(file, &code));
    printf(" code %d\n", (int)code);
    rmdir(folder);
    printf("type %d %s\n", CFGetTypeID(url) == CFURLGetTypeID(), text(CFCopyTypeIDDescription(CFURLGetTypeID())));
    return 0;
}
