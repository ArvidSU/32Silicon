#import "mlte.h"

#include "fonts.h"

#include <ctype.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

struct out {
    char *p;
    size_t n, cap;
};

static void put(struct out *o, const char *s, size_t n)
{
    if (o->n + n + 1 > o->cap) {
        o->cap = (o->n + n + 1) * 2;
        o->p = realloc(o->p, o->cap);
    }
    memcpy(o->p + o->n, s, n);
    o->n += n;
}

static void puts_(struct out *o, const char *s) { put(o, s, strlen(s)); }

static void putf(struct out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void putf(struct out *o, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) put(o, buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
}

static void put_text(struct out *o, const UniChar *u, uint32_t n)
{
    for (uint32_t k = 0; k < n; ++k) {
        UniChar c = u[k];
        if (c == '\\' || c == '{' || c == '}') {
            char b[3] = {'\\', (char)c, 0};
            puts_(o, b);
        } else if (c == 0x0D) {
            puts_(o, "\\par\n");
            if (k + 1 < n && u[k + 1] == 0x0A) ++k;
        } else if (c == 0x0A || c == 0x2029) {
            puts_(o, "\\par\n");
        } else if (c == 0x2028) {
            puts_(o, "\\line ");
        } else if (c == 0x09) {
            puts_(o, "\\tab ");
        } else if (c >= 0x20 && c < 0x7F) {
            char b = (char)c;
            put(o, &b, 1);
        } else {
            putf(o, "\\u%d?", (int)(int16_t)c);
        }
    }
}

static const char *const info_words[] = {"title", "*\\company", "subject", "author", "keywords", "doccomm",
                                         "operator", "creatim", "revtim", "*\\copyright"};

static void put_info(struct out *o, CFDictionaryRef attributes)
{
    if (!attributes || !CFDictionaryGetCount(attributes)) return;
    puts_(o, "{\\info");
    for (int k = 0; k < 10; ++k) {
        CFTypeRef v = CFDictionaryGetValue(attributes, txn_const(C_DOC_TITLE + k));
        if (!v) continue;
        if (CFGetTypeID(v) == CFDateGetTypeID()) {
            CFGregorianDate g = CFAbsoluteTimeGetGregorianDate(CFDateGetAbsoluteTime(v), NULL);
            putf(o, "{\\%s\\yr%d\\mo%d\\dy%d\\hr%d\\min%d\\sec%d}", info_words[k], (int)g.year, g.month, g.day, g.hour,
                 g.minute, (int)g.second);
        } else if (CFGetTypeID(v) == CFStringGetTypeID()) {
            CFIndex n = CFStringGetLength(v);
            UniChar *u = malloc(sizeof(UniChar) * (size_t)(n ? n : 1));
            CFStringGetCharacters(v, CFRangeMake(0, n), u);
            putf(o, "{\\%s ", info_words[k]);
            put_text(o, u, (uint32_t)n);
            puts_(o, "}");
            free(u);
        }
    }
    puts_(o, "}\n");
}

static void put_object(struct out *o, const struct tobj *obj)
{
    char type[5] = {(char)(obj->type >> 24), (char)(obj->type >> 16), (char)(obj->type >> 8), (char)obj->type, 0};
    putf(o, "{\\*\\s32object %s %d %d ", type, obj->width, obj->height);
    static const char hex[] = "0123456789abcdef";
    for (uint32_t k = 0; k < obj->size; ++k) {
        char b[2] = {hex[obj->data[k] >> 4], hex[obj->data[k] & 15]};
        put(o, b, 2);
    }
    puts_(o, "}");
}

CFDataRef mlte_rtf_write(struct txn *t, uint32_t start, uint32_t end, CFDictionaryRef attributes)
{
    struct out o = {0};
    int16_t fonts[256];
    int nfonts = 0;
    uint16_t colors[256][3];
    int ncolors = 0;
    for (uint32_t k = start; k < end; ++k) {
        const struct tstyle *s = style_at((int)t->sid[k]);
        int f = 0;
        while (f < nfonts && fonts[f] != s->family) ++f;
        if (f == nfonts && nfonts < 256) fonts[nfonts++] = s->family;
        int c = 0;
        while (c < ncolors && memcmp(colors[c], s->color, 6)) ++c;
        if (c == ncolors && ncolors < 256) memcpy(colors[ncolors++], s->color, 6);
    }
    puts_(&o, "{\\rtf1\\ansi\\ansicpg1252\\uc1\\deff0\n{\\fonttbl");
    for (int f = 0; f < nfonts; ++f) {
        CFStringRef name = s32_font_family_copy_name(fonts[f]);
        char text[256] = "Helvetica";
        if (name) {
            CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
            CFRelease(name);
        }
        putf(&o, "\\f%d\\fnil %s;", f, text);
    }
    puts_(&o, "}\n{\\colortbl;");
    for (int c = 0; c < ncolors; ++c) putf(&o, "\\red%d\\green%d\\blue%d;", colors[c][0] >> 8, colors[c][1] >> 8, colors[c][2] >> 8);
    puts_(&o, "}\n");
    put_info(&o, attributes);
    uint32_t k = start;
    while (k < end) {
        uint32_t e = k + 1;
        while (e < end && t->sid[e] == t->sid[k] && !t->obj[e] && !t->obj[k]) ++e;
        const struct tstyle *s = style_at((int)t->sid[k]);
        int f = 0, c = 0;
        while (f < nfonts && fonts[f] != s->family) ++f;
        while (c < ncolors && memcmp(colors[c], s->color, 6)) ++c;
        putf(&o, "{\\f%d\\fs%d\\cf%d", f, (int)lround(s->size / 32768.0), c + 1);
        if (s->face & 1) puts_(&o, "\\b");
        if (s->face & 2) puts_(&o, "\\i");
        if (s->face & 4) puts_(&o, "\\ul");
        if (s->face & 8) puts_(&o, "\\outl");
        if (s->face & 16) puts_(&o, "\\shad");
        if (s->face & 32) puts_(&o, "\\expnd-2\\expndtw-10");
        if (s->face & 64) puts_(&o, "\\expnd2\\expndtw10");
        puts_(&o, " ");
        if (t->obj[k]) put_object(&o, t->obj[k]);
        else put_text(&o, t->text + k, e - k);
        puts_(&o, "}");
        k = e;
    }
    puts_(&o, "}\n");
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)o.p, (CFIndex)o.n);
    free(o.p);
    return data;
}

