#include "objc.h"
#include "../loader/loader.h"

#include <string.h>

CFStringRef s32_prefs_current_application(void)
{
    static CFStringRef name;
    if (name) return name;
    const char *bundle_path = s32_guest_bundle_path();
    if (bundle_path) {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)bundle_path,
                                                               (CFIndex)strlen(bundle_path), true);
        CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
        CFStringRef identifier = bundle ? CFBundleGetIdentifier(bundle) : NULL;
        if (identifier) name = CFStringCreateCopy(NULL, identifier);
        if (bundle) CFRelease(bundle);
        if (url) CFRelease(url);
    }
    if (!name) {
        const char *exe = loader_process.executable_path;
        const char *base = exe ? strrchr(exe, '/') : NULL;
        base = base ? base + 1 : exe ? exe : "32silicon";
        name = CFStringCreateWithCString(NULL, base, kCFStringEncodingUTF8);
    }
    return name;
}
