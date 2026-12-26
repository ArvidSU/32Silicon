#include "bridge.h"
#include "handles.h"

#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <ctype.h>
#include <iconv.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

BRIDGE(b_locale_charset)
{
    static uint32_t cell;
    if (!cell) cell = gstrdup("UTF-8");
    R32(c, cell);
}

/* iconv's extras */

/* the library keeps a pointer to the hooks, so each converter has its own that stay */
struct conversion_hooks {
    uint32_t unicode, wide, data, converter;
    struct iconv_hooks host;
    struct conversion_hooks *next;
};
static struct conversion_hooks *all_hooks;
static pthread_mutex_t hooks_lock = PTHREAD_MUTEX_INITIALIZER;

static void unicode_seen(unsigned int ch, void *data)
{
    const struct conversion_hooks *h = data;
    const uint32_t args[] = {ch, h->data};
    if (h->unicode) cpu_call(h->unicode, args, 2);
}
static void wide_seen(wchar_t ch, void *data)
{
    const struct conversion_hooks *h = data;
    const uint32_t args[] = {(uint32_t)ch, h->data};
    if (h->wide) cpu_call(h->wide, args, 2);
}

BRIDGE(b_iconvctl)
{
    int request = (int)A(c, 1), r;
    if (!handle_is(A(c, 0))) {
        guest_set_errno(EBADF);
        R32(c, (uint32_t)-1);
        return;
    }
    iconv_t cd = handle_host(A(c, 0));
    if (request == ICONV_SET_HOOKS) {
        struct conversion_hooks *own = NULL;
        if (A(c, 2)) {
            pthread_mutex_lock(&hooks_lock);
            for (own = all_hooks; own && own->converter != A(c, 0);) own = own->next;
            if (!own) {
                own = calloc(1, sizeof(*own));
                own->converter = A(c, 0);
                own->next = all_hooks;
                all_hooks = own;
            }
            memcpy(own, AP(c, 2), 12);
            own->host = (struct iconv_hooks){own->unicode ? unicode_seen : NULL, own->wide ? wide_seen : NULL, own};
            pthread_mutex_unlock(&hooks_lock);
        }
        r = iconvctl(cd, request, own ? &own->host : NULL);
    } else if (request == ICONV_SET_FALLBACKS) {
        errno = EINVAL;
        r = -1;
    } else {
        r = iconvctl(cd, request, AP(c, 2));
    }
    if (r) guest_set_errno(errno);
    R32(c, (uint32_t)r);
}

struct listing {
    uint32_t function, data;
    int stopped;
};

static int list_one(unsigned int count, const char *const *names, void *user)
{
    struct listing *l = user;
    if (l->stopped) return l->stopped;
    size_t size = 4 * (size_t)count;
    for (unsigned k = 0; k < count; ++k) size += strlen(names[k]) + 1;
    uint32_t list = gmalloc((uint32_t)size + 4), at = list + 4 * count;
    for (uint32_t k = 0; k < count; ++k) {
        gw32(list + 4 * k, at);
        strcpy(g2h(at), names[k]);
        at += (uint32_t)strlen(names[k]) + 1;
    }
    const uint32_t args[] = {count, list, l->data};
    l->stopped = (int)(uint32_t)cpu_call(l->function, args, 3);
    gfree(list);
    return l->stopped;
}

/* the names of the library of that time: in capitals, and a name it does not know is its own */
BRIDGE(b_iconv_canonicalize)
{
    static const char *const old[][2] = {{"ISO646-US", "US-ASCII"}, {"UTF-16-INTERNAL", "UCS-2-INTERNAL"}, {"UTF-32-INTERNAL", "UCS-4-INTERNAL"}};
    static uint32_t cell;
    const char *name = iconv_canonicalize(AS(c, 0));
    if (!name || !*name) {
        R32(c, A(c, 0));
        return;
    }
    for (unsigned k = 0; k < sizeof(old) / sizeof(old[0]); ++k)
        if (!strcmp(name, old[k][0])) name = old[k][1];
    if (!cell) cell = gcalloc(1, 64);
    char *out = g2h(cell);
    for (int k = 0; k < 63 && (out[k] = (char)toupper((unsigned char)name[k])); ++k) {}
    R32(c, cell);
}

BRIDGE(b_iconvlist)
{
    struct listing l = {A(c, 0), A(c, 1), 0};
    iconvlist(list_one, &l);
}

/* UTF-8 as the file system has it */

