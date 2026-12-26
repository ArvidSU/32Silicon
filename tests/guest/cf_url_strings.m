// sdk: 10.6
// What the text of a file URL looks like, by the way the URL was made and by the way it is read.
#import <Foundation/Foundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[512];
    if (!s || !CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8)) strcpy(buffer, s ? "?" : "(null)");
    printf("  %s [%s]\n", label, buffer);
}

static void describe(const char *how, CFURLRef u)
{
    printf("%s\n", how);
    if (!u) {
        printf("  none\n");
        return;
    }
    show("string", CFURLGetString(u));
    show("scheme", CFURLCopyScheme(u));
    show("net location", CFURLCopyNetLocation(u));
    show("host", CFURLCopyHostName(u));
    show("path", CFURLCopyPath(u));
    show("file system path", CFURLCopyFileSystemPath(u, kCFURLPOSIXPathStyle));
    show("resource specifier", CFURLCopyResourceSpecifier(u));
    UInt8 bytes[256];
    CFRange with = {-7, -7}, host = CFURLGetByteRangeForComponent(u, kCFURLComponentHost, &with);
    CFIndex length = CFURLGetBytes(u, bytes, sizeof(bytes));
    printf("  bytes %ld [%.*s] host at %ld for %ld\n", (long)length, (int)(length > 0 ? length : 0), bytes, (long)host.location,
           (long)host.length);
    CFDataRef data = CFURLCreateData(NULL, u, kCFStringEncodingUTF8, true);
    printf("  data [%.*s]\n", data ? (int)CFDataGetLength(data) : 0, data ? (const char *)CFDataGetBytePtr(data) : "");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CFURLRef path = CFURLCreateWithFileSystemPath(NULL, CFSTR("/usr/share/a b.txt"), kCFURLPOSIXPathStyle, false);
    describe("from a path", path);
    CFURLRef folder = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/usr/lib", 8, true);
    describe("from a folder's bytes", folder);
    describe("from a string", CFURLCreateWithString(NULL, CFSTR("file:///usr/lib/x"), NULL));
    describe("from a string with localhost", CFURLCreateWithString(NULL, CFSTR("file://localhost/usr/lib/x"), NULL));
    describe("from bytes", CFURLCreateWithBytes(NULL, (const UInt8 *)"file:///usr/lib/x", 17, kCFStringEncodingUTF8, NULL));
    CFURLRef relative = CFURLCreateWithFileSystemPathRelativeToBase(NULL, CFSTR("x/y"), kCFURLPOSIXPathStyle, false, folder);
    describe("relative path", relative);
    describe("made absolute", CFURLCopyAbsoluteURL(relative));
    describe("relative string on a path", CFURLCopyAbsoluteURL(CFURLCreateWithString(NULL, CFSTR("../z"), folder)));
    describe("appended", CFURLCreateCopyAppendingPathComponent(NULL, folder, CFSTR("c d"), true));
    describe("last deleted", CFURLCreateCopyDeletingLastPathComponent(NULL, path));
    describe("extension appended", CFURLCreateCopyAppendingPathExtension(NULL, folder, CFSTR("e")));
    describe("extension deleted", CFURLCreateCopyDeletingPathExtension(NULL, path));
    describe("web", CFURLCreateWithString(NULL, CFSTR("http://example.com/x"), NULL));
    FSRef ref;
    FSPathMakeRef((const UInt8 *)"/usr/lib", &ref, NULL);
    describe("from an fsref", CFURLCreateFromFSRef(NULL, &ref));

    CFURLRef text = CFURLCreateWithString(NULL, CFSTR("file:///usr/lib/"), NULL);
    CFURLRef local = CFURLCreateWithString(NULL, CFSTR("file://localhost/usr/lib/"), NULL);
    CFURLRef again = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/usr/lib", 8, true);
    printf("equal: path and path %d path and string %d path and localhost %d string and localhost %d\n", CFEqual(folder, again),
           CFEqual(folder, text), CFEqual(folder, local), CFEqual(text, local));

    NSURL *ns = [NSURL fileURLWithPath:@"/usr/lib"];
    printf("nsurl %s host %s path %s is file %d\n", [[ns absoluteString] UTF8String], [[ns host] UTF8String], [[ns path] UTF8String],
           [ns isFileURL]);
    printf("relative string %s resource %s description %s\n", [[ns relativeString] UTF8String], [[ns resourceSpecifier] UTF8String],
           [[ns description] UTF8String]);
    NSURL *made = [NSURL URLWithString:@"file:///usr/lib/"];
    printf("nsurl from string %s host %s\n", [[made absoluteString] UTF8String], [[made host] UTF8String]);
    printf("nsurl appended %s\n", [[[ns URLByAppendingPathComponent:@"q r"] absoluteString] UTF8String]);
    printf("nsurl standardized %s\n", [[[[NSURL fileURLWithPath:@"/usr/lib/../bin"] standardizedURL] absoluteString] UTF8String]);
    NSURL *stored = [NSUnarchiver unarchiveObjectWithData:[NSArchiver archivedDataWithRootObject:ns]];
    printf("archived %s\n", [[stored absoluteString] UTF8String]);
    NSString *bundle = [[[NSBundle mainBundle] bundleURL] absoluteString];
    printf("bundle url starts %s\n", [[bundle substringToIndex:17] UTF8String]);
    NSURL *home = [[[NSFileManager defaultManager] URLsForDirectory:NSLibraryDirectory inDomains:NSLocalDomainMask] objectAtIndex:0];
    printf("file manager url %s\n", [[home absoluteString] UTF8String]);
    [pool release];
    return 0;
}