enum { D_TEXT, D_SKIP, D_FONTS, D_COLORS, D_INFO_FIELD, D_INFO, D_OBJECT };

struct state {
    int dest;
    int font, size, color, face, uc;
    int info;
};

struct font_entry {
    int index;
    int16_t family;
    uint8_t face;
};

struct reader {
    const uint8_t *p, *end;
    struct state st[64];
    int depth;
    UniChar *text;
    uint32_t *sid;
    struct tobj **obj;
    uint32_t len, cap;
    struct font_entry fonts[256];
    int nfonts;
    char fontname[256];
    size_t fontname_len;
    uint16_t colors[256][3];
    int ncolors, red, green, blue;
    int skip;
    CFStringEncoding codepage;
    struct tstyle base;
    CFMutableDictionaryRef info;
    CFMutableStringRef field;
    CFGregorianDate date;
    int date_field;
    struct out object;
    int cache_key[6], cache_id;
};

static void grow(struct reader *r)
{
    if (r->len < r->cap) return;
    r->cap = r->cap ? r->cap * 2 : 256;
    r->text = realloc(r->text, sizeof(UniChar) * r->cap);
    r->sid = realloc(r->sid, sizeof(uint32_t) * r->cap);
    r->obj = realloc(r->obj, sizeof(struct tobj *) * r->cap);
}

static const struct font_entry *font_of(struct reader *r, int index)
{
    for (int k = 0; k < r->nfonts; ++k) {
        if (r->fonts[k].index == index) return &r->fonts[k];
    }
    return r->nfonts ? &r->fonts[0] : NULL;
}

static int current_style(struct reader *r)
{
    struct state *s = &r->st[r->depth];
    int key[6] = {s->font, s->size, s->color, s->face, 0, 0};
    if (r->cache_id >= 0 && !memcmp(key, r->cache_key, sizeof(key))) return r->cache_id;
    struct tstyle st = r->base;
    const struct font_entry *f = font_of(r, s->font);
    if (f) {
        st.family = f->family;
        st.face = (uint8_t)(s->face | f->face);
    } else {
        st.face = (uint8_t)s->face;
    }
    st.size = (int32_t)lround(s->size * 32768.0);
    if (s->color >= 0 && s->color < r->ncolors) memcpy(st.color, r->colors[s->color], 6);
    else memset(st.color, 0, 6);
    memcpy(r->cache_key, key, sizeof(key));
    r->cache_id = style_intern(&st);
    return r->cache_id;
}

