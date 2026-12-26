#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "qt_rest.h"

enum {
    CONTAINER_HEADER = 12,
    ATOM_HEADER = 20,
    kSpritePropertyMatrix = 1,
    kSpritePropertyVisible = 4,
    kSpritePropertyLayer = 5,
    kSpritePropertyGraphicsMode = 6,
    kSpritePropertyActionHandlingSpriteID = 8,
    kSpritePropertyCanBeHitTested = 9,
    kSpritePropertyImageIndex = 100,
    kSpriteTrackPropertyBackgroundColor = 101,
    kSpriteTrackPropertySampleFormat = 103,
    kSpriteTrackPropertyVisible = 106,
    kSpriteImagePropertyRegistrationPoint = 1000,
    kSpriteImagePropertyGroupID = 1001,
    kKeyFrameAndAllOverrides = 1 << 2,
    spriteHitTestImage = 1 << 1,
    spriteHitTestInvisibleSprites = 1 << 2,
    spriteHitTestTreatAllSpritesAsHitTestable = 1 << 5,
    ditherCopy = 64,
    mediaSampleNotSync = 1 << 0,
    noSuchSprite = -2067,
    invalidImageIndex = -2068,
    invalidSpriteIndex = -2069,
    spriteAlreadyExists = -2105,
};

struct picture {
    uint32_t id, size;
    uint8_t name[256];
    uint8_t *bytes;
    int32_t registration[2];
    uint32_t group;
    struct qt_image image;
    int decoded;
};

struct actor {
    uint32_t id;
    uint8_t name[256];
    int32_t matrix[9];
    int visible, hittable, made;
    int16_t layer, picture;
    int32_t mode;
    uint16_t op[3];
    uint32_t action;
    uint32_t set;
};

struct variable {
    uint32_t id;
    float value;
    char *text;
};

struct qt_sprite_state {
    struct picture *pictures;
    struct actor *actors;
    struct variable *variables;
    int npictures, nactors, nvariables;
    int64_t key, shown;
};

