// sdk: 10.6
// Uniform type identifiers, display names and what Launch Services says about files.
#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *text(CFTypeRef s)
{
    static char out[4][512];
    static int turn;
    char *p = out[turn++ & 3];
    if (!s)
        return "(null)";
    if (CFGetTypeID(s) != CFStringGetTypeID())
        return "(other)";
    CFStringGetCString(s, p, 512, kCFStringEncodingUTF8);
    return p;
}

static void identifiers(void)
{
    static const char *const extensions[] = {
        "txt",  "TXT", "jpg", "jpeg",  "png",   "gif", "tiff", "bmp",    "ico",       "icns", "pdf",    "rtf",
        "html", "xml", "mp3", "mov",   "avi",   "mp4", "app",  "bundle", "framework", "zip",  "c",      "h",
        "m",    "cpp", "sh",  "plist", "dfont", "psd", "tga",  "pict",   "webloc",    "",     "s32none"};
    for (int k = 0; k < (int)(sizeof(extensions) / sizeof(extensions[0])); ++k) {
        CFStringRef e = CFStringCreateWithCString(NULL, extensions[k], kCFStringEncodingUTF8);
        CFStringRef type = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, e, NULL);
        int dynamic = type && CFStringHasPrefix(type, CFSTR("dyn."));
        printf("%s: %s", extensions[k], dynamic ? "dynamic" : text(type));
        if (type) {
            printf(" extension %s", text(UTTypeCopyPreferredTagWithClass(type, kUTTagClassFilenameExtension)));
            printf(" mime %s", text(UTTypeCopyPreferredTagWithClass(type, kUTTagClassMIMEType)));
            printf(" image %d text %d data %d\n", UTTypeConformsTo(type, kUTTypeImage),
                   UTTypeConformsTo(type, kUTTypeText), UTTypeConformsTo(type, kUTTypeData));
        } else {
            printf("\n");
        }
    }
    static const char *const sounds[] = {"wav", "aif", "aiff", "m4a", "caf"};
    for (int k = 0; k < 5; ++k) {
        CFStringRef type = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassFilenameExtension, CFStringCreateWithCString(NULL, sounds[k], kCFStringEncodingUTF8), NULL);
        printf("%s audio %d image %d\n", sounds[k], UTTypeConformsTo(type, kUTTypeAudio),
               UTTypeConformsTo(type, kUTTypeImage));
    }
    static const OSType types[] = {'TEXT', 'JPEG', 'PNGf', 'GIFf', 'TIFF', 'PICT', 'MooV', 'AIFF', 'fold', '????'};
    for (int k = 0; k < 10; ++k) {
        CFStringRef tag = UTCreateStringForOSType(types[k]);
        CFStringRef type = UTTypeCreatePreferredIdentifierForTag(kUTTagClassOSType, tag, NULL);
        printf("%s: %s", text(tag), type && CFStringHasPrefix(type, CFSTR("dyn.")) ? "dynamic" : text(type));
        printf(" back %d\n", UTGetOSTypeFromString(tag) == types[k]);
    }
    printf("mime image/png %s audio/mpeg %s\n",
           text(UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("image/png"), NULL)),
           text(UTTypeCreatePreferredIdentifierForTag(kUTTagClassMIMEType, CFSTR("audio/mpeg"), NULL)));
    printf("png is image %d data %d item %d text %d\n", UTTypeConformsTo(kUTTypePNG, kUTTypeImage),
           UTTypeConformsTo(kUTTypePNG, kUTTypeData), UTTypeConformsTo(kUTTypePNG, kUTTypeItem),
           UTTypeConformsTo(kUTTypePNG, kUTTypeText));
    printf("itself %d case %d unknown %d\n", UTTypeConformsTo(kUTTypePNG, kUTTypePNG),
           UTTypeConformsTo(CFSTR("PUBLIC.PNG"), kUTTypeImage), UTTypeConformsTo(CFSTR("com.none"), kUTTypeData));
    printf("equal %d %d %d\n", UTTypeEqual(kUTTypePNG, CFSTR("Public.Png")), UTTypeEqual(kUTTypePNG, kUTTypeJPEG),
           UTTypeEqual(CFSTR("a.b"), CFSTR("A.B")));
    printf("described %d, %s, %s\n", UTTypeCopyDescription(kUTTypePNG) != NULL,
           text(UTTypeCopyDescription(kUTTypeApplication)), text(UTTypeCopyDescription(CFSTR("com.none"))));
    printf("numbers %s %s '%s' %u\n", text(UTCreateStringForOSType(0)), text(UTCreateStringForOSType(0x61626364)),
           text(UTCreateStringForOSType('ab  ')), (unsigned)UTGetOSTypeFromString(CFSTR("abc")));
}

static char base[1024];

static CFURLRef item(const char *name, int kind)
{
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", base, name);
    if (kind == 1) {
        FILE *f = fopen(path, "w");
        if (f)
            fputs("x", f), fclose(f);
    } else if (kind == 2) {
        mkdir(path, 0755);
    }
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), kind == 2);
}

static void items(void)
{
    static const struct {
        const char *name;
        int kind;
    } all[] = {{"plain.txt", 1},   {"none", 1},         {"folder", 2},   {"folder.with.dots", 2},
               {"Game.app", 2},    {"thing.bundle", 2}, {".hidden", 1},  {"slash:name.txt", 1},
               {"missing.txt", 0}, {"sheet.xls", 1},    {"photo.JPG", 1}};

    for (int k = 0; k < (int)(sizeof(all) / sizeof(all[0])); ++k) {
        CFURLRef url = item(all[k].name, all[k].kind);
        CFStringRef name = NULL;
        printf("%s: %d", all[k].name, (int)LSCopyDisplayNameForURL(url, &name));
        printf(" '%s'", text(name));
        LSItemInfoRecord info;
        memset(&info, 0, sizeof(info));
        int err = LSCopyItemInfoForURL(url, kLSRequestAllInfo, &info);
        printf(" info %d flags %x type %x creator %x extension %s\n", err, (unsigned)(info.flags & 0xfff),
               (unsigned)info.filetype, (unsigned)info.creator, text(info.extension));
        FSRef ref;
        if (CFURLGetFSRef(url, &ref)) {
            name = NULL;
            printf("  by reference %d", (int)LSCopyDisplayNameForRef(&ref, &name));
            printf(" '%s'", text(name));
            CFTypeRef value = NULL;
            printf(" type %d", (int)LSCopyItemAttribute(&ref, kLSRolesAll, kLSItemContentType, &value));
            printf(" %s", value && CFStringHasPrefix(value, CFSTR("dyn.")) ? "dynamic" : text(value));
            value = NULL;
            printf(" extension hidden %d",
                   (int)LSCopyItemAttribute(&ref, kLSRolesAll, kLSItemExtensionIsHidden, &value));
            printf(" %d", value ? CFBooleanGetValue(value) : -1);
            printf("\n");
        }
    }
    UniChar u[64];
    static const char *const names[] = {"a.txt",     "none",       ".hidden", "two.tar.gz",
                                        "trailing.", "space .txt", "a.t xt",  "a."};
    for (int k = 0; k < 8; ++k) {
        int n = 0;
        for (; names[k][n]; ++n)
            u[n] = names[k][n];
        UniCharCount start = 99;
        printf("extension of %s: %d", names[k], (int)LSGetExtensionInfo(n, u, &start));
        printf(" %ld\n", start == kLSInvalidExtensionIndex ? -1 : (long)start);
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    snprintf(base, sizeof(base), "%s/items", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdir(base, 0755);
    identifiers();
    items();
    return 0;
}
