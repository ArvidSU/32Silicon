#include "mgl.h"

#include <stdlib.h>
#include <string.h>

enum { CHUNK_SIZE = 4 << 20 };

struct chunk {
    struct mgl_buffer buffer;
    size_t used;
    uint64_t serial;
};

struct mgl_stream {
    struct chunk **chunks;
    int count, current;
};

static int make_chunk(struct mgl_ctx *ctx, struct chunk *c, size_t size)
{
    memset(c, 0, sizeof(*c));
    id<MTLBuffer> mtl = [ctx->device newBufferWithLength:size
                                                 options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined];
    if (!mtl) return 0;
    c->buffer.mtl = mtl;
    c->buffer.data = mtl.contents;
    c->buffer.size = (GLsizeiptr)size;
    return 1;
}

void *mgl_stream_alloc(struct mgl_ctx *ctx, size_t size, struct mgl_buffer **buffer, size_t *offset)
{
    struct mgl_stream *s = ctx->stream;
    if (!s) s = ctx->stream = calloc(1, sizeof(*s));
    size = (size + 15) & ~(size_t)15;
    if (!size) size = 16;
    mgl_command_buffer(ctx);
    struct chunk *c = s->count ? s->chunks[s->current] : NULL;
    if (!c || c->used + size > (size_t)c->buffer.size) {
        c = NULL;
        for (int k = 1; k <= s->count; ++k) {
            int i = (s->current + k) % s->count;
            struct chunk *d = s->chunks[i];
            if ((size_t)d->buffer.size >= size && mgl_serial_done(ctx, MAX(d->serial, d->buffer.used_serial))) {
                d->used = 0;
                s->current = i;
                c = d;
                break;
            }
        }
        if (!c) {
            c = malloc(sizeof(*c));
            if (!make_chunk(ctx, c, size > CHUNK_SIZE ? size : CHUNK_SIZE)) {
                free(c);
                return NULL;
            }
            s->chunks = realloc(s->chunks, sizeof(*s->chunks) * (size_t)(s->count + 1));
            s->chunks[s->count] = c;
            s->current = s->count++;
        }
    }
    *offset = c->used;
    c->used += size;
    c->serial = ctx->serial;
    *buffer = &c->buffer;
    return c->buffer.data + *offset;
}

/* More room right behind what was taken last, or NULL. */
void *mgl_stream_extend(struct mgl_ctx *ctx, struct mgl_buffer *buffer, size_t end, size_t more)
{
    struct mgl_stream *s = ctx->stream;
    struct chunk *c = s->chunks[s->current];
    size_t used = (end + more + 15) & ~(size_t)15;
    if (&c->buffer != buffer || c->used != ((end + 15) & ~(size_t)15) || used > (size_t)buffer->size) return NULL;
    mgl_command_buffer(ctx);
    c->used = used;
    c->serial = ctx->serial;
    return buffer->data + end;
}

void mgl_stream_release(struct mgl_ctx *ctx)
{
    struct mgl_stream *s = ctx->stream;
    if (!s) return;
    for (int k = 0; k < s->count; ++k) {
        [s->chunks[k]->buffer.mtl release];
        free(s->chunks[k]);
    }
    free(s->chunks);
    free(s);
    ctx->stream = NULL;
}
