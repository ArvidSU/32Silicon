#include <Carbon/Carbon.h>
#include <Security/Security.h>

#include "bridge.h"
#include "carbon_files.h"
#include "cf.h"
#include "handles.h"
#include "../cpu/cpu.h"

#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

extern OSStatus host_FSPathMakeRef(const UInt8 *, FSRef *, Boolean *) __asm("_FSPathMakeRef");
extern OSStatus host_FSRefMakePath(const FSRef *, UInt8 *, UInt32) __asm("_FSRefMakePath");

#define FAIL(c, v)                      \
    do {                                \
        R32(c, (uint32_t)(int32_t)(v)); \
        return;                         \
    } while (0)

static uint32_t guest_call(const char *name, uint32_t *args, unsigned n)
{
    uint32_t fn = bridge_lookup(name);
    return fn ? (uint32_t)cpu_call(fn, args, n) : 0;
}

static CFTypeRef typed(struct gcall *c, unsigned i, CFTypeID type)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == type ? o : NULL;
}

#define KEYCHAIN(i) ((KCRef)typed(c, i, SecKeychainGetTypeID()))
#define ITEM(i) ((KCItemRef)typed(c, i, SecKeychainItemGetTypeID()))

static void *ptr(uint32_t g) { return g ? g2h(g) : NULL; }

static void give(uint32_t out, CFTypeRef o)
{
    if (out) gw32(out, o ? cf_give(o) : 0);
    else if (o) CFRelease(o);
}

static OSStatus item_result(OSStatus err, KCItemRef item, uint32_t out)
{
    give(out, err ? NULL : item);
    if (err && item) CFRelease(item);
    return err;
}

static uint8_t *pascal_host(uint32_t p)
{
    if (!p) return NULL;
    uint8_t *s = malloc(256);
    memcpy(s, g2h(p), (size_t)gr8(p) + 1);
    return s;
}

static const char *cstr(uint32_t p) { return p ? (const char *)g2h(p) : NULL; }

#define OUT_ITEM(i) KCItemRef item = NULL; KCItemRef *item_out = A(c, i) ? &item : NULL
#define DONE_ITEM(i, call) R32(c, (uint32_t)item_result((call), item, A(c, i)))

BRIDGE(b_KCAddGenericPassword)
{
    uint8_t *service = pascal_host(A(c, 0)), *account = pascal_host(A(c, 1));
    OUT_ITEM(4);
    OSStatus err = KCAddGenericPassword(service, account, A(c, 2), ptr(A(c, 3)), item_out);
    free(service);
    free(account);
    DONE_ITEM(4, err);
}

BRIDGE(b_kcaddgenericpassword)
{
    OUT_ITEM(4);
    DONE_ITEM(4, kcaddgenericpassword(cstr(A(c, 0)), cstr(A(c, 1)), A(c, 2), ptr(A(c, 3)), item_out));
}

BRIDGE(b_KCAddInternetPassword)
{
    uint8_t *server = pascal_host(A(c, 0)), *domain = pascal_host(A(c, 1)), *account = pascal_host(A(c, 2));
    OUT_ITEM(8);
    OSStatus err = KCAddInternetPassword(server, domain, account, (UInt16)A(c, 3), A(c, 4), A(c, 5), A(c, 6), ptr(A(c, 7)),
                                         item_out);
    free(server);
    free(domain);
    free(account);
    DONE_ITEM(8, err);
}

BRIDGE(b_kcaddinternetpassword)
{
    OUT_ITEM(8);
    DONE_ITEM(8, kcaddinternetpassword(cstr(A(c, 0)), cstr(A(c, 1)), cstr(A(c, 2)), (UInt16)A(c, 3), A(c, 4), A(c, 5),
                                       A(c, 6), ptr(A(c, 7)), item_out));
}

