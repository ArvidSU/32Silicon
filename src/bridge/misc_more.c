#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <Security/Security.h>

#include "bridge.h"
#include "carbon_files.h"
#include "cf.h"
#include "handles.h"
#include "window.h"
#include "../cpu/cpu.h"

#include <Block.h>
#include <stdlib.h>
#include <sys/stat.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

CFBundleRef cf_main_bundle(void);
void s32_res_error_set(int16_t err);
uint32_t carbon_event_create(uint32_t cls, uint32_t kind, void *native);
void carbon_event_set_param(uint32_t event, uint32_t name, uint32_t type, uint32_t size, const void *bytes);
int32_t carbon_send(uint32_t event, uint32_t target, uint32_t options);
void carbon_event_release(uint32_t event);
uint32_t carbon_application_target(void);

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

static int is_type(CFTypeRef o, CFTypeID type) { return o && CFGetTypeID(o) == type; }

static CFTypeRef any(struct gcall *c, unsigned i) { return A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL; }

static CFTypeRef typed(struct gcall *c, unsigned i, CFTypeID type)
{
    CFTypeRef o = any(c, i);
    return is_type(o, type) ? o : NULL;
}

#define STRING(i) ((CFStringRef)typed(c, i, CFStringGetTypeID()))

static CFStringRef main_book(void)
{
    CFBundleRef b = cf_main_bundle();
    CFTypeRef book = b ? CFBundleGetValueForInfoDictionaryKey(b, CFSTR("CFBundleHelpBookName")) : NULL;
    if (!is_type(book, CFStringGetTypeID())) return NULL;
    CFURLRef url = CFBundleCopyBundleURL(b);
    if (url) {
        AHRegisterHelpBookWithURL(url);
        CFRelease(url);
    }
    return book;
}

static CFStringRef book_arg(struct gcall *c, unsigned i, int *bad)
{
    *bad = 0;
    if (!A(c, i)) return main_book();
    CFStringRef s = STRING(i);
    if (!s) *bad = 1;
    return s;
}

BRIDGE(b_AHGotoMainTOC)
{
    if (s32_headless()) FAIL(c, noErr);
    R32(c, (uint32_t)AHGotoMainTOC((AHTOCType)A(c, 0)));
}

BRIDGE(b_AHGotoPage)
{
    if (s32_headless()) FAIL(c, noErr);
    int bad;
    CFStringRef book = book_arg(c, 0, &bad);
    if (bad || (A(c, 1) && !STRING(1)) || (A(c, 2) && !STRING(2))) FAIL(c, paramErr);
    R32(c, (uint32_t)AHGotoPage(book, STRING(1), STRING(2)));
}

BRIDGE(b_AHLookupAnchor)
{
    if (s32_headless()) FAIL(c, noErr);
    int bad;
    CFStringRef book = book_arg(c, 0, &bad);
    if (bad || !STRING(1)) FAIL(c, paramErr);
    R32(c, (uint32_t)AHLookupAnchor(book, STRING(1)));
}

BRIDGE(b_AHSearch)
{
    if (s32_headless()) FAIL(c, noErr);
    int bad;
    CFStringRef book = book_arg(c, 0, &bad);
    if (bad || !STRING(1)) FAIL(c, paramErr);
    R32(c, (uint32_t)AHSearch(book, STRING(1)));
}

static OSStatus register_url(CFURLRef url)
{
    if (!url) return paramErr;
    CFBundleRef bundle = CFBundleCreate(NULL, url);
    int has_help = bundle && CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("CFBundleHelpBookName"));
    if (bundle) CFRelease(bundle);
    if (!has_help) return paramErr;
    return s32_headless() ? noErr : AHRegisterHelpBookWithURL(url);
}

BRIDGE(b_AHRegisterHelpBook)
{
    const char *path = A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL;
    if (!path) FAIL(c, paramErr);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), true);
    OSStatus err = register_url(url);
    if (url) CFRelease(url);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AHRegisterHelpBookWithURL) { R32(c, (uint32_t)register_url((CFURLRef)typed(c, 0, CFURLGetTypeID()))); }

