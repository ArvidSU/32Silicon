#include "ae_desc.h"
#include "bridge.h"
#include "carbon_files.h"
#include "cf.h"
#include "handles.h"
#include "longtail.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    T_NULL = 'null',
    T_WILD = '****',
    T_LIST = 'list',
    T_RECORD = 'reco',
    T_EVENT = 'aevt',
    T_FSREF = 'fsrf',
    T_FSS = 'fss ',
    T_ALIAS = 'alis',
    T_FURL = 'furl',
    E_COERCION = -1700,
    E_NOT_FOUND = -1701,
    E_WRONG_TYPE = -1703,
    E_NOT_RECORD = -1704,
    E_ILLEGAL_INDEX = -1719,
};

static int32_t next_return_id = 1;

struct ae_record *s32_ae_record_for_handle(uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct ae_record *r = handle_host(handle);
    return r && !cf_is_tagged(r) && r->magic == AE_MAGIC && r->handle == handle ? r : NULL;
}

struct ae_record *s32_ae_desc_record(uint32_t desc)
{
    if (!desc) return NULL;
    uint32_t type = gr32(desc);
    struct ae_record *r = s32_ae_record_for_handle(gr32(desc + 4));
    if (!r || type == T_NULL) return NULL;
    if (r->type != type && r->kind != AE_EVENT) r->type = type;
    return r;
}

static struct ae_record *ae_alloc(int kind, uint32_t type)
{
    struct ae_record *r = calloc(1, sizeof(*r));
    r->magic = AE_MAGIC;
    r->kind = kind;
    r->type = type;
    return r;
}

struct ae_record *ae_new_data(uint32_t type, const void *bytes, uint32_t size)
{
    struct ae_record *r = ae_alloc(AE_DATA, type);
    r->data = malloc(size ? size : 1);
    if (size && bytes) memcpy(r->data, bytes, size);
    else if (size) memset(r->data, 0, size);
    r->size = size;
    return r;
}

struct ae_record *ae_new_list(int record) { return ae_alloc(record ? AE_RECORD : AE_LIST, record ? T_RECORD : T_LIST); }

static void free_items(struct ae_item *items, uint32_t count)
{
    for (uint32_t k = 0; k < count; ++k) ae_free_value(items[k].value);
    free(items);
}

void ae_free_value(struct ae_record *r)
{
    if (!r) return;
    free_items(r->items, r->count);
    free_items(r->attrs, r->nattrs);
    free(r->data);
    if (r->host) ae_host_release(r->host);
    if (r->handle) handle_drop(r->handle);
    r->magic = 0;
    free(r);
}

void s32_ae_record_free(struct ae_record *r) { ae_free_value(r); }

static struct ae_item *copy_items(const struct ae_item *items, uint32_t count)
{
    struct ae_item *out = calloc(count ? count : 1, sizeof(*out));
    for (uint32_t k = 0; k < count; ++k) out[k] = (struct ae_item){items[k].key, ae_copy(items[k].value)};
    return out;
}

struct ae_record *ae_copy(const struct ae_record *r)
{
    if (!r) return NULL;
    struct ae_record *c = ae_alloc(r->kind, r->type);
    c->data = malloc(r->size ? r->size : 1);
    if (r->size) memcpy(c->data, r->data, r->size);
    c->size = r->size;
    c->items = copy_items(r->items, r->count);
    c->count = c->cap = r->count;
    c->attrs = copy_items(r->attrs, r->nattrs);
    c->nattrs = c->cattrs = r->nattrs;
    c->cls = r->cls;
    c->id = r->id;
    c->send_mode = r->send_mode;
    c->timeout = r->timeout;
    c->sent = r->sent;
    c->return_id = r->return_id;
    c->transaction = r->transaction;
    c->reply = r->reply;
    c->status = r->status;
    return c;
}

void ae_store(uint32_t desc, struct ae_record *r)
{
    if (!desc) {
        ae_free_value(r);
        return;
    }
    if (!r || (r->kind == AE_DATA && r->type == T_NULL)) {
        ae_free_value(r);
        ae_store_null(desc);
        return;
    }
    if (!r->handle) r->handle = handle_for_opaque(r);
    gw32(desc, r->type);
    gw32(desc + 4, r->handle);
}

void ae_store_null(uint32_t desc)
{
    if (!desc) return;
    gw32(desc, T_NULL);
    gw32(desc + 4, 0);
}