BRIDGE(b_KCAddInternetPasswordWithPath)
{
    uint8_t *server = pascal_host(A(c, 0)), *domain = pascal_host(A(c, 1)), *account = pascal_host(A(c, 2));
    uint8_t *path = pascal_host(A(c, 3));
    OUT_ITEM(9);
    OSStatus err = KCAddInternetPasswordWithPath(server, domain, account, path, (UInt16)A(c, 4), A(c, 5), A(c, 6), A(c, 7),
                                                 ptr(A(c, 8)), item_out);
    free(server);
    free(domain);
    free(account);
    free(path);
    DONE_ITEM(9, err);
}

BRIDGE(b_kcaddinternetpasswordwithpath)
{
    OUT_ITEM(9);
    DONE_ITEM(9, kcaddinternetpasswordwithpath(cstr(A(c, 0)), cstr(A(c, 1)), cstr(A(c, 2)), cstr(A(c, 3)), (UInt16)A(c, 4),
                                               A(c, 5), A(c, 6), A(c, 7), ptr(A(c, 8)), item_out));
}

BRIDGE(b_KCAddAppleSharePassword)
{
    uint8_t *address = pascal_host(A(c, 1)), *server = pascal_host(A(c, 2)), *volume = pascal_host(A(c, 3));
    uint8_t *account = pascal_host(A(c, 4));
    OUT_ITEM(7);
    OSStatus err = KCAddAppleSharePassword(ptr(A(c, 0)), address, server, volume, account, A(c, 5), ptr(A(c, 6)), item_out);
    free(address);
    free(server);
    free(volume);
    free(account);
    DONE_ITEM(7, err);
}

BRIDGE(b_kcaddapplesharepassword)
{
    OUT_ITEM(7);
    DONE_ITEM(7, kcaddapplesharepassword(ptr(A(c, 0)), cstr(A(c, 1)), cstr(A(c, 2)), cstr(A(c, 3)), cstr(A(c, 4)), A(c, 5),
                                         ptr(A(c, 6)), item_out));
}

BRIDGE(b_KCAddItem)
{
    KCItemRef item = ITEM(0);
    R32(c, item ? (uint32_t)KCAddItem(item) : (uint32_t)errSecInvalidItemRef);
}

BRIDGE(b_KCCopyItem)
{
    KCItemRef item = ITEM(0);
    KCRef dest = KEYCHAIN(1);
    if (!item) FAIL(c, errSecInvalidItemRef);
    if (A(c, 1) && !dest) FAIL(c, errSecInvalidKeychain);
    KCItemRef copy = NULL;
    OSStatus err = KCCopyItem(item, dest, A(c, 2) ? &copy : NULL);
    R32(c, (uint32_t)item_result(err, copy, A(c, 2)));
}

BRIDGE(b_KCCreateKeychain)
{
    uint8_t *password = pascal_host(A(c, 0));
    KCRef kc = NULL;
    OSStatus err = KCCreateKeychain(password, A(c, 1) ? &kc : NULL);
    free(password);
    give(A(c, 1), err ? NULL : kc);
    R32(c, (uint32_t)err);
}

BRIDGE(b_kccreatekeychain)
{
    KCRef kc = NULL;
    OSStatus err = kccreatekeychain(cstr(A(c, 0)), A(c, 1) ? &kc : NULL);
    give(A(c, 1), err ? NULL : kc);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCUnlock)
{
    if (A(c, 0) && !KEYCHAIN(0)) FAIL(c, errSecInvalidKeychain);
    uint8_t *password = pascal_host(A(c, 1));
    OSStatus err = KCUnlock(KEYCHAIN(0), password);
    free(password);
    R32(c, (uint32_t)err);
}

BRIDGE(b_kcunlock)
{
    if (A(c, 0) && !KEYCHAIN(0)) FAIL(c, errSecInvalidKeychain);
    R32(c, (uint32_t)kcunlock(KEYCHAIN(0), cstr(A(c, 1))));
}

BRIDGE(b_KCLock)
{
    KCRef kc = KEYCHAIN(0);
    R32(c, kc ? (uint32_t)KCLock(kc) : (uint32_t)errSecInvalidKeychain);
}

BRIDGE(b_KCChangeSettings)
{
    KCRef kc = KEYCHAIN(0);
    if (A(c, 0) && !kc) FAIL(c, errSecInvalidKeychain);
    R32(c, (uint32_t)KCChangeSettings(kc));
}