BRIDGE(b_CSBackupSetItemExcluded)
{
    CFURLRef url = CFA(c, 0);
    OSStatus err = url ? CSBackupSetItemExcluded(url, (uint8_t)A(c, 1) != 0, (uint8_t)A(c, 2) != 0) : paramErr;
    R32(c, (uint32_t)(err == kPOSIXErrorENOENT ? wrPermErr : err));
}

BRIDGE(b_CSIdentityGetPosixID)
{
    CSIdentityRef i = (CSIdentityRef)typed(c, 0, CSIdentityGetTypeID());
    R32(c, i ? (uint32_t)CSIdentityGetPosixID(i) : 0);
}

BRIDGE(b_CSIdentityQueryCreateForPosixID)
{
    CFTypeRef authority = any(c, 3);
    if (A(c, 3) && !is_type(authority, CSIdentityAuthorityGetTypeID())) FAIL(c, 0);
    CSIdentityQueryRef q = CSIdentityQueryCreateForPosixID(NULL, (id_t)A(c, 1), (CSIdentityClass)(int32_t)A(c, 2),
                                                           (CSIdentityAuthorityRef)authority);
    R32(c, cf_give(q));
}

BRIDGE(b_DCSCopyTextDefinition)
{
    CFStringRef text = STRING(1);
    CFTypeRef dict = any(c, 0);
    if (!text) FAIL(c, 0);
    CFRange r = CFRangeMake((CFIndex)(int32_t)A(c, 2), (CFIndex)(int32_t)A(c, 3));
    if (r.location < 0 || r.length < 0 || r.location + r.length > CFStringGetLength(text)) FAIL(c, 0);
    R32(c, cf_give(DCSCopyTextDefinition((DCSDictionaryRef)dict, text, r)));
}

BRIDGE(b_DCSGetTermRangeInString)
{
    CFStringRef text = STRING(1);
    CFRange r = {kCFNotFound, 0};
    if (text && (int32_t)A(c, 2) >= 0 && (CFIndex)(int32_t)A(c, 2) < CFStringGetLength(text))
        r = DCSGetTermRangeInString((DCSDictionaryRef)any(c, 0), text, (CFIndex)(int32_t)A(c, 2));
    R64(c, (uint64_t)(uint32_t)r.length << 32 | (uint32_t)r.location);
}

BRIDGE(b_GetNextFOND)
{
    uint32_t h = A(c, 0);
    if (!h) {
        s32_res_error_set(nilHandleErr);
        FAIL(c, 0);
    }
    uint32_t args[4] = {h};
    int16_t file = (int16_t)guest_call("_HomeResFile", args, 1);
    uint32_t info = gcalloc(1, 264);
    args[0] = h;
    args[1] = info;
    args[2] = info + 4;
    args[3] = info + 8;
    guest_call("_GetResInfo", args, 4);
    int16_t id = (int16_t)gr16(info);
    uint32_t type = gr32(info + 4);
    uint32_t found = 0;
    if (file >= 0 && type == 'FOND') {
        int16_t saved = (int16_t)guest_call("_CurResFile", NULL, 0);
        uint32_t next = info + 12;
        uint32_t at = (uint32_t)file;
        for (int guard = 0; !found && guard < 256; ++guard) {
            uint32_t a[2] = {at, next};
            if (guest_call("_GetNextResourceFile", a, 2) != noErr) break;
            at = (uint32_t)(int16_t)gr16(next);
            if (!at) break;
            uint32_t use[1] = {at};
            guest_call("_UseResFile", use, 1);
            uint32_t get[2] = {'FOND', (uint32_t)id};
            found = guest_call("_Get1Resource", get, 2);
            uint32_t home[1] = {found};
            if (found && (uint32_t)(int16_t)guest_call("_HomeResFile", home, 1) != at) found = 0;
        }
        uint32_t use[1] = {(uint32_t)saved};
        guest_call("_UseResFile", use, 1);
    }
    gfree(info);
    s32_res_error_set(found ? noErr : resNotFound);
    R32(c, found);
}

