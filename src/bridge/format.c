#include "format.h"
#include "bridge.h"
#include "../gmem.h"
#include "../interp/interp.h"

#include <locale.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

void s32_buffer_init(struct s32_buffer *b)
{
    b->data = b->inline_space;
    b->length = 0;
    b->capacity = sizeof(b->inline_space);
    b->data[0] = '\0';
}

void s32_buffer_append(struct s32_buffer *b, const char *text, size_t length)
{
    if (b->length + length + 1 > b->capacity) {
        size_t capacity = b->capacity * 2;
        while (capacity < b->length + length + 1) capacity *= 2;
        char *data = malloc(capacity);
        if (!data) return;
        memcpy(data, b->data, b->length);
        if (b->data != b->inline_space) free(b->data);
        b->data = data;
        b->capacity = capacity;
    }
    memcpy(b->data + b->length, text, length);
    b->length += length;
    b->data[b->length] = '\0';
}

void s32_buffer_free(struct s32_buffer *b)
{
    if (b->data != b->inline_space) free(b->data);
    s32_buffer_init(b);
}

static uint32_t va32(struct gva *v)
{
    uint32_t x = gr32(v->p);
    v->p += 4;
    return x;
}

static uint64_t va64(struct gva *v)
{
    uint64_t x = gr64(v->p);
    v->p += 8;
    return x;
}

static double vadouble(struct gva *v)
{
    uint64_t bits = va64(v);
    double d;
    memcpy(&d, &bits, 8);
    return d;
}

static double valongdouble(struct gva *v)
{
    uint8_t bytes[10];
    memcpy(bytes, g2h(v->p), 10);
    v->p += 16;
    return f80_to_double(bytes);
}

enum { L_NONE, L_HH, L_H, L_L, L_LL, L_LD, L_J, L_Z, L_T };

static void emitf(struct s32_buffer *out, const char *spec, ...) __attribute__((format(printf, 2, 3)));

static void emitf(struct s32_buffer *out, const char *spec, ...)
{
    char small[512];
    va_list args;
    va_start(args, spec);
    int n = vsnprintf(small, sizeof(small), spec, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n < sizeof(small)) {
        s32_buffer_append(out, small, (size_t)n);
        return;
    }
    char *big = malloc((size_t)n + 1);
    if (!big) return;
    va_start(args, spec);
    vsnprintf(big, (size_t)n + 1, spec, args);
    va_end(args);
    s32_buffer_append(out, big, (size_t)n);
    free(big);
}

static uint32_t guest_wcslen(uint32_t p)
{
    uint32_t n = 0;
    while (gr32(p + 4 * n)) ++n;
    return n;
}

enum { MAX_POSITION = 64 };

static int parse_position(const char **f)
{
    const char *p = *f;
    int n = 0;
    while (isdigit((unsigned char)*p) && n < 1000) n = n * 10 + (*p++ - '0');
    if (*p != '$' || n < 1) return 0;
    *f = p + 1;
    return n;
}

/* Where each numbered argument of "%2$s %1$d" starts. */
static void find_positions(const char *f, uint32_t start, uint32_t *at)
{
    uint8_t size[MAX_POSITION + 1] = {0};
    while ((f = strchr(f, '%'))) {
        ++f;
        if (*f == '%') {
            ++f;
            continue;
        }
        int position = parse_position(&f), wide = 0, extended = 0;
        for (; *f && strchr("-+ #0'.*123456789hlqLjzt", *f); ++f) {
            wide |= *f == 'q' || *f == 'j' || (f[0] == 'l' && f[1] == 'l');
            extended |= *f == 'L';
            if (*f != '*') continue;
            ++f;
            int star = parse_position(&f);
            if (star && star <= MAX_POSITION) size[star] = 4;
            --f;
        }
        if (position && position <= MAX_POSITION && *f)
            size[position] = strchr("eEfFgGaA", *f) ? (extended ? 16 : 8) : wide && strchr("diouxX", *f) ? 8 : 4;
        if (*f) ++f;
    }
    at[1] = start;
    for (int k = 1; k < MAX_POSITION; ++k) at[k + 1] = at[k] + (size[k] ? size[k] : 4);
}

