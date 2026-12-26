#include "ae_desc.h"
#include "bridge.h"
#include "carbon_files.h"
#include "handles.h"
#include "longtail.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    M_DICT = 0x44434d64,
    M_REF = 0x44434d72,
    M_ITER = 0x44434d69,
    M_FOUND = 0x44434d66,
    M_METHOD = 0x44434d61,
    HEADER = 76,
    F_INDEXED = 0x1,
    F_REQUIRED = 0x2,
    F_IDENTIFY = 0x4,
    F_HIDDEN = (int)0x80000000,
    P_METHOD = 'amtd',
    P_PERMISSION = 'perm',
    P_LISTING = 'list',
    P_COPYRIGHT = 'info',
    E_PARAM = -7100,
    E_NOT_DICTIONARY = -7101,
    E_BAD_DICTIONARY = -7102,
    E_PERMISSION = -7103,
    E_NOT_OPEN = -7104,
    E_BUSY = -7105,
    E_NO_RECORD = -7108,
    E_DUPLICATE = -7109,
    E_NECESSARY = -7110,
    E_FIELD_INFO = -7111,
    E_FIELD_TYPE = -7112,
    E_NO_FIELD = -7113,
    E_BAD_KEY = -7115,
    E_DATA_SIZE = -7117,
    E_FIND_METHOD = -7118,
    E_PROPERTY = -7119,
    E_NO_METHOD = -7122,
    E_COMPLETE = -7126,
    E_OVERFLOW = -7127,
};

static const char method_name[] = "32Silicon Records";

static void put32be(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

struct field {
    uint32_t tag, type, max, attributes;
    struct ae_record *fallback;
    uint32_t *methods;
    uint32_t nmethods;
};

struct entry {
    uint8_t *key;
    uint32_t size;
    uint32_t uid;
    struct ae_record *data;
};

struct property {
    uint32_t tag;
    uint8_t *value;
    uint32_t size;
};

struct dictionary {
    uint32_t magic, handle;
    int registered;
    char path[PATH_MAX];
    int invisible;
    int32_t script;
    uint32_t capacity, next_uid;
    struct field *fields;
    uint32_t nfields;
    struct entry *entries;
    uint32_t nentries, centries;
    struct property *properties;
    uint32_t nproperties;
    int open;
    struct dict_ref *writer;
    struct dictionary *next;
};

struct dict_ref {
    uint32_t magic, handle;
    struct dictionary *dict;
    int open;
};

struct object_iter {
    uint32_t magic, handle;
    uint32_t *ids;
    uint32_t count, at;
};

struct found_iter {
    uint32_t magic, handle;
    struct dictionary *dict;
    struct entry *entries;
    uint32_t count, at;
};

static struct dictionary *dictionaries, *dictionaries_tail;
static uint32_t method_token;

static void *object_of(uint32_t handle, uint32_t magic)
{
    if (!handle || !handle_is(handle)) return NULL;
    uint32_t *o = handle_host(handle);
    return o && o[0] == magic && o[1] == handle ? o : NULL;
}

static uint32_t method_id(void)
{
    if (!method_token) {
        uint32_t *o = calloc(2, sizeof(uint32_t));
        o[0] = M_METHOD;
        o[1] = method_token = handle_for_opaque(o);
    }
    return method_token;
}

static struct dictionary *dict_of(uint32_t id)
{
    struct dictionary *d = object_of(id, M_DICT);
    return d && d->registered ? d : NULL;
}

static struct dict_ref *ref_of(uint32_t handle, int32_t *err)
{
    struct dict_ref *r = object_of(handle, M_REF);
    *err = !r ? E_PARAM : !r->open || !r->dict->registered ? E_NOT_OPEN : noErr;
    return *err ? NULL : r;
}

static struct property *property(struct dictionary *d, uint32_t tag)
{
    for (uint32_t k = 0; k < d->nproperties; ++k)
        if (d->properties[k].tag == tag) return &d->properties[k];
    return NULL;
}

static void set_property(struct dictionary *d, uint32_t tag, const void *value, uint32_t size)
{
    struct property *p = property(d, tag);
    if (!p) {
        d->properties = realloc(d->properties, (d->nproperties + 1) * sizeof(*d->properties));
        p = &d->properties[d->nproperties++];
        p->tag = tag;
        p->value = NULL;
    }
    free(p->value);
    p->value = malloc(size ? size : 1);
    if (size) memcpy(p->value, value, size);
    p->size = size;
}

static uint16_t property_u16(struct dictionary *d, uint32_t tag, uint16_t fallback)
{
    struct property *p = property(d, tag);
    uint16_t v = fallback;
    if (p && p->size >= 2) memcpy(&v, p->value, 2);
    return v;
}

static int listing_allowed(struct dictionary *d) { return property_u16(d, P_LISTING, 0) != 1; }

static struct field *field(struct dictionary *d, uint32_t tag)
{
    for (uint32_t k = 0; k < d->nfields; ++k)
        if (d->fields[k].tag == tag) return &d->fields[k];
    return NULL;
}

static CFNumberRef number(int64_t v) { return CFNumberCreate(NULL, kCFNumberSInt64Type, &v); }

static int64_t number_of(CFTypeRef n)
{
    int64_t v = 0;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    return v;
}

static void put(CFMutableDictionaryRef d, const char *key, CFTypeRef value)
{
    CFStringRef k = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    CFDictionarySetValue(d, k, value);
    CFRelease(k);
    CFRelease(value);
}

static CFTypeRef get(CFDictionaryRef d, const char *key)
{
    CFStringRef k = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    CFTypeRef v = CFDictionaryGetValue(d, k);
    CFRelease(k);
    return v;
}

static CFDictionaryRef value_plist(uint32_t tag, const struct ae_record *v)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put(d, "tag", number(tag));
    put(d, "type", number(v->type));
    put(d, "data", CFDataCreate(NULL, v->data, (CFIndex)(v->kind == AE_DATA ? v->size : 0)));
    return d;
}

static struct ae_record *value_from(CFDictionaryRef d, uint32_t *tag)
{
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) return NULL;
    CFDataRef data = get(d, "data");
    if (!data || CFGetTypeID(data) != CFDataGetTypeID()) return NULL;
    if (tag) *tag = (uint32_t)number_of(get(d, "tag"));
    return ae_new_data((uint32_t)number_of(get(d, "type")), CFDataGetBytePtr(data), (uint32_t)CFDataGetLength(data));
}