BRIDGE(b_KCGetStatus)
{
    KCRef kc = KEYCHAIN(0);
    if (A(c, 0) && !kc) FAIL(c, errSecInvalidKeychain);
    UInt32 status = 0;
    OSStatus err = KCGetStatus(kc, A(c, 1) ? &status : NULL);
    if (A(c, 1) && !err) gw32(A(c, 1), status);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCGetDefaultKeychain)
{
    if (!A(c, 0)) FAIL(c, paramErr);
    KCRef kc = NULL;
    OSStatus err = KCGetDefaultKeychain(&kc);
    give(A(c, 0), err ? NULL : kc);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCSetDefaultKeychain)
{
    KCRef kc = KEYCHAIN(0);
    R32(c, kc ? (uint32_t)KCSetDefaultKeychain(kc) : (uint32_t)errSecInvalidKeychain);
}

BRIDGE(b_KCGetIndKeychain)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    KCRef kc = NULL;
    OSStatus err = KCGetIndKeychain((UInt16)A(c, 0), &kc);
    give(A(c, 1), err ? NULL : kc);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCGetKeychain)
{
    KCItemRef item = ITEM(0);
    if (!item) FAIL(c, errSecInvalidItemRef);
    if (!A(c, 1)) FAIL(c, paramErr);
    KCRef kc = NULL;
    OSStatus err = KCGetKeychain(item, &kc);
    give(A(c, 1), err ? NULL : kc);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCGetKeychainName)
{
    KCRef kc = KEYCHAIN(0);
    if (!kc) FAIL(c, errSecInvalidKeychain);
    if (!A(c, 1)) FAIL(c, paramErr);
    uint8_t name[256] = {0};
    OSStatus err = KCGetKeychainName(kc, name);
    if (!err) memcpy(g2h(A(c, 1)), name, (size_t)name[0] + 1);
    R32(c, (uint32_t)err);
}

BRIDGE(b_kcgetkeychainname)
{
    KCRef kc = KEYCHAIN(0);
    if (!kc) FAIL(c, errSecInvalidKeychain);
    if (!A(c, 1)) FAIL(c, paramErr);
    char name[256] = {0};
    OSStatus err = kcgetkeychainname(kc, name);
    if (!err) memcpy(g2h(A(c, 1)), name, strlen(name) + 1);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCReleaseKeychain)
{
    uint32_t at = A(c, 0);
    if (!at) FAIL(c, paramErr);
    uint32_t ref = gr32(at);
    if (ref && !s32_cf_from_guest(ref)) FAIL(c, errSecInvalidKeychain);
    if (ref) {
        uint32_t args[1] = {ref};
        guest_call("_CFRelease", args, 1);
    }
    gw32(at, 0);
    R32(c, noErr);
}

static OSStatus open_path(const char *path, uint32_t out)
{
    SecKeychainRef kc = NULL;
    OSStatus err = SecKeychainOpen(path, &kc);
    give(out, err ? NULL : kc);
    return err;
}

BRIDGE(b_KCMakeKCRefFromFSRef)
{
    const char *path = A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL;
    if (!path || !A(c, 1)) FAIL(c, paramErr);
    R32(c, (uint32_t)open_path(path, A(c, 1)));
}

BRIDGE(b_KCMakeKCRefFromAlias)
{
    if (!A(c, 0) || !A(c, 1)) FAIL(c, paramErr);
    uint32_t ref = gcalloc(1, 84);
    uint32_t args[4] = {0, A(c, 0), ref, ref + 80};
    int32_t err = (int32_t)(int16_t)guest_call("_FSResolveAlias", args, 4);
    const char *path = err ? NULL : s32_fsref_path(ref);
    if (!err && !path) err = fnfErr;
    if (!err) err = open_path(path, A(c, 1));
    gfree(ref);
    R32(c, (uint32_t)err);
}