void s32_ae_event_new(uint32_t desc, uint32_t cls, uint32_t id, int reply)
{
    struct ae_record *r = ae_alloc(AE_EVENT, T_EVENT);
    r->cls = cls;
    r->id = id;
    r->reply = reply;
    r->return_id = next_return_id++;
    ae_store(desc, r);
}

static int is_keyed(const struct ae_record *r) { return r && (r->kind == AE_RECORD || r->kind == AE_EVENT); }
static int is_collection(const struct ae_record *r) { return r && r->kind != AE_DATA; }

static void grow(struct ae_item **items, uint32_t count, uint32_t *cap)
{
    if (count < *cap) return;
    *cap = *cap ? *cap * 2 : 8;
    *items = realloc(*items, *cap * sizeof(**items));
}

int32_t ae_put_nth(struct ae_record *list, int32_t index, struct ae_record *value)
{
    if (!list || list->kind != AE_LIST) {
        ae_free_value(value);
        return E_WRONG_TYPE;
    }
    if (index < 0 || (uint32_t)index > list->count + 1) {
        ae_free_value(value);
        return E_ILLEGAL_INDEX;
    }
    if (index == 0 || (uint32_t)index == list->count + 1) {
        grow(&list->items, list->count, &list->cap);
        list->items[list->count++] = (struct ae_item){T_WILD, value};
        return noErr;
    }
    ae_free_value(list->items[index - 1].value);
    list->items[index - 1].value = value;
    return noErr;
}

static int32_t put_keyed(struct ae_item **items, uint32_t *count, uint32_t *cap, uint32_t key, struct ae_record *value)
{
    for (uint32_t k = 0; k < *count; ++k) {
        if ((*items)[k].key == key) {
            ae_free_value((*items)[k].value);
            (*items)[k].value = value;
            return noErr;
        }
    }
    grow(items, *count, cap);
    (*items)[(*count)++] = (struct ae_item){key, value};
    return noErr;
}

int32_t ae_put_key(struct ae_record *record, uint32_t key, struct ae_record *value)
{
    if (!is_keyed(record)) {
        ae_free_value(value);
        return E_NOT_RECORD;
    }
    return put_keyed(&record->items, &record->count, &record->cap, key, value);
}

struct ae_record *ae_key(const struct ae_record *record, uint32_t key)
{
    for (uint32_t k = 0; is_keyed(record) && k < record->count; ++k)
        if (record->items[k].key == key) return record->items[k].value;
    return NULL;
}

struct ae_record *ae_nth(const struct ae_record *list, int32_t index, uint32_t *key)
{
    if (!is_collection(list) || index < 1 || (uint32_t)index > list->count) return NULL;
    if (key) *key = list->items[index - 1].key;
    return list->items[index - 1].value;
}

static int remove_key(struct ae_item *items, uint32_t *count, uint32_t key)
{
    for (uint32_t k = 0; k < *count; ++k) {
        if (items[k].key != key) continue;
        ae_free_value(items[k].value);
        memmove(items + k, items + k + 1, (size_t)(*count - k - 1) * sizeof(*items));
        --*count;
        return 1;
    }
    return 0;
}

static int file_type(uint32_t t) { return t == T_FSREF || t == T_FSS || t == T_ALIAS || t == T_FURL; }

static int path_of(const struct ae_record *r, char *out, size_t size)
{
    if (r->type == T_FSREF && r->size >= 80) {
        uint32_t temp = gmalloc(80);
        memcpy(g2h(temp), r->data, 80);
        const char *p = s32_fsref_path(temp);
        int ok = p && strlcpy(out, p, size) < size;
        gfree(temp);
        return ok;
    }
    if (r->type == T_FSS && r->size >= 70) {
        uint32_t temp = gmalloc(70);
        memcpy(g2h(temp), r->data, 70);
        int16_t e = s32_spec_path(temp, out, size);
        gfree(temp);
        return e == noErr || e == fnfErr;
    }
    if (r->type == T_ALIAS) return s32_alias_record_target(r->data, r->size, NULL, out, size);
    if (r->type == T_FURL) {
        CFURLRef u = CFURLCreateWithBytes(NULL, r->data, (CFIndex)r->size, kCFStringEncodingUTF8, NULL);
        int ok = u && CFURLGetFileSystemRepresentation(u, true, (UInt8 *)out, (CFIndex)size);
        if (u) CFRelease(u);
        return ok;
    }
    return 0;
}