static int write_dictionary(struct dictionary *d)
{
    CFMutableDictionaryRef root = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put(root, "version", number(1));
    put(root, "script", number(d->script));
    put(root, "capacity", number(d->capacity));
    put(root, "nextUID", number(d->next_uid));
    put(root, "invisible", CFRetain(d->invisible ? kCFBooleanTrue : kCFBooleanFalse));
    CFMutableArrayRef fields = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (uint32_t k = 0; k < d->nfields; ++k) {
        struct field *f = &d->fields[k];
        CFMutableDictionaryRef fd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        put(fd, "tag", number(f->tag));
        put(fd, "type", number(f->type));
        put(fd, "max", number(f->max));
        put(fd, "attributes", number(f->attributes));
        if (f->fallback) put(fd, "default", value_plist(0, f->fallback));
        CFMutableArrayRef methods = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (uint32_t m = 0; m < f->nmethods; ++m) {
            CFNumberRef n = number(f->methods[m]);
            CFArrayAppendValue(methods, n);
            CFRelease(n);
        }
        put(fd, "methods", methods);
        CFArrayAppendValue(fields, fd);
        CFRelease(fd);
    }
    put(root, "fields", fields);
    CFMutableArrayRef properties = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (uint32_t k = 0; k < d->nproperties; ++k) {
        CFMutableDictionaryRef pd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        put(pd, "tag", number(d->properties[k].tag));
        put(pd, "value", CFDataCreate(NULL, d->properties[k].value, (CFIndex)d->properties[k].size));
        CFArrayAppendValue(properties, pd);
        CFRelease(pd);
    }
    put(root, "properties", properties);
    CFMutableArrayRef records = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (uint32_t k = 0; k < d->nentries; ++k) {
        struct entry *e = &d->entries[k];
        CFMutableDictionaryRef rd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        put(rd, "key", CFDataCreate(NULL, e->key, (CFIndex)e->size));
        put(rd, "uid", number(e->uid));
        CFMutableArrayRef values = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (uint32_t v = 0; v < e->data->count; ++v) {
            CFDictionaryRef vd = value_plist(e->data->items[v].key, e->data->items[v].value);
            CFArrayAppendValue(values, vd);
            CFRelease(vd);
        }
        put(rd, "data", values);
        CFArrayAppendValue(records, rd);
        CFRelease(rd);
    }
    put(root, "records", records);
    CFDataRef body = CFPropertyListCreateData(NULL, root, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    CFRelease(root);
    if (!body) return 0;
    uint8_t header[HEADER];
    memset(header, 0, sizeof(header));
    put32be(header, 'dict');
    put32be(header + 4, 2);
    put32be(header + 8, HEADER);
    header[12] = (uint8_t)strlen(method_name);
    memcpy(header + 13, method_name, strlen(method_name));
    char temp[PATH_MAX + 16];
    snprintf(temp, sizeof(temp), "%s.s32-new", d->path);
    FILE *f = fopen(temp, "wb");
    int ok = f && fwrite(header, 1, HEADER, f) == HEADER &&
             fwrite(CFDataGetBytePtr(body), 1, (size_t)CFDataGetLength(body), f) == (size_t)CFDataGetLength(body);
    if (f && fclose(f)) ok = 0;
    CFRelease(body);
    if (ok) ok = rename(temp, d->path) == 0;
    if (!ok) unlink(temp);
    return ok;
}

static void free_field(struct field *f)
{
    ae_free_value(f->fallback);
    free(f->methods);
}

static void free_entry(struct entry *e)
{
    free(e->key);
    ae_free_value(e->data);
}

static int32_t read_dictionary(const char *path, struct dictionary *d)
{
    FILE *f = fopen(path, "rb");
    if (!f) return fnfErr;
    uint8_t header[HEADER];
    if (fread(header, 1, HEADER, f) != HEADER || memcmp(header, "dict", 4)) {
        fclose(f);
        return E_NOT_DICTIONARY;
    }
    if (header[12] != strlen(method_name) || memcmp(header + 13, method_name, strlen(method_name))) {
        fclose(f);
        return E_NO_METHOD;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    uint32_t start = (uint32_t)header[8] << 24 | (uint32_t)header[9] << 16 | (uint32_t)header[10] << 8 | header[11];
    if (start < HEADER || (long)start > size) start = HEADER;
    fseek(f, start, SEEK_SET);
    size_t got = size > (long)start ? (size_t)(size - start) : 0;
    uint8_t *bytes = malloc(got ? got : 1);
    got = fread(bytes, 1, got, f);
    fclose(f);
    CFDataRef body = CFDataCreate(NULL, bytes, (CFIndex)got);
    free(bytes);
    CFDictionaryRef root = body ? CFPropertyListCreateWithData(NULL, body, kCFPropertyListImmutable, NULL, NULL) : NULL;
    if (body) CFRelease(body);
    if (!root || CFGetTypeID(root) != CFDictionaryGetTypeID()) {
        if (root) CFRelease(root);
        return E_BAD_DICTIONARY;
    }
    if (!d) {
        CFRelease(root);
        return noErr;
    }
    d->script = (int32_t)number_of(get(root, "script"));
    d->capacity = (uint32_t)number_of(get(root, "capacity"));
    d->next_uid = (uint32_t)number_of(get(root, "nextUID"));
    if (!d->next_uid) d->next_uid = 1;
    CFBooleanRef invisible = get(root, "invisible");
    d->invisible = invisible == kCFBooleanTrue;
    CFArrayRef fields = get(root, "fields"), properties = get(root, "properties"), records = get(root, "records");
    CFIndex nf = fields && CFGetTypeID(fields) == CFArrayGetTypeID() ? CFArrayGetCount(fields) : 0;
    d->fields = calloc((size_t)(nf ? nf : 1), sizeof(*d->fields));
    for (CFIndex k = 0; k < nf; ++k) {
        CFDictionaryRef fd = CFArrayGetValueAtIndex(fields, k);
        if (CFGetTypeID(fd) != CFDictionaryGetTypeID()) continue;
        struct field *fl = &d->fields[d->nfields++];
        fl->tag = (uint32_t)number_of(get(fd, "tag"));
        fl->type = (uint32_t)number_of(get(fd, "type"));
        fl->max = (uint32_t)number_of(get(fd, "max"));
        fl->attributes = (uint32_t)number_of(get(fd, "attributes"));
        fl->fallback = value_from(get(fd, "default"), NULL);
        CFArrayRef methods = get(fd, "methods");
        CFIndex nm = methods && CFGetTypeID(methods) == CFArrayGetTypeID() ? CFArrayGetCount(methods) : 0;
        fl->methods = calloc((size_t)(nm ? nm : 1), sizeof(uint32_t));
        for (CFIndex m = 0; m < nm; ++m) fl->methods[fl->nmethods++] = (uint32_t)number_of(CFArrayGetValueAtIndex(methods, m));
    }
    CFIndex np = properties && CFGetTypeID(properties) == CFArrayGetTypeID() ? CFArrayGetCount(properties) : 0;
    for (CFIndex k = 0; k < np; ++k) {
        CFDictionaryRef pd = CFArrayGetValueAtIndex(properties, k);
        CFDataRef value = CFGetTypeID(pd) == CFDictionaryGetTypeID() ? get(pd, "value") : NULL;
        if (value && CFGetTypeID(value) == CFDataGetTypeID())
            set_property(d, (uint32_t)number_of(get(pd, "tag")), CFDataGetBytePtr(value), (uint32_t)CFDataGetLength(value));
    }
    CFIndex nr = records && CFGetTypeID(records) == CFArrayGetTypeID() ? CFArrayGetCount(records) : 0;
    d->entries = calloc((size_t)(nr ? nr : 1), sizeof(*d->entries));
    d->centries = (uint32_t)(nr ? nr : 1);
    for (CFIndex k = 0; k < nr; ++k) {
        CFDictionaryRef rd = CFArrayGetValueAtIndex(records, k);
        CFDataRef key = CFGetTypeID(rd) == CFDictionaryGetTypeID() ? get(rd, "key") : NULL;
        if (!key || CFGetTypeID(key) != CFDataGetTypeID()) continue;
        struct entry *e = &d->entries[d->nentries++];
        e->size = (uint32_t)CFDataGetLength(key);
        e->key = malloc(e->size ? e->size : 1);
        memcpy(e->key, CFDataGetBytePtr(key), e->size);
        e->uid = (uint32_t)number_of(get(rd, "uid"));
        e->data = ae_new_list(1);
        CFArrayRef values = get(rd, "data");
        CFIndex nv = values && CFGetTypeID(values) == CFArrayGetTypeID() ? CFArrayGetCount(values) : 0;
        for (CFIndex v = 0; v < nv; ++v) {
            uint32_t tag = 0;
            struct ae_record *value = value_from(CFArrayGetValueAtIndex(values, v), &tag);
            if (value) ae_put_key(e->data, tag, value);
        }
    }
    CFRelease(root);
    return noErr;
}

static struct dictionary *registered_path(const char *path)
{
    for (struct dictionary *d = dictionaries; d; d = d->next)
        if (d->registered && !strcmp(d->path, path)) return d;
    return NULL;
}

static struct dictionary *new_dictionary(const char *path)
{
    struct dictionary *d = calloc(1, sizeof(*d));
    d->magic = M_DICT;
    strlcpy(d->path, path, sizeof(d->path));
    d->next_uid = 1;
    return d;
}

static void enlist(struct dictionary *d)
{
    d->registered = 1;
    d->handle = handle_for_opaque(d);
    if (dictionaries_tail) dictionaries_tail->next = d;
    else dictionaries = d;
    dictionaries_tail = d;
}

static void forget_contents(struct dictionary *d)
{
    for (uint32_t k = 0; k < d->nfields; ++k) free_field(&d->fields[k]);
    for (uint32_t k = 0; k < d->nentries; ++k) free_entry(&d->entries[k]);
    for (uint32_t k = 0; k < d->nproperties; ++k) free(d->properties[k].value);
    free(d->fields);
    free(d->entries);
    free(d->properties);
    d->fields = NULL;
    d->entries = NULL;
    d->properties = NULL;
    d->nfields = d->nentries = d->nproperties = d->centries = 0;
}

static int32_t register_path(const char *path, struct dictionary **out)
{
    struct dictionary *d = registered_path(path);
    if (d) {
        *out = d;
        return noErr;
    }
    d = new_dictionary(path);
    int32_t err = read_dictionary(path, d);
    if (err) {
        forget_contents(d);
        free(d);
        return err;
    }
    enlist(d);
    *out = d;
    return noErr;
}

static int32_t spec_file(uint32_t spec, char *path, size_t size)
{
    if (!spec) return paramErr;
    int16_t e = s32_spec_path(spec, path, size);
    return e;
}

static uint32_t token(uint32_t magic, void *object)
{
    uint32_t *o = object;
    o[0] = magic;
    o[1] = handle_for_opaque(o);
    return o[1];
}

static struct ae_record *field_info(const struct field *f)
{
    struct ae_record *r = ae_new_list(1);
    ae_put_key(r, 'ftag', ae_new_data('enum', &f->tag, 4));
    ae_put_key(r, 'ftyp', ae_new_data('enum', &f->type, 4));
    ae_put_key(r, 'mrsz', ae_new_data('magn', &f->max, 4));
    ae_put_key(r, 'fatr', ae_new_data('fatr', &f->attributes, 4));
    if (f->fallback) ae_put_key(r, 'fdef', ae_copy(f->fallback));
    struct ae_record *methods = ae_new_list(0);
    for (uint32_t k = 0; k < f->nmethods; ++k) ae_put_nth(methods, 0, ae_new_data('fmth', &f->methods[k], 4));
    ae_put_key(r, 'ffnd', methods);
    return r;
}

static int word_of(const struct ae_record *r, uint32_t key, uint32_t *out)
{
    const struct ae_record *v = ae_key(r, key);
    if (!v || v->kind != AE_DATA || v->size < 4) return 0;
    memcpy(out, v->data, 4);
    return 1;
}

static int read_field(const struct ae_record *r, struct field *f)
{
    memset(f, 0, sizeof(*f));
    if (!r || (r->kind != AE_RECORD && r->kind != AE_EVENT)) return 0;
    if (!word_of(r, 'ftag', &f->tag) || !word_of(r, 'ftyp', &f->type)) return 0;
    word_of(r, 'mrsz', &f->max);
    word_of(r, 'fatr', &f->attributes);
    const struct ae_record *fallback = ae_key(r, 'fdef');
    if (fallback) f->fallback = ae_copy(fallback);
    const struct ae_record *methods = ae_key(r, 'ffnd');
    f->methods = calloc(methods ? methods->count + 1 : 1, sizeof(uint32_t));
    for (uint32_t k = 0; methods && methods->kind != AE_DATA && k < methods->count; ++k) {
        const struct ae_record *m = methods->items[k].value;
        if (m->kind == AE_DATA && m->size >= 4) memcpy(&f->methods[f->nmethods++], m->data, 4);
    }
    return 1;
}

static int32_t create_file(uint32_t spec, char *path, size_t size)
{
    int32_t e = spec_file(spec, path, size);
    if (e == noErr) return dupFNErr;
    if (e != fnfErr) return e;
    char parent[PATH_MAX];
    struct stat st;
    s32_parent_path(path, parent, sizeof(parent));
    return stat(parent, &st) == 0 && S_ISDIR(st.st_mode) ? noErr : dirNFErr;
}

static void default_properties(struct dictionary *d)
{
    uint16_t permission = 1, listing = 0;
    set_property(d, P_METHOD, method_name, (uint32_t)strlen(method_name));
    set_property(d, P_PERMISSION, &permission, 2);
    set_property(d, P_LISTING, &listing, 2);
}

BRIDGE(b_DCMLibraryVersion) { R32(c, 0x01608000); }

BRIDGE(b_DCMNewDictionary)
{
    char path[PATH_MAX];
    if (!A(c, 6) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!object_of(A(c, 0), M_METHOD)) {
        R32(c, (uint32_t)E_NO_METHOD);
        return;
    }
    int32_t err = create_file(A(c, 1), path, sizeof(path));
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct ae_record *list = s32_ae_desc_record(A(c, 3));
    struct dictionary *d = new_dictionary(path);
    d->script = (int16_t)A(c, 2);
    d->invisible = (uint8_t)A(c, 4) != 0;
    d->capacity = A(c, 5);
    int indexed = 0;
    err = list && list->kind == AE_LIST ? noErr : E_FIELD_INFO;
    d->fields = calloc(list && list->count ? list->count : 1, sizeof(*d->fields));
    for (uint32_t k = 0; !err && k < list->count; ++k) {
        struct field f;
        if (!read_field(list->items[k].value, &f) || field(d, f.tag)) {
            if (f.fallback || f.methods) free_field(&f);
            err = E_FIELD_INFO;
            break;
        }
        indexed |= (f.attributes & F_INDEXED) != 0;
        d->fields[d->nfields++] = f;
    }
    if (!err && !indexed) err = E_FIELD_INFO;
    if (!err) {
        default_properties(d);
        if (!write_dictionary(d)) err = ioErr;
    }
    if (err) {
        forget_contents(d);
        free(d);
        R32(c, (uint32_t)err);
        return;
    }
    enlist(d);
    gw32(A(c, 6), d->handle);
    R32(c, noErr);
}

BRIDGE(b_DCMDeriveNewDictionary)
{
    struct dictionary *src = dict_of(A(c, 0));
    char path[PATH_MAX];
    if (!src) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (!A(c, 5)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err = create_file(A(c, 1), path, sizeof(path));
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = new_dictionary(path);
    d->script = (int16_t)A(c, 2);
    d->invisible = (uint8_t)A(c, 3) != 0;
    d->capacity = A(c, 4);
    d->fields = calloc(src->nfields ? src->nfields : 1, sizeof(*d->fields));
    for (uint32_t k = 0; k < src->nfields; ++k) {
        struct field f = src->fields[k];
        f.fallback = ae_copy(f.fallback);
        f.methods = malloc((f.nmethods ? f.nmethods : 1) * sizeof(uint32_t));
        memcpy(f.methods, src->fields[k].methods, f.nmethods * sizeof(uint32_t));
        d->fields[d->nfields++] = f;
    }
    for (uint32_t k = 0; k < src->nproperties; ++k)
        set_property(d, src->properties[k].tag, src->properties[k].value, src->properties[k].size);
    uint16_t writable = 1;
    set_property(d, P_PERMISSION, &writable, 2);
    if (!write_dictionary(d)) {
        forget_contents(d);
        free(d);
        R32(c, (uint32_t)ioErr);
        return;
    }
    enlist(d);
    gw32(A(c, 5), d->handle);
    R32(c, noErr);
}

BRIDGE(b_DCMRegisterDictionaryFile)
{
    char path[PATH_MAX];
    struct stat st;
    int32_t err = A(c, 1) ? spec_file(A(c, 0), path, sizeof(path)) : paramErr;
    if (!err && (stat(path, &st) != 0 || S_ISDIR(st.st_mode))) err = fnfErr;
    struct dictionary *d = NULL;
    if (!err) err = register_path(path, &d);
    if (!err) gw32(A(c, 1), d->handle);
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMGetDictionaryIDFromFile)
{
    char path[PATH_MAX];
    struct stat st;
    int32_t err = A(c, 1) ? spec_file(A(c, 0), path, sizeof(path)) : paramErr;
    if (!err && stat(path, &st) != 0) err = fnfErr;
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = registered_path(path);
    if (d) {
        gw32(A(c, 1), d->handle);
        R32(c, noErr);
        return;
    }
    err = read_dictionary(path, NULL);
    R32(c, (uint32_t)(err == noErr || err == E_NO_METHOD ? E_BAD_DICTIONARY : err));
}

BRIDGE(b_DCMGetFileFromDictionaryID)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d || !A(c, 1)) {
        R32(c, (uint32_t)(d ? paramErr : E_PARAM));
        return;
    }
    s32_spec_store(A(c, 1), d->path);
    R32(c, noErr);
}

BRIDGE(b_DCMUnregisterDictionary)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (d->open) {
        R32(c, (uint32_t)E_BUSY);
        return;
    }
    d->registered = 0;
    forget_contents(d);
    R32(c, noErr);
}

