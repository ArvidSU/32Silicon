// sdk: 10.6
// NSFileManager and CFURLEnumerator list a folder in the order of an HFS+ disk, ignoring case.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Foundation/Foundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

static void show(const char *l, id e)
{
    printf("%s:%s", l, e ? "" : " nil");
    for (id s in e) {
        if ([s isKindOfClass:[NSURL class]]) {
            NSString *p = [s path];
            NSRange r = [p rangeOfString:@"/en"];
            s = r.length ? [p substringFromIndex:NSMaxRange(r) + 7] : p;
        }
        printf(" %s", [s UTF8String]);
    }
    printf("\n");
}

int main(void)
{
    [[NSAutoreleasePool alloc] init];
    char t[] = "/tmp/enXXXXXX";
    mkdtemp(t);
    chdir(t);
    const char *ds[] = {"d", "d/B", "d/a", "skip", "App.app", "App.app/Contents", 0};
    for (int i = 0; ds[i]; i++)
        mkdir(ds[i], 0755);
    const char *n[] = {"d/a/two", "d/a/One", "d/file", "skip/inside", "zed", "Alone", ".hid", "App.app/Contents/x",
                       "._dot",   0};
    for (int i = 0; n[i]; i++) {
        int f = open(n[i], O_CREAT | O_WRONLY, 0644);
        write(f, "abcdefghijk", i + 1);
        close(f);
    }
    symlink("d", "link");
    symlink("nowhere", "dead");
    NSFileManager *m = [NSFileManager defaultManager];
    NSString *p = [NSString stringWithUTF8String:t];
    NSURL *u = [NSURL fileURLWithPath:p];
    NSError *err = nil;
    show("contents", [m contentsOfDirectoryAtPath:p error:0]);
    show("subpaths", [m subpathsAtPath:p]);
    show("subpathsOf", [m subpathsOfDirectoryAtPath:p error:0]);
    show("enumerator", [m enumeratorAtPath:p]);
    show("link", [m enumeratorAtPath:[p stringByAppendingString:@"/link"]]);
    show("link contents", [m contentsOfDirectoryAtPath:[p stringByAppendingString:@"/link"] error:0]);
    show("missing contents", [m contentsOfDirectoryAtPath:@"/nonexistent/x" error:&err]);
    printf("error %s %ld\n", [[err domain] UTF8String], (long)[err code]);
    err = nil;
    show("missing subpaths", [m subpathsAtPath:@"/nonexistent/x"]);
    show("missing subpathsOf", [m subpathsOfDirectoryAtPath:@"/nonexistent/x" error:&err]);
    printf("error %s %ld\n", [[err domain] UTF8String], (long)[err code]);
    show("missing enumerator", [m enumeratorAtPath:@"/nonexistent/x"]);
    show("file enumerator", [m enumeratorAtPath:[p stringByAppendingString:@"/zed"]]);
    err = nil;
    show("file contents", [m contentsOfDirectoryAtPath:[p stringByAppendingString:@"/zed"] error:&err]);
    printf("error %s %ld\n", [[err domain] UTF8String], (long)[err code]);
    NSDirectoryEnumerator *e = [m enumeratorAtPath:p];
    NSString *s;
    printf("walk:");
    while ((s = [e nextObject])) {
        printf(" %s/%d/%s%lld", [s UTF8String], (int)[e level], [[[e fileAttributes] fileType] UTF8String] + 10,
               [[e fileAttributes] fileSize] * ([[[e fileAttributes] fileType] isEqual:NSFileTypeRegular] ? 1 : 0));
        if ([s isEqual:@"skip"] || [s isEqual:@"d/B"])
            [e skipDescendents];
    }
    printf(" dir %s end %d\n", [[[e directoryAttributes] fileType] UTF8String], [e nextObject] == nil);
    NSArray *k = [NSArray arrayWithObject:NSURLNameKey];
    show("urls", [m contentsOfDirectoryAtURL:u includingPropertiesForKeys:k options:0 error:0]);
    show("urls no hidden", [m contentsOfDirectoryAtURL:u
                               includingPropertiesForKeys:nil
                                                  options:NSDirectoryEnumerationSkipsHiddenFiles
                                                    error:0]);
    show("url enum", [m enumeratorAtURL:u includingPropertiesForKeys:k options:0 errorHandler:0]);
    show("url enum shallow", [m enumeratorAtURL:u
                                 includingPropertiesForKeys:k
                                                    options:NSDirectoryEnumerationSkipsSubdirectoryDescendants
                                               errorHandler:0]);
    show("url enum packages hidden", [m enumeratorAtURL:u
                                         includingPropertiesForKeys:k
                                                            options:NSDirectoryEnumerationSkipsPackageDescendants |
                                                                    NSDirectoryEnumerationSkipsHiddenFiles
                                                       errorHandler:0]);
    NSDirectoryEnumerator *ue = [m enumeratorAtURL:u includingPropertiesForKeys:k options:0 errorHandler:0];
    NSURL *x;
    printf("url walk:");
    while ((x = [ue nextObject])) {
        printf(" %s/%d", [[x lastPathComponent] UTF8String], (int)[ue level]);
        if ([[x lastPathComponent] isEqual:@"d"])
            [ue skipDescendants];
    }
    printf("\n");
    CFURLEnumeratorRef en = CFURLEnumeratorCreateForDirectoryURL(0, (CFURLRef)u, kCFURLEnumeratorDescendRecursively, 0);
    CFURLRef o;
    printf("cf recursive:");
    int r;
    while ((r = CFURLEnumeratorGetNextURL(en, &o, 0)) == kCFURLEnumeratorSuccess)
        printf(" %s/%d", [[(NSURL *)o lastPathComponent] UTF8String], (int)CFURLEnumeratorGetDescendentLevel(en));
    printf(" end %d changed %d\n", r, CFURLEnumeratorGetSourceDidChange(en));
    en = CFURLEnumeratorCreateForDirectoryURL(
        0, (CFURLRef)u,
        kCFURLEnumeratorDescendRecursively | kCFURLEnumeratorSkipInvisibles | kCFURLEnumeratorSkipPackageContents, 0);
    printf("cf post:");
    while ((r = CFURLEnumeratorGetNextURL(en, &o, 0)) == kCFURLEnumeratorSuccess)
        printf(" %s/%d", o ? [[(NSURL *)o lastPathComponent] UTF8String] : "-", r);
    printf(" end %d\n", r);
    return 0;
}
