#include "bridge.h"
#include "handles.h"
#include "keyboard_layouts.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <time.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

typedef const uint8_t *PS;

extern int16_t host_RelString(PS, PS, Boolean, Boolean) __asm("_RelString");
extern int16_t host_relstring(const char *, const char *, Boolean, Boolean) __asm("_relstring");
extern Boolean host_EqualString(PS, PS, Boolean, Boolean) __asm("_EqualString");
extern int16_t host_CharacterType(void *, int16_t, int16_t) __asm("_CharacterType");
extern Boolean host_FillParseTable(void *, int16_t) __asm("_FillParseTable");
extern void host_StringToNum(PS, long *) __asm("_StringToNum");
extern int16_t host_StringToExtended(PS, const void *, const void *, void *) __asm("_StringToExtended");
extern int16_t host_ExtendedToString(const void *, const void *, const void *, uint8_t *) __asm("_ExtendedToString");
extern int16_t host_FormatRecToString(const void *, const void *, uint8_t *, void *) __asm("_FormatRecToString");
extern int16_t host_StringToFormatRec(PS, const void *, void *) __asm("_StringToFormatRec");
extern Handle host_GetIntlResource(int16_t) __asm("_GetIntlResource");
extern void host_GetIntlResourceTable(int16_t, int16_t, Handle *, long *, long *) __asm("_GetIntlResourceTable");
extern void host_ClearIntlResourceCache(void) __asm("_ClearIntlResourceCache");
extern OSErr host_TransliterateText(Handle, Handle, int16_t, long, int16_t) __asm("_TransliterateText");
extern int16_t host_IntlTokenize(void *) __asm("_IntlTokenize");
extern OSStatus host_ConvertLocalTimeToUTC(UInt32, UInt32 *) __asm("_ConvertLocalTimeToUTC");
extern OSStatus host_ConvertUTCToLocalTime(UInt32, UInt32 *) __asm("_ConvertUTCToLocalTime");
extern OSStatus host_ConvertLocalToUTCDateTime(const void *, void *) __asm("_ConvertLocalToUTCDateTime");
extern OSStatus host_ConvertUTCToLocalDateTime(const void *, void *) __asm("_ConvertUTCToLocalDateTime");
extern OSStatus host_GetLocalDateTime(void *, OptionBits) __asm("_GetLocalDateTime");
extern OSStatus host_GetUTCDateTime(void *, OptionBits) __asm("_GetUTCDateTime");
extern int16_t host_BatteryCount(void) __asm("_BatteryCount");
extern Boolean host_IsMetric(void) __asm("_IsMetric");
extern uint32_t host_KBGetLayoutType(int16_t) __asm("_KBGetLayoutType");

#define FAIL(c, v)                      \
    do {                                \
        R32(c, (uint32_t)(int32_t)(v)); \
        return;                         \
    } while (0)

static const char *const collation[] = {
    " \xca", "\"\xc7\xc8\xd2\xd3", "'\xd4\xd5", "A\xe7\xcb\xe5\x80\xcc\x81" "a\x87\x88\x89\x8a\x8b\x8c", "C\x82" "c\x8d",
    "E\x83\xe9\xe6\xe8" "e\x8e\x8f\x90\x91", "I\xea\xed\xeb\xec" "i\x92\x93\x94\x95", "N\x84n\x96",
    "O\xee\xf1\xef\x85\xcd\xaf" "o\x97\x98\x99\x9a\x9b\xbf", "U\xf2\xf4\xf3\x86" "u\x9c\x9d\x9e\x9f", "Yy\xd8\xd9",
};

static const char *const ligatures[] = {"\xae" "AE", "\xbe" "ae", "\xce" "OE", "\xcf" "oe", "\xa7" "ss", "\xde" "fi", "\xdf" "fl"};

static uint32_t sort_keys(const uint8_t *p, uint32_t n, uint8_t *firsts, uint8_t *seconds)
{
    uint32_t count = 0;
    for (uint32_t k = 0; k < n; ++k) {
        const uint8_t *from = &p[k];
        int length = 1, joined = 0;
        for (size_t l = 0; l < sizeof(ligatures) / sizeof(*ligatures); ++l) {
            if ((uint8_t)ligatures[l][0] == p[k]) from = (const uint8_t *)ligatures[l] + 1, length = 2, joined = 1;
        }
        for (; length; --length, ++from) {
            uint8_t ch = *from == 0xf5 ? 'i' : *from;
            uint8_t first = ch >= 'a' && ch <= 'z' ? ch - 32 : ch, second = ch != first;
            for (size_t g = 0; ch && g < sizeof(collation) / sizeof(*collation); ++g) {
                const char *at = strchr(collation[g], ch);
                if (at) first = (uint8_t)collation[g][0], second = (uint8_t)(at - collation[g]);
            }
            firsts[count] = first;
            seconds[count++] = (uint8_t)(2 * second + (joined && length == 1));
        }
    }
    return count;
}

static int16_t compare_text(const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn, int *identical)
{
    uint8_t *keys = malloc(4 * ((size_t)an + bn) + 1);
    uint8_t *x = keys, *x2 = x + 2 * an, *y = x2 + 2 * an, *y2 = y + 2 * bn;
    uint32_t xn = sort_keys(a, an, x, x2), yn = sort_keys(b, bn, y, y2), n = xn < yn ? xn : yn;
    int r = memcmp(x, y, n);
    if (!r) r = xn < yn ? -1 : xn > yn;
    *identical = !r;
    if (!r) r = memcmp(x2, y2, n);
    free(keys);
    return (int16_t)(r < 0 ? -1 : r > 0);
}