struct value_fn {
    uint32_t fn, context, callbacks[5];
    int has_callbacks;
};

static const void *cb_retain(CFAllocatorRef a, const void *v, struct value_fn *f)
{
    if (!f->callbacks[1]) return v;
    uint32_t args[2] = {0, (uint32_t)(uintptr_t)v};
    return (const void *)(uintptr_t)(uint32_t)cpu_call(f->callbacks[1], args, 2);
}

static struct value_fn *result_fn, *value_fn;

static const void *result_retain(CFAllocatorRef a, const void *v) { return cb_retain(a, v, result_fn); }
static const void *value_retain(CFAllocatorRef a, const void *v) { return cb_retain(a, v, value_fn); }

static void cb_release(const void *v, struct value_fn *f)
{
    if (!f->callbacks[2]) return;
    uint32_t args[2] = {0, (uint32_t)(uintptr_t)v};
    cpu_call(f->callbacks[2], args, 2);
}

static void result_release(CFAllocatorRef a, const void *v) { cb_release(v, result_fn); }
static void value_release(CFAllocatorRef a, const void *v) { cb_release(v, value_fn); }

static Boolean cb_equal(const void *x, const void *y, struct value_fn *f)
{
    if (!f->callbacks[4]) return x == y;
    uint32_t args[2] = {(uint32_t)(uintptr_t)x, (uint32_t)(uintptr_t)y};
    return (cpu_call(f->callbacks[4], args, 2) & 0xff) != 0;
}

static Boolean result_equal(const void *x, const void *y) { return cb_equal(x, y, result_fn); }
static Boolean value_equal(const void *x, const void *y) { return cb_equal(x, y, value_fn); }

static const void *make_result(MDQueryRef q, MDItemRef item, void *context)
{
    struct value_fn *f = context;
    uint32_t args[3] = {s32_cf_to_guest(q), s32_cf_to_guest(item), f->context};
    return (const void *)(uintptr_t)(uint32_t)cpu_call(f->fn, args, 3);
}

static const void *make_value(MDQueryRef q, CFStringRef name, CFTypeRef value, void *context)
{
    struct value_fn *f = context;
    uint32_t args[4] = {s32_cf_to_guest(q), s32_cf_to_guest(name), s32_cf_to_guest(value), f->context};
    return (const void *)(uintptr_t)(uint32_t)cpu_call(f->fn, args, 4);
}

static CFMutableSetRef guest_value_queries;

int s32_mdquery_guest_values(const void *query)
{
    return guest_value_queries && query && CFSetContainsValue(guest_value_queries, query);
}

static struct value_fn *value_fn_new(struct gcall *c)
{
    struct value_fn *f = calloc(1, sizeof(*f));
    f->fn = A(c, 1);
    f->context = A(c, 2);
    if (A(c, 3)) {
        f->has_callbacks = 1;
        for (int k = 0; k < 5; ++k) f->callbacks[k] = gr32(A(c, 3) + 4 * (uint32_t)k);
    }
    return f;
}

BRIDGE(b_MDQuerySetCreateResultFunction)
{
    MDQueryRef q = (MDQueryRef)typed(c, 0, MDQueryGetTypeID());
    if (!q) return;
    if (!A(c, 1)) {
        MDQuerySetCreateResultFunction(q, NULL, NULL, NULL);
        if (guest_value_queries) CFSetRemoveValue(guest_value_queries, q);
        return;
    }
    result_fn = value_fn_new(c);
    CFArrayCallBacks cb = {0, result_retain, result_release, NULL, result_equal};
    MDQuerySetCreateResultFunction(q, make_result, result_fn, result_fn->has_callbacks ? &cb : NULL);
    if (!guest_value_queries) guest_value_queries = CFSetCreateMutable(NULL, 0, NULL);
    CFSetAddValue(guest_value_queries, q);
}

