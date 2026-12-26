#include "qt_rest.h"

#include <pthread.h>
#include <stdlib.h>

enum {
    FMT_UDTA = QT_FOURCC('u', 'd', 't', 'a'),
    FMT_MDTA = QT_FOURCC('m', 'd', 't', 'a'),
    FMT_ITMS = QT_FOURCC('i', 't', 'm', 's'),
    KEY_ITSK = QT_FOURCC('i', 't', 's', 'k'),
    KEY_ITLK = QT_FOURCC('i', 't', 'l', 'k'),
    KEY_COMN = QT_FOURCC('c', 'o', 'm', 'n'),
    OWNER_MOVIE = QT_FOURCC('m', 'o', 'o', 'v'),
    OWNER_TRACK = QT_FOURCC('t', 'r', 'a', 'k'),
    OWNER_MEDIA = QT_FOURCC('m', 'd', 'i', 'a'),
    CLASS_ITEM = QT_FOURCC('m', 'd', 'i', 't'),
    CLASS_META = QT_FOURCC('m', 'e', 't', 'a'),
    ID_VALUE = QT_FOURCC('v', 'a', 'l', 'u'),
    ID_TYPE = QT_FOURCC('d', 't', 'y', 'p'),
    ID_STORAGE = QT_FOURCC('s', 'f', 'm', 't'),
    ID_KEY = QT_FOURCC('k', 'e', 'y', ' '),
    ID_KEYFORMAT = QT_FOURCC('k', 'e', 'y', 'f'),
    ID_LOCALE = QT_FOURCC('l', 'o', 'c', ' '),
    ID_FORMATS = QT_FOURCC('f', 'm', 't', 's'),
    ID_OWNER_TYPE = QT_FOURCC('o', 'w', 'n', 't'),
    ID_OWNER = QT_FOURCC('o', 'w', 'n', 'r'),
    kQTMetaDataNoMoreItemsErr = -2177,
    kQTMetaDataInvalidItemErr = -2174,
    kQTMetaDataInvalidMetaDataErr = -2173,
    kQTMetaDataInvalidStorageFormatErr = -2175,
    kQTMetaDataInvalidKeyFormatErr = -2176,
    TYPE_BINARY = 0,
    TYPE_UTF8 = 1,
    TYPE_MAC_TEXT = 3,
    LANG_UNSPECIFIED = 0x7FFF,
    LANG_UNDETERMINED = 0x55C4,
};

#define UD_FLAG ((uint64_t)1 << 62)

struct item {
    uint64_t id;
    uint32_t storage, key_format;
    struct qt_blob key, value;
    uint32_t type;
    char locale[16];
};

struct store {
    uint32_t owner, owner_type;
    int refs;
    struct item *items;
    int count, capacity;
    struct store *next;
};