BRIDGE(b_DCMDeleteDictionary)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (d->open) {
        R32(c, (uint32_t)E_BUSY);
        return;
    }
    int32_t err = unlink(d->path) == 0 ? noErr : s32_errno_oserr(errno);
    if (!err) {
        d->registered = 0;
        forget_contents(d);
    }
    R32(c, (uint32_t)err);
}

static struct object_iter *new_iter(uint32_t *ids, uint32_t count)
{
    struct object_iter *it = calloc(1, sizeof(*it));
    it->ids = ids;
    it->count = count;
    token(M_ITER, it);
    return it;
}

BRIDGE(b_DCMCreateAccessMethodIterator)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t *ids = malloc(sizeof(uint32_t));
    ids[0] = method_id();
    gw32(A(c, 0), new_iter(ids, 1)->handle);
    R32(c, noErr);
}

static void scan(const char *dir, int depth)
{
    DIR *d = depth < 8 ? opendir(dir) : NULL;
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char path[PATH_MAX];
        s32_join(path, sizeof(path), dir, e->d_name);
        struct stat st;
        if (lstat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!strchr(e->d_name, '.')) scan(path, depth + 1);
        } else if (S_ISREG(st.st_mode) && st.st_size >= HEADER) {
            char clean[PATH_MAX];
            s32_canonical(path, clean, sizeof(clean));
            struct dictionary *found;
            register_path(clean, &found);
        }
    }
    closedir(d);
}

