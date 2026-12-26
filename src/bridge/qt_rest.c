#include "qt_rest.h"

#include <pthread.h>
#include <stdlib.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int32_t object_count(uint32_t handle, int change);

#define CLASS(kind) [kind] = {0x5200 + kind, object_count}
static const struct handle_class classes[] = {
    CLASS(QT_KIND_SAMPLE_TABLE),
    CLASS(QT_KIND_METADATA),
    CLASS(QT_KIND_AUDIO_CONTEXT),
};

void *qt_object_new(size_t size, int kind, void (*destroy)(void *self))
{
    struct qt_object *o = calloc(1, size);
    o->magic = QT_OBJ_MAGIC;
    o->kind = kind;
    o->refs = 1;
    o->destroy = destroy;
    o->handle = handle_for_opaque(o);
    if ((size_t)kind < sizeof(classes) / sizeof(*classes) && classes[kind].count) handle_set_class(o->handle, &classes[kind]);
    return o;
}

void *qt_object_of(uint32_t handle, int kind)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct qt_object *o = handle_host(handle);
    return o && o->magic == QT_OBJ_MAGIC && o->kind == kind ? o : NULL;
}

void qt_object_free(void *object)
{
    struct qt_object *o = object;
    if (!o) return;
    if (o->destroy) o->destroy(o);
    o->magic = 0;
    handle_drop(o->handle);
    free(o);
}

uint32_t qt_object_retain(uint32_t handle, int kind)
{
    struct qt_object *o = qt_object_of(handle, kind);
    if (!o) return 0;
    pthread_mutex_lock(&lock);
    ++o->refs;
    pthread_mutex_unlock(&lock);
    return handle;
}

void qt_object_release(uint32_t handle, int kind)
{
    struct qt_object *o = qt_object_of(handle, kind);
    if (!o) return;
    pthread_mutex_lock(&lock);
    int last = --o->refs <= 0;
    pthread_mutex_unlock(&lock);
    if (last) qt_object_free(o);
}

static int32_t object_count(uint32_t handle, int change)
{
    struct qt_object *o = handle_host(handle);
    if (!o || o->magic != QT_OBJ_MAGIC) return 0;
    int32_t count = o->refs + change;
    if (change > 0) qt_object_retain(handle, o->kind);
    if (change < 0) qt_object_release(handle, o->kind);
    return count;
}

void qt_prop_info(uint32_t type_out, uint32_t size_out, uint32_t flags_out, uint32_t type, uint32_t size,
                  uint32_t flags)
{
    if (type_out) gw32(type_out, type);
    if (size_out) gw32(size_out, size);
    if (flags_out) gw32(flags_out, flags);
}

int32_t qt_prop_out(uint32_t size, uint32_t out, uint32_t used_out, const void *value, uint32_t value_size,
                    int variable)
{
    if (variable ? size < value_size : size != value_size) return kQTPropertyBadValueSizeErr;
    if (!out && value_size) return paramErr;
    if (value_size) memcpy(g2h(out), value, value_size);
    if (used_out) gw32(used_out, value_size);
    return noErr;
}

void qt_clear32(uint32_t address)
{
    if (address) gw32(address, 0);
}

void qt_clear64(uint32_t address)
{
    if (address) gw64(address, 0);
}

void qt_clear_outputs(const struct gcall *c, const char *spec)
{
    for (const char *p = spec; p[0] && p[1]; p += 2) {
        uint32_t at = A(c, (unsigned)(p[0] - '0'));
        if (!at) continue;
        switch (p[1]) {
        case 'r':
            qt_toolbox("_SetEmptyRgn", &at, 1);
            break;
        case 'h':
            if (gr32(at)) qt_handle_set(at, NULL, 0);
            break;
        case 'p':
            gw8(at, 0);
            break;
        case 'm':
            memset(g2h(at), 0, 36);
            break;
        case 'g':
            memset(g2h(at), 0, 16);
            break;
        default:
            memset(g2h(at), 0, (size_t)(p[1] - '0'));
        }
    }
}

static __thread uint32_t cell;

uint32_t qt_guest_cell(void)
{
    if (!cell) cell = gcalloc(1, 64);
    return cell;
}

void qt_rest_register(void)
{
    qt_samples_register();
    qt_editstate_register();
    qt_extract_register();
    qt_sounddesc_register();
    qt_movie_rest_register();
    qt_tasking_register();
    qt_metadata_register();
    qt_services_register();
    qt_icm_rest_register();
    qt_sprites_register();
    qt_tweens_register();
    qt_vr_register();
    qt_qts_register();
    qt_movie_view_register();
}