struct ref {
    struct qt_object o;
    struct store *store;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct store *stores;
static uint64_t next_item;

static const struct {
    uint32_t common, udta;
    const char *name;
} common_keys[] = {
    {QT_FOURCC('a', 'u', 't', 'h'), 0xA9617574, "author"},
    {QT_FOURCC('c', 'm', 'm', 't'), 0xA9636D74, "comment"},
    {QT_FOURCC('c', 'p', 'r', 't'), 0xA9637079, "copyright"},
    {QT_FOURCC('d', 't', 'o', 'r'), 0xA9646972, "director"},
    {QT_FOURCC('n', 'a', 'm', 'e'), 0xA96E616D, "displayname"},
    {QT_FOURCC('i', 'n', 'f', 'o'), 0xA9696E66, "information"},
    {QT_FOURCC('k', 'e', 'y', 'w'), 0xA96B6579, "keywords"},
    {QT_FOURCC('p', 'r', 'o', 'd'), 0xA9707264, "producer"},
    {QT_FOURCC('a', 'l', 'b', 'm'), 0xA9616C62, "album"},
    {QT_FOURCC('a', 'r', 't', 's'), 0xA9415254, "artist"},
    {QT_FOURCC('a', 'r', 't', 'w'), 0, "artwork"},
    {QT_FOURCC('d', 'e', 's', 'c'), 0xA9646573, "description"},
    {QT_FOURCC('g', 'e', 'n', 'r'), 0xA967656E, "genre"},
    {QT_FOURCC('s', 'o', 'f', 't'), 0xA9737772, "software"},
    {QT_FOURCC('c', 'h', 'a', 'p'), 0xA9636870, NULL},
    {QT_FOURCC('c', 'o', 'm', 'p'), 0xA9636F6D, NULL},
    {QT_FOURCC('o', 'r', 'i', 'f'), 0xA9666D74, NULL},
    {QT_FOURCC('o', 'r', 'i', 's'), 0xA9737263, NULL},
    {QT_FOURCC('p', 'e', 'r', 'f'), 0xA9707266, NULL},
    {QT_FOURCC('w', 'r', 't', 'r'), 0xA9777274, NULL},
};

int qt_metadata_common_key(unsigned index, uint32_t *common, uint32_t *udta)
{
    if (index >= sizeof(common_keys) / sizeof(common_keys[0])) return 0;
    *common = common_keys[index].common;
    *udta = common_keys[index].udta;
    return 1;
}

static int common_index(uint32_t key)
{
    for (size_t k = 0; k < sizeof(common_keys) / sizeof(common_keys[0]); ++k)
        if (common_keys[k].common == key) return (int)k;
    return -1;
}

static uint32_t owner_userdata(const struct store *s)
{
    if (s->owner_type == OWNER_MOVIE) {
        struct qt_movie *m = qt_movie_of(s->owner);
        return m ? m->userdata : 0;
    }
    if (s->owner_type == OWNER_TRACK) {
        struct qt_track *t = qt_track_of(s->owner);
        return t ? t->userdata : 0;
    }
    if (s->owner_type == OWNER_MEDIA) {
        struct qt_media *md = qt_media_of(s->owner);
        return md ? md->userdata : 0;
    }
    return 0;
}

static uint32_t owner_type_of(uint32_t owner)
{
    if (qt_movie_of(owner)) return OWNER_MOVIE;
    if (qt_track_of(owner)) return OWNER_TRACK;
    if (qt_media_of(owner)) return OWNER_MEDIA;
    return 0;
}

static struct store *store_new(uint32_t owner, uint32_t owner_type)
{
    struct store *s = calloc(1, sizeof(*s));
    s->owner = owner;
    s->owner_type = owner_type;
    s->refs = owner ? 1 : 0;
    s->next = stores;
    stores = s;
    return s;
}

static struct store *store_for(uint32_t owner, int create)
{
    for (struct store *s = stores; s; s = s->next)
        if (s->owner == owner && owner) return s;
    uint32_t type = owner_type_of(owner);
    return create && type ? store_new(owner, type) : NULL;
}

static void item_free(struct item *it)
{
    free(it->key.bytes);
    free(it->value.bytes);
}

static void store_release(struct store *s)
{
    if (--s->refs > 0) return;
    for (struct store **p = &stores; *p; p = &(*p)->next) {
        if (*p == s) {
            *p = s->next;
            break;
        }
    }
    for (int k = 0; k < s->count; ++k) item_free(&s->items[k]);
    free(s->items);
    free(s);
}

void qt_metadata_forget(uint32_t owner)
{
    pthread_mutex_lock(&lock);
    for (struct store *s = stores; s; s = s->next) {
        if (s->owner != owner || !owner) continue;
        s->owner = 0;
        store_release(s);
        break;
    }
    pthread_mutex_unlock(&lock);
}

void qt_metadata_owner_gone(struct qt_movie *m)
{
    for (int k = 0; k < m->ntracks; ++k) {
        qt_metadata_forget(m->tracks[k]->handle);
        if (m->tracks[k]->media) qt_metadata_forget(m->tracks[k]->media->handle);
    }
    qt_metadata_forget(m->handle);
}

static struct item *add_item(struct store *s, uint32_t storage, uint32_t key_format, const void *key, uint32_t key_size,
                             const void *value, uint32_t value_size, uint32_t type)
{
    if (s->count == s->capacity) {
        s->capacity = s->capacity ? s->capacity * 2 : 8;
        s->items = realloc(s->items, sizeof(*s->items) * (size_t)s->capacity);
    }
    struct item *it = &s->items[s->count++];
    memset(it, 0, sizeof(*it));
    it->id = ++next_item;
    it->storage = storage;
    it->key_format = key_format;
    qt_blob_set(&it->key, key, key_size);
    qt_blob_set(&it->value, value, value_size);
    it->type = type;
    return it;
}

static struct item *find_item(struct store *s, uint64_t id)
{
    for (int k = 0; s && k < s->count; ++k)
        if (s->items[k].id == id) return &s->items[k];
    return NULL;
}

struct view {
    uint64_t id;
    uint32_t storage, key_format, type;
    uint8_t *key;
    uint32_t key_size;
    uint8_t *value;
    uint32_t value_size;
    const char *locale;
    uint8_t key_native[4];
};

static void view_free(struct view *v)
{
    if (v->storage == FMT_UDTA) free(v->value);
}

static int user_view(uint32_t ud, int k, struct view *v)
{
    uint64_t id;
    uint32_t type, size;
    uint8_t *data;
    if (!qt_userdata_at(ud, k, &id, &type, &data, &size)) return 0;
    memset(v, 0, sizeof(*v));
    v->id = UD_FLAG | id;
    v->storage = FMT_UDTA;
    v->key_format = FMT_UDTA;
    memcpy(v->key_native, &type, 4);
    v->key = v->key_native;
    v->key_size = 4;
    v->locale = "";
    if ((type >> 24) == 0xA9) {
        uint32_t n = size >= 4 ? qt_be16(data) : 0, code = size >= 4 ? qt_be16(data + 2) : 0;
        v->type = code < 0x400 || code == LANG_UNSPECIFIED ? TYPE_MAC_TEXT : TYPE_UTF8;
        v->locale = code == 0 ? "en" : code == LANG_UNDETERMINED ? "  " : "";
        if (n > size - 4) n = size >= 4 ? size - 4 : 0;
        memmove(data, data + 4, n);
        v->value_size = n;
    } else {
        v->type = TYPE_BINARY;
        v->value_size = size;
    }
    v->value = data;
    return 1;
}

static void item_view(const struct item *it, struct view *v)
{
    memset(v, 0, sizeof(*v));
    v->id = it->id;
    v->storage = it->storage;
    v->key_format = it->key_format;
    v->type = it->type;
    v->key = it->key.bytes;
    v->key_size = it->key.size;
    v->value = it->value.bytes;
    v->value_size = it->value.size;
    v->locale = it->locale;
}

static int key_bytes_match(const struct view *v, const uint8_t *key, uint32_t size)
{
    return v->key_size == size && (!size || !memcmp(v->key, key, size));
}

static int matches(const struct view *v, uint32_t storage, uint32_t key_format, const uint8_t *key, uint32_t key_size)
{
    if (storage && v->storage != storage) return 0;
    if (!key_format) return !key || !key_size || key_bytes_match(v, key, key_size);
    if (key_format == KEY_COMN) {
        if (!key || !key_size) return 1;
        if (key_size != 4) return 0;
        uint32_t common;
        memcpy(&common, key, 4);
        int k = common_index(common);
        if (k < 0) return 0;
        if (v->storage == FMT_UDTA || (v->storage == FMT_ITMS && v->key_format == KEY_ITSK)) {
            uint32_t code = common_keys[k].udta;
            if (!code && common == QT_FOURCC('a', 'r', 't', 'w') && v->storage == FMT_ITMS)
                code = QT_FOURCC('c', 'o', 'v', 'r');
            uint8_t native[4];
            memcpy(native, &code, 4);
            return code && key_bytes_match(v, native, 4);
        }
        if (v->storage == FMT_MDTA && common_keys[k].name) {
            char name[64];
            snprintf(name, sizeof(name), "com.apple.quicktime.%s", common_keys[k].name);
            return key_bytes_match(v, (const uint8_t *)name, (uint32_t)strlen(name));
        }
        return 0;
    }
    if (v->key_format != key_format) return 0;
    return !key || !key_size || key_bytes_match(v, key, key_size);
}

static int view_at(struct store *s, int index, struct view *v)
{
    uint32_t ud = owner_userdata(s);
    int nud = ud ? qt_userdata_count_all(ud) : 0;
    if (index < nud) return user_view(ud, index, v);
    index -= nud;
    for (int pass = 0; pass < 2; ++pass) {
        uint32_t want = pass ? FMT_ITMS : FMT_MDTA;
        for (int k = 0; k < s->count; ++k) {
            if (s->items[k].storage != want) continue;
            if (!index--) {
                item_view(&s->items[k], v);
                return 1;
            }
        }
    }
    return 0;
}

static int find_view(struct store *s, uint64_t id, struct view *v)
{
    for (int k = 0; view_at(s, k, v); ++k) {
        if (v->id == id) return 1;
        view_free(v);
    }
    return 0;
}

static struct ref *ref_of(uint32_t h) { return qt_object_of(h, QT_KIND_METADATA); }

static void destroy_ref(void *self)
{
    struct ref *r = self;
    pthread_mutex_lock(&lock);
    store_release(r->store);
    pthread_mutex_unlock(&lock);
}

static uint32_t new_ref(struct store *s)
{
    struct ref *r = qt_object_new(sizeof(*r), QT_KIND_METADATA, destroy_ref);
    r->store = s;
    ++s->refs;
    return r->o.handle;
}

static void copy_metadata(struct gcall *c, uint32_t owner, int valid, int32_t invalid)
{
    uint32_t out = A(c, 1);
    if (!valid || !out) {
        qt_clear32(out);
        R32(c, (uint32_t)(valid ? paramErr : invalid));
        return;
    }
    pthread_mutex_lock(&lock);
    gw32(out, new_ref(store_for(owner, 1)));
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_QTCopyMovieMetaData) { copy_metadata(c, A(c, 0), qt_movie_of(A(c, 0)) != NULL, invalidMovie); }
BRIDGE(b_QTCopyTrackMetaData) { copy_metadata(c, A(c, 0), qt_track_of(A(c, 0)) != NULL, invalidTrack); }
BRIDGE(b_QTCopyMediaMetaData) { copy_metadata(c, A(c, 0), qt_media_of(A(c, 0)) != NULL, invalidMedia); }
BRIDGE(b_QTMetaDataRetain) { R32(c, qt_object_retain(A(c, 0), QT_KIND_METADATA)); }
BRIDGE(b_QTMetaDataRelease) { qt_object_release(A(c, 0), QT_KIND_METADATA); }

static const uint8_t *key_arg(uint32_t key, uint32_t size) { return key && size ? g2h(key) : NULL; }

BRIDGE(b_QTMetaDataGetNextItem)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t storage = A(c, 1), key_format = A(c, 4), key = A(c, 5), key_size = A(c, 6), out = A(c, 7);
    uint64_t current = AQ(c, 2);
    if (!r || !out) {
        qt_clear64(out);
        R32(c, (uint32_t)(r ? paramErr : kQTMetaDataInvalidMetaDataErr));
        return;
    }
    pthread_mutex_lock(&lock);
    struct view v;
    int started = current == 0, found = 0;
    for (int k = 0; !found && view_at(r->store, k, &v); ++k) {
        if (started && matches(&v, storage, key_format, key_arg(key, key_size), key_size)) {
            gw64(out, v.id);
            found = 1;
        }
        if (v.id == current) started = 1;
        view_free(&v);
    }
    pthread_mutex_unlock(&lock);
    if (!found) gw64(out, 0);
    R32(c, (uint32_t)(found ? noErr : kQTMetaDataNoMoreItemsErr));
}