static int16_t identical_text(const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn)
{
    int identical;
    compare_text(a, an, b, bn, &identical);
    return identical ? 0 : 1;
}

static int16_t ordered_text(const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn)
{
    int identical;
    return compare_text(a, an, b, bn, &identical);
}

static uint32_t text_len(uint32_t v) { return (int16_t)v > 0 ? (uint32_t)(int16_t)v : 0; }

BRIDGE(b_CompareString)
{
    const uint8_t *a = AP(c, 0), *b = AP(c, 1);
    R32(c, (uint32_t)(int32_t)ordered_text(a ? a + 1 : NULL, a ? a[0] : 0, b ? b + 1 : NULL, b ? b[0] : 0));
}

BRIDGE(b_IdenticalString)
{
    const uint8_t *a = AP(c, 0), *b = AP(c, 1);
    R32(c, (uint32_t)identical_text(a ? a + 1 : NULL, a ? a[0] : 0, b ? b + 1 : NULL, b ? b[0] : 0));
}

BRIDGE(b_CompareText)
{
    R32(c, (uint32_t)(int32_t)ordered_text(AP(c, 0), text_len(A(c, 2)), AP(c, 1), text_len(A(c, 3))));
}

BRIDGE(b_IdenticalText) { R32(c, (uint32_t)identical_text(AP(c, 0), text_len(A(c, 2)), AP(c, 1), text_len(A(c, 3)))); }

static int16_t order_codes(int16_t a, int16_t b)
{
    if (a == b) return 0;
    if (a == 0) return -1;
    if (b == 0) return 1;
    return a < b ? -1 : 1;
}

BRIDGE(b_ScriptOrder) { R32(c, (uint32_t)(int32_t)order_codes((int16_t)A(c, 0), (int16_t)A(c, 1))); }
BRIDGE(b_LanguageOrder) { R32(c, (uint32_t)(int32_t)order_codes((int16_t)A(c, 0), (int16_t)A(c, 1))); }

static int16_t order(const uint8_t *a, uint32_t an, const uint8_t *b, uint32_t bn, int16_t as, int16_t bs, int16_t al,
                     int16_t bl)
{
    if (as != bs) return order_codes(as, bs);
    if (al != bl) return order_codes(al, bl);
    return ordered_text(a, an, b, bn);
}

BRIDGE(b_StringOrder)
{
    const uint8_t *a = AP(c, 0), *b = AP(c, 1);
    R32(c, (uint32_t)(int32_t)order(a ? a + 1 : NULL, a ? a[0] : 0, b ? b + 1 : NULL, b ? b[0] : 0, (int16_t)A(c, 2),
                                    (int16_t)A(c, 3), (int16_t)A(c, 4), (int16_t)A(c, 5)));
}

BRIDGE(b_TextOrder)
{
    R32(c, (uint32_t)(int32_t)order(AP(c, 0), text_len(A(c, 2)), AP(c, 1), text_len(A(c, 3)), (int16_t)A(c, 4),
                                    (int16_t)A(c, 5), (int16_t)A(c, 6), (int16_t)A(c, 7)));
}

static const uint8_t empty_pascal[1];

static PS pstr_arg(struct gcall *c, unsigned i) { return A(c, i) ? (PS)AP(c, i) : empty_pascal; }

BRIDGE(b_RelString)
{
    R32(c, (uint32_t)(int32_t)host_RelString(pstr_arg(c, 0), pstr_arg(c, 1), (uint8_t)A(c, 2), (uint8_t)A(c, 3)));
}

BRIDGE(b_relstring)
{
    R32(c, (uint32_t)(int32_t)host_relstring(AS(c, 0) ? AS(c, 0) : "", AS(c, 1) ? AS(c, 1) : "", (uint8_t)A(c, 2),
                                             (uint8_t)A(c, 3)));
}

BRIDGE(b_EqualString) { R32(c, host_EqualString(pstr_arg(c, 0), pstr_arg(c, 1), (uint8_t)A(c, 2), (uint8_t)A(c, 3))); }

BRIDGE(b_CharacterType)
{
    if (!A(c, 0)) FAIL(c, 0);
    R32(c, (uint32_t)(uint16_t)host_CharacterType(AP(c, 0), (int16_t)A(c, 1), (int16_t)A(c, 2)));
}

BRIDGE(b_FillParseTable) { R32(c, A(c, 0) ? host_FillParseTable(AP(c, 0), (int16_t)A(c, 1)) : 0); }

BRIDGE(b_FontScript) { R32(c, smRoman); }
BRIDGE(b_IntlScript) { R32(c, smRoman); }

static int16_t sys_direction;

BRIDGE(b_GetSysDirection) { R32(c, (uint32_t)(int32_t)sys_direction); }
BRIDGE(b_SetSysDirection) { sys_direction = (int16_t)A(c, 0); }

