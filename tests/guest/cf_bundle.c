#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[256];
    if (!s) {
        printf("%s: (null)\n", label);
        return;
    }
    CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s: [%s]\n", label, buffer);
}

static void show_last(const char *label, CFURLRef url)
{
    if (!url) {
        printf("%s: (null)\n", label);
        return;
    }
    CFStringRef last = CFURLCopyLastPathComponent(url);
    show(label, last);
    CFRelease(last);
    CFRelease(url);
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static const char *info_plist =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\"><dict>\n"
    "<key>CFBundleIdentifier</key><string>com.example.cf-bundle-test</string>\n"
    "<key>CFBundleVersion</key><string>1.0.5</string>\n"
    "<key>CFBundleName</key><string>TestBundle</string>\n"
    "<key>CFBundleDevelopmentRegion</key><string>English</string>\n"
    "<key>CFBundlePackageType</key><string>BNDL</string>\n"
    "<key>CFBundleSignature</key><string>TEST</string>\n"
    "<key>Answer</key><integer>42</integer>\n"
    "</dict></plist>\n";

int main(void)
{
    CFBundleRef main_bundle = CFBundleGetMainBundle();
    printf("main bundle exists: %d same twice %d\n", main_bundle != NULL, main_bundle == CFBundleGetMainBundle());
    printf("main bundle type: %d\n", CFGetTypeID(main_bundle) == CFBundleGetTypeID());

    CFBundleRef cf = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.CoreFoundation"));
    printf("CoreFoundation bundle: %d\n", cf != NULL);
    CFIndex (*get_length)(CFStringRef) = (CFIndex(*)(CFStringRef))CFBundleGetFunctionPointerForName(cf, CFSTR("CFStringGetLength"));
    printf("function pointer: %d result %ld\n", get_length != NULL, get_length ? (long)get_length(CFSTR("four")) : -1L);
    printf("missing function: %d\n", CFBundleGetFunctionPointerForName(cf, CFSTR("NoSuchFunctionAnywhere")) == NULL);
    printf("executable loaded: %d\n", CFBundleIsExecutableLoaded(cf));

    char root[] = "/tmp/cf-bundle-test.XXXXXX";
    if (!mkdtemp(root)) return 1;
    char path[512];
    snprintf(path, sizeof(path), "%s/Test.bundle", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/English.lproj", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/sub", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Info.plist", root);
    write_file(path, info_plist);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/data.txt", root);
    write_file(path, "data\n");
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/sub/inner.png", root);
    write_file(path, "png\n");
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/English.lproj/Localizable.strings", root);
    write_file(path, "\"hello\" = \"Hello from the bundle\";\n\"count\" = \"%d items\";\n");

    snprintf(path, sizeof(path), "%s/Test.bundle", root);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), true);
    CFBundleRef b = CFBundleCreate(NULL, url);
    printf("bundle created: %d\n", b != NULL);
    show("identifier", CFBundleGetIdentifier(b));
    printf("version number: 0x%08x\n", (unsigned)CFBundleGetVersionNumber(b));
    show("name", CFBundleGetValueForInfoDictionaryKey(b, kCFBundleNameKey));
    show("version key", CFBundleGetValueForInfoDictionaryKey(b, kCFBundleVersionKey));
    CFNumberRef answer = CFBundleGetValueForInfoDictionaryKey(b, CFSTR("Answer"));
    int value = 0;
    if (answer) CFNumberGetValue(answer, kCFNumberIntType, &value);
    printf("answer: %d\n", value);
    CFDictionaryRef info = CFBundleGetInfoDictionary(b);
    printf("info has identifier: %d\n", info && CFDictionaryContainsKey(info, kCFBundleIdentifierKey));
    UInt32 type = 0, creator = 0;
    CFBundleGetPackageInfo(b, &type, &creator);
    printf("package: %.4s %.4s\n", (char[]){(char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type},
           (char[]){(char)(creator >> 24), (char)(creator >> 16), (char)(creator >> 8), (char)creator});
    show_last("resources dir", CFBundleCopyResourcesDirectoryURL(b));
    show_last("data resource", CFBundleCopyResourceURL(b, CFSTR("data"), CFSTR("txt"), NULL));
    show_last("sub resource", CFBundleCopyResourceURL(b, CFSTR("inner"), CFSTR("png"), CFSTR("sub")));
    show_last("missing resource", CFBundleCopyResourceURL(b, CFSTR("nothing"), CFSTR("here"), NULL));
    CFArrayRef pngs = CFBundleCopyResourceURLsOfType(b, CFSTR("png"), CFSTR("sub"));
    printf("png count: %ld\n", pngs ? (long)CFArrayGetCount(pngs) : -1L);
    if (pngs) CFRelease(pngs);
    CFStringRef hello = CFBundleCopyLocalizedString(b, CFSTR("hello"), CFSTR("fallback"), NULL);
    show("localized", hello);
    CFRelease(hello);
    CFStringRef missing = CFBundleCopyLocalizedString(b, CFSTR("absent"), CFSTR("fallback"), NULL);
    show("localized missing", missing);
    CFRelease(missing);
    CFStringRef count = CFBundleCopyLocalizedString(b, CFSTR("count"), NULL, NULL);
    CFStringRef formatted = CFStringCreateWithFormat(NULL, NULL, count, 3);
    show("localized format", formatted);
    CFRelease(formatted);
    CFRelease(count);
    show("development region", CFBundleGetDevelopmentRegion(b));
    CFArrayRef localizations = CFBundleCopyBundleLocalizations(b);
    printf("localizations: %ld\n", localizations ? (long)CFArrayGetCount(localizations) : -1L);
    if (localizations) CFRelease(localizations);
    printf("found by identifier: %d\n", CFBundleGetBundleWithIdentifier(CFSTR("com.example.cf-bundle-test")) == b);
    show_last("bundle url", CFBundleCopyBundleURL(b));
    CFDictionaryRef direct = CFBundleCopyInfoDictionaryInDirectory(url);
    show("info in directory", direct ? CFDictionaryGetValue(direct, kCFBundleIdentifierKey) : NULL);
    if (direct) CFRelease(direct);
    CFRelease(b);
    CFRelease(url);

    char file[512];
    const char *files[] = {"Contents/Resources/English.lproj/Localizable.strings", "Contents/Resources/sub/inner.png",
                           "Contents/Resources/data.txt", "Contents/Info.plist"};
    for (int k = 0; k < 4; ++k) {
        snprintf(file, sizeof(file), "%s/Test.bundle/%s", root, files[k]);
        unlink(file);
    }
    const char *dirs[] = {"Contents/Resources/English.lproj", "Contents/Resources/sub", "Contents/Resources", "Contents", ""};
    for (int k = 0; k < 5; ++k) {
        snprintf(file, sizeof(file), "%s/Test.bundle/%s", root, dirs[k]);
        rmdir(file);
    }
    printf("cleaned up: %d\n", rmdir(root) == 0);
    return 0;
}
