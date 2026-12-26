#include "qt_internal.h"

#include <pthread.h>
#include <stdlib.h>

enum {
    USERDATA_MAGIC = 0x71747564,
    kQTCopyUserDataReplace = QT_FOURCC('r', 'p', 'l', 'c'),
    kQTCopyUserDataMerge = QT_FOURCC('m', 'e', 'r', 'g'),
};

struct item {
    uint32_t type;
    uint8_t *data;
    uint32_t size;
    uint64_t id;
};

struct userdata {
    uint32_t magic;
    uint32_t handle;
    struct item *items;
    int count;
    int capacity;
    int changed;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static struct userdata *ud_of(uint32_t handle)
{
    struct userdata *u = handle ? handle_host(handle) : NULL;
    return u && u->magic == USERDATA_MAGIC ? u : NULL;
}

int qt_userdata_valid(uint32_t ud) { return ud_of(ud) != NULL; }

uint32_t qt_userdata_new(void)
{
    struct userdata *u = calloc(1, sizeof(*u));
    u->magic = USERDATA_MAGIC;
    u->handle = handle_for_opaque(u);
    return u->handle;
}

static void clear(struct userdata *u)
{
    for (int k = 0; k < u->count; ++k) free(u->items[k].data);
    u->count = 0;
}

void qt_userdata_dispose(uint32_t ud)
{
    struct userdata *u = ud_of(ud);
    if (!u) return;
    clear(u);
    free(u->items);
    handle_drop(u->handle);
    u->magic = 0;
    free(u);
}

static struct item *append(struct userdata *u, uint32_t type, const void *data, uint32_t size)
{
    if (u->count == u->capacity) {
        u->capacity = u->capacity ? u->capacity * 2 : 8;
        u->items = realloc(u->items, (size_t)u->capacity * sizeof(*u->items));
    }
    static uint64_t next_id;
    struct item *it = &u->items[u->count++];
    u->changed = 1;
    it->id = ++next_id;
    it->type = type;
    it->size = size;
    it->data = malloc(size ? size : 1);
    if (size) memcpy(it->data, data, size);
    return it;
}

int qt_userdata_changed(uint32_t ud)
{
    const struct userdata *u = ud_of(ud);
    return u && u->changed;
}

void qt_userdata_saved(uint32_t ud)
{
    struct userdata *u = ud_of(ud);
    if (u) u->changed = 0;
}

static int find(struct userdata *u, uint32_t type, int32_t index)
{
    int n = 0;
    for (int k = 0; k < u->count; ++k) {
        if (u->items[k].type == type && ++n == index) return k;
    }
    return -1;
}

static void remove_at(struct userdata *u, int k)
{
    free(u->items[k].data);
    memmove(u->items + k, u->items + k + 1, (size_t)(u->count - k - 1) * sizeof(*u->items));
    --u->count;
    u->changed = 1;
}

int qt_userdata_count_all(uint32_t ud)
{
    struct userdata *u = ud_of(ud);
    return u ? u->count : 0;
}

int qt_userdata_at(uint32_t ud, int k, uint64_t *id, uint32_t *type, uint8_t **data, uint32_t *size)
{
    struct userdata *u = ud_of(ud);
    pthread_mutex_lock(&lock);
    int ok = u && k >= 0 && k < u->count;
    if (ok) {
        const struct item *it = &u->items[k];
        if (id) *id = it->id;
        if (type) *type = it->type;
        if (size) *size = it->size;
        if (data) {
            *data = malloc(it->size ? it->size : 1);
            memcpy(*data, it->data, it->size);
        }
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

int qt_userdata_find_id(uint32_t ud, uint64_t id)
{
    struct userdata *u = ud_of(ud);
    int found = -1;
    pthread_mutex_lock(&lock);
    for (int k = 0; u && k < u->count && found < 0; ++k)
        if (u->items[k].id == id) found = k;
    pthread_mutex_unlock(&lock);
    return found;
}

int qt_userdata_index_in_type(uint32_t ud, int k)
{
    struct userdata *u = ud_of(ud);
    int n = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; u && i <= k && i < u->count; ++i)
        if (u->items[i].type == u->items[k].type) ++n;
    pthread_mutex_unlock(&lock);
    return n;
}

void qt_userdata_replace_at(uint32_t ud, int k, const void *data, uint32_t size)
{
    struct userdata *u = ud_of(ud);
    pthread_mutex_lock(&lock);
    if (u && k >= 0 && k < u->count) {
        struct item *it = &u->items[k];
        free(it->data);
        it->data = malloc(size ? size : 1);
        if (size) memcpy(it->data, data, size);
        it->size = size;
    }
    pthread_mutex_unlock(&lock);
}

void qt_userdata_remove_at(uint32_t ud, int k)
{
    struct userdata *u = ud_of(ud);
    pthread_mutex_lock(&lock);
    if (u && k >= 0 && k < u->count) remove_at(u, k);
    pthread_mutex_unlock(&lock);
}

uint64_t qt_userdata_append(uint32_t ud, uint32_t type, const void *data, uint32_t size)
{
    struct userdata *u = ud_of(ud);
    if (!u) return 0;
    pthread_mutex_lock(&lock);
    uint64_t id = append(u, type, data, size)->id;
    pthread_mutex_unlock(&lock);
    return id;
}

uint8_t *qt_userdata_serialize(uint32_t ud, uint32_t *size)
{
    struct userdata *u = ud_of(ud);
    uint32_t total = 0;
    pthread_mutex_lock(&lock);
    for (int k = 0; u && k < u->count; ++k) total += 8 + u->items[k].size;
    uint8_t *out = malloc(total ? total : 1), *p = out;
    for (int k = 0; u && k < u->count; ++k) {
        qt_put32(p, 8 + u->items[k].size);
        qt_put32(p + 4, u->items[k].type);
        memcpy(p + 8, u->items[k].data, u->items[k].size);
        p += 8 + u->items[k].size;
    }
    pthread_mutex_unlock(&lock);
    *size = total;
    return out;
}

int qt_userdata_parse(uint32_t ud, const uint8_t *bytes, uint32_t size)
{
    struct userdata *u = ud_of(ud);
    if (!u) return paramErr;
    pthread_mutex_lock(&lock);
    uint32_t at = 0;
    while (at + 8 <= size) {
        uint32_t length = qt_be32(bytes + at);
        if (length < 8 || at + length > size) break;
        append(u, qt_be32(bytes + at + 4), bytes + at + 8, length - 8);
        at += length;
    }
    pthread_mutex_unlock(&lock);
    return noErr;
}

static void finish(struct gcall *c, int32_t err)
{
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

BRIDGE(b_NewUserData)
{
    uint32_t ud = qt_userdata_new();
    if (A(c, 0)) gw32(A(c, 0), ud);
    finish(c, noErr);
}

BRIDGE(b_DisposeUserData)
{
    if (!ud_of(A(c, 0))) {
        finish(c, paramErr);
        return;
    }
    qt_userdata_dispose(A(c, 0));
    finish(c, noErr);
}

static uint8_t *copy_handle(uint32_t h, uint32_t *size)
{
    *size = s32_handle_size(h);
    uint8_t *bytes = malloc(*size ? *size : 1);
    if (*size) memcpy(bytes, qt_handle_data(h), *size);
    return bytes;
}

BRIDGE(b_AddUserData)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u || !A(c, 1)) {
        finish(c, paramErr);
        return;
    }
    uint32_t size;
    uint8_t *bytes = copy_handle(A(c, 1), &size);
    pthread_mutex_lock(&lock);
    append(u, A(c, 2), bytes, size);
    pthread_mutex_unlock(&lock);
    free(bytes);
    finish(c, noErr);
}

BRIDGE(b_GetUserData)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 2), (int32_t)A(c, 3));
    int32_t err = k < 0 ? userDataItemNotFound : noErr;
    if (!err && A(c, 1)) {
        uint32_t size = u->items[k].size;
        uint8_t *bytes = malloc(size ? size : 1);
        memcpy(bytes, u->items[k].data, size);
        pthread_mutex_unlock(&lock);
        err = qt_handle_set(A(c, 1), bytes, size);
        free(bytes);
    } else {
        pthread_mutex_unlock(&lock);
    }
    finish(c, err);
}

