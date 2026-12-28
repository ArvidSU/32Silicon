#include "security.h"
#include "cf.h"
#include "../loader/loader.h"

#include <Security/Security.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* A program that asks who signed it means itself, not the runtime. macOS checks the original program's own signature here, which
   also covers the Info.plist it was signed with: a patched app keeps that in Original, laid out like a bundle around the program. */

static SecCodeRef self;       /* this process, which the program is given */
static SecStaticCodeRef own;  /* what every question about it is answered from */
static pthread_once_t once = PTHREAD_ONCE_INIT;

static CFURLRef url_of(const char *path) { return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false); }

static SecStaticCodeRef code_at(const char *path)
{
    int32_t type = CPU_TYPE_I386;
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt32Type, &type);
    const void *keys[] = {kSecCodeAttributeArchitecture}, *values[] = {number};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFURLRef url = url_of(path);
    SecStaticCodeRef code = NULL;
    if (url) SecStaticCodeCreateWithPathAndAttributes(url, kSecCSDefaultFlags, attributes, &code);
    if (url) CFRelease(url);
    CFRelease(attributes);
    CFRelease(number);
    return code;
}

static void find_own(void)
{
    char program[PATH_MAX], original[PATH_MAX];
    if (!loader_main || !realpath(loader_main->path, program)) return;
    snprintf(original, sizeof(original), "%.*s/Original", (int)(strrchr(program, '/') - program), program);
    if (access(original, R_OK) == 0) own = code_at(original);
    if (!own) own = code_at(program);
    if (own) SecCodeCopySelf(kSecCSDefaultFlags, &self);
}

static int is_own(CFTypeRef code) { return code && (code == (CFTypeRef)self || code == (CFTypeRef)own); }

BRIDGE(b_SecCodeCopySelf)
{
    pthread_once(&once, find_own);
    if (self && !A(c, 0) && A(c, 1)) {
        gw32(A(c, 1), cf_give(CFRetain(self)));
        R32(c, errSecSuccess);
        return;
    }
    SecCodeRef code = NULL;
    OSStatus s = A(c, 1) ? SecCodeCopySelf(A(c, 0), &code) : errSecCSObjectRequired;
    if (code) gw32(A(c, 1), cf_give(code));
    R32(c, (uint32_t)s);
}

/* like the check of a running program, it leaves out the resources */
static OSStatus check(CFTypeRef code, SecCSFlags flags, SecRequirementRef requirement, CFErrorRef *error)
{
    if (is_own(code))
        return SecStaticCodeCheckValidityWithErrors(own, (flags & (SecCSFlags)kSecCSConsiderExpiration) | kSecCSDoNotValidateResources,
                                                    requirement, error);
    return SecCodeCheckValidityWithErrors((SecCodeRef)code, flags, requirement, error);
}

BRIDGE(b_SecCodeCheckValidity)
{
    R32(c, (uint32_t)check(CFA(c, 0), A(c, 1), (SecRequirementRef)CFA(c, 2), NULL));
}

BRIDGE(b_SecCodeCheckValidityWithErrors)
{
    CFErrorRef error = NULL;
    OSStatus s = check(CFA(c, 0), A(c, 1), (SecRequirementRef)CFA(c, 2), A(c, 3) ? &error : NULL);
    if (error) gw32(A(c, 3), cf_give(error));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCodeCopyStaticCode)
{
    CFTypeRef code = CFA(c, 0);
    SecStaticCodeRef other = NULL;
    OSStatus s = errSecSuccess;
    if (is_own(code)) other = (SecStaticCodeRef)CFRetain(own);
    else s = SecCodeCopyStaticCode((SecCodeRef)code, A(c, 1), &other);
    if (other) gw32(A(c, 2), cf_give(other));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCodeCopyPath)
{
    CFTypeRef code = CFA(c, 0);
    CFURLRef url = NULL;
    OSStatus s = errSecSuccess;
    if (is_own(code)) {
        const char *path = loader_process.executable_path ? loader_process.executable_path : loader_main->path, *end = strstr(path, ".app/Contents/MacOS/");
        char bundle[PATH_MAX];
        snprintf(bundle, sizeof(bundle), "%.*s", end ? (int)(end + 4 - path) : (int)strlen(path), path);
        url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)bundle, (CFIndex)strlen(bundle), end != NULL);
    } else {
        s = SecCodeCopyPath((SecStaticCodeRef)code, A(c, 1), &url);
    }
    if (url) gw32(A(c, 2), cf_give(url));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCodeCopySigningInformation)
{
    CFTypeRef code = CFA(c, 0);
    CFDictionaryRef information = NULL;
    OSStatus s = SecCodeCopySigningInformation(is_own(code) ? own : (SecStaticCodeRef)code, A(c, 1), A(c, 2) ? &information : NULL);
    if (information) gw32(A(c, 2), cf_give(information));
    R32(c, (uint32_t)s);
}

static const struct bridge_def defs[] = {
    BFN("_SecCodeCopySelf", b_SecCodeCopySelf),
    BFN("_SecCodeCheckValidity", b_SecCodeCheckValidity),
    BFN("_SecCodeCheckValidityWithErrors", b_SecCodeCheckValidityWithErrors),
    BFN("_SecCodeCopyStaticCode", b_SecCodeCopyStaticCode),
    BFN("_SecCodeCopyPath", b_SecCodeCopyPath),
    BFN("_SecCodeCopySigningInformation", b_SecCodeCopySigningInformation),
};

void sec_code_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