BRIDGE(b_QTMetaDataGetItemCountWithKey)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t storage = A(c, 1), key_format = A(c, 2), key = A(c, 3), key_size = A(c, 4), out = A(c, 5);
    if (!r || !out) {
        qt_clear32(out);
        R32(c, (uint32_t)(r ? paramErr : kQTMetaDataInvalidMetaDataErr));
        return;
    }
    uint32_t n = 0;
    pthread_mutex_lock(&lock);
    struct view v;
    for (int k = 0; view_at(r->store, k, &v); ++k) {
        n += (uint32_t)matches(&v, storage, key_format, key_arg(key, key_size), key_size);
        view_free(&v);
    }
    pthread_mutex_unlock(&lock);
    gw32(out, n);
    R32(c, noErr);
}

static int key_format_ok(uint32_t storage, uint32_t key_format)
{
    if (key_format == KEY_COMN) return 1;
    if (storage == FMT_UDTA) return key_format == FMT_UDTA;
    if (storage == FMT_MDTA) return key_format == FMT_MDTA || key_format == FMT_UDTA;
    return key_format == KEY_ITSK || key_format == KEY_ITLK;
}

static int32_t resolve_common(uint32_t storage, uint32_t *key_format, const uint8_t **key, uint32_t *key_size,
                              uint8_t buffer[64])
{
    if (*key_format != KEY_COMN) return noErr;
    if (*key_size != 4) return paramErr;
    uint32_t common;
    memcpy(&common, *key, 4);
    int k = common_index(common);
    if (k < 0) return paramErr;
    if (storage == FMT_MDTA) {
        if (!common_keys[k].name) return kQTMetaDataInvalidKeyFormatErr;
        snprintf((char *)buffer, 64, "com.apple.quicktime.%s", common_keys[k].name);
        *key_size = (uint32_t)strlen((char *)buffer);
        *key_format = FMT_MDTA;
    } else {
        uint32_t code = common_keys[k].udta;
        if (!code && storage == FMT_ITMS && common == QT_FOURCC('a', 'r', 't', 'w')) code = QT_FOURCC('c', 'o', 'v', 'r');
        if (!code) return kQTMetaDataInvalidKeyFormatErr;
        memcpy(buffer, &code, 4);
        *key_size = 4;
        *key_format = storage == FMT_UDTA ? FMT_UDTA : KEY_ITSK;
    }
    *key = buffer;
    return noErr;
}

