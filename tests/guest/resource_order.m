// sdk: 10.6
// Bundle resources and plug-ins come in the order of an HFS+ disk within each folder.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Foundation/Foundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
static char base[] = "/tmp/bnXXXXXX";

static void show(const char *l, NSArray *e)
{
    printf("%s:%s", l, e ? "" : " nil");
    for (id s in e) {
        if ([s isKindOfClass:[NSURL class]])
            s = [s path];
        NSRange r = [s rangeOfString:@"/T.app/"];
        printf(" %s", [r.length ? [s substringFromIndex:NSMaxRange(r)] : s UTF8String]);
    }
    printf("\n");
}

int main(void)
{
    [[NSAutoreleasePool alloc] init];
    mkdtemp(base);
    chdir(base);
    const char *ds[] = {"T.app",
                        "T.app/Contents",
                        "T.app/Contents/Resources",
                        "T.app/Contents/Resources/Sub",
                        "T.app/Contents/Resources/en.lproj",
                        "T.app/Contents/PlugIns",
                        "T.app/Contents/PlugIns/Z.bundle",
                        "T.app/Contents/PlugIns/a.bundle",
                        "T.app/Contents/PlugIns/M.bundle",
                        0};
    for (int i = 0; ds[i]; i++)
        mkdir(ds[i], 0755);
    const char *n[] = {
        "zeta.txt",  "Alpha.txt", "beta.txt",         "img10.png",        "img9.png", "Img1.png", "Sub/z.txt",
        "Sub/A.txt", "Sub/m.txt", "en.lproj/loc.txt", "en.lproj/Bee.txt", "noext",    0};
    for (int i = 0; n[i]; i++) {
        char p[200];
        sprintf(p, "T.app/Contents/Resources/%s", n[i]);
        close(open(p, O_CREAT | O_WRONLY, 0644));
    }
    FILE *f = fopen("T.app/Contents/Info.plist", "w");
    fprintf(f, "<?xml version=\"1.0\"?><plist "
               "version=\"1.0\"><dict><key>CFBundleIdentifier</key><string>t.t</string><key>CFBundleDevelopmentRegion</"
               "key><string>en</string></dict></plist>");
    fclose(f);
    NSBundle *b = [NSBundle bundleWithPath:[[NSString stringWithUTF8String:base] stringByAppendingString:@"/T.app"]];
    show("txt", [b pathsForResourcesOfType:@"txt" inDirectory:nil]);
    show("png", [b pathsForResourcesOfType:@"png" inDirectory:nil]);
    show("sub", [b pathsForResourcesOfType:@"txt" inDirectory:@"Sub"]);
    show("all", [b pathsForResourcesOfType:nil inDirectory:nil]);
    show("sub all", [b pathsForResourcesOfType:nil inDirectory:@"Sub"]);
    show("plugins", [NSBundle pathsForResourcesOfType:@"bundle" inDirectory:[b builtInPlugInsPath]]);
    CFBundleRef c = CFBundleCreate(0, (CFURLRef)[NSURL fileURLWithPath:[b bundlePath]]);
    show("cf txt", (NSArray *)CFBundleCopyResourceURLsOfType(c, CFSTR("txt"), 0));
    show("cf sub", (NSArray *)CFBundleCopyResourceURLsOfType(c, CFSTR("txt"), CFSTR("Sub")));
    show("cf in dir", (NSArray *)CFBundleCopyResourceURLsOfTypeInDirectory((CFURLRef)[b bundleURL], CFSTR("txt"), 0));
    CFArrayRef a = CFBundleCreateBundlesFromDirectory(0, (CFURLRef)[NSURL fileURLWithPath:[b builtInPlugInsPath]],
                                                      CFSTR("bundle"));
    printf("bundles:");
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++)
        printf(" %s", [[[(NSURL *)CFBundleCopyBundleURL((CFBundleRef)CFArrayGetValueAtIndex(a, i)) absoluteURL]
                          lastPathComponent] UTF8String]);
    printf("\n");
    show("cf loc", (NSArray *)CFBundleCopyResourceURLsOfTypeForLocalization(c, CFSTR("txt"), 0, CFSTR("en")));
    return 0;
}
