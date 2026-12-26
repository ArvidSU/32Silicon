#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "qt_movie.h"

enum {
    ATTRIBUTE = 22,
    ELEMENT = 16,
    CONTENT = 20,
    xmlParseFlagAllowUppercase = 1,
    xmlParseFlagAllowUnquotedAttributeValues = 2,
    xmlParseFlagEventParseOnly = 4,
    xmlParseFlagPreserveWhiteSpace = 8,
    elementFlagAlwaysSelfContained = 1,
    elementFlagPreserveWhiteSpace = 2,
    kindInteger = 1,
    kindPercent = 2,
    kindBoolean = 4,
    kindOnOff = 8,
    kindColor = 16,
    kindEnum = 32,
    kindCaseSensEnum = 64,
    badlyFormed = -2158,
    MAX_DEPTH = 256,
};

enum { START_DOCUMENT, END_DOCUMENT, START_ELEMENT, END_ELEMENT, CHARACTERS, INSTRUCTION, COMMENT, CDATA, HANDLERS };

struct known_attribute {
    char *name;
    uint32_t id, kinds;
    char *choices[7];
};

struct known_element {
    char *name;
    uint32_t id;
    uint32_t flags;
    struct known_attribute *attributes;
    int count;
};

struct attribute {
    char *name, *text;
    const struct known_attribute *known;
};

struct element;

struct content {
    struct element *element;
    char *text;
};

struct element {
    char *name;
    const struct known_element *known;
    struct attribute *attributes;
    struct content *contents;
    int attribute_count, content_count;
};

struct parser {
    struct known_element *elements;
    int count;
    uint32_t next_id, next_space;
    uint32_t handlers[HANDLERS], refcon;
    uint32_t offset, limit;
    int32_t error_line;
    char error[128];
    const char *at, *end, *begin;
    uint32_t flags;
};

static char *copy_text(const char *from, size_t size)
{
    char *s = malloc(size + 1);
    memcpy(s, from, size);
    s[size] = 0;
    return s;
}

static int32_t fail(struct parser *p, int32_t err, const char *why, int with_line)
{
    snprintf(p->error, sizeof(p->error), "%s", why);
    p->error_line = 0;
    for (const char *s = p->begin; with_line && s < p->at; ++s) p->error_line += *s == '\n';
    return err;
}

static int32_t tell(const struct parser *p, int which, const char *text, const struct element *e)
{
    if (!p->handlers[which]) return noErr;
    uint32_t args[3], n = 0, name = 0, list = 0;
    if (text) {
        name = gmemdup(text, (uint32_t)strlen(text) + 1);
        args[n++] = name;
    }
    if (which == START_ELEMENT || which == INSTRUCTION) {
        int count = e ? e->attribute_count : 0;
        list = gcalloc((uint32_t)(2 * count + 1), 4);
        for (int k = 0; k < count; ++k) {
            gw32(list + 8 * (uint32_t)k, gmemdup(e->attributes[k].name, (uint32_t)strlen(e->attributes[k].name) + 1));
            gw32(list + 8 * (uint32_t)k + 4, gmemdup(e->attributes[k].text, (uint32_t)strlen(e->attributes[k].text) + 1));
        }
        args[n++] = list;
    }
    args[n++] = p->refcon;
    int32_t err = (int32_t)cpu_call(p->handlers[which], args, n);
    for (uint32_t k = 0; list && gr32(list + 4 * k); ++k) gfree(gr32(list + 4 * k));
    if (list) gfree(list);
    if (name) gfree(name);
    return err;
}

static int same_name(const struct parser *p, const char *a, const char *b)
{
    return p->flags & xmlParseFlagAllowUppercase ? !strcasecmp(a, b) : !strcmp(a, b);
}

static int starts(const struct parser *p, const char *what)
{
    size_t n = strlen(what);
    return (size_t)(p->end - p->at) >= n && !memcmp(p->at, what, n);
}

static const char *find(const struct parser *p, const char *what)
{
    return memmem(p->at, (size_t)(p->end - p->at), what, strlen(what));
}