static uint8_t *text_entry(const void *value, uint32_t *size, uint32_t data_type)
{
    if (*size > 0xFFFF) *size = 0xFFFF;
    uint8_t *entry = malloc(*size + 4);
    qt_put16(entry, (uint16_t)*size);
    qt_put16(entry + 2, data_type == TYPE_MAC_TEXT ? LANG_UNSPECIFIED : LANG_UNDETERMINED);
    if (*size) memcpy(entry + 4, value, *size);
    *size += 4;
    return entry;
}

static uint64_t add_user_item(uint32_t ud, uint32_t type, const uint8_t *value, uint32_t size, uint32_t data_type)
{
    if ((type >> 24) != 0xA9) return qt_userdata_append(ud, type, value, size);
    uint8_t *entry = text_entry(value, &size, data_type);
    uint64_t id = qt_userdata_append(ud, type, entry, size);
    free(entry);
    return id;
}

BRIDGE(b_QTMetaDataAddItem)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t storage = A(c, 1), key_format = A(c, 2), key_size = A(c, 4), value_size = A(c, 6), type = A(c, 7);
    uint32_t out = A(c, 8);
    const uint8_t *key = key_arg(A(c, 3), key_size), *value = A(c, 5) ? g2h(A(c, 5)) : NULL;
    int32_t err = noErr;
    if (!r) err = kQTMetaDataInvalidMetaDataErr;
    else if (storage != FMT_UDTA && storage != FMT_MDTA && storage != FMT_ITMS) err = kQTMetaDataInvalidStorageFormatErr;
    else if (!key_format_ok(storage, key_format)) err = kQTMetaDataInvalidKeyFormatErr;
    else if (!key || (value_size && !value)) err = paramErr;
    uint8_t buffer[64];
    if (!err) err = resolve_common(storage, &key_format, &key, &key_size, buffer);
    if (!err && (storage == FMT_UDTA || key_format == KEY_ITSK) && key_size != 4) err = paramErr;
    if (!err && storage == FMT_UDTA && !owner_userdata(r->store)) err = kQTMetaDataInvalidStorageFormatErr;
    if (err) {
        qt_clear64(out);
        R32(c, (uint32_t)err);
        return;
    }
    pthread_mutex_lock(&lock);
    uint64_t id;
    if (storage == FMT_UDTA) {
        uint32_t code;
        memcpy(&code, key, 4);
        if ((code >> 24) == 0xA9 && type == TYPE_BINARY) {
            pthread_mutex_unlock(&lock);
            qt_clear64(out);
            R32(c, (uint32_t)paramErr);
            return;
        }
        id = UD_FLAG | add_user_item(owner_userdata(r->store), code, value, value_size, type);
    } else {
        id = add_item(r->store, storage, key_format, key, key_size, value, value_size, type)->id;
    }
    pthread_mutex_unlock(&lock);
    if (out) gw64(out, id);
    R32(c, noErr);
}

static int user_index(struct store *s, uint64_t id)
{
    uint32_t ud = owner_userdata(s);
    return ud && (id & UD_FLAG) ? qt_userdata_find_id(ud, id & ~UD_FLAG) : -1;
}

static int32_t set_value(struct store *s, uint64_t id, const void *value, uint32_t size, const uint32_t *type)
{
    struct item *it = find_item(s, id);
    if (it) {
        qt_blob_set(&it->value, value, size);
        if (type) it->type = *type;
        return noErr;
    }
    int k = user_index(s, id);
    uint32_t ud = owner_userdata(s), code;
    if (k < 0 || !qt_userdata_at(ud, k, NULL, &code, NULL, NULL)) return kQTMetaDataInvalidItemErr;
    if ((code >> 24) != 0xA9) {
        qt_userdata_replace_at(ud, k, value, size);
        return noErr;
    }
    struct view v;
    uint32_t kind = type ? *type : user_view(ud, k, &v) ? v.type : TYPE_MAC_TEXT;
    if (!type) view_free(&v);
    uint8_t *entry = text_entry(value, &size, kind);
    qt_userdata_replace_at(ud, k, entry, size);
    free(entry);
    return noErr;
}

BRIDGE(b_QTMetaDataSetItem)
{
    struct ref *r = ref_of(A(c, 0));
    uint64_t id = AQ(c, 1);
    uint32_t value = A(c, 3), size = A(c, 4), type = A(c, 5);
    if (!r) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    if (size && !value) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int32_t err = set_value(r->store, id, size ? g2h(value) : NULL, size, &type);
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

static int remove_id(struct store *s, uint64_t id)
{
    for (int k = 0; k < s->count; ++k) {
        if (s->items[k].id != id) continue;
        item_free(&s->items[k]);
        memmove(s->items + k, s->items + k + 1, sizeof(*s->items) * (size_t)(s->count - k - 1));
        --s->count;
        return 1;
    }
    int k = user_index(s, id);
    if (k < 0) return 0;
    qt_userdata_remove_at(owner_userdata(s), k);
    return 1;
}

BRIDGE(b_QTMetaDataRemoveItem)
{
    struct ref *r = ref_of(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int ok = remove_id(r->store, AQ(c, 1));
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)(ok ? noErr : kQTMetaDataInvalidItemErr));
}

BRIDGE(b_QTMetaDataRemoveItemsWithKey)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t storage = A(c, 1), key_format = A(c, 2), key = A(c, 3), key_size = A(c, 4);
    if (!r) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    for (;;) {
        struct view v;
        uint64_t victim = 0;
        for (int k = 0; !victim && view_at(r->store, k, &v); ++k) {
            if (matches(&v, storage, key_format, key_arg(key, key_size), key_size)) victim = v.id;
            view_free(&v);
        }
        if (!victim || !remove_id(r->store, victim)) break;
    }
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_QTMetaDataGetItemValue)
{
    struct ref *r = ref_of(A(c, 0));
    uint64_t id = AQ(c, 1);
    uint32_t out = A(c, 3), size = A(c, 4), actual = A(c, 5);
    if (!r) {
        qt_clear32(actual);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct view v;
    int found = find_view(r->store, id, &v);
    if (found) {
        uint32_t n = v.value_size < size ? v.value_size : size;
        if (out && n) memcpy(g2h(out), v.value, n);
        if (actual) gw32(actual, v.value_size);
        view_free(&v);
    } else {
        qt_clear32(actual);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)(found ? noErr : kQTMetaDataInvalidItemErr));
}