BRIDGE(b_MDQuerySetCreateValueFunction)
{
    MDQueryRef q = (MDQueryRef)typed(c, 0, MDQueryGetTypeID());
    if (!q) return;
    if (!A(c, 1)) {
        MDQuerySetCreateValueFunction(q, NULL, NULL, NULL);
        return;
    }
    value_fn = value_fn_new(c);
    CFArrayCallBacks cb = {0, value_retain, value_release, NULL, value_equal};
    MDQuerySetCreateValueFunction(q, make_value, value_fn, value_fn->has_callbacks ? &cb : NULL);
}

BRIDGE(b_MDQuerySetSortComparatorBlock)
{
    MDQueryRef q = (MDQueryRef)typed(c, 0, MDQueryGetTypeID());
    if (!q) return;
    uint32_t block = A(c, 1);
    if (!block) {
        MDQuerySetSortComparatorBlock(q, NULL);
        return;
    }
    uint32_t copy[1] = {block};
    uint32_t kept = guest_call("__Block_copy", copy, 1);
    if (kept) block = kept;
    CFArrayRef sorting = MDQueryCopySortingAttributes(q);
    CFIndex n = sorting ? CFArrayGetCount(sorting) : 0;
    if (sorting) CFRelease(sorting);
    uint32_t invoke = gr32(block + 12);
    MDQuerySetSortComparatorBlock(q, ^CFComparisonResult(const CFTypeRef *a, const CFTypeRef *b) {
        uint32_t ga = gcalloc((uint32_t)(n ? n : 1), 4), gb = gcalloc((uint32_t)(n ? n : 1), 4);
        for (CFIndex k = 0; k < n; ++k) {
            gw32(ga + 4 * (uint32_t)k, s32_cf_to_guest(a[k]));
            gw32(gb + 4 * (uint32_t)k, s32_cf_to_guest(b[k]));
        }
        uint32_t args[3] = {block, ga, gb};
        int32_t r = (int32_t)cpu_call(invoke, args, 3);
        gfree(ga);
        gfree(gb);
        return r < 0 ? kCFCompareLessThan : r > 0 ? kCFCompareGreaterThan : kCFCompareEqualTo;
    });
}

BRIDGE(b_TextToPhonemes)
{
    uint32_t chan = A(c, 0), text = A(c, 1), bytes = A(c, 2), out = A(c, 3), out_size = A(c, 4);
    if (!out || (bytes && !text)) FAIL(c, paramErr);
    uint32_t copy = bridge_lookup("_CopyPhonemesFromText");
    if (!copy) FAIL(c, noSynthFound);
    CFStringRef s = CFStringCreateWithBytes(NULL, text ? g2h(text) : (const UInt8 *)"", (CFIndex)bytes,
                                            kCFStringEncodingMacRoman, false);
    uint32_t slot = gcalloc(1, 4);
    uint32_t args[3] = {chan, s32_cf_to_guest(s), slot};
    int32_t err = (int32_t)(int16_t)cpu_call(copy, args, 3);
    uint32_t phonemes = gr32(slot);
    gfree(slot);
    CFRelease(s);
    if (!err) {
        CFStringRef p = phonemes ? s32_cf_from_guest(phonemes) : NULL;
        CFIndex n = 0, len = is_type(p, CFStringGetTypeID()) ? CFStringGetLength(p) : 0;
        CFStringGetBytes(p, CFRangeMake(0, len), kCFStringEncodingMacRoman, '?', false, NULL, 0, &n);
        err = s32_handle_resize(out, (uint32_t)n);
        if (!err && n) CFStringGetBytes(p, CFRangeMake(0, len), kCFStringEncodingMacRoman, '?', false, g2h(gr32(out)), n, NULL);
        if (out_size) gw32(out_size, err ? 0 : (uint32_t)n);
    }
    if (phonemes) {
        uint32_t r[1] = {phonemes};
        guest_call("_CFRelease", r, 1);
    }
    R32(c, (uint32_t)err);
}

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