BRIDGE(b_DCMCreateDictionaryIterator)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    const char *home = getenv("HOME");
    if (home) {
        char dir[PATH_MAX];
        snprintf(dir, sizeof(dir), "%s/Library/Dictionaries", home);
        scan(dir, 0);
    }
    scan("/Library/Dictionaries", 0);
    uint32_t count = 0;
    for (struct dictionary *d = dictionaries; d; d = d->next) count += d->registered && !d->invisible;
    uint32_t *ids = malloc((count ? count : 1) * sizeof(uint32_t)), n = 0;
    for (struct dictionary *d = dictionaries; d; d = d->next)
        if (d->registered && !d->invisible) ids[n++] = d->handle;
    gw32(A(c, 0), new_iter(ids, n)->handle);
    R32(c, noErr);
}

BRIDGE(b_DCMCountObjectIterator)
{
    struct object_iter *it = object_of(A(c, 0), M_ITER);
    R32(c, it ? it->count : 0);
}

BRIDGE(b_DCMIterateObject)
{
    struct object_iter *it = object_of(A(c, 0), M_ITER);
    if (!it || !A(c, 1)) {
        R32(c, (uint32_t)(it ? paramErr : E_PARAM));
        return;
    }
    if (it->at >= it->count) {
        R32(c, (uint32_t)E_COMPLETE);
        return;
    }
    gw32(A(c, 1), it->ids[it->at++]);
    R32(c, noErr);
}