enum { REVERSE = 1, NO_END = 2, DECOMPOSED = 4, PRECOMPOSED = 8 };

static unsigned decomposed(uint32_t ch, UniChar out[8])
{
    out[0] = (UniChar)ch;
    if (ch < 0xc0 || (ch >= 0x2000 && ch < 0x3000) || (ch >= 0xd800 && ch < 0xfb00)) return 1;
    CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
    CFStringAppendCharacters(s, out, 1);
    CFStringNormalize(s, kCFStringNormalizationFormD);
    CFIndex n = CFStringGetLength(s);
    if (n > 8) n = 8;
    CFStringGetCharacters(s, CFRangeMake(0, n), out);
    CFRelease(s);
    return (unsigned)n;
}

static uint32_t composed(uint32_t first, uint32_t second)
{
    if (first > 0xffff || second > 0xffff || second < 0x300) return 0;
    if (first >= 0xac00 && first < 0xd7a4 && second > 0x11a7 && second < 0x11c3) return (first - 0xac00) % 28 ? 0 : first + second - 0x11a7;
    const UniChar pair[] = {(UniChar)first, (UniChar)second};
    CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
    CFStringAppendCharacters(s, pair, 2);
    CFStringNormalize(s, kCFStringNormalizationFormC);
    uint32_t result = CFStringGetLength(s) == 1 ? CFStringGetCharacterAtIndex(s, 0) : 0;
    CFRelease(s);
    return result;
}

static unsigned utf8_from(uint32_t ch, uint8_t out[4])
{
    if (ch < 0x80) {
        out[0] = (uint8_t)ch;
        return 1;
    }
    unsigned n = ch < 0x800 ? 2 : ch < 0x10000 ? 3 : 4;
    for (unsigned k = n - 1; k; --k, ch >>= 6) out[k] = (uint8_t)(0x80 | (ch & 0x3f));
    out[0] = (uint8_t)((0xf00 >> n & 0xff) | ch);
    return n;
}

BRIDGE(b_utf8_encodestr)
{
    const uint8_t *in = AP(c, 0), *end = in + (A(c, 1) & ~1u);
    uint8_t *out = AP(c, 2), *start = out, *limit = out + A(c, 4);
    int flags = (int)A(c, 6), result = 0;
    if (!(flags & NO_END)) --limit;
    while (in < end && !result) {
        uint16_t unit[2];
        memcpy(unit, in, in + 4 <= end ? 4 : 2);
        if (flags & REVERSE) unit[0] = __builtin_bswap16(unit[0]), unit[1] = __builtin_bswap16(unit[1]);
        uint32_t ch = unit[0];
        in += 2;
        if ((ch & 0xfc00) == 0xd800 && in + 2 <= end && (unit[1] & 0xfc00) == 0xdc00) {
            ch = 0x10000 + ((ch - 0xd800) << 10) + (unit[1] - 0xdc00u);
            in += 2;
        }
        UniChar parts[8];
        unsigned count = flags & DECOMPOSED && ch < 0x10000 ? decomposed(ch, parts) : 1;
        for (unsigned k = 0; k < count && !result; ++k) {
            uint8_t bytes[4];
            unsigned n = utf8_from(count > 1 ? parts[k] : ch, bytes);
            if (out + n > limit) {
                result = ENAMETOOLONG;
                break;
            }
            memcpy(out, bytes, n);
            out += n;
        }
    }
    gw32(A(c, 3), (uint32_t)(out - start));
    if (!(flags & NO_END) && out <= limit) *out = 0;
    R32(c, (uint32_t)result);
}

static int next_utf8(const uint8_t *in, const uint8_t *end, uint32_t *ch)
{
    static const uint32_t least[] = {0, 0, 0x80, 0x800, 0x10000};
    uint32_t v = *in;
    if (v < 0x80) {
        *ch = v;
        return 1;
    }
    int n = v >= 0xc2 && v < 0xe0 ? 2 : (v & 0xf0) == 0xe0 ? 3 : v >= 0xf0 && v < 0xf5 ? 4 : 0;
    if (!n || in + n > end) return 0;
    v &= 0x7fu >> n;
    for (int k = 1; k < n; ++k) {
        if ((in[k] & 0xc0) != 0x80) return 0;
        v = v << 6 | (in[k] & 0x3f);
    }
    if (v < least[n] || v > 0x10ffff || (v >= 0xd800 && v < 0xe000)) return 0;
    *ch = v;
    return n;
}