static void fill(struct s32_buffer *out, char ch, int count)
{
    char run[64];
    memset(run, ch, sizeof(run));
    for (; count > 0; count -= (int)sizeof(run)) s32_buffer_append(out, run, count < (int)sizeof(run) ? (size_t)count : sizeof(run));
}

/* prefix, zeros and digits or text in a field, as printf lays them out */
static void put_field(struct s32_buffer *out, const char *prefix, int zeros, const char *text, size_t length, int width, int left)
{
    size_t before = strlen(prefix), all = before + (size_t)zeros + length;
    int pad = width > 0 && (size_t)width > all ? (int)((size_t)width - all) : 0;
    if (!left) fill(out, ' ', pad);
    if (before) s32_buffer_append(out, prefix, before);
    fill(out, '0', zeros);
    s32_buffer_append(out, text, length);
    if (left) fill(out, ' ', pad);
}

/* d, i, o, u, x and X without the ' flag */
static void put_integer(struct s32_buffer *out, const char *flags, int width, int precision, char conversion, uint64_t value)
{
    static const char lower[] = "0123456789abcdef", upper[] = "0123456789ABCDEF";
    char digits[24], *end = digits + sizeof(digits), *p = end;
    const char *prefix = "";
    int left = 0, zero = 0, alternate = 0;
    char sign = 0;
    for (; *flags; ++flags) {
        if (*flags == '-') left = 1;
        else if (*flags == '0') zero = 1;
        else if (*flags == '#') alternate = 1;
        else if (*flags == '+' || !sign) sign = *flags;
    }
    if (conversion == 'd' || conversion == 'i') {
        if ((int64_t)value < 0) {
            prefix = "-";
            value = 0 - value;
        } else if (sign) {
            prefix = sign == '+' ? "+" : " ";
        }
        for (; value; value /= 10) *--p = (char)('0' + value % 10);
    } else if (conversion == 'u') {
        for (; value; value /= 10) *--p = (char)('0' + value % 10);
    } else if (conversion == 'o') {
        for (; value; value >>= 3) *--p = (char)('0' + (value & 7));
    } else {
        if (alternate && value) prefix = conversion == 'x' ? "0x" : "0X";
        for (; value; value >>= 4) *--p = (conversion == 'x' ? lower : upper)[value & 15];
    }
    int count = (int)(end - p), least = precision < 0 ? 1 : precision;
    if (precision < 0 && zero && !left) least = width - (int)strlen(prefix) > 1 ? width - (int)strlen(prefix) : 1;
    if (conversion == 'o' && alternate && least <= count) least = count + 1;
    put_field(out, prefix, least > count ? least - count : 0, p, (size_t)count, width, left);
}

static char *put_number(char *p, unsigned value)
{
    char digits[10];
    int n = 0;
    do digits[n++] = (char)('0' + value % 10);
    while (value /= 10);
    while (n) *p++ = digits[--n];
    return p;
}