enum { DICT_HEADER = 42, ENTRY_PRON = 0x21, ENTRY_ABBR = 0x22, FIELD_TEXT = 0x21, FIELD_PHONEMES = 0x22 };

static CFDictionaryRef parse_dictionary(const uint8_t *p, uint32_t size)
{
    if (size < DICT_HEADER || be32(p) != size || be32(p + 4) != 'dict' || be32(p + 8) != 1) return NULL;
    int16_t language = (int16_t)be16(p + 14), region = (int16_t)be16(p + 16);
    uint32_t date = be32(p + 18), count = be32(p + 38), at = DICT_HEADER;
    CFMutableArrayRef prons = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef abbrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    int ok = 1;
    for (uint32_t k = 0; ok && k < count; ++k) {
        if (at + 6 > size) {
            ok = 0;
            break;
        }
        uint32_t length = be16(p + at), type = be16(p + at + 2), fields = be16(p + at + 4);
        if (length < 6 || at + length > size) {
            ok = 0;
            break;
        }
        CFStringRef spelling = NULL, phonemes = NULL;
        uint32_t f = at + 6;
        for (uint32_t j = 0; ok && j < fields; ++j) {
            if (f + 4 > at + length) {
                ok = 0;
                break;
            }
            uint32_t flen = be16(p + f), ftype = be16(p + f + 2);
            if (flen < 4 || f + flen > at + length) {
                ok = 0;
                break;
            }
            CFStringRef s = CFStringCreateWithBytes(NULL, p + f + 4, (CFIndex)(flen - 4), kCFStringEncodingMacRoman, false);
            if (ftype == FIELD_TEXT && !spelling) spelling = s;
            else if (ftype == FIELD_PHONEMES && !phonemes) phonemes = s;
            else if (s) CFRelease(s);
            f += flen + (flen & 1);
        }
        if (ok && spelling && phonemes && (type == ENTRY_PRON || type == ENTRY_ABBR)) {
            const void *keys[2] = {kSpeechDictionaryEntrySpelling, kSpeechDictionaryEntryPhonemes};
            const void *values[2] = {spelling, phonemes};
            CFDictionaryRef e = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                                                   &kCFTypeDictionaryValueCallBacks);
            CFArrayAppendValue(type == ENTRY_PRON ? prons : abbrs, e);
            CFRelease(e);
        }
        if (spelling) CFRelease(spelling);
        if (phonemes) CFRelease(phonemes);
        at += length + (length & 1);
    }
    CFDictionaryRef result = NULL;
    if (ok) {
        CFStringRef locale = CFLocaleCreateCanonicalLocaleIdentifierFromScriptManagerCodes(NULL, language, region);
        CFDateRef when = CFDateCreate(NULL, (CFAbsoluteTime)date - kCFAbsoluteTimeIntervalSince1904);
        const void *keys[4] = {kSpeechDictionaryLocaleIdentifier, kSpeechDictionaryModificationDate,
                               kSpeechDictionaryPronunciations, kSpeechDictionaryAbbreviations};
        const void *values[4] = {locale ? (CFTypeRef)locale : CFSTR("en_US"), when, prons, abbrs};
        result = CFDictionaryCreate(NULL, keys, values, 4, &kCFTypeDictionaryKeyCallBacks,
                                    &kCFTypeDictionaryValueCallBacks);
        if (locale) CFRelease(locale);
        CFRelease(when);
    }
    CFRelease(prons);
    CFRelease(abbrs);
    return result;
}