BRIDGE(b_GetUserDataItem)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 3), (int32_t)A(c, 4));
    int32_t err = k < 0 ? userDataItemNotFound : noErr;
    if (!err && A(c, 1)) {
        uint32_t room = A(c, 2), size = u->items[k].size;
        memcpy(AP(c, 1), u->items[k].data, size < room ? size : room);
    }
    pthread_mutex_unlock(&lock);
    finish(c, err);
}

BRIDGE(b_SetUserDataItem)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    uint32_t size = A(c, 2);
    uint8_t *bytes = malloc(size ? size : 1);
    if (size && A(c, 1)) memcpy(bytes, AP(c, 1), size);
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 3), (int32_t)A(c, 4));
    if (k >= 0) {
        free(u->items[k].data);
        u->items[k].data = bytes;
        u->items[k].size = size;
        u->changed = 1;
    } else {
        append(u, A(c, 3), bytes, size);
        free(bytes);
    }
    pthread_mutex_unlock(&lock);
    finish(c, noErr);
}

BRIDGE(b_RemoveUserData)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 1), (int32_t)A(c, 2));
    if (k >= 0) remove_at(u, k);
    pthread_mutex_unlock(&lock);
    finish(c, k < 0 ? userDataItemNotFound : noErr);
}

BRIDGE(b_CountUserDataType)
{
    struct userdata *u = ud_of(A(c, 0));
    int n = 0;
    pthread_mutex_lock(&lock);
    for (int k = 0; u && k < u->count; ++k) n += u->items[k].type == A(c, 1);
    pthread_mutex_unlock(&lock);
    qt_set_error(u ? noErr : paramErr);
    R32(c, (uint32_t)n);
}