void s32_format(struct s32_buffer *out, const char *f, struct gva *next)
{
    const char *format = f;
    uint32_t first = next->p, positions[MAX_POSITION + 1];
    int numbered = 0;
    if (!f) {
        s32_buffer_append(out, "(null)", 6);
        return;
    }
    while (*f) {
        if (*f != '%') {
            const char *start = f;
            while (*f && *f != '%') ++f;
            s32_buffer_append(out, start, (size_t)(f - start));
            continue;
        }
        const char *spec_start = f++;
        struct gva *va = next, one;
        int position = parse_position(&f);
        if (position && position <= MAX_POSITION) {
            if (!numbered) find_positions(format, first, positions);
            numbered = 1;
            one.p = positions[position];
            va = &one;
        }
        char flags[8];
        int nflags = 0, width = -1, precision = -1, longs = 0, shorts = 0, length = L_NONE;
        for (;; ++f) {
            if (*f && strchr("-+ #0'", *f)) {
                if (!memchr(flags, *f, (size_t)nflags)) flags[nflags++] = *f;
            } else if (*f == '*' || *f == '.' || isdigit((unsigned char)*f)) {
                int point = *f == '.', value = 0;
                f += point;
                if (*f == '*') {
                    ++f;
                    int star = parse_position(&f);
                    value = numbered && star && star <= MAX_POSITION ? (int32_t)gr32(positions[star]) : (int32_t)va32(next);
                } else {
                    while (isdigit((unsigned char)*f)) value = value * 10 + (*f++ - '0');
                }
                --f;
                if (point) {
                    precision = value < 0 ? -1 : value;
                } else {
                    if (value < 0 && !memchr(flags, '-', (size_t)nflags)) flags[nflags++] = '-';
                    width = value < 0 ? -value : value;
                }
            } else if (*f == 'h') {
                ++shorts;
            } else if (*f == 'l') {
                ++longs;
            } else if (*f && strchr("qLjzt", *f)) {
                length = *f == 'q' ? L_LL : *f == 'L' ? L_LD : *f == 'j' ? L_J : *f == 'z' ? L_Z : L_T;
            } else {
                break;
            }
        }
        flags[nflags] = '\0';
        if (length == L_NONE) length = longs > 1 ? L_LL : longs ? L_L : shorts > 1 ? L_HH : shorts ? L_H : L_NONE;
        char conversion = *f;
        if (!conversion) {
            s32_buffer_append(out, spec_start, strlen(spec_start));
            break;
        }
        ++f;
        char spec[64], *end = spec;
        *end++ = '%';
        for (const char *g = flags; *g; ++g) *end++ = *g;
        if (width >= 0) end = put_number(end, (unsigned)width);
        if (precision >= 0) {
            *end++ = '.';
            end = put_number(end, (unsigned)precision);
        }
        int left = strchr(flags, '-') != NULL, grouped = strchr(flags, '\'') != NULL;
        switch (conversion) {
        case 'D':
            length = L_L;
            conversion = 'd';
            break;
        case 'O':
            length = L_L;
            conversion = 'o';
            break;
        case 'U':
            length = L_L;
            conversion = 'u';
            break;
        default:
            break;
        }
        switch (conversion) {
        case 'd':
        case 'i': {
            long long value;
            if (length == L_LL || length == L_J) value = (long long)va64(va);
            else value = (int32_t)va32(va);
            if (length == L_HH) value = (signed char)value;
            if (length == L_H) value = (short)value;
            if (!grouped) {
                put_integer(out, flags, width, precision, conversion, (uint64_t)value);
                break;
            }
            memcpy(end, (char[4]){'l', 'l', conversion}, 4);
            emitf(out, spec, value);
            break;
        }
        case 'o':
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long value;
            if (length == L_LL || length == L_J) value = va64(va);
            else value = va32(va);
            if (length == L_HH) value &= 0xff;
            if (length == L_H) value &= 0xffff;
            if (!grouped) {
                put_integer(out, flags, width, precision, conversion, value);
                break;
            }
            memcpy(end, (char[4]){'l', 'l', conversion}, 4);
            emitf(out, spec, value);
            break;
        }
        case 'c':
        case 'C':
            if (length == L_L || conversion == 'C') {
                strcpy(end, "lc");
                emitf(out, spec, (wint_t)va32(va));
            } else {
                strcpy(end, "c");
                emitf(out, spec, (int)va32(va));
            }
            break;
        case 's':
        case 'S': {
            uint32_t p = va32(va);
            if (length == L_L || conversion == 'S') {
                strcpy(end, "ls");
                if (!p) {
                    emitf(out, spec, L"(null)");
                } else {
                    uint32_t count = guest_wcslen(p);
                    wchar_t *wide = calloc(count + 1, sizeof(wchar_t));
                    for (uint32_t k = 0; k < count; ++k) wide[k] = (wchar_t)gr32(p + 4 * k);
                    emitf(out, spec, wide);
                    free(wide);
                }
            } else {
                const char *text = p ? (const char *)g2h(p) : "(null)";
                if (!left && strchr(flags, '0')) {
                    strcpy(end, "s");
                    emitf(out, spec, text);
                    break;
                }
                put_field(out, "", 0, text, precision < 0 ? strlen(text) : strnlen(text, (size_t)precision), width, left);
            }
            break;
        }
        case 'p': {
            char text[16];
            snprintf(text, sizeof(text), "0x%x", va32(va));
            char pad[24];
            snprintf(pad, sizeof(pad), "%%%s%ds", strchr(flags, '-') ? "-" : "", width > 0 ? width : 0);
            emitf(out, pad, text);
            break;
        }
        case 'n': {
            uint32_t p = va32(va);
            if (!p) break;
            uint32_t count = (uint32_t)out->length;
            if (length == L_HH) gw8(p, (uint8_t)count);
            else if (length == L_H) gw16(p, (uint16_t)count);
            else if (length == L_LL || length == L_J) gw64(p, count);
            else gw32(p, count);
            break;
        }
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A': {
            double value = length == L_LD ? valongdouble(va) : vadouble(va);
            memcpy(end, (char[2]){conversion}, 2);
            emitf(out, spec, value);
            break;
        }
        case '%':
            s32_buffer_append(out, "%", 1);
            break;
        default:
            s32_buffer_append(out, spec_start, (size_t)(f - spec_start));
            break;
        }
    }
}