BRIDGE(b_DCMResetObjectIterator)
{
    struct object_iter *it = object_of(A(c, 0), M_ITER);
    if (it) it->at = 0;
    R32(c, it ? noErr : (uint32_t)E_PARAM);
}

BRIDGE(b_DCMDisposeObjectIterator)
{
    struct object_iter *it = object_of(A(c, 0), M_ITER);
    if (it) {
        it->magic = 0;
        free(it->ids);
        it->ids = NULL;
    }
    R32(c, it ? noErr : (uint32_t)E_PARAM);
}

BRIDGE(b_DCMGetAccessMethodIDFromName)
{
    uint8_t name[256];
    s32_pascal_from_guest(A(c, 0), name);
    if (!A(c, 1) || !A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (name[0] != strlen(method_name) || memcmp(name + 1, method_name, name[0])) {
        R32(c, (uint32_t)E_NO_METHOD);
        return;
    }
    gw32(A(c, 1), method_id());
    R32(c, noErr);
}

BRIDGE(b_DCMCountRecord)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (d && A(c, 1)) gw32(A(c, 1), d->nentries);
    R32(c, d ? (A(c, 1) ? noErr : (uint32_t)paramErr) : (uint32_t)E_PARAM);
}

BRIDGE(b_DCMCompactDictionary)
{
    struct dictionary *d = dict_of(A(c, 0));
    R32(c, !d ? (uint32_t)E_PARAM : write_dictionary(d) ? noErr : (uint32_t)ioErr);
}

BRIDGE(b_DCMReorganizeDictionary)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (d) d->capacity += A(c, 1);
    R32(c, !d ? (uint32_t)E_PARAM : write_dictionary(d) ? noErr : (uint32_t)ioErr);
}

BRIDGE(b_DCMGetDictionaryPropertyList)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), d->nproperties);
    for (uint32_t k = 0; A(c, 3) && k < d->nproperties && k < A(c, 1); ++k) gw32(A(c, 3) + 4 * k, d->properties[k].tag);
    R32(c, noErr);
}

BRIDGE(b_DCMGetDictionaryProperty)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    struct property *p = property(d, A(c, 1));
    if (!p) {
        R32(c, (uint32_t)E_PROPERTY);
        return;
    }
    if (A(c, 3)) gw32(A(c, 3), p->size);
    uint32_t n = p->size < A(c, 2) ? p->size : A(c, 2);
    if (A(c, 4) && n) memcpy(AP(c, 4), p->value, n);
    R32(c, noErr);
}

BRIDGE(b_DCMSetDictionaryProperty)
{
    struct dictionary *d = dict_of(A(c, 0));
    uint32_t tag = A(c, 1), size = A(c, 2);
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (size && !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (tag == P_METHOD || (tag == P_COPYRIGHT && property(d, tag))) {
        R32(c, (uint32_t)E_PERMISSION);
        return;
    }
    set_property(d, tag, AP(c, 3), size);
    R32(c, write_dictionary(d) ? noErr : (uint32_t)ioErr);
}

BRIDGE(b_DCMOpenDictionary)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (!A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct dict_ref *r = calloc(1, sizeof(*r));
    r->dict = d;
    r->open = 1;
    ++d->open;
    gw32(A(c, 3), token(M_REF, r));
    R32(c, noErr);
}

BRIDGE(b_DCMCloseDictionary)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    if (r) {
        if (r->dict->writer == r) r->dict->writer = NULL;
        --r->dict->open;
        r->open = 0;
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMGetDictionaryIDFromRef)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    R32(c, r ? r->dict->handle : 0);
}

BRIDGE(b_DCMGetDictionaryWriteAccess)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    if (r) {
        struct dictionary *d = r->dict;
        if (property_u16(d, P_PERMISSION, 1) == 0 || (d->writer && d->writer != r)) err = E_PERMISSION;
        else d->writer = r;
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMReleaseDictionaryWriteAccess)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    if (r && r->dict->writer == r) r->dict->writer = NULL;
    R32(c, (uint32_t)err);
}

static int compare_entry(const uint8_t *key, uint32_t size, uint32_t uid, const struct entry *e)
{
    uint32_t n = size < e->size ? size : e->size;
    int o = n ? memcmp(key, e->key, n) : 0;
    if (o) return o;
    if (size != e->size) return size < e->size ? -1 : 1;
    return uid < e->uid ? -1 : uid > e->uid ? 1 : 0;
}

static int32_t find_entry(struct dictionary *d, const uint8_t *key, uint32_t size, uint32_t uid)
{
    for (uint32_t k = 0; k < d->nentries; ++k)
        if (!compare_entry(key, size, uid, &d->entries[k])) return (int32_t)k;
    return -1;
}

static int same_key(const struct entry *e, const uint8_t *key, uint32_t size)
{
    return e->size == size && (!size || !memcmp(e->key, key, size));
}

static struct field *key_field(struct dictionary *d, uint32_t tag, int32_t *err)
{
    struct field *f = field(d, tag);
    *err = f && (f->attributes & F_INDEXED) ? noErr : E_BAD_KEY;
    return *err ? NULL : f;
}

static int32_t convert_data(struct dictionary *d, uint32_t key_tag, const struct ae_record *data, struct ae_record **out, int check_required)
{
    *out = NULL;
    if (!data || (data->kind != AE_RECORD && data->kind != AE_EVENT)) return E_PARAM;
    struct ae_record *converted = ae_new_list(1);
    for (uint32_t k = 0; k < data->count; ++k) {
        uint32_t tag = data->items[k].key;
        if (tag == key_tag) continue;
        struct field *f = field(d, tag);
        if (!f) {
            ae_free_value(converted);
            return E_NO_FIELD;
        }
        struct ae_record *value = NULL;
        if (ae_coerce(data->items[k].value, f->type, &value) || !value || value->kind != AE_DATA) {
            ae_free_value(value);
            ae_free_value(converted);
            return E_FIELD_TYPE;
        }
        if (f->max && value->size > f->max) {
            ae_free_value(value);
            ae_free_value(converted);
            return E_DATA_SIZE;
        }
        ae_put_key(converted, tag, value);
    }
    for (uint32_t k = 0; check_required && k < d->nfields; ++k) {
        struct field *f = &d->fields[k];
        if ((f->attributes & F_REQUIRED) && f->tag != key_tag && !ae_key(converted, f->tag)) {
            ae_free_value(converted);
            return E_NECESSARY;
        }
    }
    *out = converted;
    return noErr;
}