struct value {
    uint32_t type, size, flags;
    uint8_t bytes[256];
    const uint8_t *large;
};

static int item_property(const struct view *v, uint32_t id, struct value *out)
{
    memset(out, 0, sizeof(*out));
    out->flags = QT_PF_GET_NOW;
    switch (id) {
    case ID_VALUE:
        out->type = QT_FOURCC('b', 'b', 'u', 'f');
        out->size = v->value_size;
        out->large = v->value;
        out->flags |= QT_PF_SET_NOW;
        return 1;
    case ID_TYPE:
        out->type = QT_PT_UI32;
        out->size = 4;
        memcpy(out->bytes, &v->type, 4);
        out->flags |= v->storage == FMT_UDTA ? 0 : QT_PF_SET_NOW;
        return 1;
    case ID_STORAGE:
        out->type = QT_PT_CODE;
        out->size = 4;
        memcpy(out->bytes, &v->storage, 4);
        return 1;
    case ID_KEY:
        out->type = v->key_size == 4 && (v->key_format == FMT_UDTA || v->key_format == KEY_ITSK) ? QT_PT_CODE : QT_PT_DATA;
        out->size = v->key_size;
        out->large = v->key;
        return 1;
    case ID_KEYFORMAT:
        out->type = v->storage == FMT_ITMS ? v->key_format : QT_PT_CODE;
        out->size = 4;
        memcpy(out->bytes, &v->key_format, 4);
        return 1;
    case ID_LOCALE:
        out->type = QT_FOURCC('c', 's', 't', 'r');
        out->size = v->locale[0] ? (uint32_t)strlen(v->locale) + 1 : 0;
        memcpy(out->bytes, v->locale, out->size);
        out->flags |= QT_PF_SET_NOW;
        return 1;
    }
    return 0;
}

BRIDGE(b_QTMetaDataGetItemPropertyInfo)
{
    struct ref *r = ref_of(A(c, 0));
    uint64_t id = AQ(c, 1);
    if (!r) {
        qt_prop_info(A(c, 5), A(c, 6), A(c, 7), 0, 0, 0);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct view v;
    int32_t err = kQTMetaDataInvalidItemErr;
    if (find_view(r->store, id, &v)) {
        struct value p;
        err = A(c, 3) == CLASS_ITEM && item_property(&v, A(c, 4), &p) ? noErr : kQTPropertyNotSupportedErr;
        if (!err) qt_prop_info(A(c, 5), A(c, 6), A(c, 7), p.type, p.size, p.flags);
        view_free(&v);
    }
    if (err) qt_prop_info(A(c, 5), A(c, 6), A(c, 7), 0, 0, 0);
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTMetaDataGetItemProperty)
{
    struct ref *r = ref_of(A(c, 0));
    uint64_t id = AQ(c, 1);
    uint32_t size = A(c, 5), out = A(c, 6), used = A(c, 7);
    if (!r) {
        qt_clear32(used);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct view v;
    int32_t err = kQTMetaDataInvalidItemErr;
    if (find_view(r->store, id, &v)) {
        struct value p;
        if (A(c, 3) != CLASS_ITEM || !item_property(&v, A(c, 4), &p)) {
            err = kQTPropertyNotSupportedErr;
        } else {
            int variable = A(c, 4) == ID_VALUE || A(c, 4) == ID_KEY || A(c, 4) == ID_LOCALE;
            err = qt_prop_out(size, out, used, p.large ? p.large : p.bytes, p.size, variable);
        }
        view_free(&v);
    }
    if (err) qt_clear32(used);
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTMetaDataSetItemProperty)
{
    struct ref *r = ref_of(A(c, 0));
    uint64_t id = AQ(c, 1);
    uint32_t cls = A(c, 3), pid = A(c, 4), size = A(c, 5), in = A(c, 6);
    if (!r) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int32_t err = noErr;
    struct item *it = find_item(r->store, id);
    struct view v;
    int is_user = !it && find_view(r->store, id, &v);
    if (is_user) view_free(&v);
    if (!it && !is_user) err = kQTMetaDataInvalidItemErr;
    else if (cls != CLASS_ITEM) err = kQTPropertyNotSupportedErr;
    else if (pid == ID_STORAGE) err = kQTPropertyReadOnlyErr;
    else if (pid != ID_VALUE && pid != ID_TYPE && pid != ID_KEY && pid != ID_KEYFORMAT && pid != ID_LOCALE) err = kQTPropertyNotSupportedErr;
    else if (size && !in) err = paramErr;
    else if (pid == ID_VALUE) err = set_value(r->store, id, size ? g2h(in) : NULL, size, NULL);
    else if (is_user) err = pid == ID_LOCALE || pid == ID_KEYFORMAT ? kQTPropertyReadOnlyErr : paramErr;
    if (!err && is_user && pid == ID_KEY) err = paramErr;
    if (!err && is_user && pid == ID_TYPE) err = kQTPropertyReadOnlyErr;
    if (!err && pid != ID_VALUE) {
        if (pid == ID_TYPE) {
            if (size != 4) err = kQTPropertyBadValueSizeErr;
            else it->type = gr32(in);
        } else if (pid == ID_KEY) {
            qt_blob_set(&it->key, size ? g2h(in) : NULL, size);
        } else if (pid == ID_KEYFORMAT) {
            if (size != 4) err = kQTPropertyBadValueSizeErr;
            else if (!key_format_ok(it->storage, gr32(in)) || gr32(in) == KEY_COMN) err = kQTMetaDataInvalidKeyFormatErr;
            else it->key_format = gr32(in);
        } else {
            uint32_t n = size < sizeof(it->locale) - 1 ? size : (uint32_t)sizeof(it->locale) - 1;
            memset(it->locale, 0, sizeof(it->locale));
            if (n) memcpy(it->locale, g2h(in), n);
        }
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTMetaDataGetPropertyInfo)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t cls = A(c, 1), id = A(c, 2);
    if (!r) {
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    uint32_t size = 0, type = 0;
    if (cls == CLASS_META && id == ID_FORMATS) {
        type = QT_PT_DATA;
        size = r->store->owner_type == OWNER_MOVIE ? 12 : 8;
    } else if (cls == CLASS_META && id == ID_OWNER_TYPE) {
        type = QT_PT_CODE;
        size = 4;
    } else if (cls == CLASS_META && id == ID_OWNER) {
        type = QT_PT_PTR;
        size = 4;
    } else {
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)kQTPropertyNotSupportedErr);
        return;
    }
    qt_prop_info(A(c, 3), A(c, 4), A(c, 5), type, size, QT_PF_GET_NOW);
    R32(c, noErr);
}

BRIDGE(b_QTMetaDataGetProperty)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t cls = A(c, 1), id = A(c, 2), size = A(c, 3), out = A(c, 4), used = A(c, 5);
    if (!r) {
        qt_clear32(used);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    int32_t err;
    if (cls == CLASS_META && id == ID_FORMATS) {
        uint32_t formats[3] = {FMT_UDTA, FMT_MDTA, FMT_ITMS};
        err = qt_prop_out(size, out, used, formats, r->store->owner_type == OWNER_MOVIE ? 12 : 8, 1);
    } else if (cls == CLASS_META && id == ID_OWNER_TYPE) {
        uint32_t type = r->store->owner ? r->store->owner_type : 0;
        err = qt_prop_out(size, out, used, &type, 4, 0);
    } else if (cls == CLASS_META && id == ID_OWNER) {
        err = qt_prop_out(size, out, used, &r->store->owner, 4, 0);
    } else {
        err = kQTPropertyNotSupportedErr;
    }
    if (err) qt_clear32(used);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTMetaDataSetProperty)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t cls = A(c, 1), id = A(c, 2);
    if (!r) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    int known = cls == CLASS_META && (id == ID_FORMATS || id == ID_OWNER_TYPE || id == ID_OWNER);
    R32(c, (uint32_t)(known ? kQTPropertyReadOnlyErr : kQTPropertyNotSupportedErr));
}