/* Script Manager selectors that 64-bit programs do not see. */
enum {
    smVersion = 0,
    smEnabled = 4,
    smIntlForce = 10,
    smDoubleByte = 36,
    smKeyDisableState = 42,
    smScriptVersion = 0,
    smScriptEnabled = 4,
    smScriptRedraw = 10,
    smScriptSysFond = 12,
    smScriptAppFond = 14,
    smScriptNumber = 16,
    smScriptDate = 18,
    smScriptSort = 20,
    smScriptFlags = 22,
    smScriptToken = 24,
    smScriptEncoding = 26,
    smScriptLang = 28,
    smScriptKeys = 32,
    smScriptIcon = 34,
    smScriptCreator = 40,
    smScriptName = 44,
    smScriptMonoFondSize = 78,
    smScriptPrefFondSize = 80,
    smScriptSmallFondSize = 82,
    smScriptSysFondSize = 84,
    smScriptAppFondSize = 86,
    smScriptHelpFondSize = 88,
    smScriptValidStyles = 90,
    smScriptAliasStyle = 92,
};

struct script_var {
    int16_t script, selector;
    uint32_t value;
};

static struct script_var script_vars[64];
static int script_var_count;

/* The seven scripts of an international Mac OS X, as its Script Manager describes them. */
static const struct installed_script {
    int16_t script;
    uint8_t two_byte;
    uint8_t name_length;
    const char *name;
    int32_t system_font, application_font;
    uint32_t resources, encoding, keys, icon, language, flags;
    uint32_t mono_size, preferred_size, small_size, system_size, application_size, help_size;
} installed_scripts[] = {
    {smRoman, 0, 5, "Roman", 0x400, 3, 0, 0, 0, 0, langEnglish, 0x107,
     0x40009, 0x3000c, 0x30009, 0x400000d, 0x3000c, 0x30009},
    {smJapanese, 1, 6, "\x93\xfa\x96\x7b\x8c\xea", -14783, 0x4000, 0x4000, 0x4000, 0, 0x4001, langJapanese, 0,
     0x4034000c, 0x4000000c, 0x40000009, 0xc641000d, 0x4000000c, 0x40000009},
    {smTradChinese, 1, 8, "\xc1\x63\xc5\xe9\xa4\xa4\xa4\xe5", -1118, -1118, 0x4200, 0x4200, 0x4200, 0x4200,
     langTradChinese, 0, 0xfba2000c, 0xfba2000c, 0xfba2000a, 0xfba2000c, 0xfba2000c, 0xfba2000a},
    {smKorean, 1, 4, "\xc7\xd1\xb1\xdb", -15965, 0x4401, 0x4400, 0x4400, 0x4400, 0x4400, langKorean, 0,
     0x4402000c, 0x4402000c, 0x44020009, 0xc1a3000d, 0x4401000c, 0x4402000c},
    {smCyrillic, 0, 8, "Cyrillic", 0x4c08, 0x4c03, 0x4c00, 0x4c00, 0x4c00, 0x4c00, langRussian, 0x47,
     0x4c040009, 0x4c03000c, 0x4c030009, 0x4c08000d, 0x4c03000c, 0x4c030009},
    {smSimpChinese, 1, 8, "\xbc\xf2\xcc\xe5\xd6\xd0\xce\xc4", -2631, -2631, 0x7000, 0x7000, 0x7000, 0x7000,
     langSimpChinese, 0, 0xf5b9000c, 0xf5b9000c, 0xf5b9000a, 0xf5b9000c, 0xf5b9000c, 0xf5b9000a},
    {smCentralEuroRoman, 0, 16, "Central European", 0x7816, 0x7803, 0x7838, 0, 0x7838, 0x7838, langCzech, 0x47,
     0x7803000c, 0x7803000c, 0x78030009, 0x7816000c, 0x7803000c, 0x78030009},
};

enum {
    INSTALLED_SCRIPTS = sizeof(installed_scripts) / sizeof(*installed_scripts),
    SCRIPT_MANAGER = -1000,
    SCRIPT_VERSION = 0x1000,
    NO_SUCH_SCRIPT = -2,
};

static const struct installed_script *find_script(int16_t script)
{
    for (int k = 0; k < INSTALLED_SCRIPTS; ++k)
        if (installed_scripts[k].script == script) return &installed_scripts[k];
    return NULL;
}

static int16_t real_script(int16_t script) { return script < 0 ? smRoman : script; }

static int known_selector(int16_t script, int16_t selector)
{
    if (selector < 0 || (selector & 1)) return 0;
    if (script == SCRIPT_MANAGER) return selector <= smKeyDisableState;
    return selector <= smScriptName || (selector >= smScriptMonoFondSize && selector <= smScriptAliasStyle);
}

static int find_var(int16_t script, int16_t selector)
{
    for (int k = 0; k < script_var_count; ++k)
        if (script_vars[k].script == script && script_vars[k].selector == selector) return k;
    return -1;
}

static void put_var(int16_t script, int16_t selector, uint32_t value)
{
    int k = find_var(script, selector);
    if (k < 0) {
        if (script_var_count == 64) return;
        k = script_var_count++;
    }
    script_vars[k] = (struct script_var){script, selector, value};
}

static int32_t set_var(int16_t script, int16_t selector, uint32_t value)
{
    if (script != SCRIPT_MANAGER && !find_script(script)) return NO_SUCH_SCRIPT;
    if (!known_selector(script, selector)) return smBadVerb;
    put_var(script, selector, value);
    if (script != SCRIPT_MANAGER && selector == smScriptAppFondSize) put_var(script, smScriptAppFond, value >> 16);
    if (script != SCRIPT_MANAGER && selector == smScriptSysFondSize) put_var(script, smScriptSysFond, value >> 16);
    return noErr;
}