/* precomposed, one character with the marks after it is taken at a time */
BRIDGE(b_utf8_decodestr)
{
    const uint8_t *in = AP(c, 0), *start = in, *end = in + A(c, 1);
    uint32_t out = A(c, 2), limit = out + A(c, 4), first = out;
    int flags = (int)A(c, 6), result = 0;
    while (in < end) {
        uint32_t ch, mark, joined;
        int n = next_utf8(in, end, &ch), more;
        if (!n) {
            result = EINVAL;
            break;
        }
        while (flags & PRECOMPOSED && in + n < end && (more = next_utf8(in + n, end, &mark)) && (joined = composed(ch, mark))) {
            ch = joined;
            n += more;
        }
        uint16_t units[2] = {(uint16_t)ch, 0};
        uint32_t count = 1;
        if (ch >= 0x10000) {
            units[0] = (uint16_t)(0xd800 + ((ch - 0x10000) >> 10));
            units[1] = (uint16_t)(0xdc00 + (ch & 0x3ff));
            count = 2;
        }
        if (out + 2 * count > limit) {
            result = ENAMETOOLONG;
            break;
        }
        for (uint32_t k = 0; k < count; ++k, out += 2) gw16(out, flags & REVERSE ? __builtin_bswap16(units[k]) : units[k]);
        in += n;
        if (flags & PRECOMPOSED) break;
    }
    gw32(A(c, 3), out - first);
    if (A(c, 7)) gw32(A(c, 7), (uint32_t)(in - start));
    R32(c, (uint32_t)result);
}

BRIDGE(b_iconv_open)
{
    iconv_t cd = iconv_open(AS(c, 0), AS(c, 1));
    if (cd == (iconv_t)-1) {
        guest_set_errno(errno);
        R32(c, (uint32_t)-1);
        return;
    }
    R32(c, handle_for_opaque(cd));
}

static iconv_t guest_iconv(uint32_t handle)
{
    return handle_is(handle) ? (iconv_t)handle_host(handle) : (iconv_t)-1;
}

BRIDGE(b_iconv)
{
    iconv_t cd = guest_iconv(A(c, 0));
    if (cd == (iconv_t)-1) {
        guest_set_errno(EBADF);
        R32(c, (uint32_t)-1);
        return;
    }
    uint32_t in_cell = A(c, 1), in_left_cell = A(c, 2), out_cell = A(c, 3), out_left_cell = A(c, 4);
    uint32_t in_guest = in_cell ? gr32(in_cell) : 0, out_guest = out_cell ? gr32(out_cell) : 0;
    char *in = in_guest ? g2h(in_guest) : NULL, *out = out_guest ? g2h(out_guest) : NULL;
    char *in_start = in, *out_start = out;
    size_t in_left = in_left_cell ? gr32(in_left_cell) : 0, out_left = out_left_cell ? gr32(out_left_cell) : 0;
    size_t r = iconv(cd, in_cell ? &in : NULL, in_left_cell ? &in_left : NULL, out_cell ? &out : NULL,
                     out_left_cell ? &out_left : NULL);
    int error = errno;
    if (in_guest) gw32(in_cell, in_guest + (uint32_t)(in - in_start));
    if (in_left_cell) gw32(in_left_cell, (uint32_t)in_left);
    if (out_guest) gw32(out_cell, out_guest + (uint32_t)(out - out_start));
    if (out_left_cell) gw32(out_left_cell, (uint32_t)out_left);
    if (r == (size_t)-1) guest_set_errno(error);
    R32(c, (uint32_t)r);
}

BRIDGE(b_iconv_close)
{
    iconv_t cd = guest_iconv(A(c, 0));
    if (cd == (iconv_t)-1) {
        guest_set_errno(EBADF);
        R32(c, (uint32_t)-1);
        return;
    }
    handle_drop(A(c, 0));
    R32(c, (uint32_t)iconv_close(cd));
}

static const struct bridge_def defs[] = {
#define D(name) BFN("_" #name, b_##name)
    D(locale_charset), D(iconvctl), D(iconvlist), D(iconv_canonicalize), D(utf8_encodestr), D(utf8_decodestr),
    D(iconv_open), D(iconv), D(iconv_close),
    BFN("_libiconv_open", b_iconv_open), BFN("_libiconv", b_iconv), BFN("_libiconv_close", b_iconv_close),
};

void bridge_charsets_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