static void emit(struct reader *r, UniChar c)
{
    struct state *s = &r->st[r->depth];
    if (r->skip > 0) {
        --r->skip;
        return;
    }
    if (s->dest == D_FONTS) {
        if (c == ';') {
            r->fontname[r->fontname_len] = 0;
            CFStringRef name = CFStringCreateWithCString(NULL, r->fontname, kCFStringEncodingUTF8);
            int16_t family = name ? s32_font_family_named(name) : kInvalidFontFamily;
            uint8_t face = 0;
            if (name && family == kInvalidFontFamily) {
                CTFontRef ct = s32_font_named(name, 12, NULL);
                CFStringRef fam = ct ? CTFontCopyFamilyName(ct) : NULL;
                if (fam) {
                    family = s32_font_family_named(fam);
                    CTFontSymbolicTraits traits = CTFontGetSymbolicTraits(ct);
                    face = (uint8_t)((traits & kCTFontBoldTrait ? 1 : 0) | (traits & kCTFontItalicTrait ? 2 : 0));
                    CFRelease(fam);
                }
                if (ct) CFRelease(ct);
            }
            if (name) CFRelease(name);
            if (family == kInvalidFontFamily) family = s32_font_app_family();
            if (r->nfonts < 256) r->fonts[r->nfonts++] = (struct font_entry){s->font, family, face};
            r->fontname_len = 0;
        } else if (r->fontname_len < sizeof(r->fontname) - 4 && (c != ' ' || r->fontname_len)) {
            if (c < 0x80) r->fontname[r->fontname_len++] = (char)c;
        }
        return;
    }
    if (s->dest == D_COLORS) {
        if (c == ';' && r->ncolors < 256) {
            uint16_t *e = r->colors[r->ncolors++];
            e[0] = (uint16_t)(r->red > 0 ? r->red * 257 : 0);
            e[1] = (uint16_t)(r->green > 0 ? r->green * 257 : 0);
            e[2] = (uint16_t)(r->blue > 0 ? r->blue * 257 : 0);
            r->red = r->green = r->blue = -1;
        }
        return;
    }
    if (s->dest == D_INFO_FIELD) {
        if (r->field) CFStringAppendCharacters(r->field, &c, 1);
        return;
    }
    if (s->dest == D_OBJECT) {
        char b = c < 0x80 ? (char)c : '?';
        put(&r->object, &b, 1);
        return;
    }
    if (s->dest != D_TEXT) return;
    grow(r);
    r->text[r->len] = c;
    r->sid[r->len] = (uint32_t)current_style(r);
    r->obj[r->len] = NULL;
    ++r->len;
}

static void finish_object(struct reader *r)
{
    put(&r->object, "", 1);
    char type[5] = {0};
    int w = 32, h = 32, used = 0;
    if (sscanf(r->object.p, " %4c %d %d %n", type, &w, &h, &used) >= 3) {
        const char *hex = r->object.p + used;
        size_t n = strlen(hex) / 2;
        struct tobj *o = calloc(1, sizeof(*o));
        o->type = (uint32_t)(uint8_t)type[0] << 24 | (uint32_t)(uint8_t)type[1] << 16 | (uint32_t)(uint8_t)type[2] << 8 |
                  (uint8_t)type[3];
        o->data = malloc(n ? n : 1);
        for (size_t k = 0; k < n; ++k) {
            unsigned v = 0;
            sscanf(hex + 2 * k, "%2x", &v);
            o->data[k] = (uint8_t)v;
        }
        o->size = (uint32_t)n;
        o->width = (int16_t)w;
        o->height = (int16_t)h;
        r->st[r->depth].dest = D_TEXT;
        emit(r, 0xFFFC);
        r->obj[r->len - 1] = o;
        r->st[r->depth].dest = D_OBJECT;
    }
    r->object.n = 0;
}

static void end_info_field(struct reader *r)
{
    struct state *s = &r->st[r->depth];
    if (s->dest != D_INFO_FIELD || s->info < 0 || !r->info) return;
    CFStringRef key = txn_const(C_DOC_TITLE + s->info);
    if (s->info == 7 || s->info == 8) {
        CFAbsoluteTime at = CFGregorianDateGetAbsoluteTime(r->date, NULL);
        CFDateRef d = CFDateCreate(NULL, at);
        CFDictionarySetValue(r->info, key, d);
        CFRelease(d);
    } else if (r->field) {
        CFDictionarySetValue(r->info, key, r->field);
    }
    if (r->field) CFRelease(r->field);
    r->field = NULL;
}