static void skip_space(struct parser *p)
{
    while (p->at < p->end && isspace((uint8_t)*p->at)) ++p->at;
}

static char *read_name(struct parser *p)
{
    const char *from = p->at;
    while (p->at < p->end && !isspace((uint8_t)*p->at) && !strchr("<>/=?\"'", *p->at)) ++p->at;
    return p->at > from ? copy_text(from, (size_t)(p->at - from)) : NULL;
}

static size_t put_character(char *out, uint32_t c)
{
    if (c < 0x80) return out[0] = (char)c, 1;
    if (c < 0x800) return out[0] = (char)(0xc0 | c >> 6), out[1] = (char)(0x80 | (c & 63)), 2;
    if (c < 0x10000) return out[0] = (char)(0xe0 | c >> 12), out[1] = (char)(0x80 | (c >> 6 & 63)), out[2] = (char)(0x80 | (c & 63)), 3;
    out[0] = (char)(0xf0 | (c >> 18 & 7));
    out[1] = (char)(0x80 | (c >> 12 & 63));
    out[2] = (char)(0x80 | (c >> 6 & 63));
    out[3] = (char)(0x80 | (c & 63));
    return 4;
}

static char *decode(const char *from, size_t size)
{
    static const struct {
        const char *name;
        char value;
    } entities[] = {{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};
    char *out = malloc(size + 5);
    size_t n = 0;
    for (size_t k = 0; k < size;) {
        if (from[k] == '&') {
            size_t used = 0;
            for (size_t e = 0; !used && e < sizeof(entities) / sizeof(entities[0]); ++e) {
                size_t length = strlen(entities[e].name);
                if (size - k < length || memcmp(from + k, entities[e].name, length)) continue;
                out[n++] = entities[e].value;
                used = length;
            }
            if (!used && size - k > 3 && from[k + 1] == '#') {
                int hex = from[k + 2] == 'x' || from[k + 2] == 'X';
                size_t j = k + 2 + (size_t)hex, first = j;
                uint32_t value = 0;
                for (; j < size && j - first < 8 && (hex ? isxdigit((uint8_t)from[j]) : isdigit((uint8_t)from[j])); ++j)
                    value = value * (hex ? 16 : 10) + (uint32_t)(isdigit((uint8_t)from[j]) ? from[j] - '0' : (tolower((uint8_t)from[j]) - 'a' + 10));
                if (j > first && j < size && from[j] == ';' && value && value < 0x110000) {
                    n += put_character(out + n, value);
                    used = j + 1 - k;
                }
            }
            if (used) {
                k += used;
                continue;
            }
        }
        out[n++] = from[k++];
    }
    out[n] = 0;
    return out;
}

static char *squeeze(const char *from, size_t size)
{
    char *out = malloc(size + 1);
    size_t n = 0;
    for (size_t k = 0; k < size;) {
        size_t run = k;
        int only_spaces = 1;
        for (; run < size && isspace((uint8_t)from[run]); ++run) only_spaces &= from[run] == ' ';
        if (run == k) {
            out[n++] = from[k++];
            continue;
        }
        if (only_spaces || (k && run < size)) out[n++] = ' ';
        k = run;
    }
    out[n] = 0;
    return out;
}

static int32_t read_attributes(struct parser *p, struct element *e, const char *closing)
{
    for (;;) {
        skip_space(p);
        if (p->at >= p->end) return fail(p, fnfErr, "Missing end of element tag", 0);
        if (strchr(closing, *p->at)) return noErr;
        char *name = read_name(p);
        if (!name) return fail(p, badlyFormed, "Attribute name not found", 0);
        e->attributes = realloc(e->attributes, (size_t)(e->attribute_count + 1) * sizeof(*e->attributes));
        struct attribute *a = &e->attributes[e->attribute_count++];
        *a = (struct attribute){name, NULL, NULL};
        skip_space(p);
        if (p->at >= p->end || *p->at != '=') {
            a->text = copy_text("", 0);
            return fail(p, fnfErr, "Whitespace after attribute name not found", 0);
        }
        ++p->at;
        skip_space(p);
        const char *from = p->at;
        if (p->at < p->end && (*p->at == '"' || *p->at == '\'')) {
            const char *close = memchr(p->at + 1, *p->at, (size_t)(p->end - p->at - 1));
            if (!close) {
                a->text = copy_text("", 0);
                return fail(p, fnfErr, "Closing quote in attribute not found", 0);
            }
            a->text = decode(from + 1, (size_t)(close - from - 1));
            p->at = close + 1;
        } else if (p->flags & xmlParseFlagAllowUnquotedAttributeValues) {
            while (p->at < p->end && !isspace((uint8_t)*p->at)) ++p->at;
            a->text = decode(from, (size_t)(p->at - from));
            if (p->at >= p->end) return fail(p, fnfErr, "Whitespace for unquoted attribute not found", 0);
        } else {
            a->text = copy_text("", 0);
            return fail(p, badlyFormed, "Opening quote not found", 0);
        }
    }
}

static void free_element(struct element *e)
{
    for (int k = 0; k < e->attribute_count; ++k) {
        free(e->attributes[k].name);
        free(e->attributes[k].text);
    }
    for (int k = 0; k < e->content_count; ++k) {
        if (e->contents[k].element) free_element(e->contents[k].element);
        free(e->contents[k].text);
    }
    free(e->attributes);
    free(e->contents);
    free(e->name);
    free(e);
}

static void append(struct element *e, struct element *child, char *text)
{
    e->contents = realloc(e->contents, (size_t)(e->content_count + 1) * sizeof(*e->contents));
    e->contents[e->content_count++] = (struct content){child, text};
}

static int32_t skip_markup(struct parser *p, int *found)
{
    *found = 1;
    const char *close;
    if (starts(p, "<!--")) {
        p->at += 4;
        if (!(close = find(p, "-->"))) return fail(p, fnfErr, "End of the comment not found", 0);
        char *text = copy_text(p->at, (size_t)(close - p->at));
        int32_t err = tell(p, COMMENT, text, NULL);
        free(text);
        p->at = close + 3;
        return err;
    }
    if (starts(p, "<![CDATA[")) {
        p->at += 9;
        if (!(close = find(p, "]]>"))) return fail(p, fnfErr, "End of the comment not found", 0);
        char *text = copy_text(p->at, (size_t)(close - p->at));
        int32_t err = tell(p, CDATA, text, NULL);
        free(text);
        p->at = close + 3;
        return err;
    }
    if (starts(p, "<?")) {
        p->at += 2;
        if (!(close = find(p, "?>"))) return fail(p, fnfErr, "End of the instruction not found", 0);
        struct element *e = calloc(1, sizeof(*e));
        const char *end = p->end;
        e->name = read_name(p);
        p->end = close + 1;
        if (read_attributes(p, e, "?")) p->error[0] = 0;
        p->end = end;
        int32_t err = e->name ? tell(p, INSTRUCTION, e->name, e) : noErr;
        free_element(e);
        p->at = close + 2;
        return err;
    }
    if (starts(p, "<!")) {
        int depth = 0;
        for (; p->at < p->end; ++p->at) {
            depth += *p->at == '[';
            depth -= *p->at == ']';
            if (*p->at == '>' && depth <= 0) return ++p->at, noErr;
        }
        return fail(p, fnfErr, "End of the declaration not found", 0);
    }
    *found = 0;
    return noErr;
}

static int32_t read_element(struct parser *p, struct element **out, int depth)
{
    struct element *e = calloc(1, sizeof(*e));
    *out = e;
    ++p->at;
    e->name = read_name(p);
    if (!e->name || depth > MAX_DEPTH) return fail(p, badlyFormed, "Element name not found", 0);
    for (int k = 0; k < p->count && !e->known; ++k)
        if (same_name(p, p->elements[k].name, e->name)) e->known = &p->elements[k];
    int32_t err = read_attributes(p, e, "/>");
    if (err) return err;
    for (int k = 0; e->known && k < e->attribute_count; ++k)
        for (int j = 0; j < e->known->count && !e->attributes[k].known; ++j)
            if (same_name(p, e->known->attributes[j].name, e->attributes[k].name)) e->attributes[k].known = &e->known->attributes[j];
    if ((err = tell(p, START_ELEMENT, e->name, e))) return err;
    int empty = *p->at == '/' || (e->known && e->known->flags & elementFlagAlwaysSelfContained);
    if (*p->at == '/') ++p->at;
    if (p->at >= p->end || *p->at != '>') return fail(p, fnfErr, "Missing end of element tag", 0);
    ++p->at;
    int keep = p->flags & xmlParseFlagPreserveWhiteSpace || (e->known && e->known->flags & elementFlagPreserveWhiteSpace);
    while (!empty) {
        const char *next = memchr(p->at, '<', (size_t)(p->end - p->at));
        if (!next) {
            p->at = p->end;
            return fail(p, fnfErr, "Next tag begin not found", 1);
        }
        if (next > p->at) {
            size_t size = (size_t)(next - p->at);
            char *raw = decode(p->at, size);
            err = tell(p, CHARACTERS, raw, NULL);
            if (!keep) {
                char *less = squeeze(p->at, size);
                free(raw);
                raw = decode(less, strlen(less));
                free(less);
            }
            if (*raw) append(e, NULL, raw);
            else free(raw);
            p->at = next;
            if (err) return err;
        }
        if (starts(p, "</")) {
            p->at += 2;
            char *name = read_name(p);
            int match = name && same_name(p, name, e->name);
            free(name);
            if (!match) return fail(p, badlyFormed, "Closing tag does not match opening tag", 0);
            skip_space(p);
            if (p->at >= p->end || *p->at != '>') return fail(p, fnfErr, "End of close tag not found", 0);
            ++p->at;
            break;
        }
        int found;
        if ((err = skip_markup(p, &found))) return err;
        if (found) continue;
        struct element *child = NULL;
        err = read_element(p, &child, depth + 1);
        append(e, child, NULL);
        if (err) return err;
    }
    return tell(p, END_ELEMENT, e->name, NULL);
}

static int32_t parse(struct parser *p, struct element **root)
{
    int32_t err = tell(p, START_DOCUMENT, NULL, NULL);
    int found = 1;
    while (!err && found) {
        const char *next = memchr(p->at, '<', (size_t)(p->end - p->at));
        if (!next) return fail(p, fnfErr, "tag for root element not found", 0);
        p->at = next;
        err = skip_markup(p, &found);
    }
    if (!err) err = read_element(p, root, 0);
    if (!err && p->count && !(p->flags & xmlParseFlagEventParseOnly) && !(*root)->known)
        err = fail(p, fnfErr, "tag for root element not found", 0);
    return err ? err : tell(p, END_DOCUMENT, NULL, NULL);
}

static int is_number(const char *s, size_t n)
{
    for (size_t k = 0; k < n; ++k)
        if (!isdigit((uint8_t)s[k])) return 0;
    return n > 0 && n < 11;
}

static int read_color(const char *text, uint16_t rgb[3])
{
    static const struct {
        const char *name;
        uint32_t value;
    } colors[] = {{"black", 0x000000}, {"silver", 0xc0c0c0}, {"gray", 0x808080},  {"white", 0xffffff}, {"maroon", 0x800000}, {"red", 0xff0000},
                  {"purple", 0x800080}, {"fuchsia", 0xff00ff}, {"green", 0x008000}, {"lime", 0x00ff00},  {"olive", 0x808000},  {"yellow", 0xffff00},
                  {"navy", 0x000080},  {"blue", 0x0000ff},   {"teal", 0x008080},  {"aqua", 0x00ffff}};
    uint32_t value = 0;
    int found = 0;
    if (text[0] == '#' && strlen(text) == 7 && strspn(text + 1, "0123456789abcdefABCDEF") == 6) {
        value = (uint32_t)strtoul(text + 1, NULL, 16);
        found = 1;
    }
    for (size_t k = 0; !found && k < sizeof(colors) / sizeof(colors[0]); ++k) {
        if (strcasecmp(text, colors[k].name)) continue;
        value = colors[k].value;
        found = 1;
    }
    for (int k = 0; k < 3; ++k) rgb[k] = (uint16_t)((value >> (16 - 8 * k) & 255) * 0x101);
    return found;
}

static int choice_of(const char *list, const char *text, int exact)
{
    for (int k = 0; list && *list; ++k, list += strlen(list) + 1)
        if (exact ? !strcmp(list, text) : !strcasecmp(list, text)) return k;
    return -1;
}

static uint32_t value_of(const struct attribute *a, uint8_t out[6])
{
    const uint32_t kinds = a->known ? a->known->kinds : 0;
    const size_t n = strlen(a->text);
    uint32_t v = 0;
    memset(out, 0, 6);
    if (kinds & kindInteger && is_number(a->text, n)) {
        v = (uint32_t)strtoul(a->text, NULL, 10);
        return memcpy(out, &v, 4), kindInteger;
    }
    if (kinds & kindPercent && n && a->text[n - 1] == '%' && is_number(a->text, n - 1)) {
        v = (uint32_t)strtoul(a->text, NULL, 10);
        return memcpy(out, &v, 4), kindPercent;
    }
    if (kinds & kindBoolean && (!strcasecmp(a->text, "true") || !strcasecmp(a->text, "false"))) return out[0] = tolower((uint8_t)a->text[0]) == 't', kindBoolean;
    if (kinds & kindOnOff && (!strcasecmp(a->text, "on") || !strcasecmp(a->text, "off"))) return out[0] = tolower((uint8_t)a->text[1]) == 'n', kindOnOff;
    uint16_t rgb[3];
    if (kinds & kindColor && read_color(a->text, rgb)) return memcpy(out, rgb, 6), kindColor;
    for (int bit = 5; bit < 7; ++bit) {
        int choice = kinds & 1u << bit ? choice_of(a->known->choices[bit], a->text, bit == 6) : -1;
        if (choice < 0) continue;
        v = (uint32_t)choice;
        return memcpy(out, &v, 4), 1u << bit;
    }
    return 0;
}

static size_t text_size(const char *s) { return strlen(s) + 1; }

static size_t tree_size(const struct element *e)
{
    size_t size = (size_t)(e->attribute_count + 1) * ATTRIBUTE + (size_t)(e->content_count + 1) * CONTENT + text_size(e->name);
    for (int k = 0; k < e->attribute_count; ++k) size += text_size(e->attributes[k].name) + text_size(e->attributes[k].text);
    for (int k = 0; k < e->content_count; ++k) size += e->contents[k].element ? tree_size(e->contents[k].element) : text_size(e->contents[k].text);
    return size;
}

static uint32_t put_text(uint32_t *room, const char *text)
{
    uint32_t at = *room;
    memcpy(g2h(at), text, text_size(text));
    *room += (uint32_t)text_size(text);
    return at;
}

static void put_element(uint32_t at, const struct element *e, uint32_t *room)
{
    uint32_t attributes = *room, contents = attributes + (uint32_t)(e->attribute_count + 1) * ATTRIBUTE;
    *room = contents + (uint32_t)(e->content_count + 1) * CONTENT;
    gw32(at, e->known ? e->known->id : 0xffffffffu);
    gw32(at + 4, e->known ? 0 : put_text(room, e->name));
    gw32(at + 8, attributes);
    gw32(at + 12, contents);
    for (int k = 0; k < e->attribute_count; ++k, attributes += ATTRIBUTE) {
        const struct attribute *a = &e->attributes[k];
        gw32(attributes, a->known ? a->known->id : 0xffffffffu);
        gw32(attributes + 4, a->known ? 0 : put_text(room, a->name));
        gw32(attributes + 8, value_of(a, g2h(attributes + 12)));
        gw32(attributes + 18, put_text(room, a->text));
    }
    for (int k = 0; k < e->content_count; ++k, contents += CONTENT) {
        const struct content *c = &e->contents[k];
        gw32(contents, c->element ? 1 : 2);
        if (c->element) put_element(contents + 4, c->element, room);
        else gw32(contents + 4, put_text(room, c->text));
    }
}

static uint8_t *load(uint32_t ref, uint32_t type, const char *path, size_t *size)
{
    char found[PATH_MAX];
    if (!path && type == QT_FOURCC('h', 'n', 'd', 'l')) {
        uint8_t *d = s32_handle_size(ref) >= 4 ? qt_handle_data(ref) : NULL;
        uint32_t inner = 0;
        if (d) memcpy(&inner, d, 4);
        *size = inner ? s32_handle_size(inner) : 0;
        return inner ? (uint8_t *)copy_text((const char *)qt_handle_data(inner), *size) : NULL;
    }
    if (!path && type == QT_FOURCC('p', 't', 'r', ' ')) {
        uint8_t *d = s32_handle_size(ref) >= 8 ? qt_handle_data(ref) : NULL;
        uint32_t at[2] = {0};
        if (d) memcpy(at, d, 8);
        *size = at[1];
        return at[0] ? (uint8_t *)copy_text(g2h(at[0]), at[1]) : NULL;
    }
    if (!path && qt_dataref_path(ref, type, found, sizeof(found))) path = found;
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    rewind(f);
    uint8_t *bytes = malloc((size_t)(length > 0 ? length : 0) + 1);
    *size = fread(bytes, 1, (size_t)(length > 0 ? length : 0), f);
    fclose(f);
    return bytes;
}

static int32_t document(struct parser *p, uint8_t *bytes, size_t size, uint32_t flags, uint32_t out)
{
    if (!bytes) return fnfErr;
    size_t from = p->offset < size ? p->offset : size, to = p->limit && p->limit < size ? p->limit : size;
    p->begin = p->at = (const char *)bytes + from;
    p->end = (const char *)bytes + (to > from ? to : from);
    p->flags = flags;
    p->error[0] = 0;
    p->error_line = 0;
    struct element *root = NULL;
    int32_t err = parse(p, &root);
    if (!err && out && !(flags & xmlParseFlagEventParseOnly)) {
        uint32_t doc = gcalloc(1, (uint32_t)(4 + ELEMENT + tree_size(root))), room = doc + 4 + ELEMENT;
        put_element(doc + 4, root, &room);
        gw32(out, doc);
    }
    if (root) free_element(root);
    free(bytes);
    p->begin = p->at = p->end = NULL;
    return err;
}

static struct known_element *element_of(struct parser *p, uint32_t id)
{
    for (int k = 0; k < p->count; ++k)
        if (p->elements[k].id == id) return &p->elements[k];
    return NULL;
}

static int32_t add_kind(struct known_attribute *a, uint32_t kind, uint32_t info)
{
    a->kinds |= kind;
    for (int bit = 5; bit < 7; ++bit) {
        if (!(kind & 1u << bit) || !info) continue;
        const char *list = g2h(info);
        size_t size = 0;
        while (list[size]) size += strlen(list + size) + 1;
        free(a->choices[bit]);
        a->choices[bit] = copy_text(list, size);
    }
    return noErr;
}

static int32_t add_attribute(struct parser *p, uint32_t element, const char *name, uint32_t id, uint32_t kind, uint32_t info)
{
    struct known_element *e = element_of(p, element);
    if (!e || !id) return paramErr;
    if (!gr32(id)) gw32(id, ++p->next_id);
    e->attributes = realloc(e->attributes, (size_t)(e->count + 1) * sizeof(*e->attributes));
    struct known_attribute *a = &e->attributes[e->count++];
    *a = (struct known_attribute){.name = strdup(name), .id = gr32(id)};
    return add_kind(a, kind, info);
}

static int32_t add_attributes(struct parser *p, const uint32_t *a, int values)
{
    if (!a[2] || !a[3]) return paramErr;
    const char *name = g2h(a[2]);
    for (uint32_t k = 0; *name; ++k, name += strlen(name) + 1) {
        int32_t err = add_attribute(p, a[0], name, a[3] + 4 * k, values && a[4] ? gr32(a[4] + 4 * k) : 0, values && a[5] ? gr32(a[5] + 4 * k) : 0);
        if (err) return err;
    }
    return noErr;
}

static void clear(struct parser *p)
{
    for (int k = 0; k < p->count; ++k) {
        for (int j = 0; j < p->elements[k].count; ++j) {
            free(p->elements[k].attributes[j].name);
            for (int bit = 0; bit < 7; ++bit) free(p->elements[k].attributes[j].choices[bit]);
        }
        free(p->elements[k].attributes);
        free(p->elements[k].name);
    }
    free(p->elements);
}

static int32_t xml_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    struct parser *p = self->state;
    uint32_t a[6] = {0};
    for (unsigned k = 0; k < words && k < 6; ++k) a[k] = args[k];
    switch (selector) {
    case kComponentOpenSelect: self->state = calloc(1, sizeof(*p)); return noErr;
    case kComponentCloseSelect:
        if (p) clear(p);
        free(p);
        self->state = NULL;
        return noErr;
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect: return (int16_t)a[0] >= kComponentTargetSelect && (int16_t)a[0] <= 0x15 && a[0];
    }
    if (!p) return badComponentInstance;
    switch (selector) {
    case 0x0001: {
        size_t size = 0;
        if (a[3]) gw32(a[3], 0);
        uint8_t *bytes = load(a[0], a[1], NULL, &size);
        return document(p, bytes, size, a[2], a[3]);
    }
    case 0x0002: {
        char path[PATH_MAX];
        size_t size = 0;
        if (a[2]) gw32(a[2], 0);
        if (!qt_fsspec_path(a[0], path, sizeof(path))) return fnfErr;
        uint8_t *bytes = load(0, 0, path, &size);
        return document(p, bytes, size, a[1], a[2]);
    }
    case 0x0003:
        if (a[0]) gfree(a[0]);
        return noErr;
    case 0x0004:
        if (a[0]) gw32(a[0], (uint32_t)p->error_line);
        if (a[1]) {
            gw8(a[1], (uint8_t)strlen(p->error));
            memcpy(g2h(a[1] + 1), p->error, strlen(p->error));
        }
        return noErr;
    case 0x0005:
        if (!a[0] || !a[2]) return paramErr;
        if (!gr32(a[2])) gw32(a[2], ++p->next_id);
        p->elements = realloc(p->elements, (size_t)(p->count + 1) * sizeof(*p->elements));
        p->elements[p->count++] = (struct known_element){strdup(g2h(a[0])), gr32(a[2]), a[3], NULL, 0};
        return noErr;
    case 0x0006: return a[2] ? add_attribute(p, a[0], g2h(a[2]), a[3], 0, 0) : paramErr;
    case 0x0007: return add_attributes(p, a, 0);
    case 0x0008: return a[2] ? add_attribute(p, a[0], g2h(a[2]), a[3], a[4], a[5]) : paramErr;
    case 0x0009: return add_attributes(p, a, 1);
    case 0x000a: {
        struct known_element *e = element_of(p, a[0]);
        for (int k = 0; e && k < e->count; ++k)
            if (e->attributes[k].id == a[1]) return add_kind(&e->attributes[k], a[2], a[3]);
        return paramErr;
    }
    case 0x000b:
        if (!a[0] || !a[1]) return paramErr;
        if (!gr32(a[1])) gw32(a[1], ++p->next_space);
        return noErr;
    case 0x000c:
        p->offset = a[0];
        p->limit = a[1];
        return noErr;
    case 0x000d: p->refcon = a[0]; return noErr;
    }
    if (selector < 0x000e || selector > 0x0015) return badComponentSelector;
    p->handlers[selector - 0x000e] = a[0];
    return noErr;
}

