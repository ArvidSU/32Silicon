#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned char hidden[80]; } TestFSRef;
extern OSStatus LSFindApplicationForInfo(OSType creator, CFStringRef bundle, CFStringRef name, TestFSRef *ref,
                                         CFURLRef *url);
extern OSStatus LSGetApplicationForURL(CFURLRef url, UInt32 roles, TestFSRef *ref, CFURLRef *app);
extern OSStatus LSGetApplicationForInfo(OSType type, OSType creator, CFStringRef extension, UInt32 roles,
                                        TestFSRef *ref, CFURLRef *app);
extern OSStatus FSRefMakePath(const TestFSRef *ref, unsigned char *path, UInt32 max);

static int ends_with(CFURLRef url, const char *suffix)
{
    char path[1024] = "";
    if (!url || !CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof(path))) return 0;
    size_t n = strlen(path), m = strlen(suffix);
    return n >= m && !strcmp(path + n - m, suffix);
}

int main(void)
{
    TestFSRef ref;
    CFURLRef url = NULL;
    OSStatus err = LSFindApplicationForInfo(0, CFSTR("com.apple.finder"), NULL, &ref, &url);
    unsigned char path[1024] = "";
    FSRefMakePath(&ref, path, sizeof(path));
    printf("finder by bundle %d, url %d, ref %d\n", (int)err, ends_with(url, "/Finder.app"),
           strstr((char *)path, "Finder.app") != NULL);
    if (url) CFRelease(url);
    url = NULL;
    err = LSFindApplicationForInfo(0, NULL, CFSTR("Finder"), NULL, &url);
    printf("by name %d\n", (int)err);
    if (url) CFRelease(url);
    url = NULL;
    err = LSFindApplicationForInfo(0, CFSTR("com.example.s32.missing"), NULL, NULL, &url);
    printf("missing %d, url %d\n", (int)err, url == NULL);
    char file[1024];
    snprintf(file, sizeof(file), "%s/s32-ls-apps.txt", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    FILE *f = fopen(file, "w");
    if (f) {
        fputs("text\n", f);
        fclose(f);
    }
    CFURLRef text = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)file, strlen(file), false);
    CFURLRef app = NULL;
    err = LSGetApplicationForURL(text, 0xFFFFFFFF, NULL, &app);
    printf("text file app %d, is app %d\n", (int)err, ends_with(app, ".app"));
    CFRelease(text);
    remove(file);
    if (app) CFRelease(app);
    app = NULL;
    err = LSGetApplicationForInfo(0, 0, CFSTR("txt"), 0xFFFFFFFF, NULL, &app);
    printf("txt extension app %d, is app %d\n", (int)err, ends_with(app, ".app"));
    if (app) CFRelease(app);
    app = NULL;
    err = LSGetApplicationForInfo(0, 'S32?', NULL, 0xFFFFFFFF, NULL, &app);
    printf("unknown creator %d, app %d\n", (int)err, app == NULL);
    return 0;
}