static void word(struct reader *r, const char *w, int has, int param)
{
    struct state *s = &r->st[r->depth];
    if (!strcmp(w, "fonttbl")) s->dest = D_FONTS;
    else if (!strcmp(w, "colortbl")) {
        s->dest = D_COLORS;
        r->red = r->green = r->blue = -1;
    } else if (!strcmp(w, "info")) s->dest = D_INFO;
    else if (!strcmp(w, "stylesheet") || !strcmp(w, "pict") || !strcmp(w, "header") || !strcmp(w, "footer") ||
             !strcmp(w, "footnote") || !strcmp(w, "fldinst") || !strcmp(w, "object") || !strcmp(w, "listtable") ||
             !strcmp(w, "listoverridetable") || !strcmp(w, "expandedcolortbl") || !strcmp(w, "themedata"))
        s->dest = D_SKIP;
    else if (!strcmp(w, "s32object")) {
        s->dest = D_OBJECT;
        r->object.n = 0;
    } else if (s->dest == D_INFO) {
        for (int k = 0; k < 10; ++k) {
            const char *name = info_words[k][0] == '*' ? info_words[k] + 2 : info_words[k];
            if (!strcmp(w, name)) {
                s->dest = D_INFO_FIELD;
                s->info = k;
                if (r->field) CFRelease(r->field);
                r->field = CFStringCreateMutable(NULL, 0);
                memset(&r->date, 0, sizeof(r->date));
                r->date.year = 2001;
                r->date.month = r->date.day = 1;
                return;
            }
        }
        s->dest = D_SKIP;
    } else if (s->dest == D_INFO_FIELD) {
        if (!strcmp(w, "yr")) r->date.year = param;
        else if (!strcmp(w, "mo")) r->date.month = (SInt8)param;
        else if (!strcmp(w, "dy")) r->date.day = (SInt8)param;
        else if (!strcmp(w, "hr")) r->date.hour = (SInt8)param;
        else if (!strcmp(w, "min")) r->date.minute = (SInt8)param;
        else if (!strcmp(w, "sec")) r->date.second = param;
        else if (!strcmp(w, "u")) emit(r, (UniChar)(int16_t)param);
    } else if (s->dest == D_COLORS) {
        if (!strcmp(w, "red")) r->red = param;
        else if (!strcmp(w, "green")) r->green = param;
        else if (!strcmp(w, "blue")) r->blue = param;
    } else if (!strcmp(w, "f")) {
        s->font = param;
        r->cache_id = -1;
    } else if (!strcmp(w, "fs")) {
        if (has && param > 0) s->size = param;
    } else if (!strcmp(w, "cf")) {
        s->color = param;
    } else if (!strcmp(w, "plain")) {
        s->face = 0;
        s->size = 24;
        s->color = 0;
        s->font = 0;
    } else if (!strcmp(w, "b") || !strcmp(w, "i") || !strcmp(w, "ul") || !strcmp(w, "outl") || !strcmp(w, "shad")) {
        int bit = w[0] == 'b' ? 1 : w[0] == 'i' ? 2 : w[0] == 'u' ? 4 : w[0] == 'o' ? 8 : 16;
        if (has && param == 0) s->face &= ~bit;
        else s->face |= bit;
    } else if (!strcmp(w, "ulnone")) {
        s->face &= ~4;
    } else if (!strcmp(w, "expnd") || !strcmp(w, "expndtw")) {
        s->face &= ~(32 | 64);
        if (has && param < 0) s->face |= 32;
        else if (has && param > 0) s->face |= 64;
    } else if (!strcmp(w, "par") || !strcmp(w, "sect")) {
        emit(r, 0x0D);
    } else if (!strcmp(w, "line")) {
        emit(r, 0x2028);
    } else if (!strcmp(w, "tab")) {
        emit(r, 0x09);
    } else if (!strcmp(w, "u")) {
        emit(r, (UniChar)(int16_t)param);
        r->skip = s->uc;
    } else if (!strcmp(w, "uc")) {
        s->uc = param;
    } else if (!strcmp(w, "ansicpg")) {
        CFStringEncoding e = CFStringConvertWindowsCodepageToEncoding((UInt32)param);
        if (e != kCFStringEncodingInvalidId) r->codepage = e;
    } else if (!strcmp(w, "mac")) {
        r->codepage = kCFStringEncodingMacRoman;
    } else if (!strcmp(w, "lquote")) emit(r, 0x2018);
    else if (!strcmp(w, "rquote")) emit(r, 0x2019);
    else if (!strcmp(w, "ldblquote")) emit(r, 0x201C);
    else if (!strcmp(w, "rdblquote")) emit(r, 0x201D);
    else if (!strcmp(w, "bullet")) emit(r, 0x2022);
    else if (!strcmp(w, "endash")) emit(r, 0x2013);
    else if (!strcmp(w, "emdash")) emit(r, 0x2014);
}