struct zlib_state {
    int packs, open;
    z_stream z;
};

static void end_stream(struct zlib_state *s)
{
    if (s->open && s->packs) deflateEnd(&s->z);
    else if (s->open) inflateEnd(&s->z);
    s->open = 0;
}

static int32_t zlib_partial(struct zlib_state *s, const uint32_t *a)
{
    const int finish = s->packs && (uint8_t)a[6];
    const uint32_t done = s->packs ? a[7] : a[6];
    for (int k = 0; k < 6; ++k)
        if (!a[k]) return paramErr;
    if (!s->open) {
        memset(&s->z, 0, sizeof(s->z));
        if (s->packs ? deflateInit(&s->z, Z_DEFAULT_COMPRESSION) : inflateInit(&s->z)) return memFullErr;
        s->open = 1;
    }
    s->z.next_in = g2h(gr32(a[0]));
    s->z.avail_in = gr32(a[1]);
    s->z.next_out = g2h(gr32(a[3]));
    s->z.avail_out = gr32(a[4]);
    int err = s->packs ? deflate(&s->z, finish ? Z_FINISH : Z_NO_FLUSH) : inflate(&s->z, Z_NO_FLUSH);
    gw32(a[0], gr32(a[0]) + gr32(a[1]) - s->z.avail_in);
    gw32(a[1], s->z.avail_in);
    gw32(a[2], (uint32_t)s->z.total_in);
    gw32(a[3], gr32(a[3]) + gr32(a[4]) - s->z.avail_out);
    gw32(a[4], s->z.avail_out);
    gw32(a[5], (uint32_t)s->z.total_out);
    if (done) gw8(done, err == Z_STREAM_END);
    if (err == Z_STREAM_END) end_stream(s);
    return err == Z_OK || err == Z_STREAM_END || err == Z_BUF_ERROR ? noErr : paramErr;
}