BRIDGE(b_UseDictionary)
{
    uint32_t h = A(c, 1);
    if (!A(c, 0)) FAIL(c, paramErr);
    if (!h || !gr32(h)) FAIL(c, nilHandleErr);
    CFDictionaryRef d = parse_dictionary(g2h(gr32(h)), s32_handle_size(h));
    if (!d) FAIL(c, badDictFormat);
    uint32_t use = bridge_lookup("_UseSpeechDictionary");
    if (!use) {
        CFRelease(d);
        FAIL(c, noSynthFound);
    }
    uint32_t args[2] = {A(c, 0), s32_cf_to_guest(d)};
    int32_t err = (int32_t)(int16_t)cpu_call(use, args, 2);
    CFRelease(d);
    R32(c, (uint32_t)err);
}

static int host_ref(uint32_t guest, FSRef *out)
{
    const char *p = guest ? s32_fsref_path(guest) : NULL;
    return p && host_FSPathMakeRef((const UInt8 *)p, out, NULL) == noErr;
}

BRIDGE(b_TranslationPerformForFile)
{
    CFTypeRef t = any(c, 0);
    FSRef src, dir, made;
    if (!is_type(t, TranslationGetTypeID()) || !host_ref(A(c, 1), &src) || (A(c, 2) && !host_ref(A(c, 2), &dir)) ||
        (A(c, 3) && !STRING(3)))
        FAIL(c, paramErr);
    OSStatus err = TranslationPerformForFile((TranslationRef)t, &src, A(c, 2) ? &dir : NULL, STRING(3),
                                             A(c, 4) ? &made : NULL);
    if (!err && A(c, 4)) {
        char path[PATH_MAX];
        if (host_FSRefMakePath(&made, (UInt8 *)path, sizeof(path)) == noErr) s32_fsref_store(A(c, 4), path);
        else err = fnfErr;
    }
    R32(c, (uint32_t)err);
}

static void post_command(uint32_t target, uint32_t command, uint32_t identity)
{
    uint32_t event = carbon_event_create(kEventClassCommand, kEventCommandProcess, NULL);
    uint8_t bytes[14] = {0};
    memcpy(bytes + 4, &command, 4);
    carbon_event_set_param(event, kEventParamDirectObject, typeHICommand, 14, bytes);
    if (identity) carbon_event_set_param(event, typeSecIdentityRef, typeSecIdentityRef, 4, &identity);
    carbon_send(event, target ? target : carbon_application_target(), 0);
    carbon_event_release(event);
}

static OSStatus choose(struct gcall *c, unsigned info, unsigned list, uint32_t *chosen)
{
    CFArrayRef identities = (CFArrayRef)typed(c, list, CFArrayGetTypeID());
    if (!identities || (A(c, info) && !STRING(info))) return paramErr;
    if (s32_headless()) return userCanceledErr;
    SecIdentityRef id = NULL;
    OSStatus err = SecChooseIdentity(STRING(info), identities, &id);
    *chosen = err || !id ? 0 : s32_cf_to_guest(id);
    return err;
}

BRIDGE(b_SecChooseIdentity)
{
    uint32_t chosen = 0;
    if (!A(c, 2)) FAIL(c, paramErr);
    OSStatus err = choose(c, 0, 1, &chosen);
    gw32(A(c, 2), chosen);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SecChooseIdentityAsSheet)
{
    uint32_t chosen = 0;
    OSStatus err = choose(c, 2, 3, &chosen);
    if (err == paramErr) FAIL(c, err);
    post_command(A(c, 1), err ? kHICommandCancel : kHICommandOK, chosen);
    R32(c, noErr);
}

BRIDGE(b_SecDisplayCertificate)
{
    CFTypeRef cert = typed(c, 0, SecCertificateGetTypeID());
    CFTypeRef list = any(c, 1);
    if (!cert || (A(c, 1) && !is_type(list, CFArrayGetTypeID()))) FAIL(c, paramErr);
    if (s32_headless()) FAIL(c, noErr);
    R32(c, (uint32_t)SecDisplayCertificate((SecCertificateRef)cert, (CFArrayRef)list));
}