BRIDGE(b_KCMakeAliasFromKCRef)
{
    KCRef kc = KEYCHAIN(0);
    if (!kc) FAIL(c, errSecInvalidKeychain);
    if (!A(c, 1)) FAIL(c, paramErr);
    char path[PATH_MAX];
    UInt32 len = sizeof(path);
    OSStatus err = SecKeychainGetPath(kc, &len, path);
    if (err) FAIL(c, err);
    uint32_t ref = gcalloc(1, 80);
    s32_fsref_store(ref, path);
    uint32_t args[3] = {0, ref, A(c, 1)};
    err = (int16_t)guest_call("_FSNewAlias", args, 3);
    gfree(ref);
    R32(c, (uint32_t)err);
}

struct attrs {
    SecKeychainAttributeList list;
    SecKeychainAttribute items[64];
};

static int convert_attrs(uint32_t g, struct attrs *out)
{
    uint32_t n = gr32(g), at = gr32(g + 4);
    if (n > 64 || (n && !at)) return 0;
    for (uint32_t k = 0; k < n; ++k) {
        out->items[k].tag = gr32(at + 12 * k);
        out->items[k].length = gr32(at + 12 * k + 4);
        uint32_t data = gr32(at + 12 * k + 8);
        out->items[k].data = data ? g2h(data) : NULL;
    }
    out->list.count = n;
    out->list.attr = out->items;
    return 1;
}

BRIDGE(b_KCFindFirstItem)
{
    if (A(c, 0) && !KEYCHAIN(0)) FAIL(c, errSecInvalidKeychain);
    struct attrs a;
    if (A(c, 1) && !convert_attrs(A(c, 1), &a)) FAIL(c, paramErr);
    KCSearchRef search = NULL;
    KCItemRef item = NULL;
    OSStatus err = KCFindFirstItem(KEYCHAIN(0), A(c, 1) ? &a.list : NULL, A(c, 2) ? &search : NULL, A(c, 3) ? &item : NULL);
    give(A(c, 2), err ? NULL : search);
    give(A(c, 3), err ? NULL : item);
    if (err && search) CFRelease(search);
    if (err && item) CFRelease(item);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_KCAddGenericPassword", b_KCAddGenericPassword),
    BFN("_kcaddgenericpassword", b_kcaddgenericpassword),
    BFN("_KCAddInternetPassword", b_KCAddInternetPassword),
    BFN("_kcaddinternetpassword", b_kcaddinternetpassword),
    BFN("_KCAddInternetPasswordWithPath", b_KCAddInternetPasswordWithPath),
    BFN("_kcaddinternetpasswordwithpath", b_kcaddinternetpasswordwithpath),
    BFN("_KCAddAppleSharePassword", b_KCAddAppleSharePassword),
    BFN("_kcaddapplesharepassword", b_kcaddapplesharepassword),
    BFN("_KCAddItem", b_KCAddItem),
    BFN("_KCCopyItem", b_KCCopyItem),
    BFN("_KCCreateKeychain", b_KCCreateKeychain),
    BFN("_kccreatekeychain", b_kccreatekeychain),
    BFN("_KCUnlock", b_KCUnlock),
    BFN("_kcunlock", b_kcunlock),
    BFN("_KCLock", b_KCLock),
    BFN("_KCChangeSettings", b_KCChangeSettings),
    BFN("_KCGetStatus", b_KCGetStatus),
    BFN("_KCGetDefaultKeychain", b_KCGetDefaultKeychain),
    BFN("_KCSetDefaultKeychain", b_KCSetDefaultKeychain),
    BFN("_KCGetIndKeychain", b_KCGetIndKeychain),
    BFN("_KCGetKeychain", b_KCGetKeychain),
    BFN("_KCGetKeychainName", b_KCGetKeychainName),
    BFN("_kcgetkeychainname", b_kcgetkeychainname),
    BFN("_KCReleaseKeychain", b_KCReleaseKeychain),
    BFN("_KCMakeKCRefFromFSRef", b_KCMakeKCRefFromFSRef),
    BFN("_KCMakeKCRefFromAlias", b_KCMakeKCRefFromAlias),
    BFN("_KCMakeAliasFromKCRef", b_KCMakeAliasFromKCRef),
    BFN("_KCFindFirstItem", b_KCFindFirstItem),
};

void keychain_kc_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