static int same_identity(struct dictionary *d, const struct entry *e, const struct ae_record *data)
{
    for (uint32_t k = 0; k < d->nfields; ++k) {
        struct field *f = &d->fields[k];
        if (!(f->attributes & F_IDENTIFY) || (f->attributes & F_INDEXED)) continue;
        const struct ae_record *a = ae_key(e->data, f->tag), *b = ae_key(data, f->tag);
        if (!a != !b) return 0;
        if (a && (a->size != b->size || memcmp(a->data, b->data, a->size))) return 0;
    }
    return 1;
}

static void insert_entry(struct dictionary *d, struct entry e)
{
    if (d->nentries == d->centries) {
        d->centries = d->centries ? d->centries * 2 : 8;
        d->entries = realloc(d->entries, d->centries * sizeof(*d->entries));
    }
    uint32_t at = 0;
    while (at < d->nentries && compare_entry(e.key, e.size, e.uid, &d->entries[at]) > 0) ++at;
    memmove(d->entries + at + 1, d->entries + at, (d->nentries - at) * sizeof(*d->entries));
    d->entries[at] = e;
    ++d->nentries;
}

static int writable(struct dict_ref *r) { return r->dict->writer == r; }

BRIDGE(b_DCMAddRecord)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    if (!r) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = r->dict;
    int check = (uint8_t)A(c, 4) != 0;
    if (!check && !writable(r)) {
        R32(c, (uint32_t)E_PERMISSION);
        return;
    }
    struct field *kf = key_field(d, A(c, 1), &err);
    if (!kf) {
        R32(c, (uint32_t)err);
        return;
    }
    uint32_t size = A(c, 2);
    const uint8_t *key = AP(c, 3);
    if ((kf->max && size > kf->max) || (size && !key)) {
        R32(c, (uint32_t)E_DATA_SIZE);
        return;
    }
    struct ae_record *data = NULL;
    err = convert_data(d, kf->tag, s32_ae_desc_record(A(c, 5)), &data, 1);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    for (uint32_t k = 0; k < d->nentries; ++k) {
        struct entry *e = &d->entries[k];
        if (!same_key(e, key, size) || !same_identity(d, e, data)) continue;
        if (A(c, 6)) gw32(A(c, 6), e->uid);
        if (!check) {
            for (uint32_t v = 0; v < data->count; ++v) ae_put_key(e->data, data->items[v].key, ae_copy(data->items[v].value));
            write_dictionary(d);
        }
        ae_free_value(data);
        R32(c, (uint32_t)E_DUPLICATE);
        return;
    }
    if (check) {
        ae_free_value(data);
        R32(c, noErr);
        return;
    }
    struct entry e = {malloc(size ? size : 1), size, d->next_uid++, data};
    if (size) memcpy(e.key, key, size);
    insert_entry(d, e);
    if (A(c, 6)) gw32(A(c, 6), e.uid);
    R32(c, write_dictionary(d) ? noErr : (uint32_t)ioErr);
}

static struct entry *named_entry(struct gcall *c, struct dict_ref **ref, int32_t *err, int read)
{
    struct dict_ref *r = ref_of(A(c, 0), err);
    *ref = r;
    if (!r) return NULL;
    if (read && !listing_allowed(r->dict)) {
        *err = E_PERMISSION;
        return NULL;
    }
    if (!key_field(r->dict, A(c, 1), err)) return NULL;
    int32_t at = find_entry(r->dict, AP(c, 3), A(c, 2), A(c, 4));
    *err = at < 0 ? E_NO_RECORD : noErr;
    return at < 0 ? NULL : &r->dict->entries[at];
}

BRIDGE(b_DCMDeleteRecord)
{
    struct dict_ref *r;
    int32_t err;
    struct entry *e = named_entry(c, &r, &err, 0);
    if (r && !writable(r) && err != E_BAD_KEY) err = E_PERMISSION;
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = r->dict;
    uint32_t at = (uint32_t)(e - d->entries);
    free_entry(e);
    memmove(d->entries + at, d->entries + at + 1, (d->nentries - at - 1) * sizeof(*d->entries));
    --d->nentries;
    R32(c, write_dictionary(d) ? noErr : (uint32_t)ioErr);
}

static struct ae_record *field_values(struct dictionary *d, const struct entry *e, uint32_t key_tag, uint32_t count, uint32_t tags)
{
    struct ae_record *out = ae_new_list(1);
    for (uint32_t k = 0; k < count; ++k) {
        uint32_t tag = gr32(tags + 4 * k);
        struct field *f = field(d, tag);
        const struct ae_record *v = ae_key(e->data, tag);
        if (tag == key_tag && f) {
            ae_put_key(out, tag, ae_new_data(f->type, e->key, e->size));
            continue;
        }
        if (!v && f) v = f->fallback;
        if (v) ae_put_key(out, tag, ae_copy(v));
    }
    return out;
}

BRIDGE(b_DCMGetFieldData)
{
    struct dict_ref *r;
    int32_t err;
    struct entry *e = named_entry(c, &r, &err, 1);
    if (!err && !A(c, 7)) err = paramErr;
    if (!err) ae_store(A(c, 7), field_values(r->dict, e, A(c, 1), A(c, 5), A(c, 6)));
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMSetFieldData)
{
    struct dict_ref *r;
    int32_t err;
    struct entry *e = named_entry(c, &r, &err, 0);
    if (!err && !writable(r)) err = E_PERMISSION;
    const struct ae_record *given = err ? NULL : s32_ae_desc_record(A(c, 5));
    if (!err && given && ae_key(given, A(c, 1))) err = E_BAD_KEY;
    struct ae_record *data = NULL;
    if (!err) err = convert_data(r->dict, A(c, 1), given, &data, 0);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    for (uint32_t v = 0; v < data->count; ++v) ae_put_key(e->data, data->items[v].key, ae_copy(data->items[v].value));
    ae_free_value(data);
    R32(c, write_dictionary(r->dict) ? noErr : (uint32_t)ioErr);
}

static int32_t give_key(const struct entry *e, uint32_t max, uint32_t size_out, uint32_t key_out, uint32_t uid_out)
{
    if (size_out) gw32(size_out, e->size);
    if (e->size > max) return E_OVERFLOW;
    if (key_out && e->size) memcpy(g2h(key_out), e->key, e->size);
    if (uid_out) gw32(uid_out, e->uid);
    return noErr;
}