static uint32_t manager_value(int16_t selector)
{
    switch (selector) {
    case smVersion: return SCRIPT_VERSION;
    case smEnabled: return INSTALLED_SCRIPTS;
    case smIntlForce:
    case smDoubleByte:
    case smKeyDisableState: return 0xff;
    case smKCHRCache: return keyboard_current_kchr();
    default: return 0;
    }
}

static uint32_t script_name(const struct installed_script *s)
{
    static uint32_t names[INSTALLED_SCRIPTS];
    size_t k = (size_t)(s - installed_scripts);
    if (!names[k]) {
        uint32_t name = bridge_data_alloc(s->name_length + 1u);
        gw8(name, s->name_length);
        memcpy(g2h(name + 1), s->name, s->name_length);
        names[k] = name;
    }
    return names[k];
}

static uint32_t script_value(const struct installed_script *s, int16_t selector)
{
    int k;
    switch (selector) {
    case smScriptVersion: return SCRIPT_VERSION;
    case smScriptEnabled: return 0xff;
    case smScriptRedraw: return s->two_byte;
    case smScriptSysFond: return (uint32_t)s->system_font;
    case smScriptAppFond: return (uint32_t)s->application_font;
    case smScriptNumber:
    case smScriptDate:
    case smScriptSort:
    case smScriptToken: return s->resources;
    case smScriptEncoding: return s->encoding;
    case smScriptFlags: return s->flags;
    case smScriptLang: return s->language;
    case smScriptKeys: return s->script == smRoman ? (uint16_t)keyboard_current_identifier() : s->keys;
    case smScriptIcon: return s->icon;
    case smScriptCreator: return s->two_byte ? 'doub' : 'ZSYS';
    case smScriptName: return script_name(s);
    case smScriptMonoFondSize: return s->mono_size;
    case smScriptPrefFondSize: return s->preferred_size;
    case smScriptSmallFondSize: return s->small_size;
    case smScriptSysFondSize:
        k = find_var(s->script, smScriptSysFond);
        return k < 0 ? s->system_size : script_vars[k].value << 16 | (s->system_size & 0xffff);
    case smScriptAppFondSize:
        k = find_var(s->script, smScriptAppFond);
        return k < 0 ? s->application_size : script_vars[k].value << 16 | (s->application_size & 0xffff);
    case smScriptHelpFondSize: return s->help_size;
    case smScriptValidStyles: return 0x7f;
    case smScriptAliasStyle: return italic;
    default: return 0;
    }
}

BRIDGE(b_SetScriptManagerVariable) { R32(c, (uint32_t)set_var(SCRIPT_MANAGER, (int16_t)A(c, 0), A(c, 1))); }
BRIDGE(b_SetScriptVariable)
{
    R32(c, (uint32_t)set_var(real_script((int16_t)A(c, 0)), (int16_t)A(c, 1), A(c, 2)));
}

BRIDGE(b_GetScriptManagerVariable)
{
    int16_t selector = (int16_t)A(c, 0);
    int k = find_var(SCRIPT_MANAGER, selector);
    R32(c, k >= 0 ? script_vars[k].value : manager_value(selector));
}

BRIDGE(b_GetScriptVariable)
{
    int16_t script = real_script((int16_t)A(c, 0)), selector = (int16_t)A(c, 1);
    const struct installed_script *s = find_script(script);
    int k = find_var(script, selector);
    R32(c, k >= 0 ? script_vars[k].value : s ? script_value(s, selector) : 0);
}

struct intl {
    Handle host;
    uint32_t guest;
};

static struct intl intls[32];
static int intl_count;
static pthread_mutex_t intl_lock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t guest_intl(Handle h)
{
    if (!h) return 0;
    pthread_mutex_lock(&intl_lock);
    for (int k = 0; k < intl_count; ++k) {
        if (intls[k].host == h) {
            uint32_t g = intls[k].guest;
            pthread_mutex_unlock(&intl_lock);
            return g;
        }
    }
    uint32_t size = (uint32_t)GetHandleSize(h);
    uint32_t g = s32_handle_new(size, 0);
    if (size) memcpy(g2h(gr32(g)), *h, size);
    if (intl_count < 32) intls[intl_count++] = (struct intl){h, g};
    pthread_mutex_unlock(&intl_lock);
    return g;
}

static Handle host_intl(uint32_t g, int *temporary)
{
    *temporary = 0;
    if (!g) return NULL;
    pthread_mutex_lock(&intl_lock);
    for (int k = 0; k < intl_count; ++k) {
        if (intls[k].guest == g) {
            Handle h = intls[k].host;
            pthread_mutex_unlock(&intl_lock);
            return h;
        }
    }
    pthread_mutex_unlock(&intl_lock);
    uint32_t size = s32_handle_size(g);
    Handle h = NewHandle((Size)size);
    if (h && size) memcpy(*h, g2h(gr32(g)), size);
    *temporary = 1;
    return h;
}

BRIDGE(b_GetIntlResource) { R32(c, guest_intl(host_GetIntlResource((int16_t)A(c, 0)))); }

BRIDGE(b_GetIntlResourceTable)
{
    Handle h = NULL;
    long offset = 0, length = 0;
    host_GetIntlResourceTable((int16_t)A(c, 0), (int16_t)A(c, 1), &h, &offset, &length);
    if (A(c, 2)) gw32(A(c, 2), guest_intl(h));
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)offset);
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)length);
}

