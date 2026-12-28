#include "mgl.h"

#include <stdlib.h>
#include <string.h>

enum { CHUNK_SIZE = 4 << 20, CLASSES = 12, ROUNDED_UP_TO = 256 << 20 };

struct chunk {
    struct mgl_buffer buffer;
    size_t used;
    uint64_t serial;
    struct chunk *next;
};

/* Memory that is written once and drawn from. Chunks that are full wait in the order in which they filled up, so only
   the oldest has to be asked whether the GPU is done with it; those that are free are kept by size, where class k
   holds chunks of at least CHUNK_SIZE << k bytes. */
struct mgl_stream {
    struct chunk *current, *oldest, *newest, *ready[CLASSES];
};

static int class_of(size_t size, int fits)
{
    int k = 0;
    while (k + 1 < CLASSES && (size_t)CHUNK_SIZE << k < size) ++k;
    return !fits && k && (size_t)CHUNK_SIZE << k > size ? k - 1 : k;
}

static struct chunk *make_chunk(struct mgl_ctx *ctx, size_t size, MTLResourceOptions options)
{
    size_t rounded = size <= ROUNDED_UP_TO ? (size_t)CHUNK_SIZE << class_of(size, 1) : size;
    id<MTLBuffer> mtl = [ctx->device newBufferWithLength:rounded options:options];
    if (!mtl) return NULL;
    struct chunk *c = calloc(1, sizeof(*c));
    c->buffer.mtl = mtl;
    c->buffer.data = mtl.contents;
    c->buffer.size = (GLsizeiptr)rounded;
    return c;
}

static struct chunk *ready_chunk(struct mgl_ctx *ctx, struct mgl_stream *s, size_t size)
{
    while (s->oldest && mgl_serial_done(ctx, MAX(s->oldest->serial, s->oldest->buffer.used_serial))) {
        struct chunk *c = s->oldest;
        s->oldest = c->next;
        if (!s->oldest) s->newest = NULL;
        int k = class_of((size_t)c->buffer.size, 0);
        c->used = 0;
        c->next = s->ready[k];
        s->ready[k] = c;
    }
    for (int k = class_of(size, 1); k < CLASSES; ++k) {
        struct chunk *c = s->ready[k];
        if (!c || (size_t)c->buffer.size < size) continue;
        s->ready[k] = c->next;
        c->next = NULL;
        return c;
    }
    return NULL;
}

/* With marked set, whoever draws from it notes that in the buffer's used_serial. */
static void *take(struct mgl_ctx *ctx, struct mgl_stream **stream, size_t size, size_t unit, int marked, MTLResourceOptions options,
                  struct mgl_buffer **buffer, size_t *offset)
{
    struct mgl_stream *s = *stream;
    if (!s) s = *stream = calloc(1, sizeof(*s));
    size = size ? (size + unit - 1) & ~(unit - 1) : unit;
    mgl_command_buffer(ctx);
    struct chunk *c = s->current;
    if (!c || c->used + size > (size_t)c->buffer.size) {
        struct chunk *full = c;
        c = ready_chunk(ctx, s, size);
        if (!c) c = make_chunk(ctx, size, options);
        if (!c) return NULL;
        if (full) {
            if (!marked) full->serial = ctx->serial;
            if (s->newest) s->newest->next = full;
            else s->oldest = full;
            s->newest = full;
        }
        s->current = c;
    }
    *offset = c->used;
    c->used += size;
    c->serial = ctx->serial;
    *buffer = &c->buffer;
    return c->buffer.data + *offset;
}

void *mgl_stream_alloc(struct mgl_ctx *ctx, size_t size, struct mgl_buffer **buffer, size_t *offset)
{
    return take(ctx, &ctx->stream, size, 16, 1, MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined, buffer, offset);
}

/* Memory for constants and for what is copied to textures. */
id<MTLBuffer> mgl_transient(struct mgl_ctx *ctx, const void *bytes, NSUInteger size, NSUInteger *offset)
{
    struct mgl_buffer *b;
    size_t at = 0;
    void *to = take(ctx, &ctx->transient, size, 256, 0, MTLResourceStorageModeShared, &b, &at);
    *offset = at;
    if (!to) return nil;
    if (bytes) memcpy(to, bytes, size);
    return b->mtl;
}

/* More room right behind what was taken last, or NULL. */
void *mgl_stream_extend(struct mgl_ctx *ctx, struct mgl_buffer *buffer, size_t end, size_t more)
{
    struct chunk *c = ctx->stream->current;
    size_t used = (end + more + 15) & ~(size_t)15;
    if (&c->buffer != buffer || c->used != ((end + 15) & ~(size_t)15) || used > (size_t)buffer->size) return NULL;
    mgl_command_buffer(ctx);
    c->used = used;
    c->serial = ctx->serial;
    return buffer->data + end;
}

static void release(struct chunk *c)
{
    for (struct chunk *next; c; c = next) {
        next = c->next;
        [c->buffer.mtl release];
        free(c);
    }
}

void mgl_stream_release(struct mgl_ctx *ctx)
{
    struct mgl_stream *all[] = {ctx->stream, ctx->transient};
    for (int k = 0; k < 2; ++k) {
        if (!all[k]) continue;
        release(all[k]->current);
        release(all[k]->oldest);
        for (int c = 0; c < CLASSES; ++c) release(all[k]->ready[c]);
        free(all[k]);
    }
    ctx->stream = ctx->transient = NULL;
}