int ae_file_path(const struct ae_record *r, char *out, size_t size) { return r && file_type(r->type) && path_of(r, out, size); }

int32_t ae_next_return_id(void) { return next_return_id++; }

static struct ae_record *file_desc(uint32_t type, const char *path)
{
    struct stat st;
    int exists = stat(path, &st) == 0;
    if (type == T_FSREF) {
        if (!exists) return NULL;
        uint32_t temp = gcalloc(1, 80);
        s32_fsref_store(temp, path);
        struct ae_record *r = ae_new_data(T_FSREF, g2h(temp), 80);
        gfree(temp);
        return r;
    }
    if (type == T_FSS) {
        uint32_t temp = gcalloc(1, 70);
        s32_spec_store(temp, path);
        struct ae_record *r = ae_new_data(T_FSS, g2h(temp), 70);
        gfree(temp);
        return r;
    }
    if (type == T_ALIAS) {
        if (!exists) return NULL;
        uint32_t size = 0;
        uint8_t *bytes = s32_alias_record(path, NULL, &size);
        struct ae_record *r = bytes ? ae_new_data(T_ALIAS, bytes, size) : NULL;
        free(bytes);
        return r;
    }
    CFURLRef u = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), exists && S_ISDIR(st.st_mode));
    if (!u) return NULL;
    char text[PATH_MAX * 3];
    int ok = CFStringGetCString(CFURLGetString(u), text, sizeof(text), kCFStringEncodingUTF8);
    CFRelease(u);
    return ok ? ae_new_data(T_FURL, text, (uint32_t)strlen(text)) : NULL;
}

int32_t ae_coerce(const struct ae_record *from, uint32_t type, struct ae_record **out)
{
    *out = NULL;
    if (!from) {
        if (type == T_NULL || type == T_WILD) return noErr;
        return E_COERCION;
    }
    if (type == T_WILD || type == from->type) {
        *out = ae_copy(from);
        return noErr;
    }
    int32_t handled;
    if (ae_coerce_handler(from, type, out, &handled)) return handled;
    if (from->kind == AE_LIST) return E_COERCION;
    if (from->kind != AE_DATA) {
        if (type == T_LIST || type == T_EVENT) return E_COERCION;
        struct ae_record *c = ae_copy(from);
        c->kind = AE_RECORD;
        c->type = type;
        free_items(c->attrs, c->nattrs);
        c->attrs = NULL;
        c->nattrs = c->cattrs = 0;
        *out = c;
        return noErr;
    }
    if (type == T_LIST) {
        struct ae_record *list = ae_new_list(0);
        ae_put_nth(list, 0, ae_copy(from));
        *out = list;
        return noErr;
    }
    if (file_type(from->type) || file_type(type)) {
        char path[PATH_MAX];
        if (!file_type(from->type) || !file_type(type) || !path_of(from, path, sizeof(path))) return E_COERCION;
        *out = file_desc(type, path);
        return *out ? noErr : E_COERCION;
    }
    AEDesc host = {typeNull, NULL};
    if (AECoercePtr(from->type, from->data, (Size)from->size, type, &host) != noErr) return E_COERCION;
    Size n = AEGetDescDataSize(&host);
    uint8_t *bytes = malloc(n > 0 ? (size_t)n : 1);
    if (n > 0) AEGetDescData(&host, bytes, n);
    *out = ae_new_data(host.descriptorType, bytes, n > 0 ? (uint32_t)n : 0);
    free(bytes);
    AEDisposeDesc(&host);
    return noErr;
}

static void put_data(struct gcall *c, unsigned type_arg, unsigned data_arg, unsigned max_arg, unsigned actual_arg,
                     const struct ae_record *r)
{
    if (A(c, type_arg)) gw32(A(c, type_arg), r ? r->type : T_NULL);
    uint32_t size = r && r->kind == AE_DATA ? r->size : 0;
    uint32_t max = (int32_t)A(c, max_arg) > 0 ? A(c, max_arg) : 0;
    uint32_t n = size < max ? size : max;
    if (A(c, data_arg) && n) memcpy(AP(c, data_arg), r->data, n);
    if (A(c, actual_arg)) gw32(A(c, actual_arg), size);
}

