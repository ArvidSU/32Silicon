// sdk: 10.6
// framework: Security
// framework: CoreFoundation
#include <CoreFoundation/CoreFoundation.h>
#include <Security/CodeSigning.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    SecCodeRef code = NULL, again = NULL;
    printf("self %d %d\n", (int)SecCodeCopySelf(kSecCSDefaultFlags, &code), code != NULL);
    printf("same again %d %d\n", (int)SecCodeCopySelf(kSecCSDefaultFlags, &again), CFEqual(code, again));
    printf("without a signature %d\n", (int)SecCodeCheckValidity(code, kSecCSDefaultFlags, NULL));
    SecRequirementRef maker = NULL;
    printf("requirement %d\n", (int)SecRequirementCreateWithString(CFSTR("anchor apple generic"), kSecCSDefaultFlags, &maker));
    printf("nor by a maker %d\n", (int)SecCodeCheckValidity(code, kSecCSDefaultFlags, maker));
    CFErrorRef error = NULL;
    OSStatus s = SecCodeCheckValidityWithErrors(code, kSecCSDefaultFlags, NULL, &error);
    printf("with an error %d %d\n", (int)s, error ? (int)CFErrorGetCode(error) : 0);
    SecStaticCodeRef fixed = NULL;
    printf("static code %d %d\n", (int)SecCodeCopyStaticCode(code, kSecCSDefaultFlags, &fixed), fixed != NULL);
    CFURLRef url = NULL;
    char path[1024] = "";
    s = SecCodeCopyPath(fixed, kSecCSDefaultFlags, &url);
    if (url) CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof(path));
    const char *name = strrchr(path, '/');
    printf("path %d %d\n", (int)s, name && !strncmp(name + 1, "security_code", 13));
    CFDictionaryRef facts = NULL;
    s = SecCodeCopySigningInformation(fixed, kSecCSSigningInformation, &facts);
    printf("facts %d, an identifier %d\n", (int)s, facts && CFDictionaryContainsKey(facts, kSecCodeInfoIdentifier));
    printf("types %d %d\n", CFGetTypeID(code) == SecCodeGetTypeID(), CFGetTypeID(fixed) == SecStaticCodeGetTypeID());
    if (facts) CFRelease(facts);
    CFRelease(url);
    CFRelease(fixed);
    CFRelease(maker);
    CFRelease(again);
    CFRelease(code);
    return 0;
}
