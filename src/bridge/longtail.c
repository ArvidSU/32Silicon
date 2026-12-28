#include "cf.h"
#include "carbon_files.h"
#include "longtail.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <Security/Security.h>
#include <dlfcn.h>
#include <limits.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int is_type(const void *o, CFTypeID type) { return o && !cf_is_tagged(o) && CFGetTypeID(o) == type; }

static void *security_symbol(const char *name)
{
    static void *image;
    if (!image) image = dlopen("/System/Library/Frameworks/Security.framework/Security", RTLD_LAZY | RTLD_GLOBAL);
    return image ? dlsym(image, name) : NULL;
}

static void attribute_list(struct gcall *c)
{
    MDItemRef item = (MDItemRef)CFA(c, 0);
    if (!is_type(item, MDItemGetTypeID())) {
        R32(c, 0);
        return;
    }
    CFMutableArrayRef names = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (unsigned k = 1; k < 1024; ++k) {
        uint32_t word = gr32(c->sp + 4 * (k + 1));
        if (!word) break;
        CFTypeRef name = s32_cf_from_guest(word);
        if (name) CFArrayAppendValue(names, name);
    }
    CFDictionaryRef result = MDItemCopyAttributes(item, names);
    CFRelease(names);
    RGIVE(c, result);
}

BRIDGE(b_MDItemCopyAttributeList) { attribute_list(c); }

BRIDGE(b_MDItemCreate)
{
    CFStringRef path = CFA(c, 1);
    RGIVE(c, is_type(path, CFStringGetTypeID()) ? MDItemCreate(cf_allocator_in(A(c, 0)), path) : NULL);
}

BRIDGE(b_MDItemCreateWithURL)
{
    CFURLRef url = CFA(c, 1);
    RGIVE(c, is_type(url, CFURLGetTypeID()) ? MDItemCreateWithURL(cf_allocator_in(A(c, 0)), url) : NULL);
}

BRIDGE(b_MDItemCopyAttribute)
{
    MDItemRef item = (MDItemRef)CFA(c, 0);
    CFStringRef name = CFA(c, 1);
    RGIVE(c, is_type(item, MDItemGetTypeID()) && name ? MDItemCopyAttribute(item, name) : NULL);
}

BRIDGE(b_MDItemCopyAttributes)
{
    MDItemRef item = (MDItemRef)CFA(c, 0);
    CFArrayRef names = cf_array_of_objects(CFA(c, 1));
    RGIVE(c, is_type(item, MDItemGetTypeID()) && names ? MDItemCopyAttributes(item, names) : NULL);
    if (names) CFRelease(names);
}

BRIDGE(b_MDItemCopyAttributeNames)
{
    MDItemRef item = (MDItemRef)CFA(c, 0);
    RGIVE(c, is_type(item, MDItemGetTypeID()) ? MDItemCopyAttributeNames(item) : NULL);
}

BRIDGE(b_KCMakeKCRefFromFSSpec)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    char path[PATH_MAX];
    int16_t e = s32_spec_path(A(c, 0), path, sizeof(path));
    if (e != noErr && e != fnfErr) {
        R32(c, (uint32_t)errSecNoSuchKeychain);
        return;
    }
    FILE *file = fopen(path, "rb");
    char magic[4] = "";
    int is_keychain = file && fread(magic, 1, 4, file) == 4 && !memcmp(magic, "kych", 4);
    if (file) fclose(file);
    if (!is_keychain) {
        gw32(A(c, 1), 0);
        R32(c, (uint32_t)errSecInvalidKeychain);
        return;
    }
    OSStatus (*open_keychain)(const char *, SecKeychainRef *) = security_symbol("SecKeychainOpen");
    SecKeychainRef keychain = NULL;
    OSStatus status = open_keychain ? open_keychain(path, &keychain) : unimpErr;
    if (status == noErr) gw32(A(c, 1), cf_give(keychain));
    R32(c, (uint32_t)status);
}

BRIDGE(b_SSLGetTrustedRoots)
{
    SSLContextRef context = (SSLContextRef)CFA(c, 0);
    CFTypeID (*context_type)(void) = security_symbol("SSLContextGetTypeID");
    OSStatus (*copy_roots)(SSLContextRef, CFArrayRef *) = security_symbol("SSLCopyTrustedRoots");
    if (!A(c, 1) || !context_type || !copy_roots || !is_type(context, context_type())) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFArrayRef roots = NULL;
    OSStatus status = copy_roots(context, &roots);
    if (status == noErr) {
        for (CFIndex k = 0; roots && k < CFArrayGetCount(roots); ++k) CFRetain(CFArrayGetValueAtIndex(roots, k));
        gw32(A(c, 1), cf_give(roots));
    }
    R32(c, (uint32_t)status);
}

BRIDGE(b_MDItemGetTypeID) { R32(c, (uint32_t)MDItemGetTypeID()); }

BRIDGE(b_KCCountKeychains) { R32(c, KCCountKeychains()); }
BRIDGE(b_KCIsInteractionAllowed) { R32(c, KCIsInteractionAllowed()); }

/* SDL asks the window server not to act on the system's shortcuts while it has the keyboard. They stay on. */
BRIDGE(b_CGSDefaultConnection) { R32(c, 1); }
BRIDGE(b_CGSSetGlobalHotKeyOperatingMode) { R32(c, 0); }

static const struct bridge_def defs[] = {
    BFN("__CGSDefaultConnection", b_CGSDefaultConnection),
    BFN("_CGSSetGlobalHotKeyOperatingMode", b_CGSSetGlobalHotKeyOperatingMode),
    BFN("_MDItemGetTypeID", b_MDItemGetTypeID),
    BFN("_KCCountKeychains", b_KCCountKeychains),
    BFN("_KCIsInteractionAllowed", b_KCIsInteractionAllowed),
    BFN("_MDItemCopyAttributeList", b_MDItemCopyAttributeList),
    BFN("___MDItemCopyAttributesEllipsis1", b_MDItemCopyAttributeList),
    BFN("_MDItemCreate", b_MDItemCreate),
    BFN("_MDItemCreateWithURL", b_MDItemCreateWithURL),
    BFN("_MDItemCopyAttribute", b_MDItemCopyAttribute),
    BFN("_MDItemCopyAttributes", b_MDItemCopyAttributes),
    BFN("_MDItemCopyAttributeNames", b_MDItemCopyAttributeNames),
    BFN("_KCMakeKCRefFromFSSpec", b_KCMakeKCRefFromFSSpec),
    BFN("_SSLGetTrustedRoots", b_SSLGetTrustedRoots),
};

void longtail_bridges_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}

void bridge_longtail_register(void)
{
    longtail_bridges_register();
    url_access_register();
    objc_longtail_init();
    qt_capture_register();
    obsolete_register();
    mach_rest_register();
    ae_desc_register();
    dictionary_register();
}