static int32_t get_ptr(struct gcall *c, const struct ae_record *item, uint32_t desired, unsigned type_arg)
{
    struct ae_record *value = NULL;
    int32_t err = ae_coerce(item, desired, &value);
    if (!err) put_data(c, type_arg, type_arg + 1, type_arg + 2, type_arg + 3, value);
    ae_free_value(value);
    return err;
}

static int32_t get_desc(const struct ae_record *item, uint32_t desired, uint32_t result)
{
    struct ae_record *value = NULL;
    int32_t err = ae_coerce(item, desired, &value);
    if (err) {
        ae_store_null(result);
        return err;
    }
    ae_store(result, value);
    return noErr;
}

static struct ae_record *desc_copy(uint32_t desc)
{
    struct ae_record *r = s32_ae_desc_record(desc);
    if (r) return ae_copy(r);
    return ae_new_data(desc ? gr32(desc) : T_NULL, NULL, 0);
}

void ae_dispose(uint32_t desc)
{
    struct ae_record *r = s32_ae_record_for_handle(gr32(desc + 4));
    if (r && !(r->kind == AE_EVENT && r->dispatcher_owned)) {
        if (r->kind == AE_EVENT) carbon_ae_forget(r->handle);
        ae_free_value(r);
    }
    ae_store_null(desc);
}

BRIDGE(b_AEInitializeDesc) { ae_store_null(A(c, 0)); }

BRIDGE(b_AEDisposeDesc)
{
    if (A(c, 0)) ae_dispose(A(c, 0));
    R32(c, noErr);
}

BRIDGE(b_AECreateDesc)
{
    if (!A(c, 3) || ((int32_t)A(c, 2) > 0 && !A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t size = (int32_t)A(c, 2) > 0 ? A(c, 2) : 0;
    ae_store(A(c, 3), ae_new_data(A(c, 0), AP(c, 1), size));
    R32(c, noErr);
}

BRIDGE(b_AEDuplicateDesc)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    if (r) ae_store(A(c, 1), ae_copy(r));
    else ae_store_null(A(c, 1));
    R32(c, noErr);
}

BRIDGE(b_AECoerceDesc)
{
    if (!A(c, 0) || !A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)get_desc(s32_ae_desc_record(A(c, 0)), A(c, 1), A(c, 2)));
}

BRIDGE(b_AECoercePtr)
{
    if (!A(c, 4) || ((int32_t)A(c, 2) > 0 && !A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *from = ae_new_data(A(c, 0), AP(c, 1), (int32_t)A(c, 2) > 0 ? A(c, 2) : 0);
    int32_t err = get_desc(from, A(c, 3), A(c, 4));
    ae_free_value(from);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AECreateList)
{
    if (!A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    ae_store(A(c, 3), ae_new_list((uint8_t)A(c, 2) != 0));
    R32(c, noErr);
}

BRIDGE(b_AECountItems)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!is_collection(r)) {
        R32(c, (uint32_t)E_WRONG_TYPE);
        return;
    }
    gw32(A(c, 1), r->count);
    R32(c, noErr);
}

BRIDGE(b_AEPutPtr)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    if ((int32_t)A(c, 4) > 0 && !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)ae_put_nth(list, (int32_t)A(c, 1), ae_new_data(A(c, 2), AP(c, 3), (int32_t)A(c, 4) > 0 ? A(c, 4) : 0)));
}

BRIDGE(b_AEPutDesc) { R32(c, (uint32_t)ae_put_nth(s32_ae_desc_record(A(c, 0)), (int32_t)A(c, 1), desc_copy(A(c, 2)))); }

static const struct ae_record *nth_item(struct gcall *c, int32_t *err)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    uint32_t key = T_WILD;
    if (!is_collection(list)) {
        *err = E_WRONG_TYPE;
        return NULL;
    }
    const struct ae_record *item = ae_nth(list, (int32_t)A(c, 1), &key);
    *err = item ? noErr : E_NOT_FOUND;
    if (item && A(c, 3)) gw32(A(c, 3), key);
    return item;
}

BRIDGE(b_AEGetNthPtr)
{
    int32_t err;
    const struct ae_record *item = nth_item(c, &err);
    R32(c, (uint32_t)(item ? get_ptr(c, item, A(c, 2), 4) : err));
}

BRIDGE(b_AEGetNthDesc)
{
    int32_t err;
    const struct ae_record *item = nth_item(c, &err);
    R32(c, (uint32_t)(item ? get_desc(item, A(c, 2), A(c, 4)) : err));
}