BRIDGE(b_ClearIntlResourceCache)
{
    host_ClearIntlResourceCache();
    pthread_mutex_lock(&intl_lock);
    intl_count = 0;
    pthread_mutex_unlock(&intl_lock);
}

static Handle copy_in(uint32_t g)
{
    uint32_t size = g ? s32_handle_size(g) : 0;
    Handle h = NewHandle((Size)size);
    if (h && size) memcpy(*h, g2h(gr32(g)), size);
    return h;
}

BRIDGE(b_TransliterateText)
{
    uint32_t src = A(c, 0), dst = A(c, 1);
    if (!src || !dst || !gr32(src) || !gr32(dst)) FAIL(c, nilHandleErr);
    Handle hs = copy_in(src), hd = NewHandle(0);
    OSErr err = host_TransliterateText(hs, hd, (int16_t)A(c, 2), (long)(int32_t)A(c, 3), (int16_t)A(c, 4));
    if (!err) {
        uint32_t size = (uint32_t)GetHandleSize(hd);
        err = (OSErr)s32_handle_resize(dst, size);
        if (!err && size) memcpy(g2h(gr32(dst)), *hd, size);
    }
    DisposeHandle(hs);
    DisposeHandle(hd);
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_ReplaceText)
{
    uint32_t base = A(c, 0), sub = A(c, 1);
    const uint8_t *key = AP(c, 2);
    if (!base || !sub || !gr32(base) || !gr32(sub)) FAIL(c, nilHandleErr);
    if (!key || !key[0]) FAIL(c, paramErr);
    uint32_t n = s32_handle_size(base), sn = s32_handle_size(sub), kn = key[0];
    uint8_t *text = malloc(n + 1), *rep = malloc(sn + 1);
    memcpy(text, g2h(gr32(base)), n);
    memcpy(rep, g2h(gr32(sub)), sn);
    uint8_t *out = NULL;
    uint32_t on = 0, cap = 0;
    int32_t count = 0;
    for (uint32_t i = 0; i < n;) {
        int hit = i + kn <= n && !memcmp(text + i, key + 1, kn);
        uint32_t piece = hit ? sn : 1;
        if (on + piece > cap) {
            cap = (on + piece) * 2 + 16;
            out = realloc(out, cap);
        }
        if (hit) {
            memcpy(out + on, rep, sn);
            i += kn;
            ++count;
        } else {
            out[on] = text[i++];
        }
        on += piece;
    }
    int32_t err = count ? s32_handle_resize(base, on) : noErr;
    if (!err && count && on) memcpy(g2h(gr32(base)), out, on);
    free(text);
    free(rep);
    free(out);
    R32(c, (uint32_t)(err ? err : count));
}

#pragma pack(push, 2)
struct host_token_block {
    void *source;
    long source_length;
    void *token_list;
    long token_length, token_count;
    void *string_list;
    long string_length, string_count;
    uint8_t flags[4];
    int16_t delims[14];
    Handle itl;
    long reserved[8];
};

struct host_token {
    int16_t token;
    void *position;
    long length;
    void *string;
};
#pragma pack(pop)

static uint32_t guest_ptr(void *p) { return p ? h2g(p) : 0; }

BRIDGE(b_IntlTokenize)
{
    uint32_t b = A(c, 0);
    if (!b) FAIL(c, tokenErr);
    struct host_token_block h;
    memset(&h, 0, sizeof(h));
    h.source = gp(gr32(b));
    h.source_length = (int32_t)gr32(b + 4);
    uint32_t list = gr32(b + 8);
    h.token_length = (int32_t)gr32(b + 12);
    h.token_count = (int32_t)gr32(b + 16);
    h.string_list = gp(gr32(b + 20));
    h.string_length = (int32_t)gr32(b + 24);
    h.string_count = (int32_t)gr32(b + 28);
    memcpy(h.flags, g2h(b + 32), 4);
    for (int k = 0; k < 14; ++k) h.delims[k] = (int16_t)gr16(b + 36 + 2 * (uint32_t)k);
    int temporary = 0;
    h.itl = host_intl(gr32(b + 64), &temporary);
    long max = h.token_length > 0 ? h.token_length : 0;
    struct host_token *tokens = calloc((size_t)max + 1, sizeof(*tokens));
    long existing = h.flags[1] && h.token_count > 0 ? h.token_count : 0;
    for (long k = 0; k < existing && k < max; ++k) {
        uint32_t t = list + 14 * (uint32_t)k;
        tokens[k] = (struct host_token){(int16_t)gr16(t), gp(gr32(t + 2)), (int32_t)gr32(t + 6), gp(gr32(t + 10))};
    }
    h.token_list = list ? tokens : NULL;
    int16_t result = host_IntlTokenize(&h);
    for (long k = 0; list && k < h.token_count && k < max; ++k) {
        uint32_t t = list + 14 * (uint32_t)k;
        gw16(t, (uint16_t)tokens[k].token);
        gw32(t + 2, guest_ptr(tokens[k].position));
        gw32(t + 6, (uint32_t)tokens[k].length);
        gw32(t + 10, guest_ptr(tokens[k].string));
    }
    gw32(b + 16, (uint32_t)h.token_count);
    gw32(b + 28, (uint32_t)h.string_count);
    free(tokens);
    if (temporary && h.itl) DisposeHandle(h.itl);
    R32(c, (uint32_t)(int32_t)result);
}