struct out {
    uint8_t *p;
    uint32_t n;
};

static void put(struct out *o, const void *bytes, uint32_t n)
{
    o->p = realloc(o->p, o->n + n + 1);
    if (n) memcpy(o->p + o->n, bytes, n);
    o->n += n;
}

static uint32_t open_atom(struct out *o, uint32_t type)
{
    uint8_t h[8] = {0};
    qt_put32(h + 4, type);
    put(o, h, 8);
    return o->n - 8;
}

static void close_atom(struct out *o, uint32_t at) { qt_put32(o->p + at, o->n - at); }

static void put32(struct out *o, uint32_t v)
{
    uint8_t b[4];
    qt_put32(b, v);
    put(o, b, 4);
}

static void put_hdlr(struct out *o, uint32_t handler)
{
    uint32_t at = open_atom(o, QT_FOURCC('h', 'd', 'l', 'r'));
    put32(o, 0);
    put32(o, 0);
    put32(o, handler);
    put32(o, 0);
    put32(o, 0);
    put32(o, 0);
    uint8_t zero = 0;
    put(o, &zero, 1);
    close_atom(o, at);
}

static uint32_t locale_word(const char *locale)
{
    if (!locale || strlen(locale) < 2) return 0;
    uint32_t language = (uint32_t)(uint8_t)locale[0] << 8 | (uint8_t)locale[1], country = 0;
    if (strlen(locale) >= 5 && locale[2] == '_') country = (uint32_t)(uint8_t)locale[3] << 8 | (uint8_t)locale[4];
    return country << 16 | language;
}

static void locale_text(uint32_t word, char out[16])
{
    memset(out, 0, 16);
    uint32_t language = word & 0xFFFF, country = word >> 16;
    if (language >= 0x2020 && (language & 0xFF) >= 0x20) {
        out[0] = (char)(language >> 8);
        out[1] = (char)language;
        if (country >= 0x2020 && (country & 0xFF) >= 0x20) {
            out[2] = '_';
            out[3] = (char)(country >> 8);
            out[4] = (char)country;
        }
    }
}

static void put_data(struct out *o, const struct item *it)
{
    uint32_t at = open_atom(o, QT_FOURCC('d', 'a', 't', 'a'));
    put32(o, it->type & 0xFFFFFF);
    put32(o, locale_word(it->locale));
    put(o, it->value.bytes, it->value.size);
    close_atom(o, at);
}

static uint8_t *quicktime_atom(struct store *s, uint32_t *size)
{
    int n = 0;
    for (int k = 0; k < s->count; ++k) n += s->items[k].storage == FMT_MDTA;
    *size = 0;
    if (!n) return NULL;
    struct out o = {0};
    uint32_t meta = open_atom(&o, QT_FOURCC('m', 'e', 't', 'a'));
    put_hdlr(&o, FMT_MDTA);
    uint32_t keys = open_atom(&o, QT_FOURCC('k', 'e', 'y', 's'));
    put32(&o, 0);
    put32(&o, (uint32_t)n);
    for (int k = 0; k < s->count; ++k) {
        const struct item *it = &s->items[k];
        if (it->storage != FMT_MDTA) continue;
        put32(&o, 8 + it->key.size);
        put32(&o, it->key_format);
        put(&o, it->key.bytes, it->key.size);
    }
    close_atom(&o, keys);
    uint32_t ilst = open_atom(&o, QT_FOURCC('i', 'l', 's', 't')), index = 0;
    for (int k = 0; k < s->count; ++k) {
        const struct item *it = &s->items[k];
        if (it->storage != FMT_MDTA) continue;
        uint32_t entry = open_atom(&o, ++index);
        put_data(&o, it);
        close_atom(&o, entry);
    }
    close_atom(&o, ilst);
    close_atom(&o, meta);
    *size = o.n;
    return o.p;
}