struct source {
    const char *s;
    uint32_t wide_s;
    FILE *file;
    int wide, count;
};

static int get(struct source *src)
{
    int ch;
    if (src->file) {
        wint_t w = src->wide ? fgetwc(src->file) : (wint_t)getc_unlocked(src->file);
        ch = src->wide && w == WEOF ? EOF : (int)w;
    } else if (src->wide) {
        ch = (int)gr32(src->wide_s);
        if (ch) src->wide_s += 4;
        else ch = EOF;
    } else {
        ch = *src->s ? (unsigned char)*src->s++ : EOF;
    }
    if (ch != EOF) ++src->count;
    return ch;
}

static void unget(struct source *src, int ch)
{
    if (ch == EOF) return;
    --src->count;
    if (src->file) src->wide ? (void)ungetwc((wint_t)ch, src->file) : (void)ungetc(ch, src->file);
    else if (src->wide) src->wide_s -= 4;
    else --src->s;
}

static int is_space(const struct source *src, int ch)
{
    return ch != EOF && (src->wide ? iswspace((wint_t)ch) : isspace(ch));
}

static void skip_space(struct source *src)
{
    int ch;
    while (is_space(src, ch = get(src))) {}
    unget(src, ch);
}

static void store_int(uint32_t p, int length, unsigned long long value)
{
    if (!p) return;
    if (length == L_HH) gw8(p, (uint8_t)value);
    else if (length == L_H) gw16(p, (uint16_t)value);
    else if (length == L_LL || length == L_J) gw64(p, value);
    else gw32(p, (uint32_t)value);
}

static int in_set(const uint32_t *set, const uint32_t *set_end, int negate, int ch)
{
    int found = 0;
    for (const uint32_t *p = set; p < set_end; ++p) {
        if (p + 2 < set_end && p[1] == '-' && p[2] != ']' && p[2] >= p[0]) {
            if ((uint32_t)ch >= p[0] && (uint32_t)ch <= p[2]) found = 1;
            p += 2;
        } else if (*p == (uint32_t)ch) {
            found = 1;
        }
    }
    return negate ? !found : found;
}

static int digit_value(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 10;
    return 99;
}

/* takes characters while they can go on a number; what follows the last complete one goes back */
struct number {
    struct source *src;
    int used, limit;
    char text[513];
};