BRIDGE(b_StringToNum)
{
    long n = 0;
    host_StringToNum(pstr_arg(c, 0), &n);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)n);
}

BRIDGE(b_StringToExtended)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2) || !A(c, 3)) FAIL(c, fFormatOK + 1);
    R32(c, (uint32_t)(int32_t)host_StringToExtended(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3)));
}

BRIDGE(b_ExtendedToString)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2) || !A(c, 3)) FAIL(c, fFormatOK + 1);
    R32(c, (uint32_t)(int32_t)host_ExtendedToString(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3)));
}

BRIDGE(b_FormatRecToString)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2) || !A(c, 3)) FAIL(c, fFormatOK + 1);
    R32(c, (uint32_t)(int32_t)host_FormatRecToString(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3)));
}

BRIDGE(b_StringToFormatRec)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2)) FAIL(c, fFormatOK + 1);
    R32(c, (uint32_t)(int32_t)host_StringToFormatRec(AP(c, 0), AP(c, 1), AP(c, 2)));
}

BRIDGE(b_BitAnd) { R32(c, A(c, 0) & A(c, 1)); }
BRIDGE(b_BitOr) { R32(c, A(c, 0) | A(c, 1)); }
BRIDGE(b_BitXor) { R32(c, A(c, 0) ^ A(c, 1)); }
BRIDGE(b_BitNot) { R32(c, ~A(c, 0)); }

BRIDGE(b_BitShift)
{
    int16_t n = (int16_t)A(c, 1);
    uint32_t v = A(c, 0);
    R32(c, n >= 0 ? v << (n & 31) : v >> (-n & 31));
}

BRIDGE(b_WideCompare)
{
    if (!A(c, 0) || !A(c, 1)) FAIL(c, 0);
    int64_t a = (int64_t)((uint64_t)gr32(A(c, 0)) << 32 | gr32(A(c, 0) + 4));
    int64_t b = (int64_t)((uint64_t)gr32(A(c, 1)) << 32 | gr32(A(c, 1) + 4));
    R32(c, (uint32_t)(a < b ? -1 : a > b ? 1 : 0));
}

#define WIDE_REMAINDER(c) (A(c, 2) == 0xFFFFFFFF ? (SInt32 *)-1 : (SInt32 *)AP(c, 2))

BRIDGE(b_WideDivide) { R32(c, A(c, 0) ? (uint32_t)WideDivide(AP(c, 0), (SInt32)A(c, 1), WIDE_REMAINDER(c)) : 0); }

BRIDGE(b_WideWideDivide)
{
    if (A(c, 0)) WideWideDivide(AP(c, 0), (SInt32)A(c, 1), WIDE_REMAINDER(c));
    R32(c, A(c, 0));
}

BRIDGE(b_IncrementAtomic8) { R32(c, (uint32_t)(int32_t)(int8_t)__atomic_fetch_add((uint8_t *)AP(c, 0), 1, __ATOMIC_SEQ_CST)); }
BRIDGE(b_DecrementAtomic8) { R32(c, (uint32_t)(int32_t)(int8_t)__atomic_fetch_sub((uint8_t *)AP(c, 0), 1, __ATOMIC_SEQ_CST)); }

BRIDGE(b_ConvertLocalTimeToUTC)
{
    UInt32 out = 0;
    if (!A(c, 1)) FAIL(c, paramErr);
    OSStatus err = host_ConvertLocalTimeToUTC(A(c, 0), &out);
    if (!err) gw32(A(c, 1), out);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ConvertUTCToLocalTime)
{
    UInt32 out = 0;
    if (!A(c, 1)) FAIL(c, paramErr);
    OSStatus err = host_ConvertUTCToLocalTime(A(c, 0), &out);
    if (!err) gw32(A(c, 1), out);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ConvertLocalToUTCDateTime)
{
    if (!A(c, 0) || !A(c, 1)) FAIL(c, paramErr);
    R32(c, (uint32_t)host_ConvertLocalToUTCDateTime(AP(c, 0), AP(c, 1)));
}

BRIDGE(b_ConvertUTCToLocalDateTime)
{
    if (!A(c, 0) || !A(c, 1)) FAIL(c, paramErr);
    R32(c, (uint32_t)host_ConvertUTCToLocalDateTime(AP(c, 0), AP(c, 1)));
}

BRIDGE(b_GetLocalDateTime)
{
    if (!A(c, 0)) FAIL(c, paramErr);
    R32(c, (uint32_t)host_GetLocalDateTime(AP(c, 0), A(c, 1)));
}

BRIDGE(b_GetUTCDateTime)
{
    if (!A(c, 0)) FAIL(c, paramErr);
    R32(c, (uint32_t)host_GetUTCDateTime(AP(c, 0), A(c, 1)));
}

BRIDGE(b_SetDateTimeFails) { R32(c, (uint32_t)clkWrErr); }

static int16_t mhz(const char *name)
{
    uint64_t hz = 0;
    size_t size = sizeof(hz);
    if (sysctlbyname(name, &hz, &size, NULL, 0) == 0 && hz) return (int16_t)(hz / 1000000 > 32767 ? 32767 : hz / 1000000);
    return 2000;
}