static UniChar byte_char(struct reader *r, uint8_t b)
{
    if (b < 0x80) return b;
    CFStringRef s = CFStringCreateWithBytes(NULL, &b, 1, r->codepage, false);
    UniChar c = s && CFStringGetLength(s) ? CFStringGetCharacterAtIndex(s, 0) : '?';
    if (s) CFRelease(s);
    return c;
}

int mlte_rtf_read(struct txn *t, const uint8_t *bytes, size_t n, struct tspan *out, CFDictionaryRef *attributes)
{
    memset(out, 0, sizeof(*out));
    if (attributes) *attributes = NULL;
    if (n < 5 || memcmp(bytes, "{\\rtf", 5)) return 0;
    struct reader *r = calloc(1, sizeof(*r));
    r->p = bytes;
    r->end = bytes + n;
    r->codepage = kCFStringEncodingWindowsLatin1;
    r->base = *style_at(default_style(t));
    r->cache_id = -1;
    r->st[0] = (struct state){D_TEXT, 0, 24, 0, 0, 1, -1};
    r->info = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int ignore_next = 0;
    while (r->p < r->end) {
        uint8_t c = *r->p++;
        if (c == '{') {
            if (r->depth < 63) {
                r->st[r->depth + 1] = r->st[r->depth];
                ++r->depth;
            }
            r->skip = 0;
            continue;
        }
        if (c == '}') {
            if (r->st[r->depth].dest == D_INFO_FIELD) end_info_field(r);
            if (r->st[r->depth].dest == D_OBJECT) finish_object(r);
            if (r->depth > 0) --r->depth;
            r->cache_id = -1;
            r->skip = 0;
            continue;
        }
        if (c == '\\') {
            if (r->p >= r->end) break;
            uint8_t d = *r->p;
            if (isalpha(d)) {
                char w[32];
                int wn = 0;
                while (r->p < r->end && isalpha(*r->p)) {
                    if (wn < 31) w[wn++] = (char)*r->p;
                    ++r->p;
                }
                w[wn] = 0;
                int has = 0, neg = 0, param = 0;
                if (r->p < r->end && *r->p == '-') {
                    neg = 1;
                    ++r->p;
                }
                while (r->p < r->end && isdigit(*r->p)) {
                    has = 1;
                    param = param * 10 + (*r->p++ - '0');
                }
                if (neg) param = -param;
                if (r->p < r->end && *r->p == ' ') ++r->p;
                if (ignore_next) {
                    ignore_next = 0;
                    if (strcmp(w, "s32object") && strcmp(w, "company") && strcmp(w, "copyright")) {
                        r->st[r->depth].dest = D_SKIP;
                        continue;
                    }
                }
                if (r->st[r->depth].dest == D_SKIP) continue;
                word(r, w, has, param);
                continue;
            }
            ++r->p;
            if (d == '*') {
                ignore_next = 1;
            } else if (d == '\'') {
                if (r->p + 2 <= r->end) {
                    unsigned v = 0;
                    char hex[3] = {(char)r->p[0], (char)r->p[1], 0};
                    sscanf(hex, "%2x", &v);
                    r->p += 2;
                    if (r->st[r->depth].dest != D_SKIP) emit(r, byte_char(r, (uint8_t)v));
                }
            } else if (d == '~') {
                if (r->st[r->depth].dest != D_SKIP) emit(r, 0xA0);
            } else if (d == '_') {
                if (r->st[r->depth].dest != D_SKIP) emit(r, 0x2011);
            } else if (d == '-') {
            } else if (d == '\n' || d == '\r') {
                if (r->st[r->depth].dest != D_SKIP) emit(r, 0x0D);
            } else if (r->st[r->depth].dest != D_SKIP) {
                emit(r, d);
            }
            continue;
        }
        if (c == '\n' || c == '\r') continue;
        if (r->st[r->depth].dest == D_SKIP) continue;
        if (c >= 0x80) emit(r, byte_char(r, c));
        else emit(r, c);
    }
    out->len = r->len;
    out->text = r->text ? r->text : calloc(1, sizeof(UniChar));
    out->sid = r->sid ? r->sid : calloc(1, sizeof(uint32_t));
    out->obj = r->obj ? r->obj : calloc(1, sizeof(struct tobj *));
    if (attributes && CFDictionaryGetCount(r->info)) *attributes = CFRetain(r->info);
    CFRelease(r->info);
    if (r->field) CFRelease(r->field);
    free(r->object.p);
    free(r);
    return 1;
}