static int peek(struct number *n)
{
    if (n->used >= n->limit) return EOF;
    int ch = get(n->src);
    unget(n->src, ch);
    return ch;
}

static void take(struct number *n)
{
    n->text[n->used++] = (char)get(n->src);
}

static void keep(struct number *n, int length)
{
    while (n->used > length) unget(n->src, (unsigned char)n->text[--n->used]);
    n->text[length] = '\0';
}

static int take_word(struct number *n, const char *word)
{
    int k = 0;
    for (; word[k]; ++k) {
        int ch = peek(n);
        if (ch == EOF || tolower(ch) != word[k]) break;
        take(n);
    }
    return k;
}

static int take_digits(struct number *n, int base)
{
    int start = n->used;
    while (digit_value(peek(n)) < base) take(n);
    return n->used - start;
}

static int scan_integer(struct number *n, int base)
{
    int ch = peek(n);
    if (ch == '+' || ch == '-') take(n);
    int digits = n->used;
    if ((base == 0 || base == 16) && peek(n) == '0') {
        take(n);
        ch = peek(n);
        if (ch == 'x' || ch == 'X') {
            take(n);
            int found = take_digits(n, 16);
            keep(n, found ? n->used : digits + 1);
            return found || base ? 16 : 8;
        }
        if (!base) base = 8;
    }
    if (!base) base = 10;
    take_digits(n, base);
    keep(n, n->used == digits ? 0 : n->used);
    return base;
}

static void scan_real(struct number *n)
{
    int radix = (unsigned char)*localeconv()->decimal_point, ch = peek(n), good;
    if (ch == '+' || ch == '-') take(n);
    int start = n->used;
    if ((ch = peek(n)) == 'i' || ch == 'I') {
        int matched = take_word(n, "infinity");
        keep(n, matched == 8 ? start + 8 : matched >= 3 ? start + 3 : 0);
        return;
    }
    if (ch == 'n' || ch == 'N') {
        if (take_word(n, "nan") < 3) {
            keep(n, 0);
            return;
        }
        good = n->used;
        if (peek(n) == '(') {
            take(n);
            while ((ch = peek(n)) == '_' || digit_value(ch) < 36) take(n);
            if (ch == ')') {
                take(n);
                good = n->used;
            }
        }
        keep(n, good);
        return;
    }
    int base = 10, digits = 0;
    good = 0;
    if (ch == '0') {
        take(n);
        digits = 1, good = n->used;
        if ((ch = peek(n)) == 'x' || ch == 'X') {
            take(n);
            base = 16, digits = 0;
        }
    }
    digits += take_digits(n, base);
    if (digits) good = n->used;
    if (peek(n) == radix) {
        take(n);
        digits += take_digits(n, base);
        if (digits) good = n->used;
    }
    ch = peek(n);
    if (digits && (base == 16 ? ch == 'p' || ch == 'P' : ch == 'e' || ch == 'E')) {
        take(n);
        if ((ch = peek(n)) == '+' || ch == '-') take(n);
        if (take_digits(n, 10)) good = n->used;
    }
    keep(n, good);
}

static size_t to_multibyte(char *out, int ch, mbstate_t *state)
{
    size_t size = wcrtomb(out, (wchar_t)ch, state);
    if (size != (size_t)-1) return size;
    memset(state, 0, sizeof(*state));
    out[0] = '?';
    return 1;
}

/* one character: a byte, or with %lc and %ls what the bytes stand for */
static int get_wide(struct source *src)
{
    if (src->wide) return get(src);
    char bytes[MB_LEN_MAX];
    for (int used = 0; used < (int)sizeof(bytes);) {
        int ch = get(src);
        if (ch == EOF) return EOF;
        bytes[used++] = (char)ch;
        mbstate_t state = {0};
        wchar_t wide;
        size_t size = mbrtowc(&wide, bytes, (size_t)used, &state);
        if (size == (size_t)-1) break;
        if (size != (size_t)-2) return (int)wide;
    }
    guest_set_errno(EILSEQ);
    return EOF;
}