BRIDGE(b_CurrentProcessorSpeed) { R32(c, (uint32_t)(uint16_t)mhz("hw.cpufrequency")); }
BRIDGE(b_MaximumProcessorSpeed) { R32(c, (uint32_t)(uint16_t)mhz("hw.cpufrequency_max")); }
BRIDGE(b_MinimumProcessorSpeed) { R32(c, (uint32_t)(uint16_t)mhz("hw.cpufrequency_min")); }
BRIDGE(b_GetCPUSpeed) { R32(c, (uint32_t)(int32_t)mhz("hw.cpufrequency")); }
BRIDGE(b_BatteryCount) { R32(c, (uint32_t)(int32_t)host_BatteryCount()); }
BRIDGE(b_IsMetric) { R32(c, host_IsMetric()); }

BRIDGE(b_ReadLocation)
{
    uint32_t loc = A(c, 0);
    if (!loc) return;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    int32_t delta = (int32_t)tm.tm_gmtoff;
    gw32(loc, 0);
    gw32(loc + 4, 0);
    gw32(loc + 8, ((uint32_t)delta & 0x00FFFFFFu) | (tm.tm_isdst > 0 ? 0x80000000u : 0));
}

BRIDGE(b_KBGetLayoutType) { R32(c, host_KBGetLayoutType((int16_t)A(c, 0))); }

BRIDGE(b_SysBreak) { s32_warn("SysBreak: debugger break requested"); }

BRIDGE(b_SysBreakStr)
{
    const uint8_t *m = AP(c, 0);
    s32_warn("SysBreakStr: %.*s", m ? m[0] : 0, m ? (const char *)m + 1 : "");
}

static UnicodeToTextInfo u2t(uint32_t h) { return h && handle_is(h) ? handle_host(h) : NULL; }

BRIDGE(b_CreateUnicodeToTextInfo)
{
    UnicodeToTextInfo info = NULL;
    if (!A(c, 0) || !A(c, 1)) FAIL(c, paramErr);
    OSStatus err = CreateUnicodeToTextInfo(AP(c, 0), &info);
    gw32(A(c, 1), !err && info ? handle_for_opaque(info) : 0);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ChangeUnicodeToTextInfo)
{
    UnicodeToTextInfo info = u2t(A(c, 0));
    if (!info || !A(c, 1)) FAIL(c, paramErr);
    R32(c, (uint32_t)ChangeUnicodeToTextInfo(info, AP(c, 1)));
}

BRIDGE(b_ResetUnicodeToTextInfo)
{
    UnicodeToTextInfo info = u2t(A(c, 0));
    if (!info) FAIL(c, paramErr);
    R32(c, (uint32_t)ResetUnicodeToTextInfo(info));
}

BRIDGE(b_ConvertFromUnicodeToText)
{
    UnicodeToTextInfo info = u2t(A(c, 0));
    uint32_t in_count = A(c, 4), in_offsets = A(c, 5), out_count = A(c, 6), out_offsets = A(c, 7);
    if (!info) FAIL(c, paramErr);
    ByteOffset *ins = calloc(in_count + 1, sizeof(*ins)), *outs = calloc(in_count + 1, sizeof(*outs));
    for (uint32_t k = 0; in_offsets && k < in_count; ++k) ins[k] = gr32(in_offsets + 4 * k);
    ItemCount n = 0;
    ByteCount read = 0, written = 0;
    OSStatus err = ConvertFromUnicodeToText(info, A(c, 1), AP(c, 2), A(c, 3), in_count, in_offsets ? ins : NULL,
                                            out_count ? &n : NULL, out_offsets ? outs : NULL, A(c, 8), &read, &written,
                                            AP(c, 11));
    if (out_count) gw32(out_count, (uint32_t)n);
    for (ItemCount k = 0; out_offsets && k < n && k < in_count; ++k) gw32(out_offsets + 4 * (uint32_t)k, (uint32_t)outs[k]);
    if (A(c, 9)) gw32(A(c, 9), (uint32_t)read);
    if (A(c, 10)) gw32(A(c, 10), (uint32_t)written);
    free(ins);
    free(outs);
    R32(c, (uint32_t)err);
}

struct fallback {
    UnicodeToTextInfo info;
    uint32_t proc, data;
};

static struct fallback fallbacks[16];

static OSStatus fallback_trampoline(UniChar *src, ByteCount src_len, ByteCount *src_used, TextPtr dst, ByteCount dst_len,
                                    ByteCount *dst_used, LogicalAddress info, ConstUnicodeMappingPtr mapping)
{
    struct fallback *f = info;
    uint32_t gs = gmalloc((uint32_t)src_len + 2), gd = gmalloc((uint32_t)dst_len + 1), cells = gcalloc(1, 8);
    uint32_t gm = gmalloc(sizeof(*mapping));
    memcpy(g2h(gs), src, src_len);
    memcpy(g2h(gm), mapping, sizeof(*mapping));
    uint32_t args[8] = {gs, (uint32_t)src_len, cells, gd, (uint32_t)dst_len, cells + 4, f->data, gm};
    OSStatus err = (OSStatus)cpu_call(f->proc, args, 8);
    *src_used = gr32(cells);
    *dst_used = gr32(cells + 4);
    if (*dst_used > dst_len) *dst_used = dst_len;
    memcpy(dst, g2h(gd), *dst_used);
    gfree(gs);
    gfree(gd);
    gfree(cells);
    gfree(gm);
    return err;
}