static struct dict_ref *walk_ref(struct gcall *c, int32_t *err)
{
    struct dict_ref *r = ref_of(A(c, 0), err);
    if (r && !listing_allowed(r->dict)) {
        *err = E_PERMISSION;
        return NULL;
    }
    if (r && !key_field(r->dict, A(c, 1), err)) return NULL;
    return r;
}

BRIDGE(b_DCMGetNthRecord)
{
    int32_t err;
    struct dict_ref *r = walk_ref(c, &err);
    uint32_t n = A(c, 2);
    if (r && (n < 1 || n > r->dict->nentries)) err = E_NO_RECORD;
    if (!err) err = give_key(&r->dict->entries[n - 1], A(c, 3), A(c, 4), A(c, 5), A(c, 6));
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMGetRecordSequenceNumber)
{
    int32_t err;
    struct dict_ref *r = walk_ref(c, &err);
    int32_t at = r ? find_entry(r->dict, AP(c, 3), A(c, 2), A(c, 4)) : -1;
    if (r && at < 0) err = E_NO_RECORD;
    if (!err && A(c, 5)) gw32(A(c, 5), (uint32_t)at + 1);
    R32(c, (uint32_t)err);
}

static void neighbour(struct gcall *c, int step)
{
    int32_t err;
    struct dict_ref *r = walk_ref(c, &err);
    if (!r) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = r->dict;
    int64_t at;
    if (!A(c, 2)) {
        at = step > 0 ? 0 : (int64_t)d->nentries - 1;
    } else {
        int32_t found = find_entry(d, AP(c, 3), A(c, 2), A(c, 4));
        at = found < 0 ? -1 : found + step;
        if (found < 0) at = -2;
    }
    if (at < 0 || at >= d->nentries) {
        R32(c, (uint32_t)E_NO_RECORD);
        return;
    }
    R32(c, (uint32_t)give_key(&d->entries[at], A(c, 5), A(c, 6), A(c, 7), A(c, 8)));
}

BRIDGE(b_DCMGetNextRecord) { neighbour(c, 1); }
BRIDGE(b_DCMGetPrevRecord) { neighbour(c, -1); }

static int matches(uint32_t method, const struct entry *e, const uint8_t *key, uint32_t size)
{
    const uint8_t *k = e->key;
    uint32_t n = e->size;
    switch (method) {
    case kAEEquals: return n == size && (!n || !memcmp(k, key, n));
    case kAEBeginsWith: return n >= size && (!size || !memcmp(k, key, size));
    case kAEEndsWith: return n >= size && (!size || !memcmp(k + n - size, key, size));
    case kAEContains:
        for (uint32_t at = 0; at + size <= n; ++at)
            if (!size || !memcmp(k + at, key, size)) return 1;
        return 0;
    case 'ftri': return size >= n && (!n || !memcmp(key, k, n));
    case 'btri': return size >= n && (!n || !memcmp(key + size - n, k, n));
    }
    return 0;
}

BRIDGE(b_DCMFindRecords)
{
    int32_t err;
    struct dict_ref *r = ref_of(A(c, 0), &err);
    if (r && !listing_allowed(r->dict)) err = E_PERMISSION;
    struct field *kf = !err ? key_field(r->dict, A(c, 1), &err) : NULL;
    uint32_t method = A(c, 4);
    int known = 0;
    for (uint32_t k = 0; kf && k < kf->nmethods; ++k) known |= kf->methods[k] == method;
    if (!err && !known) err = E_FIND_METHOD;
    if (!err && !A(c, 9)) err = paramErr;
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct dictionary *d = r->dict;
    const uint8_t *key = AP(c, 3);
    uint32_t size = A(c, 2), skip = A(c, 7), max = A(c, 8), count = 0;
    struct entry *found = calloc(d->nentries ? d->nentries : 1, sizeof(*found));
    for (uint32_t k = 0; k < d->nentries; ++k) {
        struct entry *e = &d->entries[k];
        if (!matches(method, e, key, size)) continue;
        if (skip) {
            --skip;
            continue;
        }
        if (max && count >= max) break;
        struct entry copy = {malloc(e->size ? e->size : 1), e->size, e->uid, field_values(d, e, kf->tag, A(c, 5), A(c, 6))};
        memcpy(copy.key, e->key, e->size);
        found[count++] = copy;
    }
    if (!count) {
        free(found);
        R32(c, (uint32_t)E_NO_RECORD);
        return;
    }
    struct found_iter *it = calloc(1, sizeof(*it));
    it->dict = d;
    it->entries = found;
    it->count = count;
    gw32(A(c, 9), token(M_FOUND, it));
    R32(c, noErr);
}

BRIDGE(b_DCMCountRecordIterator)
{
    struct found_iter *it = object_of(A(c, 0), M_FOUND);
    R32(c, it ? it->count : 0);
}

BRIDGE(b_DCMIterateFoundRecord)
{
    struct found_iter *it = object_of(A(c, 0), M_FOUND);
    if (!it) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (it->dict->registered && !listing_allowed(it->dict)) {
        R32(c, (uint32_t)E_PERMISSION);
        return;
    }
    if (it->at >= it->count) {
        R32(c, (uint32_t)E_COMPLETE);
        return;
    }
    struct entry *e = &it->entries[it->at];
    int32_t err = give_key(e, A(c, 1), A(c, 2), A(c, 3), A(c, 4));
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    ++it->at;
    if (A(c, 5)) ae_store(A(c, 5), ae_copy(e->data));
    R32(c, noErr);
}

BRIDGE(b_DCMDisposeRecordIterator)
{
    struct found_iter *it = object_of(A(c, 0), M_FOUND);
    if (!it) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    for (uint32_t k = 0; k < it->count; ++k) free_entry(&it->entries[k]);
    free(it->entries);
    it->entries = NULL;
    it->count = 0;
    it->magic = 0;
    R32(c, noErr);
}

BRIDGE(b_DCMCreateFieldInfoRecord)
{
    uint32_t out = A(c, 7);
    if (!out) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    struct ae_record *list = s32_ae_desc_record(out);
    if (!list && gr32(out) != typeNull) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (list && list->kind != AE_LIST) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    struct field f = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), NULL, NULL, 0};
    struct ae_record *fallback = s32_ae_desc_record(A(c, 4));
    if (fallback) f.fallback = fallback;
    uint32_t n = A(c, 5), methods = A(c, 6);
    f.methods = calloc(n ? n : 1, sizeof(uint32_t));
    for (uint32_t k = 0; methods && k < n; ++k) f.methods[f.nmethods++] = gr32(methods + 4 * k);
    struct ae_record *info = field_info(&f);
    free(f.methods);
    if (!list) {
        list = ae_new_list(0);
        ae_store(out, list);
    }
    ae_put_nth(list, 0, info);
    R32(c, noErr);
}