static void unget_wide(struct source *src, int ch)
{
    if (src->wide) {
        unget(src, ch);
        return;
    }
    char bytes[MB_LEN_MAX];
    mbstate_t state = {0};
    for (size_t size = to_multibyte(bytes, ch, &state); size > 0; --size) unget(src, (unsigned char)bytes[size - 1]);
}

static int scan(struct source *src, const uint32_t *f, struct gva *next)
{
    int assigned = 0, any = 0;
    const uint32_t first = next->p;
    while (*f) {
        if (iswspace((wint_t)*f)) {
            skip_space(src);
            ++f;
            continue;
        }
        if (*f != '%' || f[1] == '%') {
            int want = (int)*f;
            if (want == '%') {
                skip_space(src);
                ++f;
            }
            ++f;
            int ch = get(src);
            if (ch != want) {
                unget(src, ch);
                return ch == EOF && !any ? EOF : assigned;
            }
            continue;
        }
        ++f;
        struct gva *va = next, one;
        int suppress = 0, width = 0;
        if (*f == '*') {
            suppress = 1;
            ++f;
        }
        while (*f >= '0' && *f <= '9') width = width * 10 + (int)(*f++ - '0');
        if (*f == '$' && width) {
            one.p = first + 4 * (uint32_t)(width - 1);
            va = &one;
            width = 0;
            ++f;
            if (*f == '*') {
                suppress = 1;
                ++f;
            }
            while (*f >= '0' && *f <= '9') width = width * 10 + (int)(*f++ - '0');
        }
        int length = L_NONE;
        if (f[0] == 'h' && f[1] == 'h') { length = L_HH; f += 2; }
        else if (f[0] == 'h') { length = L_H; ++f; }
        else if (f[0] == 'l' && f[1] == 'l') { length = L_LL; f += 2; }
        else if (f[0] == 'l') { length = L_L; ++f; }
        else if (f[0] == 'q') { length = L_LL; ++f; }
        else if (f[0] == 'L') { length = L_LD; ++f; }
        else if (f[0] == 'j') { length = L_J; ++f; }
        else if (f[0] == 'z') { length = L_Z; ++f; }
        else if (f[0] == 't') { length = L_T; ++f; }
        int conversion = (int)*f;
        if (!conversion) break;
        ++f;
        if (conversion == 'S' || conversion == 'C') {
            conversion += 'a' - 'A';
            length = L_L;
        }
        if (conversion == 'n') {
            if (!suppress) store_int(va32(va), length, (unsigned long long)src->count);
            continue;
        }
        if (conversion != 'c' && conversion != '[') skip_space(src);
        struct number n;
        n.src = src, n.used = 0, n.limit = width && width < 512 ? width : 512;
        int before = src->count;
        switch (conversion) {
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p': {
            int at_end = peek(&n) == EOF;
            int base = scan_integer(&n, conversion == 'd' || conversion == 'u' ? 10 : conversion == 'o' ? 8 : conversion == 'i' ? 0 : 16);
            if (!n.used) return at_end && !any ? EOF : assigned;
            errno = 0;
            unsigned long long value = conversion == 'd' || conversion == 'i' ?
                (unsigned long long)strtoll(n.text, NULL, base) : strtoull(n.text, NULL, base);
            if (errno == ERANGE) guest_set_errno(ERANGE);
            if (!suppress) {
                store_int(va32(va), conversion == 'p' ? L_NONE : length, value);
                ++assigned;
            }
            break;
        }
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A': {
            int at_end = peek(&n) == EOF;
            scan_real(&n);
            if (!n.used) return at_end && !any ? EOF : assigned;
            errno = 0;
            double value = strtod(n.text, NULL);
            if (errno == ERANGE) guest_set_errno(ERANGE);
            if (!suppress) {
                uint32_t p = va32(va);
                if (length == L_L) {
                    memcpy(g2h(p), &value, 8);
                } else if (length == L_LD) {
                    uint8_t bytes[10];
                    double_to_f80(value, bytes);
                    memcpy(g2h(p), bytes, 10);
                } else {
                    float narrow = (float)value;
                    memcpy(g2h(p), &narrow, 4);
                }
                ++assigned;
            }
            break;
        }
        case 's': case 'c': case '[': {
            const uint32_t *set = NULL, *set_end = NULL;
            int negate = 0, limit = width ? width : conversion == 'c' ? 1 : 0x7fffffff, characters = 0, ended = 0;
            if (conversion == '[') {
                if (*f == '^') {
                    negate = 1;
                    ++f;
                }
                set = f;
                if (*f == ']') ++f;
                while (*f && *f != ']') ++f;
                set_end = f;
                if (*f == ']') ++f;
            }
            uint32_t p = suppress ? 0 : va32(va);
            mbstate_t state = {0};
            for (; characters < limit; ++characters) {
                int ch = length == L_L ? get_wide(src) : get(src);
                ended = ch == EOF;
                if (ended) break;
                if ((conversion == 's' && is_space(src, ch)) || (conversion == '[' && !in_set(set, set_end, negate, ch))) {
                    length == L_L ? unget_wide(src, ch) : unget(src, ch);
                    break;
                }
                if (!p) continue;
                if (length == L_L) {
                    gw32(p, (uint32_t)ch);
                    p += 4;
                } else if (src->wide) {
                    char bytes[MB_LEN_MAX];
                    size_t size = to_multibyte(bytes, ch, &state);
                    memcpy(g2h(p), bytes, size);
                    p += (uint32_t)size;
                } else {
                    gw8(p++, (uint8_t)ch);
                }
            }
            if (!characters) return ended && src->count == before && !any ? EOF : assigned;
            if (p && conversion != 'c') length == L_L ? gw32(p, 0) : gw8(p, 0);
            if (p) ++assigned;
            break;
        }
        default:
            return assigned;
        }
        any = 1;
    }
    return assigned;
}