BRIDGE(b_SecDisplayCertificateGroup)
{
    uint32_t g = A(c, 0);
    CFTypeRef list = any(c, 1);
    if (!g || (A(c, 1) && !is_type(list, CFArrayGetTypeID()))) FAIL(c, paramErr);
    uint32_t count = gr32(g + 8), certs = gr32(g + 12), kind = gr32(g + 16);
    if (kind != CSSM_CERTGROUP_DATA || (count && !certs)) FAIL(c, paramErr);
    if (s32_headless()) FAIL(c, noErr);
    CSSM_DATA *data = calloc(count ? count : 1, sizeof(*data));
    for (uint32_t k = 0; k < count; ++k) {
        data[k].Length = gr32(certs + 8 * k);
        uint32_t bytes = gr32(certs + 8 * k + 4);
        data[k].Data = bytes ? g2h(bytes) : NULL;
    }
    CSSM_CERTGROUP host = {gr32(g), gr32(g + 4), count, {.CertList = data}, kind, NULL};
    OSStatus err = SecDisplayCertificateGroup(&host, (CFArrayRef)list);
    free(data);
    R32(c, (uint32_t)err);
}

static OSStatus edit_trust(struct gcall *c, unsigned info, unsigned trust)
{
    CFTypeRef t = typed(c, trust, SecTrustGetTypeID());
    if (!t || (A(c, info) && !STRING(info))) return paramErr;
    if (s32_headless()) return userCanceledErr;
    return SecEditTrust(STRING(info), (SecTrustRef)t);
}

BRIDGE(b_SecEditTrust) { R32(c, (uint32_t)edit_trust(c, 0, 1)); }

BRIDGE(b_SecEditTrustAsSheet)
{
    OSStatus err = edit_trust(c, 2, 3);
    if (err == paramErr) FAIL(c, err);
    post_command(A(c, 1), err ? kHICommandCancel : kHICommandOK, 0);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_AHGotoMainTOC", b_AHGotoMainTOC),
    BFN("_AHGotoPage", b_AHGotoPage),
    BFN("_AHLookupAnchor", b_AHLookupAnchor),
    BFN("_AHSearch", b_AHSearch),
    BFN("_AHRegisterHelpBook", b_AHRegisterHelpBook),
    BFN("_AHRegisterHelpBookWithURL", b_AHRegisterHelpBookWithURL),
    BFN("_CSBackupSetItemExcluded", b_CSBackupSetItemExcluded),
    BFN("_CSIdentityGetPosixID", b_CSIdentityGetPosixID),
    BFN("_CSIdentityQueryCreateForPosixID", b_CSIdentityQueryCreateForPosixID),
    BFN("_DCSCopyTextDefinition", b_DCSCopyTextDefinition),
    BFN("_DCSGetTermRangeInString", b_DCSGetTermRangeInString),
    BFN("_GetNextFOND", b_GetNextFOND),
    BFN("_MDQuerySetCreateResultFunction", b_MDQuerySetCreateResultFunction),
    BFN("_MDQuerySetCreateValueFunction", b_MDQuerySetCreateValueFunction),
    BFN("_MDQuerySetSortComparatorBlock", b_MDQuerySetSortComparatorBlock),
    BFN("_TextToPhonemes", b_TextToPhonemes),
    BFN("_UseDictionary", b_UseDictionary),
    BFN("_TranslationPerformForFile", b_TranslationPerformForFile),
    BFN("_SecChooseIdentity", b_SecChooseIdentity),
    BFN("_SecChooseIdentityAsSheet", b_SecChooseIdentityAsSheet),
    BFN("_SecDisplayCertificate", b_SecDisplayCertificate),
    BFN("_SecDisplayCertificateGroup", b_SecDisplayCertificateGroup),
    BFN("_SecEditTrust", b_SecEditTrust),
    BFN("_SecEditTrustAsSheet", b_SecEditTrustAsSheet),
};

void misc_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