BRIDGE(b_GetNextUserDataType)
{
    struct userdata *u = ud_of(A(c, 0));
    uint32_t result = 0, current = A(c, 1);
    pthread_mutex_lock(&lock);
    int passed = current == 0;
    for (int k = 0; u && k < u->count && !result; ++k) {
        uint32_t type = u->items[k].type;
        int seen = 0;
        for (int j = 0; j < k; ++j) seen |= u->items[j].type == type;
        if (seen) continue;
        if (passed) result = type;
        else if (type == current) passed = 1;
    }
    pthread_mutex_unlock(&lock);
    qt_set_error(u ? noErr : paramErr);
    R32(c, result);
}

static int find_text(const struct item *it, int16_t region, uint32_t *at, uint32_t *length)
{
    uint32_t p = 0;
    while (p + 4 <= it->size) {
        uint32_t n = qt_be16(it->data + p);
        if (p + 4 + n > it->size) break;
        if (region == 0x7FFF || (int16_t)qt_be16(it->data + p + 2) == region) {
            *at = p;
            *length = n;
            return 1;
        }
        p += 4 + n;
    }
    return 0;
}

BRIDGE(b_AddUserDataText)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u || !A(c, 1)) {
        finish(c, paramErr);
        return;
    }
    uint32_t size;
    uint8_t *text = copy_handle(A(c, 1), &size);
    if (size > 0xffff) size = 0xffff;
    int16_t region = (int16_t)A(c, 4);
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 2), (int32_t)A(c, 3));
    struct item *it = k >= 0 ? &u->items[k] : append(u, A(c, 2), NULL, 0);
    uint32_t at = 0, length, old = find_text(it, region, &at, &length) ? 4 + length : 0;
    uint8_t *data = malloc(it->size - old + 4 + size);
    memcpy(data, it->data, at);
    qt_put16(data + at, (uint16_t)size);
    qt_put16(data + at + 2, (uint16_t)region);
    memcpy(data + at + 4, text, size);
    memcpy(data + at + 4 + size, it->data + at + old, it->size - at - old);
    free(it->data);
    it->data = data;
    it->size += 4 + size - old;
    pthread_mutex_unlock(&lock);
    free(text);
    finish(c, noErr);
}