static int32_t zlib_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    struct zlib_state *s = self->state;
    uint32_t a[8] = {0};
    for (unsigned k = 0; k < words && k < 8; ++k) a[k] = args[k];
    switch (selector) {
    case kComponentOpenSelect: {
        uint32_t desc[5];
        qt_instance_description(self, desc);
        self->state = s = calloc(1, sizeof(*s));
        s->packs = desc[0] == QT_FOURCC('d', 'c', 'o', 'm');
        return noErr;
    }
    case kComponentCloseSelect:
        if (s) end_stream(s);
        free(s);
        self->state = NULL;
        return noErr;
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00010000;
    }
    if (!s) return badComponentInstance;
    int16_t which = selector == kComponentCanDoSelect ? (int16_t)a[0] : selector;
    int known = which == 0x0002 || which == 0x0003 || which == 0x0007 ? s->packs : which == 0x0001 || (which >= 0x0004 && which <= 0x0006) ? !s->packs : 0;
    if (selector == kComponentCanDoSelect) return known || (which < 0 && which >= kComponentTargetSelect);
    if (!known) return badComponentSelector;
    switch (selector) {
    case 0x0001: {
        uLongf room = a[3];
        return a[0] && a[2] && uncompress(g2h(a[2]), &room, g2h(a[0]), a[1]) == Z_OK ? noErr : paramErr;
    }
    case 0x0002:
        if (!a[1]) return paramErr;
        gw32(a[1], a[0] + a[0] / 100 + 16);
        return noErr;
    case 0x0003: {
        uLongf room = a[3];
        if (!a[0] || !a[2] || compress(g2h(a[2]), &room, g2h(a[0]), a[1]) != Z_OK) return paramErr;
        if (a[4]) gw32(a[4], (uint32_t)room);
        if (a[5]) gw32(a[5], 0);
        return noErr;
    }
    case 0x0004:
    case 0x0005: return noErr;
    }
    return zlib_partial(s, a);
}

void qt_data_parts_init(void)
{
    const uint32_t appl = QT_FOURCC('a', 'p', 'p', 'l'), zlib = QT_FOURCC('z', 'l', 'i', 'b');
    qt_register_builtin(QT_FOURCC('d', 'c', 'o', 'm'), zlib, appl, 0, "zlib Compressor", "Compresses data", zlib_component);
    qt_register_builtin(QT_FOURCC('d', 'd', 'e', 'c'), zlib, appl, 0, "zlib Decompressor", "Decompresses data", zlib_component);
    qt_register_builtin(QT_FOURCC('p', 'a', 'r', 's'), QT_FOURCC('x', 'm', 'l', ' '), QT_FOURCC('a', 'p', 'p', 'l'), 0, "XML Parser", "Parses XML documents", xml_component);
}