static uint8_t *itunes_atom(struct store *s, uint32_t *size)
{
    int n = 0;
    for (int k = 0; k < s->count; ++k) n += s->items[k].storage == FMT_ITMS;
    *size = 0;
    if (!n) return NULL;
    struct out o = {0};
    uint32_t meta = open_atom(&o, QT_FOURCC('m', 'e', 't', 'a'));
    put32(&o, 0);
    put_hdlr(&o, QT_FOURCC('m', 'd', 'i', 'r'));
    uint32_t ilst = open_atom(&o, QT_FOURCC('i', 'l', 's', 't'));
    for (int k = 0; k < s->count; ++k) {
        const struct item *it = &s->items[k];
        if (it->storage != FMT_ITMS) continue;
        if (it->key_format == KEY_ITSK && it->key.size == 4) {
            uint32_t code;
            memcpy(&code, it->key.bytes, 4);
            uint32_t entry = open_atom(&o, code);
            put_data(&o, it);
            close_atom(&o, entry);
            continue;
        }
        uint32_t entry = open_atom(&o, QT_FOURCC('-', '-', '-', '-'));
        const uint8_t *key = it->key.bytes;
        uint32_t key_size = it->key.size, split = key_size;
        for (uint32_t i = 0; i < key_size; ++i)
            if (key[i] == ':') split = i;
        uint32_t mean = open_atom(&o, QT_FOURCC('m', 'e', 'a', 'n'));
        put32(&o, 0);
        put(&o, key, split < key_size ? split : 0);
        close_atom(&o, mean);
        uint32_t name = open_atom(&o, QT_FOURCC('n', 'a', 'm', 'e'));
        put32(&o, 0);
        put(&o, split < key_size ? key + split + 1 : key, split < key_size ? key_size - split - 1 : key_size);
        close_atom(&o, name);
        put_data(&o, it);
        close_atom(&o, entry);
    }
    close_atom(&o, ilst);
    close_atom(&o, meta);
    *size = o.n;
    return o.p;
}

uint8_t *qt_metadata_atom(uint32_t owner, uint32_t format, uint32_t *size)
{
    *size = 0;
    pthread_mutex_lock(&lock);
    struct store *s = store_for(owner, 0);
    uint8_t *bytes = s ? (format == FMT_ITMS ? itunes_atom(s, size) : quicktime_atom(s, size)) : NULL;
    pthread_mutex_unlock(&lock);
    return bytes;
}

static const uint8_t *child(const uint8_t *p, uint32_t n, uint32_t *at, uint32_t *type, uint32_t *size)
{
    if (*at + 8 > n) return NULL;
    uint32_t s = qt_be32(p + *at);
    if (s < 8 || *at + s > n) return NULL;
    *type = qt_be32(p + *at + 4);
    *size = s - 8;
    const uint8_t *body = p + *at + 8;
    *at += s;
    return body;
}

static const uint8_t *find(const uint8_t *p, uint32_t n, uint32_t want, uint32_t *size)
{
    uint32_t at = 0, type;
    const uint8_t *body;
    while ((body = child(p, n, &at, &type, size)))
        if (type == want) return body;
    return NULL;
}

static void add_data_items(struct store *s, uint32_t storage, uint32_t key_format, const uint8_t *key,
                           uint32_t key_size, const uint8_t *entry, uint32_t n)
{
    uint32_t at = 0, type, size;
    const uint8_t *body;
    while ((body = child(entry, n, &at, &type, &size))) {
        if (type != QT_FOURCC('d', 'a', 't', 'a') || size < 8) continue;
        struct item *it = add_item(s, storage, key_format, key, key_size, body + 8, size - 8, qt_be32(body) & 0xFFFFFF);
        locale_text(qt_be32(body + 4), it->locale);
    }
}

static int parse_quicktime(struct store *s, const uint8_t *body, uint32_t n)
{
    uint32_t hn, kn, ln;
    const uint8_t *hdlr = find(body, n, QT_FOURCC('h', 'd', 'l', 'r'), &hn);
    if (!hdlr && n >= 4) {
        body += 4;
        n -= 4;
        hdlr = find(body, n, QT_FOURCC('h', 'd', 'l', 'r'), &hn);
    }
    if (!hdlr || hn < 12 || qt_be32(hdlr + 8) != FMT_MDTA) return 0;
    const uint8_t *keys = find(body, n, QT_FOURCC('k', 'e', 'y', 's'), &kn);
    const uint8_t *ilst = find(body, n, QT_FOURCC('i', 'l', 's', 't'), &ln);
    if (!keys || kn < 8) return 1;
    uint32_t count = qt_be32(keys + 4), at = 8;
    const uint8_t **key_ptr = calloc(count + 1, sizeof(*key_ptr));
    uint32_t *key_len = calloc(count + 1, sizeof(*key_len));
    for (uint32_t k = 0; k < count && at + 8 <= kn; ++k) {
        uint32_t size = qt_be32(keys + at);
        if (size < 8 || at + size > kn) break;
        key_ptr[k] = keys + at + 8;
        key_len[k] = size - 8;
        at += size;
    }
    uint32_t it_at = 0, type, size;
    const uint8_t *entry;
    while (ilst && (entry = child(ilst, ln, &it_at, &type, &size))) {
        if (type < 1 || type > count || !key_ptr[type - 1]) continue;
        add_data_items(s, FMT_MDTA, qt_be32(key_ptr[type - 1] - 4) == FMT_UDTA ? FMT_UDTA : FMT_MDTA, key_ptr[type - 1], key_len[type - 1], entry, size);
    }
    free(key_ptr);
    free(key_len);
    return 1;
}