BRIDGE(b_AESizeOfNthItem)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    if (!is_collection(list)) {
        R32(c, (uint32_t)E_WRONG_TYPE);
        return;
    }
    const struct ae_record *item = ae_nth(list, (int32_t)A(c, 1), NULL);
    if (!item) {
        R32(c, (uint32_t)E_NOT_FOUND);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), item->type);
    if (A(c, 3)) gw32(A(c, 3), ae_size(item));
    R32(c, noErr);
}

BRIDGE(b_AEDeleteItem)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    int32_t index = (int32_t)A(c, 1);
    if (!is_collection(list)) {
        R32(c, (uint32_t)E_WRONG_TYPE);
        return;
    }
    if (index < 1 || (uint32_t)index > list->count) {
        R32(c, (uint32_t)(index < 1 ? paramErr : E_NOT_FOUND));
        return;
    }
    ae_free_value(list->items[index - 1].value);
    memmove(list->items + index - 1, list->items + index, (size_t)(list->count - (uint32_t)index) * sizeof(*list->items));
    --list->count;
    R32(c, noErr);
}

BRIDGE(b_AEPutKeyPtr)
{
    if ((int32_t)A(c, 4) > 0 && !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)ae_put_key(s32_ae_desc_record(A(c, 0)), A(c, 1),
                                ae_new_data(A(c, 2), AP(c, 3), (int32_t)A(c, 4) > 0 ? A(c, 4) : 0)));
}

BRIDGE(b_AEPutKeyDesc) { R32(c, (uint32_t)ae_put_key(s32_ae_desc_record(A(c, 0)), A(c, 1), desc_copy(A(c, 2)))); }

static const struct ae_record *keyed_item(struct gcall *c, int32_t *err)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    if (!is_keyed(r)) {
        *err = E_NOT_RECORD;
        return NULL;
    }
    const struct ae_record *item = ae_key(r, A(c, 1));
    *err = item ? noErr : E_NOT_FOUND;
    if (!item && r->kind == AE_EVENT && r->reply && r->status && A(c, 1) == keyErrorNumber) *err = 1;
    return item;
}

static int32_t status_value(struct gcall *c, uint32_t desired, unsigned type_arg, uint32_t result)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    struct ae_record *status = ae_new_data(typeSInt32, &r->status, 4);
    int32_t err = result ? get_desc(status, desired, result) : get_ptr(c, status, desired, type_arg);
    ae_free_value(status);
    return err;
}

BRIDGE(b_AEGetKeyPtr)
{
    int32_t err;
    const struct ae_record *item = keyed_item(c, &err);
    if (err == 1) err = status_value(c, A(c, 2), 3, 0);
    R32(c, (uint32_t)(item ? get_ptr(c, item, A(c, 2), 3) : err));
}

BRIDGE(b_AEGetKeyDesc)
{
    int32_t err;
    const struct ae_record *item = keyed_item(c, &err);
    if (err == 1) err = status_value(c, A(c, 2), 0, A(c, 3));
    R32(c, (uint32_t)(item ? get_desc(item, A(c, 2), A(c, 3)) : err));
}

BRIDGE(b_AESizeOfKeyDesc)
{
    int32_t err;
    const struct ae_record *item = keyed_item(c, &err);
    if (err == 1) {
        if (A(c, 2)) gw32(A(c, 2), typeSInt32);
        if (A(c, 3)) gw32(A(c, 3), 4);
        err = noErr;
    }
    if (item) {
        if (A(c, 2)) gw32(A(c, 2), item->type);
        if (A(c, 3)) gw32(A(c, 3), ae_size(item));
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_AEDeleteKeyDesc)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    if (!is_keyed(r)) {
        R32(c, (uint32_t)E_NOT_RECORD);
        return;
    }
    R32(c, remove_key(r->items, &r->count, A(c, 1)) ? noErr : (uint32_t)E_NOT_FOUND);
}

BRIDGE(b_AECheckIsRecord) { R32(c, is_keyed(s32_ae_desc_record(A(c, 0))) ? 1 : 0); }

BRIDGE(b_AEGetDescDataSize)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    R32(c, r ? ae_size(r) : 0);
}

BRIDGE(b_AEGetDescData)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    uint32_t max = (int32_t)A(c, 2) > 0 ? A(c, 2) : 0;
    uint32_t n = r && r->kind == AE_DATA ? (r->size < max ? r->size : max) : 0;
    if (n && A(c, 1)) memcpy(AP(c, 1), r->data, n);
    R32(c, noErr);
}