BRIDGE(b_SetFallbackUnicodeToText)
{
    UnicodeToTextInfo info = u2t(A(c, 0));
    if (!info) FAIL(c, paramErr);
    struct fallback *f = NULL;
    for (int k = 0; k < 16 && !f; ++k)
        if (fallbacks[k].info == info || !fallbacks[k].info) f = &fallbacks[k];
    if (!f) FAIL(c, memFullErr);
    *f = (struct fallback){info, A(c, 1), A(c, 3)};
    R32(c, (uint32_t)SetFallbackUnicodeToText(info, A(c, 1) ? fallback_trampoline : NULL, A(c, 2), f));
}

BRIDGE(b_TECGetEncodingList)
{
    TECObjectRef t = A(c, 0) && handle_is(A(c, 0)) ? handle_host(A(c, 0)) : NULL;
    if (!t) FAIL(c, paramErr);
    ItemCount n = 0;
    Handle list = NULL;
    OSStatus err = TECGetEncodingList(t, &n, &list);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)n);
    if (A(c, 2)) gw32(A(c, 2), !err && list ? guest_intl(list) : 0);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_CompareString", b_CompareString),
    BFN("_IdenticalString", b_IdenticalString),
    BFN("_CompareText", b_CompareText),
    BFN("_IdenticalText", b_IdenticalText),
    BFN("_ScriptOrder", b_ScriptOrder),
    BFN("_LanguageOrder", b_LanguageOrder),
    BFN("_StringOrder", b_StringOrder),
    BFN("_TextOrder", b_TextOrder),
    BFN("_RelString", b_RelString),
    BFN("_relstring", b_relstring),
    BFN("_EqualString", b_EqualString),
    BFN("_CharacterType", b_CharacterType),
    BFN("_FillParseTable", b_FillParseTable),
    BFN("_FontScript", b_FontScript),
    BFN("_IntlScript", b_IntlScript),
    BFN("_GetSysDirection", b_GetSysDirection),
    BFN("_SetSysDirection", b_SetSysDirection),
    BFN("_SetScriptManagerVariable", b_SetScriptManagerVariable),
    BFN("_SetScriptVariable", b_SetScriptVariable),
    BFN("_GetScriptManagerVariable", b_GetScriptManagerVariable),
    BFN("_GetScriptVariable", b_GetScriptVariable),
    BFN("_GetIntlResource", b_GetIntlResource),
    BFN("_GetIntlResourceTable", b_GetIntlResourceTable),
    BFN("_ClearIntlResourceCache", b_ClearIntlResourceCache),
    BFN("_TransliterateText", b_TransliterateText),
    BFN("_ReplaceText", b_ReplaceText),
    BFN("_IntlTokenize", b_IntlTokenize),
    BFN("_StringToNum", b_StringToNum),
    BFN("_StringToExtended", b_StringToExtended),
    BFN("_ExtendedToString", b_ExtendedToString),
    BFN("_FormatRecToString", b_FormatRecToString),
    BFN("_StringToFormatRec", b_StringToFormatRec),
    BFN("_BitAnd", b_BitAnd),
    BFN("_BitOr", b_BitOr),
    BFN("_BitXor", b_BitXor),
    BFN("_BitNot", b_BitNot),
    BFN("_BitShift", b_BitShift),
    BFN("_WideCompare", b_WideCompare),
    BFN("_WideDivide", b_WideDivide),
    BFN("_WideWideDivide", b_WideWideDivide),
    BFN("_IncrementAtomic8", b_IncrementAtomic8),
    BFN("_DecrementAtomic8", b_DecrementAtomic8),
    BFN("_ConvertLocalTimeToUTC", b_ConvertLocalTimeToUTC),
    BFN("_ConvertUTCToLocalTime", b_ConvertUTCToLocalTime),
    BFN("_ConvertLocalToUTCDateTime", b_ConvertLocalToUTCDateTime),
    BFN("_ConvertUTCToLocalDateTime", b_ConvertUTCToLocalDateTime),
    BFN("_GetLocalDateTime", b_GetLocalDateTime),
    BFN("_GetUTCDateTime", b_GetUTCDateTime),
    BFN("_SetLocalDateTime", b_SetDateTimeFails),
    BFN("_SetUTCDateTime", b_SetDateTimeFails),
    BFN("_CurrentProcessorSpeed", b_CurrentProcessorSpeed),
    BFN("_MaximumProcessorSpeed", b_MaximumProcessorSpeed),
    BFN("_MinimumProcessorSpeed", b_MinimumProcessorSpeed),
    BFN("_GetCPUSpeed", b_GetCPUSpeed),
    BFN("_BatteryCount", b_BatteryCount),
    BFN("_IsMetric", b_IsMetric),
    BFN("_ReadLocation", b_ReadLocation),
    BFN("_KBGetLayoutType", b_KBGetLayoutType),
    BFN("_SysBreak", b_SysBreak),
    BFN("_SysBreakStr", b_SysBreakStr),
    BFN("_SysBreakFunc", b_SysBreakStr),
    BFN("_CreateUnicodeToTextInfo", b_CreateUnicodeToTextInfo),
    BFN("_ChangeUnicodeToTextInfo", b_ChangeUnicodeToTextInfo),
    BFN("_ResetUnicodeToTextInfo", b_ResetUnicodeToTextInfo),
    BFN("_ConvertFromUnicodeToText", b_ConvertFromUnicodeToText),
    BFN("_SetFallbackUnicodeToText", b_SetFallbackUnicodeToText),
    BFN("_TECGetEncodingList", b_TECGetEncodingList),
};

void text_utils_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
