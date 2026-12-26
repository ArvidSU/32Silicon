// sdk: 10.6
// Everything that lists a folder does it in the order of an HFS+ disk: by name, ignoring case.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Foundation/Foundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <fts.h>
#include <glob.h>
#include <sys/stat.h>

int main(void)
{
    [[NSAutoreleasePool alloc] init];
    char t[] = "/tmp/rdXXXXXX";
    mkdtemp(t);
    chdir(t);
    const char *n[] = {"zeta", "Alpha", "beta",    "Gamma", "delta", "_under", "10",   "9",     "a b",
                       "a.b",  "A-b",   ".hidden", "eta",   "Eps",   "theta",  "iota", "kappa", 0};
    for (int i = 0; n[i]; i++) {
        if (i % 5 == 4)
            mkdir(n[i], 0755);
        else
            close(open(n[i], O_CREAT | O_WRONLY, 0644));
    }
    DIR *d = opendir(".");
    struct dirent *e;
    printf("readdir:");
    while ((e = readdir(d)))
        printf(" %s", e->d_name);
    closedir(d);
    struct dirent **l;
    int c = scandir(".", &l, 0, 0);
    printf("\nscandir:");
    for (int i = 0; i < c; i++)
        printf(" %s", l[i]->d_name);
    char *p[] = {".", 0};
    FTS *f = fts_open(p, FTS_PHYSICAL | FTS_NOCHDIR, 0);
    FTSENT *x;
    printf("\nfts:");
    while ((x = fts_read(f)))
        printf(" %s", x->fts_name);
    printf("\nfts_children:");
    f = fts_open(p, FTS_PHYSICAL | FTS_NOCHDIR, 0);
    fts_read(f);
    for (x = fts_children(f, 0); x; x = x->fts_link)
        printf(" %s", x->fts_name);
    glob_t g;
    glob("*", GLOB_NOSORT, 0, &g);
    printf("\nglob nosort:");
    for (int i = 0; i < (int)g.gl_pathc; i++)
        printf(" %s", g.gl_pathv[i]);
    glob("*", 0, 0, &g);
    printf("\nglob:");
    for (int i = 0; i < (int)g.gl_pathc; i++)
        printf(" %s", g.gl_pathv[i]);
    NSFileManager *m = [NSFileManager defaultManager];
    printf("\nNSFileManager:");
    for (NSString *s in [m contentsOfDirectoryAtPath:@"." error:0])
        printf(" %s", [s UTF8String]);
    printf("\ndirectoryContents:");
    for (NSString *s in [m directoryContentsAtPath:@"."])
        printf(" %s", [s UTF8String]);
    printf("\nsubpaths:");
    for (NSString *s in [m subpathsAtPath:@"."])
        printf(" %s", [s UTF8String]);
    printf("\nenumerator:");
    for (NSString *s in [m enumeratorAtPath:@"."])
        printf(" %s", [s UTF8String]);
    printf("\nurls:");
    for (NSURL *s in [m contentsOfDirectoryAtURL:[NSURL fileURLWithPath:@"."]
                      includingPropertiesForKeys:0
                                         options:0
                                           error:0])
        printf(" %s", [[s lastPathComponent] UTF8String]);
    printf("\nurl enumerator:");
    for (NSURL *s in [m enumeratorAtURL:[NSURL fileURLWithPath:@"."]
             includingPropertiesForKeys:0
                                options:0
                           errorHandler:0])
        printf(" %s", [[s lastPathComponent] UTF8String]);
    CFURLRef u = CFURLCreateFromFileSystemRepresentation(0, (UInt8 *)t, strlen(t), 1);
    CFURLEnumeratorRef en = CFURLEnumeratorCreateForDirectoryURL(0, u, 0, 0);
    CFURLRef o;
    printf("\nCFURLEnumerator:");
    while (CFURLEnumeratorGetNextURL(en, &o, 0) == kCFURLEnumeratorSuccess)
        printf(" %s", [[(NSURL *)o lastPathComponent] UTF8String]);
    CFArrayRef a = CFURLCreatePropertyFromResource(0, u, kCFURLFileDirectoryContents, 0);
    printf("\nCFURL contents:");
    for (NSURL *s in (NSArray *)a)
        printf(" %s", [[s lastPathComponent] UTF8String]);
    FSRef r;
    FSPathMakeRef((UInt8 *)t, &r, 0);
    FSIterator it;
    FSOpenIterator(&r, kFSIterateFlat, &it);
    HFSUniStr255 nm[40];
    ItemCount got = 0;
    FSGetCatalogInfoBulk(it, 40, &got, 0, 0, 0, 0, 0, nm);
    printf("\nbulk:");
    for (int i = 0; i < (int)got; i++)
        printf(" %s", [[NSString stringWithCharacters:nm[i].unicode length:nm[i].length] UTF8String]);
    printf("\n");
    return 0;
}