BRIDGE(b_GetUserDataText)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 2), (int32_t)A(c, 3));
    uint32_t at, length;
    int32_t err = k < 0 || !find_text(&u->items[k], (int16_t)A(c, 4), &at, &length) ? userDataItemNotFound : noErr;
    if (!err && A(c, 1)) {
        uint8_t *text = malloc(length ? length : 1);
        memcpy(text, u->items[k].data + at + 4, length);
        pthread_mutex_unlock(&lock);
        err = qt_handle_set(A(c, 1), text, length);
        free(text);
    } else {
        pthread_mutex_unlock(&lock);
    }
    finish(c, err);
}

BRIDGE(b_RemoveUserDataText)
{
    struct userdata *u = ud_of(A(c, 0));
    if (!u) {
        finish(c, paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int k = find(u, A(c, 1), (int32_t)A(c, 2));
    uint32_t at, length;
    int32_t err = k < 0 || !find_text(&u->items[k], (int16_t)A(c, 3), &at, &length) ? userDataItemNotFound : noErr;
    if (!err) {
        struct item *it = &u->items[k];
        memmove(it->data + at, it->data + at + 4 + length, it->size - at - 4 - length);
        it->size -= 4 + length;
    }
    pthread_mutex_unlock(&lock);
    finish(c, err);
}

BRIDGE(b_NewUserDataFromHandle)
{
    uint32_t ud = qt_userdata_new(), size;
    uint8_t *bytes = copy_handle(A(c, 0), &size);
    qt_userdata_parse(ud, bytes, size);
    free(bytes);
    if (A(c, 1)) gw32(A(c, 1), ud);
    finish(c, noErr);
}

BRIDGE(b_PutUserDataIntoHandle)
{
    if (!ud_of(A(c, 0)) || !A(c, 1)) {
        finish(c, paramErr);
        return;
    }
    uint32_t size;
    uint8_t *bytes = qt_userdata_serialize(A(c, 0), &size);
    int32_t err = qt_handle_set(A(c, 1), bytes, size);
    free(bytes);
    finish(c, err);
}

int32_t qt_userdata_copy(uint32_t from, uint32_t to, uint32_t rule)
{
    struct userdata *s = ud_of(from), *d = ud_of(to);
    if (!s || !d) return paramErr;
    if (s == d) return noErr;
    pthread_mutex_lock(&lock);
    if (rule == kQTCopyUserDataReplace) clear(d);
    int copies = rule == kQTCopyUserDataReplace || rule == kQTCopyUserDataMerge;
    for (int k = 0; copies && k < s->count; ++k) append(d, s->items[k].type, s->items[k].data, s->items[k].size);
    pthread_mutex_unlock(&lock);
    return noErr;
}

BRIDGE(b_CopyUserData) { finish(c, qt_userdata_copy(A(c, 0), A(c, 1), A(c, 2))); }

static const struct bridge_def defs[] = {
    BFN("_NewUserData", b_NewUserData),
    BFN("_DisposeUserData", b_DisposeUserData),
    BFN("_AddUserData", b_AddUserData),
    BFN("_GetUserData", b_GetUserData),
    BFN("_GetUserDataItem", b_GetUserDataItem),
    BFN("_SetUserDataItem", b_SetUserDataItem),
    BFN("_RemoveUserData", b_RemoveUserData),
    BFN("_CountUserDataType", b_CountUserDataType),
    BFN("_GetNextUserDataType", b_GetNextUserDataType),
    BFN("_AddUserDataText", b_AddUserDataText),
    BFN("_GetUserDataText", b_GetUserDataText),
    BFN("_RemoveUserDataText", b_RemoveUserDataText),
    BFN("_NewUserDataFromHandle", b_NewUserDataFromHandle),
    BFN("_PutUserDataIntoHandle", b_PutUserDataIntoHandle),
    BFN("_CopyUserData", b_CopyUserData),
};

void qt_userdata_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