static int parse_itunes(struct store *s, const uint8_t *body, uint32_t n)
{
    if (n < 4) return 0;
    body += 4;
    n -= 4;
    uint32_t hn, ln;
    const uint8_t *hdlr = find(body, n, QT_FOURCC('h', 'd', 'l', 'r'), &hn);
    if (!hdlr || hn < 12 || qt_be32(hdlr + 8) != QT_FOURCC('m', 'd', 'i', 'r')) return 0;
    const uint8_t *ilst = find(body, n, QT_FOURCC('i', 'l', 's', 't'), &ln);
    uint32_t at = 0, type, size;
    const uint8_t *entry;
    while (ilst && (entry = child(ilst, ln, &at, &type, &size))) {
        if (type != QT_FOURCC('-', '-', '-', '-')) {
            uint8_t key[4];
            memcpy(key, &type, 4);
            add_data_items(s, FMT_ITMS, KEY_ITSK, key, 4, entry, size);
            continue;
        }
        uint32_t mn = 0, nn = 0;
        const uint8_t *mean = find(entry, size, QT_FOURCC('m', 'e', 'a', 'n'), &mn);
        const uint8_t *name = find(entry, size, QT_FOURCC('n', 'a', 'm', 'e'), &nn);
        if (!name || nn < 4) continue;
        uint32_t ms = mean && mn >= 4 ? mn - 4 : 0, ns = nn - 4;
        uint8_t *key = malloc(ms + ns + 2);
        uint32_t ks = 0;
        if (ms) {
            memcpy(key, mean + 4, ms);
            key[ms] = ':';
            ks = ms + 1;
        }
        memcpy(key + ks, name + 4, ns);
        ks += ns;
        add_data_items(s, FMT_ITMS, KEY_ITLK, key, ks, entry, size);
        free(key);
    }
    return 1;
}

void qt_metadata_load(uint32_t owner, const uint8_t *body, uint32_t size)
{
    pthread_mutex_lock(&lock);
    struct store *s = store_for(owner, 1);
    if (s) parse_quicktime(s, body, size);
    pthread_mutex_unlock(&lock);
}

void qt_metadata_take_itunes(uint32_t owner, uint32_t userdata)
{
    pthread_mutex_lock(&lock);
    for (int k = qt_userdata_count_all(userdata) - 1; k >= 0; --k) {
        uint32_t type, size;
        uint8_t *data;
        if (!qt_userdata_at(userdata, k, NULL, &type, &data, &size)) continue;
        struct store *s = type == QT_FOURCC('m', 'e', 't', 'a') ? store_for(owner, 1) : NULL;
        if (s && parse_itunes(s, data, size)) qt_userdata_remove_at(userdata, k);
        free(data);
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_QTMetaDataGetBytes)
{
    struct ref *r = ref_of(A(c, 0));
    uint32_t size = A(c, 1), out = A(c, 2), needed_out = A(c, 3);
    if (!r) {
        qt_clear32(needed_out);
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    uint32_t n = 0;
    uint8_t *bytes = quicktime_atom(r->store, &n);
    if (!bytes) {
        struct out o = {0};
        uint32_t meta = open_atom(&o, QT_FOURCC('m', 'e', 't', 'a'));
        put_hdlr(&o, FMT_MDTA);
        close_atom(&o, meta);
        bytes = o.p;
        n = o.n;
    }
    pthread_mutex_unlock(&lock);
    if (needed_out) gw32(needed_out, n);
    if (out && size >= n) memcpy(g2h(out), bytes, n);
    free(bytes);
    R32(c, noErr);
}

BRIDGE(b_QTMetaDataCreateFromBuffer)
{
    uint32_t bytes = A(c, 0), size = A(c, 1), out = A(c, 2);
    if (out) gw32(out, 0);
    if (!bytes || size < 8 || !out || qt_be32(g2h(bytes)) > size || qt_be32((uint8_t *)g2h(bytes) + 4) != CLASS_META) {
        R32(c, (uint32_t)kQTMetaDataInvalidMetaDataErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct store *s = store_new(0, 0);
    int ok = parse_quicktime(s, (uint8_t *)g2h(bytes) + 8, qt_be32(g2h(bytes)) - 8);
    uint32_t handle = ok ? new_ref(s) : 0;
    if (!ok) {
        s->refs = 1;
        store_release(s);
    }
    pthread_mutex_unlock(&lock);
    gw32(out, handle);
    R32(c, (uint32_t)(ok ? noErr : kQTMetaDataInvalidMetaDataErr));
}

static const struct bridge_def defs[] = {
    BFN("_QTCopyMovieMetaData", b_QTCopyMovieMetaData),
    BFN("_QTCopyTrackMetaData", b_QTCopyTrackMetaData),
    BFN("_QTCopyMediaMetaData", b_QTCopyMediaMetaData),
    BFN("_QTMetaDataRetain", b_QTMetaDataRetain),
    BFN("_QTMetaDataRelease", b_QTMetaDataRelease),
    BFN("_QTMetaDataGetNextItem", b_QTMetaDataGetNextItem),
    BFN("_QTMetaDataGetItemCountWithKey", b_QTMetaDataGetItemCountWithKey),
    BFN("_QTMetaDataAddItem", b_QTMetaDataAddItem),
    BFN("_QTMetaDataSetItem", b_QTMetaDataSetItem),
    BFN("_QTMetaDataRemoveItem", b_QTMetaDataRemoveItem),
    BFN("_QTMetaDataRemoveItemsWithKey", b_QTMetaDataRemoveItemsWithKey),
    BFN("_QTMetaDataGetItemValue", b_QTMetaDataGetItemValue),
    BFN("_QTMetaDataGetItemPropertyInfo", b_QTMetaDataGetItemPropertyInfo),
    BFN("_QTMetaDataGetItemProperty", b_QTMetaDataGetItemProperty),
    BFN("_QTMetaDataSetItemProperty", b_QTMetaDataSetItemProperty),
    BFN("_QTMetaDataGetPropertyInfo", b_QTMetaDataGetPropertyInfo),
    BFN("_QTMetaDataGetProperty", b_QTMetaDataGetProperty),
    BFN("_QTMetaDataSetProperty", b_QTMetaDataSetProperty),
    BFN("_QTMetaDataGetBytes", b_QTMetaDataGetBytes),
    BFN("_QTMetaDataCreateFromBuffer", b_QTMetaDataCreateFromBuffer),
};

void qt_metadata_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