static int scan_narrow(struct source *src, const char *format, struct gva *va)
{
    uint32_t inline_space[128], *wide = inline_space;
    size_t length = strlen(format);
    if (length >= 128) wide = malloc((length + 1) * sizeof(*wide));
    for (size_t k = 0; k <= length; ++k) wide[k] = (unsigned char)format[k];
    int result = scan(src, wide, va);
    if (wide != inline_space) free(wide);
    return result;
}

int s32_scan_string(const char *input, const char *format, struct gva *va)
{
    struct source src = {.s = input ? input : ""};
    return scan_narrow(&src, format, va);
}

int s32_scan_file(FILE *file, const char *format, struct gva *va)
{
    struct source src = {.file = file};
    flockfile(file);
    int result = scan_narrow(&src, format, va);
    funlockfile(file);
    return result;
}

int s32_scan_wide(uint32_t input, FILE *file, uint32_t format, struct gva *va)
{
    struct source src = {.wide_s = input, .file = file, .wide = 1};
    return scan(&src, g2h(format), va);
}

int guest_errno_value(void);

/* syslog and asl also know %m, the text of errno */
void s32_format_log(struct s32_buffer *out, const char *format, struct gva *va)
{
    int error = guest_errno_value();
    struct s32_buffer plain;
    s32_buffer_init(&plain);
    for (const char *f = format ? format : ""; *f; ++f) {
        if (f[0] == '%' && f[1] == 'm') {
            for (const char *t = strerror(error); *t; ++t) s32_buffer_append(&plain, *t == '%' ? "%%" : t, *t == '%' ? 2 : 1);
            ++f;
        } else {
            s32_buffer_append(&plain, f, f[0] == '%' && f[1] == '%' ? 2 : 1);
            if (f[0] == '%' && f[1] == '%') ++f;
        }
    }
    s32_format(out, plain.data, va);
    s32_buffer_free(&plain);
}
