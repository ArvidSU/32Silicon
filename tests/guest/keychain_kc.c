// sdk: 10.6
// The Keychain Manager on a keychain reference to a scratch file that is not a keychain:
// references from an FSRef and through an alias, the keychain's name and status, and
// releasing. Nothing creates, unlocks or changes a keychain, reads the default one or
// touches the search list (No host side effects); under 32Silicon only, invalid references
// are rejected before the host sees them. The first part's expected output is the host
// running the program natively (clang -arch arm64, which skips the second part); the second
// part's comes from KeychainCore.h's error codes and docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char path[1024];
    snprintf(path, sizeof(path), "%s/scratch.keychain", tmp);
    FILE *f = fopen(path, "w");
    fputs("not a keychain", f);
    fclose(f);
    FSRef ref;
    printf("fsref %d\n", (int)FSPathMakeRef((const UInt8 *)path, &ref, NULL));
    KCRef kc = NULL;
    printf("from fsref %d %d\n", (int)KCMakeKCRefFromFSRef(&ref, &kc), kc != NULL);
    UInt32 status = 77;
    OSStatus err = KCGetStatus(kc, &status);
    printf("status %d %u\n", (int)err, (unsigned)status);
    Str255 name;
    memset(name, 0, sizeof(name));
    err = KCGetKeychainName(kc, name);
    printf("name %d %.*s\n", (int)err, name[0], (const char *)name + 1);
    char cname[256] = "";
    err = kcgetkeychainname(kc, cname);
    size_t cl = strlen(cname);
    printf("c name %d ends with file %d\n", (int)err, cl > 17 && !strcmp(cname + cl - 17, "/scratch.keychain"));
    AliasHandle alias = NULL;
    err = KCMakeAliasFromKCRef(kc, &alias);
    printf("alias %d %d\n", (int)err, alias != NULL);
    KCRef again = NULL;
    err = alias ? KCMakeKCRefFromAlias(alias, &again) : -1;
    Str255 name2;
    memset(name2, 0, sizeof(name2));
    if (again) KCGetKeychainName(again, name2);
    printf("from alias %d same name %d\n", (int)err, again && !memcmp(name, name2, (size_t)name[0] + 1));
    printf("release %d cleared %d\n", (int)KCReleaseKeychain(&kc), kc == NULL);
    if (again) KCReleaseKeychain(&again);
    unlink(path);

    if (!getenv("S32_HEADLESS")) return 0;
    printf("lock nil %d add nil %d keychain of nil %d\n", (int)KCLock(NULL), (int)KCAddItem(NULL), (int)KCGetKeychain(NULL, &kc));
    printf("name of nil %d release nil %d\n", (int)KCGetKeychainName(NULL, name), (int)KCReleaseKeychain(NULL));
    return 0;
}
