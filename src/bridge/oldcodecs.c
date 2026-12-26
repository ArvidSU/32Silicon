#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "../loader/loader.h"
#include "../log.h"
#include "oldcodecs.h"

static struct oldcodecs library;
static int loaded;

static void load(void)
{
    char *path = loader_runtime_file("liboldcodecs.dylib");
    void *handle = path ? dlopen(path, RTLD_LAZY | RTLD_LOCAL) : NULL;
    free(path);
    if (!handle) {
        s32_debug("quicktime: no liboldcodecs.dylib, so Sorenson Video and QDesign Music are not available");
        return;
    }
    library.video_open = (oldcodecs_video_open_fn)dlsym(handle, "oldcodecs_video_open");
    library.video_decode = (oldcodecs_video_decode_fn)dlsym(handle, "oldcodecs_video_decode");
    library.sound_open = (oldcodecs_sound_open_fn)dlsym(handle, "oldcodecs_sound_open");
    library.sound_decode = (oldcodecs_sound_decode_fn)dlsym(handle, "oldcodecs_sound_decode");
    library.close = (oldcodecs_close_fn)dlsym(handle, "oldcodecs_close");
    loaded = library.video_open && library.video_decode && library.sound_open && library.sound_decode && library.close;
}

const struct oldcodecs *s32_oldcodecs(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, load);
    return loaded ? &library : NULL;
}

int qdesign_knows(uint32_t type) { return type == 0x51444d43 || type == 0x51444d32; }

struct qdesign *qdesign_open(uint32_t type, const uint8_t *extra, uint32_t size)
{
    const struct oldcodecs *codecs = s32_oldcodecs();
    struct qdesign *q = codecs && size ? calloc(1, sizeof(*q)) : NULL;
    if (!q) return NULL;
    q->type = type;
    q->size = size;
    q->decoder = codecs->sound_open(type, extra, size, &q->format);
    if (q->decoder) q->samples = malloc((size_t)q->format.packet_frames * (size_t)q->format.channels * 2);
    if (q->samples) q->extra = malloc(size);
    if (!q->extra) {
        qdesign_close(q);
        return NULL;
    }
    memcpy(q->extra, extra, size);
    return q;
}

const int16_t *qdesign_decode(struct qdesign *q, const uint8_t *packet)
{
    if (q->decoder) s32_oldcodecs()->sound_decode(q->decoder, packet, q->samples);
    else memset(q->samples, 0, (size_t)q->format.packet_frames * (size_t)q->format.channels * 2);
    return q->samples;
}

void qdesign_reset(struct qdesign *q)
{
    if (!q) return;
    if (q->decoder) s32_oldcodecs()->close(q->decoder);
    q->decoder = s32_oldcodecs()->sound_open(q->type, q->extra, q->size, &q->format);
}

void qdesign_close(struct qdesign *q)
{
    if (!q) return;
    if (q->decoder) s32_oldcodecs()->close(q->decoder);
    free(q->samples);
    free(q->extra);
    free(q);
}
