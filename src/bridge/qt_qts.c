#include "qt_rest.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

enum {
    qtsUnsupportedFeatureErr = -5405,
    kQTSMemAllocClearMem = 1,
    kQTSNetworkAppNameIsFullNameFlag = 1,
    kQTSDuplicateBufferFlag_CopyData = 1,
    kQTSDuplicateBufferFlag_FlattenMessage = 2,
    kQTSSourcerInitializeSelect = 0x0500,
    BUFFER_SIZE = 88,
    B_NEXT = 8,
    B_RPTR = 12,
    B_WPTR = 16,
    MAX_BLOCKS = 1 << 20,
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

struct data_block {
    uint32_t start, size;
    int refs;
};

struct block {
    uint32_t header;
    struct data_block *data;
    struct block *next;
};

static struct block *blocks[256];

static struct block **slot(uint32_t header) { return &blocks[(header >> 4) & 255]; }

static struct block *block_of(uint32_t header)
{
    for (struct block *b = *slot(header); b; b = b->next)
        if (b->header == header) return b;
    return NULL;
}

static uint32_t new_block(struct data_block *shared, uint32_t size)
{
    struct data_block *d = shared;
    if (!d) {
        d = calloc(1, sizeof(*d));
        d->start = gcalloc(1, size ? size : 1);
        if (!d->start) {
            free(d);
            return 0;
        }
        d->size = size;
    }
    uint32_t header = gcalloc(1, BUFFER_SIZE);
    if (!header) {
        if (!shared) {
            gfree(d->start);
            free(d);
        }
        return 0;
    }
    ++d->refs;
    gw32(header + B_RPTR, d->start);
    gw32(header + B_WPTR, d->start);
    struct block *b = calloc(1, sizeof(*b));
    b->header = header;
    b->data = d;
    pthread_mutex_lock(&lock);
    b->next = *slot(header);
    *slot(header) = b;
    pthread_mutex_unlock(&lock);
    return header;
}

static void free_block(uint32_t header)
{
    pthread_mutex_lock(&lock);
    struct block *b = NULL;
    for (struct block **p = slot(header); *p; p = &(*p)->next) {
        if ((*p)->header == header) {
            b = *p;
            *p = b->next;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    if (!b) return;
    if (--b->data->refs <= 0) {
        gfree(b->data->start);
        free(b->data);
    }
    free(b);
    gfree(header);
}

static uint32_t message_length(uint32_t m)
{
    uint32_t total = 0;
    for (int n = 0; m && n < MAX_BLOCKS; ++n, m = gr32(m + B_NEXT)) total += gr32(m + B_WPTR) - gr32(m + B_RPTR);
    return total;
}

static void free_message(uint32_t m)
{
    for (int n = 0; m && n < MAX_BLOCKS; ++n) {
        uint32_t next = gr32(m + B_NEXT);
        free_block(m);
        m = next;
    }
}

static void copy_fields(uint32_t from, uint32_t to) { memcpy(g2h(to + 24), g2h(from + 24), BUFFER_SIZE - 24); }

static uint32_t duplicate(uint32_t m, uint32_t flags)
{
    if (!m) return 0;
    if (flags & kQTSDuplicateBufferFlag_FlattenMessage) {
        uint32_t length = message_length(m), out = new_block(NULL, length);
        if (!out) return 0;
        uint32_t at = gr32(out + B_RPTR);
        for (uint32_t b = m; b; b = gr32(b + B_NEXT)) {
            uint32_t n = gr32(b + B_WPTR) - gr32(b + B_RPTR);
            if (n) memcpy(g2h(at), g2h(gr32(b + B_RPTR)), n);
            at += n;
        }
        copy_fields(m, out);
        gw32(out + B_WPTR, at);
        return out;
    }
    uint32_t first = 0, last = 0;
    for (int n = 0; m && n < MAX_BLOCKS; ++n, m = gr32(m + B_NEXT)) {
        pthread_mutex_lock(&lock);
        struct block *b = block_of(m);
        struct data_block *d = b ? b->data : NULL;
        pthread_mutex_unlock(&lock);
        uint32_t rptr = gr32(m + B_RPTR), wptr = gr32(m + B_WPTR), out;
        if (d && !(flags & kQTSDuplicateBufferFlag_CopyData)) {
            out = new_block(d, 0);
            if (out) {
                gw32(out + B_RPTR, rptr);
                gw32(out + B_WPTR, wptr);
            }
        } else if (d) {
            out = new_block(NULL, d->size);
            if (out) {
                uint32_t start = gr32(out + B_RPTR);
                if (d->size) memcpy(g2h(start), g2h(d->start), d->size);
                gw32(out + B_RPTR, start + (rptr - d->start));
                gw32(out + B_WPTR, start + (wptr - d->start));
            }
        } else {
            out = new_block(NULL, wptr - rptr);
            if (out) {
                uint32_t start = gr32(out + B_RPTR);
                if (wptr > rptr) memcpy(g2h(start), g2h(rptr), wptr - rptr);
                gw32(out + B_WPTR, start + (wptr - rptr));
            }
        }
        if (!out) {
            free_message(first);
            return 0;
        }
        copy_fields(m, out);
        if (last) gw32(last + B_NEXT, out);
        else first = out;
        last = out;
    }
    return first;
}

BRIDGE(b_QTSNoErr) { R32(c, noErr); }

static uint32_t new_ptr(uint32_t size, uint32_t flags)
{
    return qt_toolbox(flags & kQTSMemAllocClearMem ? "_NewPtrClear" : "_NewPtr", &size, 1);
}

BRIDGE(b_QTSNewPtr)
{
    qt_clear32(A(c, 2));
    R32(c, new_ptr(A(c, 0), A(c, 1)));
}

BRIDGE(b_QTSNewHandle)
{
    qt_clear32(A(c, 2));
    uint32_t size = A(c, 0);
    R32(c, qt_toolbox(A(c, 1) & kQTSMemAllocClearMem ? "_NewHandleClear" : "_NewHandle", &size, 1));
}

BRIDGE(b_QTSAllocMemPtr) { R32(c, new_ptr(A(c, 0), A(c, 1))); }

BRIDGE(b_QTSReleaseMemPtr)
{
    uint32_t p = A(c, 0);
    if (p) qt_toolbox("_DisposePtr", &p, 1);
}

BRIDGE(b_QTSNewStreamBuffer)
{
    uint32_t out = A(c, 2);
    qt_clear32(out);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t b = new_block(NULL, A(c, 0));
    if (b) gw32(out, b);
    R32(c, b ? noErr : (uint32_t)memFullErr);
}

BRIDGE(b_QTSAllocBuffer)
{
    int32_t size = (int32_t)A(c, 0);
    R32(c, size < 0 ? 0 : new_block(NULL, (uint32_t)size));
}

BRIDGE(b_QTSDupMessage) { R32(c, duplicate(A(c, 0), 0)); }
BRIDGE(b_QTSCopyMessage) { R32(c, duplicate(A(c, 0), kQTSDuplicateBufferFlag_CopyData)); }

BRIDGE(b_QTSFlattenMessage)
{
    R32(c, duplicate(A(c, 0), kQTSDuplicateBufferFlag_CopyData | kQTSDuplicateBufferFlag_FlattenMessage));
}

BRIDGE(b_QTSFreeMessage) { free_message(A(c, 0)); }
BRIDGE(b_QTSMessageLength) { R32(c, message_length(A(c, 0))); }

BRIDGE(b_QTSStreamBufferDataInfo)
{
    uint32_t b = A(c, 0), start = A(c, 1), max = A(c, 2);
    pthread_mutex_lock(&lock);
    struct block *k = b ? block_of(b) : NULL;
    uint32_t at = k ? k->data->start : b ? gr32(b + B_RPTR) : 0;
    uint32_t size = k ? k->data->size : b ? gr32(b + B_WPTR) - gr32(b + B_RPTR) : 0;
    pthread_mutex_unlock(&lock);
    if (start) gw32(start, at);
    if (max) gw32(max, size);
}

BRIDGE(b_QTSDuplicateMessage)
{
    uint32_t out = A(c, 2);
    qt_clear32(out);
    if (!A(c, 0) || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t copy = duplicate(A(c, 0), A(c, 1));
    if (copy) gw32(out, copy);
    R32(c, copy ? noErr : (uint32_t)memFullErr);
}

static char app_name[512];

#define VERSION_SUFFIX "/7.6.6 (qtver=7.6.6;cpu=IA32;os=Mac 10.6.8)"

BRIDGE(b_QTSSetNetworkAppName)
{
    const char *name = A(c, 0) ? AS(c, 0) : NULL;
    if (!name) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    if (A(c, 1) & kQTSNetworkAppNameIsFullNameFlag) snprintf(app_name, sizeof(app_name), "%s", name);
    else snprintf(app_name, sizeof(app_name), "%s" VERSION_SUFFIX, name);
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_QTSGetNetworkAppName)
{
    uint32_t out = A(c, 1);
    qt_clear32(out);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    char name[512];
    snprintf(name, sizeof(name), "%s", app_name[0] ? app_name : "QuickTime" VERSION_SUFFIX);
    pthread_mutex_unlock(&lock);
    uint32_t size = (uint32_t)strlen(name) + 1;
    uint32_t p = qt_toolbox("_NewPtr", &size, 1);
    if (!p) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    memcpy(g2h(p), name, size);
    gw32(out, p);
    R32(c, noErr);
}

BRIDGE(b_QTSGetErrorString)
{
    static const struct {
        int32_t code;
        const char *text;
    } errors[] = {
        {-5400, "Bad selector"},     {-5401, "Bad state"},        {-5402, "Bad data"},
        {-5403, "Unsupported data type"}, {-5404, "Unsupported rate"}, {-5405, "Unsupported feature"},
        {-5406, "Too much data"},    {-5407, "Unknown value"},    {-5408, "Timed out"},
        {-5420, "Connection failed"}, {-5421, "Address busy"},
    };
    int32_t code = (int32_t)A(c, 0);
    uint32_t max = A(c, 1), out = A(c, 2);
    for (size_t k = 0; k < sizeof(errors) / sizeof(errors[0]); ++k) {
        if (errors[k].code != code) continue;
        if (out && max) {
            size_t n = strlen(errors[k].text);
            if (n > max - 1) n = max - 1;
            memcpy(g2h(out), errors[k].text, n);
            gw8(out + (uint32_t)n, 0);
        }
        R32(c, 1);
        return;
    }
    R32(c, 0);
}

static uint32_t find_by_id(uint32_t container, uint32_t parent, uint32_t type, uint32_t id)
{
    uint32_t args[5] = {container, parent, type, id, 0};
    return qt_toolbox("_QTFindChildByID", args, 5);
}

static int32_t find_or_make(uint32_t container, uint32_t parent, uint32_t type, uint32_t id, uint32_t *atom)
{
    *atom = find_by_id(container, parent, type, id);
    if (*atom) return noErr;
    uint32_t cell = gcalloc(1, 4);
    uint32_t args[8] = {container, parent, type, id, 0, 0, 0, cell};
    int32_t err = (int16_t)qt_toolbox("_QTInsertChild", args, 8);
    *atom = gr32(cell);
    gfree(cell);
    return err;
}

static int32_t set_leaf(uint32_t container, uint32_t parent, uint32_t type, uint32_t data, uint32_t size)
{
    uint32_t atom = find_by_id(container, parent, type, 1);
    if (atom) {
        uint32_t args[4] = {container, atom, size, data};
        return (int16_t)qt_toolbox("_QTSetAtomData", args, 4);
    }
    uint32_t args[8] = {container, parent, type, 1, 0, size, data, 0};
    return (int16_t)qt_toolbox("_QTInsertChild", args, 8);
}

static int32_t set_type_leaf(uint32_t container, uint32_t parent, uint32_t type, uint32_t value)
{
    uint32_t data = gmemdup(&value, 4);
    int32_t err = set_leaf(container, parent, type, data, 4);
    gfree(data);
    return err;
}

BRIDGE(b_QTSGetOrMakeStatAtomForStream)
{
    uint32_t container = A(c, 0), stream = A(c, 1), out = A(c, 2), atom = 0;
    qt_clear32(out);
    if (!container || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err = find_or_make(container, 0, QT_FOURCC('s', 't', 'r', 'm'), stream ? stream : 1, &atom);
    if (!err) gw32(out, atom);
    R32(c, (uint32_t)err);
}

static int32_t statistic(struct gcall *c, uint32_t *stat)
{
    if (!A(c, 0)) return paramErr;
    return find_or_make(A(c, 0), A(c, 1), A(c, 2), 1, stat);
}

BRIDGE(b_QTSInsertStatistic)
{
    uint32_t stat;
    int32_t err = statistic(c, &stat);
    if (!err) err = set_leaf(A(c, 0), stat, QT_FOURCC('d', 'a', 't', 'a'), A(c, 3), A(c, 4));
    if (!err) err = set_type_leaf(A(c, 0), stat, QT_FOURCC('f', 'r', 'm', 't'), A(c, 5));
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTSInsertStatisticName)
{
    uint32_t stat;
    int32_t err = statistic(c, &stat);
    if (!err) err = set_leaf(A(c, 0), stat, QT_FOURCC('n', 'a', 'm', 'e'), A(c, 3), A(c, 4));
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTSInsertStatisticUnits)
{
    uint32_t stat;
    int32_t err = statistic(c, &stat);
    if (!err) err = set_type_leaf(A(c, 0), stat, QT_FOURCC('u', 'n', 'i', 't'), A(c, 3));
    if (!err) err = set_leaf(A(c, 0), stat, QT_FOURCC('u', 'n', 'i', 'n'), A(c, 4), A(c, 5));
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTSInitializeMediaParams)
{
    uint32_t p = A(c, 0);
    if (!p) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    memset(g2h(p), 0, 80);
    int32_t m[9];
    qt_matrix_identity(m);
    for (int k = 0; k < 9; ++k) gw32(p + 8 + 4 * (uint32_t)k, (uint32_t)m[k]);
    gw16(p + 56, 0x40);
    for (int k = 0; k < 3; ++k) gw16(p + 58 + 2 * (uint32_t)k, 0x8000);
    gw16(p + 64, 0x100);
    gw16(p + 66, 0x100);
    R32(c, noErr);
}

struct candidate {
    uint32_t component;
    int32_t tags[16][2];
    int ntags;
    unsigned order;
};

struct want {
    int by_id, by_name, packetizer;
    uint32_t id;
    const char *name;
    uint32_t media_type, data_format, capabilities;
    uint8_t matrix_type;
};

static int element_matches(const struct want *w, const uint8_t *e, uint32_t n, struct candidate *cand, uint32_t *used)
{
    uint32_t at = 0;
    if (w->packetizer) {
        if (n < 24) return 0;
        at = 20;
    }
    if (n < at + 4) return 0;
    uint32_t count = qt_be32(e + at);
    at += 4;
    if (count > 64 || n < at + 8 * count + 8) return 0;
    const uint8_t *tags = e + at;
    at += 8 * count;
    uint8_t payload_id = e[at + 4];
    const char *name = (const char *)e + at + 8;
    size_t len = strnlen(name, n - at - 8);
    *used = (uint32_t)((at + 8 + len + 1 + 3) & ~3u);
    int ok = 1;
    if (w->by_id) ok = payload_id == w->id;
    if (w->by_name) ok = len < n - at - 8 && w->name && !strcasecmp(name, w->name);
    if (w->packetizer && !w->by_id && !w->by_name) {
        uint32_t media = qt_be32(e), format = qt_be32(e + 4), caps = qt_be32(e + 12);
        ok = (!media || !w->media_type || media == w->media_type) && (!format || !w->data_format || format == w->data_format) &&
             !(w->capabilities & ~caps) && e[16] >= w->matrix_type;
    }
    if (!ok) return 0;
    cand->ntags = count < 16 ? (int)count : 16;
    for (int k = 0; k < cand->ntags; ++k) {
        cand->tags[k][0] = (int32_t)qt_be32(tags + 8 * k);
        cand->tags[k][1] = (int32_t)qt_be32(tags + 8 * k + 4);
    }
    return 1;
}

static int resource_matches(uint32_t component, uint32_t resource_type, const struct want *w, struct candidate *cand)
{
    uint32_t instance = 0;
    if (qt_open_component(component, &instance) || !instance) return 0;
    uint32_t cell = gcalloc(1, 4);
    uint32_t args[3] = {resource_type, 1, cell};
    int32_t err = qt_component_call(instance, kComponentGetPublicResourceSelect, args, 3);
    uint32_t h = gr32(cell);
    gfree(cell);
    qt_close_component(instance);
    if (err || !h || !gr32(h)) return 0;
    const uint8_t *p = qt_handle_data(h);
    uint32_t size = s32_handle_size(h), at = 0, used = 0;
    int found = 0;
    while (!found && at < size) {
        found = element_matches(w, p + at, size - at, cand, &used);
        if (!used) break;
        at += used;
    }
    s32_handle_dispose(h);
    return found;
}

static uint32_t sort_request;
static int32_t sort_count;

static int32_t tag_value(const struct candidate *c, int32_t tag)
{
    for (int k = 0; k < c->ntags; ++k)
        if (c->tags[k][0] == tag) return c->tags[k][1];
    return 0;
}

static int compare_candidates(const void *a, const void *b)
{
    const struct candidate *x = a, *y = b;
    for (int32_t k = 0; k < sort_count; ++k) {
        int32_t tag = (int32_t)gr32(sort_request + 4 + 8 * (uint32_t)k);
        int32_t dir = (int32_t)gr32(sort_request + 8 + 8 * (uint32_t)k);
        int32_t vx = tag_value(x, tag), vy = tag_value(y, tag);
        if (vx != vy) return (vx < vy) == (dir >= 0) ? -1 : 1;
    }
    return x->order < y->order ? -1 : x->order > y->order;
}

static pthread_mutex_t sort_lock = PTHREAD_MUTEX_INITIALIZER;

static int32_t component_list(const struct want *w, uint32_t sort, uint32_t out)
{
    qt_clear32(out);
    if (!out) return paramErr;
    uint32_t type = w->packetizer ? QT_FOURCC('r', 't', 'p', 'm') : QT_FOURCC('r', 't', 'p', 'r');
    uint32_t resource = w->packetizer ? QT_FOURCC('p', 'c', 'k', 'i') : QT_FOURCC('r', 's', 'm', 'i');
    struct candidate *list = NULL;
    unsigned n = 0;
    for (uint32_t k = qt_find_component(0, type, 0, 0); k; k = qt_find_component(k, type, 0, 0)) {
        struct candidate cand;
        memset(&cand, 0, sizeof(cand));
        if (!resource_matches(k, resource, w, &cand)) continue;
        cand.component = k;
        cand.order = n;
        list = realloc(list, (n + 1) * sizeof(*list));
        list[n++] = cand;
    }
    if (n > 1 && sort) {
        pthread_mutex_lock(&sort_lock);
        sort_request = sort;
        sort_count = (int32_t)gr32(sort);
        if (sort_count > 64) sort_count = 64;
        qsort(list, n, sizeof(*list), compare_candidates);
        pthread_mutex_unlock(&sort_lock);
    }
    uint32_t cell = gcalloc(1, 4);
    int32_t err = (int16_t)qt_toolbox("_QTNewAtomContainer", &cell, 1);
    uint32_t container = gr32(cell);
    for (unsigned k = 0; !err && k < n; ++k) {
        uint8_t be[4];
        qt_put32(be, list[k].component);
        uint32_t data = gmemdup(be, 4);
        uint32_t args[8] = {container, 0, type, k + 1, 0, 4, data, 0};
        err = (int16_t)qt_toolbox("_QTInsertChild", args, 8);
        gfree(data);
    }
    gfree(cell);
    free(list);
    if (err) {
        if (container) qt_toolbox("_QTDisposeAtomContainer", &container, 1);
        return err;
    }
    gw32(out, container);
    return noErr;
}

BRIDGE(b_QTSFindMediaPacketizer)
{
    struct want w = {0};
    w.packetizer = 1;
    uint32_t req = A(c, 0), desc = A(c, 1);
    if (req) {
        w.media_type = gr32(req);
        w.data_format = gr32(req + 4);
        w.capabilities = gr32(req + 8);
        w.matrix_type = gr8(req + 12);
    }
    if (desc && gr32(desc) && s32_handle_size(desc) >= 8) w.data_format = gr32(gr32(desc) + 4);
    R32(c, (uint32_t)component_list(&w, A(c, 2), A(c, 3)));
}

BRIDGE(b_QTSFindMediaPacketizerForTrack)
{
    struct want w = {0};
    w.packetizer = 1;
    struct qt_track *t = qt_track_of(A(c, 0));
    if (!t || !t->media) {
        qt_clear32(A(c, 3));
        R32(c, (uint32_t)invalidTrack);
        return;
    }
    w.media_type = t->media->type;
    uint32_t desc = s32_handle_new(0, 0), media = t->media->handle;
    uint32_t args[3] = {media, A(c, 1), desc};
    qt_toolbox("_GetMediaSampleDescription", args, 3);
    if (s32_handle_size(desc) >= 8) w.data_format = gr32(gr32(desc) + 4);
    s32_handle_dispose(desc);
    R32(c, (uint32_t)component_list(&w, A(c, 2), A(c, 3)));
}

BRIDGE(b_QTSFindMediaPacketizerForPayloadID)
{
    struct want w = {0};
    w.packetizer = w.by_id = 1;
    w.id = A(c, 0) & 0xff;
    R32(c, (uint32_t)component_list(&w, A(c, 1), A(c, 2)));
}

BRIDGE(b_QTSFindMediaPacketizerForPayloadName)
{
    struct want w = {0};
    w.packetizer = w.by_name = 1;
    w.name = A(c, 0) ? AS(c, 0) : NULL;
    R32(c, (uint32_t)component_list(&w, A(c, 1), A(c, 2)));
}

BRIDGE(b_QTSFindReassemblerForPayloadID)
{
    struct want w = {0};
    w.by_id = 1;
    w.id = A(c, 0) & 0xff;
    R32(c, (uint32_t)component_list(&w, A(c, 1), A(c, 2)));
}

BRIDGE(b_QTSFindReassemblerForPayloadName)
{
    struct want w = {0};
    w.by_name = 1;
    w.name = A(c, 0) ? AS(c, 0) : NULL;
    R32(c, (uint32_t)component_list(&w, A(c, 1), A(c, 2)));
}

BRIDGE(b_QTSNewSourcer)
{
    uint32_t init = A(c, 1), out = A(c, 3);
    if (!init || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t component = qt_find_component(0, QT_FOURCC('s', 'r', 'c', 'r'), gr32(init + 8), 0), instance = 0;
    if (!component || qt_open_component(component, &instance) || !instance) {
        R32(c, (uint32_t)qtsUnsupportedFeatureErr);
        return;
    }
    int32_t err = qt_component_call(instance, kQTSSourcerInitializeSelect, &init, 1);
    if (err) {
        qt_close_component(instance);
        R32(c, (uint32_t)err);
        return;
    }
    gw32(out, instance);
    R32(c, noErr);
}

struct failure {
    const char *name;
    char result;
    const char *clear;
};

static const struct failure failures[] = {
    {"_QTSNewPresentation", 'e', "14"},
    {"_QTSNewPresentationFromData", 'e', "44"},
    {"_QTSNewPresentationFromDataRef", 'e', "34"},
    {"_QTSNewPresentationFromFile", 'e', "24"},
    {"_QTSDisposePresentation", 'n', ""},
    {"_QTSDisposeStatHelper", 'n', ""},
    {"_QTSDisposeStream", 'e', ""},
    {"_QTSNewStatHelper", 'e', "44"},
    {"_QTSPresAddSourcer", 'e', ""},
    {"_QTSPresExport", 'e', ""},
    {"_QTSPresGetActiveSegment", 'e', ""},
    {"_QTSPresGetClip", 'e', ""},
    {"_QTSPresGetDimensions", 'e', ""},
    {"_QTSPresGetEnable", 'e', ""},
    {"_QTSPresGetFlags", 'e', ""},
    {"_QTSPresGetGWorld", 'e', ""},
    {"_QTSPresGetGraphicsMode", 'e', ""},
    {"_QTSPresGetIndSourcer", 'e', ""},
    {"_QTSPresGetInfo", 'e', ""},
    {"_QTSPresGetMatrix", 'e', ""},
    {"_QTSPresGetNotificationProc", 'e', ""},
    {"_QTSPresGetPicture", 'e', ""},
    {"_QTSPresGetPlayHints", 'e', ""},
    {"_QTSPresGetPreferredRate", 'e', ""},
    {"_QTSPresGetPresenting", 'e', ""},
    {"_QTSPresGetSettings", 'e', ""},
    {"_QTSPresGetSettingsAsText", 'e', ""},
    {"_QTSPresGetTimeBase", 'e', ""},
    {"_QTSPresGetTimeScale", 'e', ""},
    {"_QTSPresGetVisualContext", 'e', ""},
    {"_QTSPresGetVolumes", 'e', ""},
    {"_QTSPresHasCharacteristic", 'e', ""},
    {"_QTSPresInvalidateRegion", 'e', ""},
    {"_QTSPresNewStream", 'e', ""},
    {"_QTSPresPreroll", 'e', ""},
    {"_QTSPresPreroll64", 'e', ""},
    {"_QTSPresPreview", 'e', ""},
    {"_QTSPresRemoveSourcer", 'e', ""},
    {"_QTSPresSetActiveSegment", 'e', ""},
    {"_QTSPresSetClip", 'e', ""},
    {"_QTSPresSetDimensions", 'e', ""},
    {"_QTSPresSetEnable", 'e', ""},
    {"_QTSPresSetFlags", 'e', ""},
    {"_QTSPresSetGWorld", 'e', ""},
    {"_QTSPresSetGraphicsMode", 'e', ""},
    {"_QTSPresSetInfo", 'e', ""},
    {"_QTSPresSetMatrix", 'e', ""},
    {"_QTSPresSetNotificationProc", 'e', ""},
    {"_QTSPresSetPlayHints", 'e', ""},
    {"_QTSPresSetPreferredRate", 'e', ""},
    {"_QTSPresSetPresenting", 'e', ""},
    {"_QTSPresSetSettings", 'e', ""},
    {"_QTSPresSetVisualContext", 'e', ""},
    {"_QTSPresSetVolumes", 'e', ""},
    {"_QTSPresSettingsDialog", 'e', ""},
    {"_QTSPresSettingsDialogWithFilters", 'e', ""},
    {"_QTSPresSkipTo", 'e', ""},
    {"_QTSPresSkipTo64", 'e', ""},
    {"_QTSPresStart", 'e', ""},
    {"_QTSPresStop", 'e', ""},
    {"_QTSStatHelperGetStats", 'e', ""},
    {"_QTSStatHelperResetIter", 'e', ""},
    {"_QTSPrefsAddConnectionSetting", 'f', ""},
    {"_QTSPrefsAddProxySetting", 'f', ""},
    {"_QTSPrefsAddProxyUserInfo", 'f', ""},
    {"_QTSPrefsFindConnectionByType", 'f', "3442"},
    {"_QTSPrefsFindProxyByType", 'f', "3442"},
    {"_QTSPrefsFindProxyUserInfoByType", 'f', "3p4p"},
    {"_QTSPrefsGetActiveConnection", 'e', "1g"},
    {"_QTSPrefsGetInstantOnSettings", 'f', "08"},
    {"_QTSPrefsGetNoProxyURLs", 'f', "04"},
    {"_QTSPrefsSetInstantOnSettings", 'f', ""},
    {"_QTSPrefsSetNoProxyURLs", 'f', ""},
    {"_QTSGetStreamPresentation", 'z', ""},
    {"_QTSPresGetIndStream", 'z', ""},
    {"_QTSPresGetNumSourcers", 'z', ""},
    {"_QTSPresGetNumStreams", 'z', ""},
    {"_QTSStatHelperGetNumStats", 'z', ""},
    {"_QTSPresIdle", 'v', ""},
    {"_QTSStatHelperNext", 'z', ""},
};

enum { FAILURE_COUNT = sizeof(failures) / sizeof(failures[0]) };

BRIDGE(b_QTSFailure)
{
    const char *name = bridge_current_name(c);
    const struct failure *f = NULL;
    for (int k = 0; name && !f && k < FAILURE_COUNT; ++k)
        if (!strcmp(failures[k].name, name)) f = &failures[k];
    if (!f) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    qt_clear_outputs(c, f->clear);
    switch (f->result) {
    case 'f':
        R32(c, (uint32_t)qtsUnsupportedFeatureErr);
        break;
    case 'n':
    case 'z':
        R32(c, 0);
        break;
    case 'v':
        break;
    default:
        R32(c, (uint32_t)paramErr);
    }
}

static const struct bridge_def defs[] = {
    BFN("_InitializeQTS", b_QTSNoErr),
    BFN("_TerminateQTS", b_QTSNoErr),
    BFN("_QTSNewPtr", b_QTSNewPtr),
    BFN("_QTSNewHandle", b_QTSNewHandle),
    BFN("_QTSAllocMemPtr", b_QTSAllocMemPtr),
    BFN("_QTSReleaseMemPtr", b_QTSReleaseMemPtr),
    BFN("_QTSNewStreamBuffer", b_QTSNewStreamBuffer),
    BFN("_QTSAllocBuffer", b_QTSAllocBuffer),
    BFN("_QTSDupMessage", b_QTSDupMessage),
    BFN("_QTSCopyMessage", b_QTSCopyMessage),
    BFN("_QTSFlattenMessage", b_QTSFlattenMessage),
    BFN("_QTSFreeMessage", b_QTSFreeMessage),
    BFN("_QTSMessageLength", b_QTSMessageLength),
    BFN("_QTSStreamBufferDataInfo", b_QTSStreamBufferDataInfo),
    BFN("_QTSDuplicateMessage", b_QTSDuplicateMessage),
    BFN("_QTSSetNetworkAppName", b_QTSSetNetworkAppName),
    BFN("_QTSGetNetworkAppName", b_QTSGetNetworkAppName),
    BFN("_QTSGetErrorString", b_QTSGetErrorString),
    BFN("_QTSInsertStatistic", b_QTSInsertStatistic),
    BFN("_QTSInsertStatisticName", b_QTSInsertStatisticName),
    BFN("_QTSInsertStatisticUnits", b_QTSInsertStatisticUnits),
    BFN("_QTSGetOrMakeStatAtomForStream", b_QTSGetOrMakeStatAtomForStream),
    BFN("_QTSInitializeMediaParams", b_QTSInitializeMediaParams),
    BFN("_QTSFindMediaPacketizer", b_QTSFindMediaPacketizer),
    BFN("_QTSFindMediaPacketizerForPayloadID", b_QTSFindMediaPacketizerForPayloadID),
    BFN("_QTSFindMediaPacketizerForPayloadName", b_QTSFindMediaPacketizerForPayloadName),
    BFN("_QTSFindMediaPacketizerForTrack", b_QTSFindMediaPacketizerForTrack),
    BFN("_QTSFindReassemblerForPayloadID", b_QTSFindReassemblerForPayloadID),
    BFN("_QTSFindReassemblerForPayloadName", b_QTSFindReassemblerForPayloadName),
    BFN("_QTSNewSourcer", b_QTSNewSourcer),
};

void qt_qts_register(void)
{
    static struct bridge_def failure_defs[FAILURE_COUNT];
    for (int k = 0; k < FAILURE_COUNT; ++k) failure_defs[k] = (struct bridge_def)BFN(failures[k].name, b_QTSFailure);
    bridge_register(failure_defs, FAILURE_COUNT);
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