struct atom {
    const uint8_t *at;
    uint32_t size;
    int children;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static uint32_t type_of(struct atom a) { return qt_be32(a.at + 4); }
static uint32_t id_of(struct atom a) { return qt_be32(a.at + 8); }

static int root_of(const uint8_t *bytes, uint32_t size, struct atom *out)
{
    if (!bytes || size < CONTAINER_HEADER + ATOM_HEADER) return 0;
    const uint8_t *at = bytes + CONTAINER_HEADER;
    uint32_t n = qt_be32(at);
    if (n < ATOM_HEADER || n > size - CONTAINER_HEADER) return 0;
    *out = (struct atom){at, n, qt_be16(at + 14)};
    return 1;
}

static int child(struct atom parent, uint32_t type, int index, struct atom *out)
{
    const uint8_t *at = parent.at + ATOM_HEADER, *end = parent.at + parent.size;
    for (int k = 0; k < parent.children && end - at >= ATOM_HEADER; ++k) {
        uint32_t n = qt_be32(at);
        if (n < ATOM_HEADER || n > (uint32_t)(end - at)) return 0;
        *out = (struct atom){at, n, qt_be16(at + 14)};
        if ((!type || type_of(*out) == type) && !index--) return 1;
        at += n;
    }
    return 0;
}

static const uint8_t *leaf(struct atom parent, uint32_t type, uint32_t need, uint32_t *size)
{
    struct atom a;
    if (!child(parent, type, 0, &a) || a.children || a.size - ATOM_HEADER < need) return NULL;
    if (size) *size = a.size - ATOM_HEADER;
    return a.at + ATOM_HEADER;
}

static void read_name(struct atom parent, uint8_t name[256])
{
    uint32_t n;
    const uint8_t *p = leaf(parent, QT_FOURCC('n', 'a', 'm', 'e'), 1, &n);
    if (!p) return;
    memset(name, 0, 256);
    name[0] = p[0] < n ? p[0] : (uint8_t)(n - 1);
    memcpy(name + 1, p + 1, name[0]);
}

static void drop_pictures(struct qt_sprite_state *s)
{
    for (int k = 0; k < s->npictures; ++k) {
        if (s->pictures[k].decoded > 0) qt_image_free(&s->pictures[k].image);
        free(s->pictures[k].bytes);
    }
    free(s->pictures);
    s->pictures = NULL;
    s->npictures = 0;
}

static void read_pictures(struct qt_sprite_state *s, struct atom root)
{
    struct atom shared, box, a;
    if (!child(root, QT_FOURCC('d', 'f', 'l', 't'), 0, &shared) || !child(shared, QT_FOURCC('i', 'm', 'c', 't'), 0, &box)) return;
    drop_pictures(s);
    s->pictures = calloc((size_t)box.children + 1, sizeof(*s->pictures));
    for (int k = 0; child(box, QT_FOURCC('i', 'm', 'a', 'g'), k, &a); ++k) {
        struct picture *p = &s->pictures[s->npictures++];
        const uint8_t *q;
        p->id = id_of(a);
        read_name(a, p->name);
        if ((q = leaf(a, QT_FOURCC('i', 'm', 'r', 'g'), 8, NULL)))
            for (int j = 0; j < 2; ++j) p->registration[j] = (int32_t)qt_be32(q + 4 * j);
        if ((q = leaf(a, QT_FOURCC('i', 'm', 'g', 'r'), 4, NULL))) p->group = qt_be32(q);
        if ((q = leaf(a, QT_FOURCC('i', 'm', 'd', 'a'), 86, &p->size)) && qt_be32(q) >= 86 && qt_be32(q) <= p->size) {
            p->bytes = malloc(p->size);
            memcpy(p->bytes, q, p->size);
            qt_swap_image_description(p->bytes, qt_be32(q));
        }
    }
}

static uint32_t description_size(const struct picture *p)
{
    uint32_t n;
    memcpy(&n, p->bytes, 4);
    return n;
}

static int picture_image(struct picture *p)
{
    if (p->decoded || !p->bytes) return p->decoded > 0;
    uint32_t n = description_size(p), desc = qt_handle_from(p->bytes, n);
    p->decoded = qt_decode_frame(desc, p->bytes + n, p->size - n, &p->image) ? -1 : 1;
    s32_handle_dispose(desc);
    return p->decoded > 0;
}

static struct actor *actor_of(struct qt_sprite_state *s, uint32_t id)
{
    for (int k = 0; k < s->nactors; ++k)
        if (s->actors[k].id == id) return &s->actors[k];
    return NULL;
}

static struct actor *add_actor(struct qt_sprite_state *s, uint32_t id)
{
    s->actors = realloc(s->actors, (size_t)(s->nactors + 1) * sizeof(*s->actors));
    struct actor *a = &s->actors[s->nactors++];
    *a = (struct actor){.id = id, .matrix = {65536, 0, 0, 0, 65536, 0, 0, 0, 1 << 30}, .hittable = 1, .mode = ditherCopy, .picture = 1, .action = id};
    return a;
}

static uint32_t bit_of(uint32_t property) { return property == kSpritePropertyImageIndex ? 1 : property < 32 ? 1u << property : 0; }

static void read_actor(struct actor *a, struct atom from)
{
    const uint8_t *p;
    uint32_t n;
    read_name(from, a->name);
#define FRESH(property, need) (!(a->set & bit_of(property)) && (p = leaf(from, property, need, &n)))
    if (FRESH(kSpritePropertyMatrix, 36))
        for (int k = 0; k < 9; ++k) a->matrix[k] = (int32_t)qt_be32(p + 4 * k);
    if (FRESH(kSpritePropertyVisible, 2)) a->visible = qt_be16(p) != 0;
    if (FRESH(kSpritePropertyLayer, 2)) a->layer = (int16_t)qt_be16(p);
    if (FRESH(kSpritePropertyImageIndex, 2)) a->picture = (int16_t)qt_be16(p);
    if (FRESH(kSpritePropertyCanBeHitTested, 1)) a->hittable = n >= 2 ? qt_be16(p) != 0 : p[0] != 0;
    if (FRESH(kSpritePropertyActionHandlingSpriteID, 4)) a->action = qt_be32(p);
    if (FRESH(kSpritePropertyGraphicsMode, 10)) {
        a->mode = (int32_t)qt_be32(p);
        for (int k = 0; k < 3; ++k) a->op[k] = qt_be16(p + 4 + 2 * k);
    }
#undef FRESH
}

static void read_actors(struct qt_sprite_state *s, struct atom root, int key)
{
    struct qt_sprite_state old = *s;
    struct atom a;
    if (key) {
        s->actors = NULL;
        s->nactors = 0;
    }
    for (int k = 0; child(root, QT_FOURCC('s', 'p', 'r', 't'), k, &a); ++k) {
        struct actor *to = key ? NULL : actor_of(s, id_of(a));
        const struct actor *was = key ? actor_of(&old, id_of(a)) : NULL;
        if (!to) to = add_actor(s, id_of(a));
        if (was && was->set) *to = *was;
        read_actor(to, a);
    }
    if (!key) return;
    for (int k = 0; k < old.nactors; ++k)
        if (old.actors[k].made && !actor_of(s, old.actors[k].id)) *add_actor(s, old.actors[k].id) = old.actors[k];
    free(old.actors);
}

static struct qt_sprite_state *state_of(struct qt_media *md)
{
    if (!md->sprites) {
        md->sprites = calloc(1, sizeof(*md->sprites));
        md->sprites->key = md->sprites->shown = -1;
    }
    return md->sprites;
}

void qt_sprite_state_free(struct qt_media *md)
{
    struct qt_sprite_state *s = md->sprites;
    if (!s) return;
    drop_pictures(s);
    for (int k = 0; k < s->nvariables; ++k) free(s->variables[k].text);
    free(s->variables);
    free(s->actors);
    free(s);
    md->sprites = NULL;
}

static int64_t numbered_sample(const struct qt_media *md, int64_t time, int64_t *key)
{
    int64_t n = 0, sync = -1;
    for (int k = 0; k < md->nruns; ++k) {
        const struct qt_run *r = &md->runs[k];
        for (uint32_t j = 0; j < r->count; ++j, ++n) {
            if (!(r->flags & mediaSampleNotSync) || !n) sync = n;
            if (time < r->start + ((int64_t)j + 1) * r->duration) {
                *key = sync;
                return time >= r->start + (int64_t)j * r->duration ? n : -1;
            }
        }
    }
    return -1;
}

static void read_sample(struct qt_media *md, int64_t number, int key)
{
    struct qt_sprite_state *s = state_of(md);
    struct qt_sample_place at;
    int32_t length;
    if (!qt_media_sample(md, number, &at, &length)) return;
    uint8_t *bytes = malloc(at.size + 1);
    struct atom root;
    if (!qt_media_read(md, at.dref, at.offset, bytes, at.size) && root_of(bytes, at.size, &root)) {
        if (key) read_pictures(s, root);
        read_actors(s, root, key);
    }
    free(bytes);
}

static uint32_t property_atom(struct qt_media *md, uint32_t type, uint8_t *out, uint32_t size)
{
    uint32_t cell = gcalloc(1, 4), args[] = {md->handle, cell}, found = 0;
    if (!qt_toolbox("_GetMediaPropertyAtom", args, 2) && gr32(cell)) {
        struct atom root;
        uint32_t h = gr32(cell), n;
        const uint8_t *p = root_of(qt_handle_data(h), s32_handle_size(h), &root) ? leaf(root, type, 1, &n) : NULL;
        if (p) memcpy(out, p, found = n < size ? n : size);
        s32_handle_dispose(h);
    }
    gfree(cell);
    return found;
}

static int show(struct qt_media *md, int64_t time)
{
    struct qt_sprite_state *s = state_of(md);
    int64_t key = -1, number = time < 0 ? -1 : numbered_sample(md, time, &key);
    if (number < 0) return 0;
    if (number == s->shown) return 1;
    read_sample(md, key, 1);
    s->key = key;
    uint8_t format[4] = {0};
    int all = property_atom(md, kSpriteTrackPropertySampleFormat, format, 4) == 4 && qt_be32(format) & kKeyFrameAndAllOverrides;
    for (int64_t k = all ? key + 1 : number; k > key && k <= number; ++k) read_sample(md, k, 0);
    s->shown = number;
    return 1;
}

static void placed(const struct qt_sprite_state *s, const struct actor *a, int32_t matrix[9])
{
    memcpy(matrix, a->matrix, 9 * sizeof(*matrix));
    if (a->picture < 1 || a->picture > s->npictures) return;
    const int32_t *r = s->pictures[a->picture - 1].registration;
    for (int k = 0; k < 2; ++k) matrix[6 + k] -= (int32_t)(((int64_t)matrix[k] * r[0] + (int64_t)matrix[3 + k] * r[1]) >> 16);
}

static struct actor **by_layer(struct qt_sprite_state *s)
{
    struct actor **all = malloc((size_t)(s->nactors + 1) * sizeof(*all));
    for (int k = 0; k < s->nactors; ++k) {
        int at = k;
        while (at && all[at - 1]->layer > s->actors[k].layer) {
            all[at] = all[at - 1];
            --at;
        }
        all[at] = &s->actors[k];
    }
    return all;
}

int32_t qt_sprite_frame(const struct qt_track *t, int64_t media_time, struct qt_image *out)
{
    int32_t w, h;
    memset(out, 0, sizeof(*out));
    qt_track_size(t, &w, &h);
    if (w < 65536 || h < 65536) return invalidTrack;
    pthread_mutex_lock(&lock);
    if (!show(t->media, media_time)) {
        pthread_mutex_unlock(&lock);
        return invalidTime;
    }
    if (!qt_image_alloc(out, w >> 16, h >> 16)) {
        pthread_mutex_unlock(&lock);
        return memFullErr;
    }
    struct qt_sprite_state *s = t->media->sprites;
    uint8_t color[6] = {0}, visible[2] = {0, 1}, ground[4] = {255, 0, 0, 0};
    if (property_atom(t->media, kSpriteTrackPropertyBackgroundColor, color, 6) == 6)
        for (int k = 0; k < 3; ++k) ground[k + 1] = color[2 * k];
    for (size_t k = 0; k < (size_t)out->row_bytes * (size_t)out->height; k += 4) memcpy(out->argb + k, ground, 4);
    uint32_t n = property_atom(t->media, kSpriteTrackPropertyVisible, visible, 2);
    struct actor **all = by_layer(s);
    for (int k = !n || visible[n - 1] ? s->nactors : 0; k-- > 0;) {
        const struct actor *a = all[k];
        int32_t matrix[9];
        if (!a->visible || a->picture < 1 || a->picture > s->npictures || !picture_image(&s->pictures[a->picture - 1])) continue;
        placed(s, a, matrix);
        qt_sprite_draw(&s->pictures[a->picture - 1].image, matrix, out, a->mode, a->op);
    }
    free(all);
    pthread_mutex_unlock(&lock);
    return noErr;
}

static int is_hit(struct qt_sprite_state *s, const struct actor *a, uint32_t flags, uint32_t point)
{
    if (!a->visible && !(flags & spriteHitTestInvisibleSprites)) return 0;
    if (!a->hittable && !(flags & spriteHitTestTreatAllSpritesAsHitTestable)) return 0;
    if (a->picture < 1 || a->picture > s->npictures || !picture_image(&s->pictures[a->picture - 1])) return 0;
    int32_t matrix[9];
    placed(s, a, matrix);
    return qt_sprite_covers(&s->pictures[a->picture - 1].image, matrix, (int16_t)(point & 0xffff), (int16_t)(point >> 16), (flags & spriteHitTestImage) != 0);
}

static uint32_t hit_any(struct qt_sprite_state *s, uint32_t flags, uint32_t point)
{
    struct actor **all = by_layer(s);
    uint32_t id = 0;
    for (int k = 0; k < s->nactors && !id; ++k)
        if (is_hit(s, all[k], flags, point)) id = all[k]->id;
    free(all);
    return id;
}

static int32_t get_property(const struct actor *a, uint32_t property, uint32_t out)
{
    if (!a) return invalidSpriteIndex;
    if (!out) return paramErr;
    switch (property) {
    case kSpritePropertyMatrix:
        for (uint32_t k = 0; k < 9; ++k) gw32(out + 4 * k, (uint32_t)a->matrix[k]);
        return noErr;
    case kSpritePropertyVisible: gw8(out, (uint8_t)a->visible); return noErr;
    case kSpritePropertyLayer: gw16(out, (uint16_t)a->layer); return noErr;
    case kSpritePropertyImageIndex: gw16(out, (uint16_t)a->picture); return noErr;
    case kSpritePropertyActionHandlingSpriteID: gw32(out, a->action); return noErr;
    case kSpritePropertyCanBeHitTested: gw8(out, (uint8_t)a->hittable); return noErr;
    case kSpritePropertyGraphicsMode:
        gw32(out, (uint32_t)a->mode);
        for (uint32_t k = 0; k < 3; ++k) gw16(out + 4 + 2 * k, a->op[k]);
        return noErr;
    }
    return invalidSpritePropertyErr;
}

static int32_t set_property(struct qt_sprite_state *s, struct actor *a, uint32_t property, uint32_t value)
{
    static const int32_t identity[9] = {65536, 0, 0, 0, 65536, 0, 0, 0, 1 << 30};
    if (!a) return invalidSpriteIndex;
    switch (property) {
    case kSpritePropertyMatrix:
        memcpy(a->matrix, identity, sizeof(identity));
        for (uint32_t k = 0; value && k < 9; ++k) a->matrix[k] = (int32_t)gr32(value + 4 * k);
        break;
    case kSpritePropertyVisible: a->visible = (value & 0xff) != 0; break;
    case kSpritePropertyLayer: a->layer = (int16_t)value; break;
    case kSpritePropertyImageIndex:
        if ((int16_t)value < 1 || (int16_t)value > s->npictures) return paramErr;
        a->picture = (int16_t)value;
        break;
    case kSpritePropertyActionHandlingSpriteID: a->action = value; break;
    case kSpritePropertyCanBeHitTested: a->hittable = (value & 0xff) != 0; break;
    case kSpritePropertyGraphicsMode:
        if (!value) return paramErr;
        a->mode = (int32_t)gr32(value);
        for (uint32_t k = 0; k < 3; ++k) a->op[k] = gr16(value + 4 + 2 * k);
        break;
    default: return invalidSpritePropertyErr;
    }
    a->set |= bit_of(property);
    return noErr;
}

static struct variable *variable_of(struct qt_sprite_state *s, uint32_t id, int create)
{
    for (int k = 0; k < s->nvariables; ++k)
        if (s->variables[k].id == id) return &s->variables[k];
    if (!create) return NULL;
    s->variables = realloc(s->variables, (size_t)(s->nvariables + 1) * sizeof(*s->variables));
    s->variables[s->nvariables] = (struct variable){.id = id};
    return &s->variables[s->nvariables++];
}

static void put_name(uint32_t out, const uint8_t name[256])
{
    if (out) memcpy(g2h(out), name, (size_t)name[0] + 1);
}

static int32_t new_actor(struct qt_sprite_state *s, uint32_t from)
{
    if (!from) return paramErr;
    if (actor_of(s, gr32(from + 4))) return spriteAlreadyExists;
    struct actor *a = add_actor(s, gr32(from + 4));
    a->made = 1;
    a->picture = (int16_t)gr16(from + 8);
    for (uint32_t k = 0; k < 9; ++k) a->matrix[k] = (int32_t)gr32(from + 10 + 4 * k);
    a->visible = gr16(from + 46) != 0;
    a->layer = (int16_t)gr16(from + 48);
    a->mode = (int32_t)gr32(from + 50);
    for (uint32_t k = 0; k < 3; ++k) a->op[k] = gr16(from + 54 + 2 * k);
    a->action = gr32(from + 60);
    return noErr;
}

static int32_t call(struct qt_media *md, int16_t selector, const uint32_t *a, int *changed, int *handled)
{
    struct qt_sprite_state *s = state_of(md);
    struct actor *actor = NULL;
    struct variable *v;
    char text[64];
    switch (selector) {
    case 0x0101:
    case 0x010a: *changed = 1; return set_property(s, actor_of(s, selector == 0x0101 ? a[0] & 0xffff : a[0]), a[1], a[2]);
    case 0x0102:
    case 0x010b: return get_property(actor_of(s, selector == 0x0102 ? a[0] & 0xffff : a[0]), a[1], a[2]);
    case 0x0103:
        if (!a[2]) return paramErr;
        if (s->shown >= 0) gw16(a[2], (uint16_t)hit_any(s, a[0], a[1]));
        return noErr;
    case 0x0104:
        if (!a[0]) return paramErr;
        gw16(a[0], (uint16_t)s->nactors);
        return noErr;
    case 0x0105:
        if (!a[0]) return paramErr;
        gw16(a[0], (uint16_t)s->npictures);
        return noErr;
    case 0x0106: {
        const struct picture *p = (int16_t)a[0] >= 1 && (int16_t)a[0] <= s->npictures ? &s->pictures[(int16_t)a[0] - 1] : NULL;
        if (!p) return invalidImageIndex;
        if (!p->bytes || !a[1] || s32_handle_resize(a[1], description_size(p))) return paramErr;
        memcpy(qt_handle_data(a[1]), p->bytes, description_size(p));
        return noErr;
    }
    case 0x0107:
        if (!a[0]) return paramErr;
        gw32(a[0], (uint32_t)(s->shown + 1));
        return noErr;
    case 0x0108:
        if (a[1]) gw8(a[1], 0);
        if ((actor = actor_of(s, a[0]))) put_name(a[1], actor->name);
        return noErr;
    case 0x0109:
        if ((int16_t)a[0] < 1 || (int16_t)a[0] > s->npictures) return paramErr;
        put_name(a[1], s->pictures[(int16_t)a[0] - 1].name);
        return noErr;
    case 0x010c:
        if (!a[2]) return paramErr;
        gw32(a[2], hit_any(s, a[0], a[1]));
        return noErr;
    case 0x010d:
        if (!a[3]) return paramErr;
        actor = actor_of(s, a[0]);
        gw8(a[3], actor && is_hit(s, actor, a[1], a[2]));
        return noErr;
    case 0x010e:
        if ((int16_t)a[0] < 1 || (int16_t)a[0] > s->nactors || !a[1]) return paramErr;
        gw32(a[1], s->actors[(int16_t)a[0] - 1].id);
        return noErr;
    case 0x010f:
        actor = actor_of(s, a[0]);
        if (a[1]) gw16(a[1], actor ? (uint16_t)(actor - s->actors + 1) : 0);
        return actor ? noErr : invalidSpriteIndex;
    case 0x0110:
        if (a[2]) gw32(a[2], 0);
        if (a[3]) gw32(a[3], 0);
        return noErr;
    case 0x0111:
        if (!a[1]) return paramErr;
        v = variable_of(s, a[0], 1);
        free(v->text);
        v->text = NULL;
        memcpy(&v->value, g2h(a[1]), 4);
        return noErr;
    case 0x0112: {
        if (!a[1]) return paramErr;
        v = variable_of(s, a[0], 0);
        const float value = v && !v->text ? v->value : 0;
        memcpy(g2h(a[1]), &value, 4);
        return noErr;
    }
    case 0x0113:
        if ((int16_t)a[0] < 1 || (int16_t)a[0] > s->npictures || !a[2]) return paramErr;
        if (a[1] == kSpriteImagePropertyRegistrationPoint) {
            for (uint32_t k = 0; k < 2; ++k) gw32(a[2] + 4 * k, (uint32_t)s->pictures[(int16_t)a[0] - 1].registration[k]);
            return noErr;
        }
        if (a[1] != kSpriteImagePropertyGroupID) return paramErr;
        gw32(a[2], s->pictures[(int16_t)a[0] - 1].group);
        return noErr;
    case 0x0114: *changed = 1; return new_actor(s, a[0]);
    case 0x0115:
        if (!(actor = actor_of(s, a[0]))) return noSuchSprite;
        memmove(actor, actor + 1, (size_t)(s->actors + --s->nactors - actor) * sizeof(*actor));
        *changed = 1;
        return noErr;
    case 0x0116:
        if (!a[1]) return paramErr;
        v = variable_of(s, a[0], 1);
        free(v->text);
        v->text = strdup(g2h(a[1]));
        return noErr;
    case 0x0117:
        if (!a[1]) return paramErr;
        v = variable_of(s, a[0], 0);
        snprintf(text, sizeof(text), "%.3f", v ? (double)v->value : 0);
        const char *string = v && v->text ? v->text : text;
        gw32(a[1], qt_handle_from(string, (uint32_t)strlen(string) + 1));
        return noErr;
    case 0x011d:
        if ((int16_t)a[0] < 1 || (int16_t)a[0] > s->npictures || !a[1]) return paramErr;
        gw32(a[1], s->pictures[(int16_t)a[0] - 1].id);
        return noErr;
    case 0x011e: {
        int k = 0;
        while (k < s->npictures && s->pictures[k].id != a[0]) ++k;
        if (a[1]) gw16(a[1], k < s->npictures ? (uint16_t)(k + 1) : 0);
        return k < s->npictures ? noErr : invalidImageIndex;
    }
    }
    *handled = 0;
    return badComponentSelector;
}

int32_t qt_sprite_media_calls(struct qt_media *md, int16_t selector, const uint32_t *args, unsigned words, int *handled)
{
    uint32_t a[4] = {0};
    int changed = 0;
    for (unsigned k = 0; k < words && k < 4; ++k) a[k] = args[k];
    *handled = 1;
    pthread_mutex_lock(&lock);
    int32_t err = call(md, selector, a, &changed, handled);
    pthread_mutex_unlock(&lock);
    if (changed && !err && md->track && md->track->movie) md->track->movie->invalid = 1;
    return err;
}