BRIDGE(b_AEReplaceDescData)
{
    if (!A(c, 3) || ((int32_t)A(c, 2) > 0 && !A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *made = ae_new_data(A(c, 0), AP(c, 1), (int32_t)A(c, 2) > 0 ? A(c, 2) : 0);
    ae_dispose(A(c, 3));
    ae_store(A(c, 3), made);
    R32(c, noErr);
}

static struct ae_record *event_of(uint32_t desc)
{
    struct ae_record *r = s32_ae_desc_record(desc);
    return r && r->kind == AE_EVENT ? r : NULL;
}

static struct ae_record *attribute(struct ae_record *e, uint32_t key, struct ae_record **made)
{
    *made = NULL;
    for (uint32_t k = 0; k < e->nattrs; ++k)
        if (e->attrs[k].key == key) return e->attrs[k].value;
    int16_t source = e->source ? e->source : kAELocalProcess, return_id = (int16_t)e->return_id;
    int32_t pid = getpid();
    switch (key) {
    case keyEventClassAttr: *made = ae_new_data(typeType, &e->cls, 4); break;
    case keyEventIDAttr: *made = ae_new_data(typeType, &e->id, 4); break;
    case keyReturnIDAttr: *made = ae_new_data(typeSInt16, &return_id, 2); break;
    case keyTransactionIDAttr: *made = ae_new_data(typeSInt32, &e->transaction, 4); break;
    case keyEventSourceAttr: *made = ae_new_data(typeSInt16, &source, 2); break;
    case keyAddressAttr: *made = ae_new_data(typeKernelProcessID, &pid, 4); break;
    case keyInteractLevelAttr: {
        int32_t level = e->send_mode & 0x70 ? e->send_mode & 0x70 : 0x70;
        *made = ae_new_data(typeSInt32, &level, 4);
        break;
    }
    case keyReplyRequestedAttr: {
        int32_t requested = e->sent && (e->send_mode & 3) > kAENoReply;
        *made = ae_new_data(typeSInt32, &requested, 4);
        break;
    }
    case keyTimeoutAttr: *made = ae_new_data(typeSInt32, &e->timeout, 4); break;
    case keyOriginalAddressAttr: return attribute(e, keyAddressAttr, made);
    }
    return *made;
}

static void set_attribute(struct ae_record *e, uint32_t key, struct ae_record *value)
{
    uint32_t word = 0;
    if (value->kind == AE_DATA && value->size >= 4) memcpy(&word, value->data, 4);
    if (key == keyEventClassAttr) e->cls = word;
    else if (key == keyEventIDAttr) e->id = word;
    else if (key == keyReturnIDAttr) e->return_id = (int32_t)word;
    else if (key == keyTransactionIDAttr) e->transaction = (int32_t)word;
    if (key == keyEventClassAttr || key == keyEventIDAttr || key == keyReturnIDAttr || key == keyTransactionIDAttr) {
        remove_key(e->attrs, &e->nattrs, key);
        ae_free_value(value);
        return;
    }
    put_keyed(&e->attrs, &e->nattrs, &e->cattrs, key, value);
}

void ae_set_attribute(struct ae_record *e, uint32_t key, struct ae_record *value) { set_attribute(e, key, value); }

BRIDGE(b_AEGetAttributePtr)
{
    struct ae_record *e = event_of(A(c, 0)), *made = NULL;
    const struct ae_record *value = e ? attribute(e, A(c, 1), &made) : NULL;
    int32_t err = value ? get_ptr(c, value, A(c, 2), 3) : e ? E_NOT_FOUND : paramErr;
    ae_free_value(made);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AEGetAttributeDesc)
{
    struct ae_record *e = event_of(A(c, 0)), *made = NULL;
    const struct ae_record *value = e ? attribute(e, A(c, 1), &made) : NULL;
    int32_t err = value ? get_desc(value, A(c, 2), A(c, 3)) : e ? E_NOT_FOUND : paramErr;
    ae_free_value(made);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AESizeOfAttribute)
{
    struct ae_record *e = event_of(A(c, 0)), *made = NULL;
    const struct ae_record *value = e ? attribute(e, A(c, 1), &made) : NULL;
    if (value) {
        if (A(c, 2)) gw32(A(c, 2), value->type);
        if (A(c, 3)) gw32(A(c, 3), ae_size(value));
    }
    ae_free_value(made);
    R32(c, (uint32_t)(value ? noErr : e ? E_NOT_FOUND : paramErr));
}

BRIDGE(b_AEPutAttributePtr)
{
    struct ae_record *e = event_of(A(c, 0));
    if (!e) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    set_attribute(e, A(c, 1), ae_new_data(A(c, 2), AP(c, 3), (int32_t)A(c, 4) > 0 ? A(c, 4) : 0));
    R32(c, noErr);
}

BRIDGE(b_AEPutAttributeDesc)
{
    struct ae_record *e = event_of(A(c, 0));
    if (!e) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    set_attribute(e, A(c, 1), desc_copy(A(c, 2)));
    R32(c, noErr);
}

BRIDGE(b_AEDeleteParam)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    if (!is_keyed(r)) {
        R32(c, (uint32_t)E_NOT_RECORD);
        return;
    }
    R32(c, remove_key(r->items, &r->count, A(c, 1)) ? noErr : (uint32_t)E_NOT_FOUND);
}

BRIDGE(b_AECreateAppleEvent)
{
    uint32_t out = A(c, 5);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    s32_ae_event_new(out, A(c, 0), A(c, 1), 0);
    struct ae_record *e = event_of(out);
    int16_t return_id = (int16_t)A(c, 3);
    if (return_id != kAutoGenerateReturnID) e->return_id = return_id;
    e->transaction = (int32_t)A(c, 4);
    struct ae_record *target = s32_ae_desc_record(A(c, 2));
    if (target) put_keyed(&e->attrs, &e->nattrs, &e->cattrs, keyAddressAttr, ae_copy(target));
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_AEInitializeDesc", b_AEInitializeDesc),
    BFN("_AEDisposeDesc", b_AEDisposeDesc),
    BFN("_AECreateDesc", b_AECreateDesc),
    BFN("_AEDuplicateDesc", b_AEDuplicateDesc),
    BFN("_AECoerceDesc", b_AECoerceDesc),
    BFN("_AECoercePtr", b_AECoercePtr),
    BFN("_AECreateList", b_AECreateList),
    BFN("_AECountItems", b_AECountItems),
    BFN("_AEPutPtr", b_AEPutPtr),
    BFN("_AEPutDesc", b_AEPutDesc),
    BFN("_AEGetNthPtr", b_AEGetNthPtr),
    BFN("_AEGetNthDesc", b_AEGetNthDesc),
    BFN("_AESizeOfNthItem", b_AESizeOfNthItem),
    BFN("_AEDeleteItem", b_AEDeleteItem),
    BFN("_AEPutKeyPtr", b_AEPutKeyPtr),
    BFN("_AEPutKeyDesc", b_AEPutKeyDesc),
    BFN("_AEGetKeyPtr", b_AEGetKeyPtr),
    BFN("_AEGetKeyDesc", b_AEGetKeyDesc),
    BFN("_AESizeOfKeyDesc", b_AESizeOfKeyDesc),
    BFN("_AEDeleteKeyDesc", b_AEDeleteKeyDesc),
    BFN("_AECheckIsRecord", b_AECheckIsRecord),
    BFN("_AEGetDescDataSize", b_AEGetDescDataSize),
    BFN("_AEGetDescData", b_AEGetDescData),
    BFN("_AEReplaceDescData", b_AEReplaceDescData),
    BFN("_AEPutParamPtr", b_AEPutKeyPtr),
    BFN("_AEPutParamDesc", b_AEPutKeyDesc),
    BFN("_AEGetParamPtr", b_AEGetKeyPtr),
    BFN("_AEGetParamDesc", b_AEGetKeyDesc),
    BFN("_AESizeOfParam", b_AESizeOfKeyDesc),
    BFN("_AEDeleteParam", b_AEDeleteParam),
    BFN("_AEGetAttributePtr", b_AEGetAttributePtr),
    BFN("_AEGetAttributeDesc", b_AEGetAttributeDesc),
    BFN("_AESizeOfAttribute", b_AESizeOfAttribute),
    BFN("_AEPutAttributePtr", b_AEPutAttributePtr),
    BFN("_AEPutAttributeDesc", b_AEPutAttributeDesc),
    BFN("_AECreateAppleEvent", b_AECreateAppleEvent),
};

void ae_desc_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