BRIDGE(b_DCMGetDictionaryFieldInfo)
{
    struct dictionary *d = dict_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_PARAM);
        return;
    }
    if (!A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 1) == typeWildCard) {
        struct ae_record *list = ae_new_list(0);
        for (uint32_t k = 0; k < d->nfields; ++k)
            if (!(d->fields[k].attributes & F_HIDDEN)) ae_put_nth(list, 0, field_info(&d->fields[k]));
        ae_store(A(c, 2), list);
        R32(c, noErr);
        return;
    }
    struct field *f = field(d, A(c, 1));
    if (!f) {
        R32(c, (uint32_t)E_NO_FIELD);
        return;
    }
    ae_store(A(c, 2), field_info(f));
    R32(c, noErr);
}

static int info_of(uint32_t desc, struct field *f)
{
    struct ae_record *r = s32_ae_desc_record(desc);
    return read_field(r, f);
}

BRIDGE(b_DCMGetFieldTagAndType)
{
    struct field f;
    if (!info_of(A(c, 0), &f)) {
        R32(c, (uint32_t)E_FIELD_INFO);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), f.tag);
    if (A(c, 2)) gw32(A(c, 2), f.type);
    free_field(&f);
    R32(c, noErr);
}

BRIDGE(b_DCMGetFieldMaxRecordSize)
{
    struct field f;
    if (!info_of(A(c, 0), &f)) {
        R32(c, (uint32_t)E_FIELD_INFO);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), f.max);
    free_field(&f);
    R32(c, noErr);
}

BRIDGE(b_DCMGetFieldAttributes)
{
    struct field f;
    if (!info_of(A(c, 0), &f)) {
        R32(c, (uint32_t)E_FIELD_INFO);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), f.attributes);
    free_field(&f);
    R32(c, noErr);
}

BRIDGE(b_DCMGetFieldDefaultData)
{
    struct field f;
    if (!info_of(A(c, 0), &f)) {
        R32(c, (uint32_t)E_FIELD_INFO);
        return;
    }
    int32_t err = f.fallback ? noErr : E_NO_FIELD;
    struct ae_record *value = NULL;
    if (!err && ae_coerce(f.fallback, A(c, 1), &value)) err = E_FIELD_TYPE;
    if (!err) ae_store(A(c, 2), value);
    free_field(&f);
    R32(c, (uint32_t)err);
}

BRIDGE(b_DCMGetFieldFindMethods)
{
    struct field f;
    if (!info_of(A(c, 0), &f)) {
        R32(c, (uint32_t)E_FIELD_INFO);
        return;
    }
    for (uint32_t k = 0; A(c, 2) && k < f.nmethods && k < A(c, 1); ++k) gw32(A(c, 2) + 4 * k, f.methods[k]);
    if (A(c, 3)) gw32(A(c, 3), f.nmethods);
    free_field(&f);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_DCMLibraryVersion", b_DCMLibraryVersion),
    BFN("_DCMNewDictionary", b_DCMNewDictionary),
    BFN("_DCMDeriveNewDictionary", b_DCMDeriveNewDictionary),
    BFN("_DCMRegisterDictionaryFile", b_DCMRegisterDictionaryFile),
    BFN("_DCMGetDictionaryIDFromFile", b_DCMGetDictionaryIDFromFile),
    BFN("_DCMGetFileFromDictionaryID", b_DCMGetFileFromDictionaryID),
    BFN("_DCMUnregisterDictionary", b_DCMUnregisterDictionary),
    BFN("_DCMDeleteDictionary", b_DCMDeleteDictionary),
    BFN("_DCMCreateAccessMethodIterator", b_DCMCreateAccessMethodIterator),
    BFN("_DCMCreateDictionaryIterator", b_DCMCreateDictionaryIterator),
    BFN("_DCMCountObjectIterator", b_DCMCountObjectIterator),
    BFN("_DCMIterateObject", b_DCMIterateObject),
    BFN("_DCMResetObjectIterator", b_DCMResetObjectIterator),
    BFN("_DCMDisposeObjectIterator", b_DCMDisposeObjectIterator),
    BFN("_DCMGetAccessMethodIDFromName", b_DCMGetAccessMethodIDFromName),
    BFN("_DCMCountRecord", b_DCMCountRecord),
    BFN("_DCMCompactDictionary", b_DCMCompactDictionary),
    BFN("_DCMReorganizeDictionary", b_DCMReorganizeDictionary),
    BFN("_DCMGetDictionaryPropertyList", b_DCMGetDictionaryPropertyList),
    BFN("_DCMGetDictionaryProperty", b_DCMGetDictionaryProperty),
    BFN("_DCMSetDictionaryProperty", b_DCMSetDictionaryProperty),
    BFN("_DCMOpenDictionary", b_DCMOpenDictionary),
    BFN("_DCMCloseDictionary", b_DCMCloseDictionary),
    BFN("_DCMGetDictionaryIDFromRef", b_DCMGetDictionaryIDFromRef),
    BFN("_DCMGetDictionaryWriteAccess", b_DCMGetDictionaryWriteAccess),
    BFN("_DCMReleaseDictionaryWriteAccess", b_DCMReleaseDictionaryWriteAccess),
    BFN("_DCMAddRecord", b_DCMAddRecord),
    BFN("_DCMDeleteRecord", b_DCMDeleteRecord),
    BFN("_DCMGetFieldData", b_DCMGetFieldData),
    BFN("_DCMSetFieldData", b_DCMSetFieldData),
    BFN("_DCMGetNthRecord", b_DCMGetNthRecord),
    BFN("_DCMGetRecordSequenceNumber", b_DCMGetRecordSequenceNumber),
    BFN("_DCMGetNextRecord", b_DCMGetNextRecord),
    BFN("_DCMGetPrevRecord", b_DCMGetPrevRecord),
    BFN("_DCMFindRecords", b_DCMFindRecords),
    BFN("_DCMCountRecordIterator", b_DCMCountRecordIterator),
    BFN("_DCMIterateFoundRecord", b_DCMIterateFoundRecord),
    BFN("_DCMDisposeRecordIterator", b_DCMDisposeRecordIterator),
    BFN("_DCMCreateFieldInfoRecord", b_DCMCreateFieldInfoRecord),
    BFN("_DCMGetDictionaryFieldInfo", b_DCMGetDictionaryFieldInfo),
    BFN("_DCMGetFieldTagAndType", b_DCMGetFieldTagAndType),
    BFN("_DCMGetFieldMaxRecordSize", b_DCMGetFieldMaxRecordSize),
    BFN("_DCMGetFieldAttributes", b_DCMGetFieldAttributes),
    BFN("_DCMGetFieldDefaultData", b_DCMGetFieldDefaultData),
    BFN("_DCMGetFieldFindMethods", b_DCMGetFieldFindMethods),
};

void dictionary_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
