#include "qt_rest.h"

#include <math.h>
#include <stdlib.h>

enum {
    buffersTooSmall = -210,
    kQTPropertyClass_SampleTable = QT_FOURCC('q', 't', 's', 't'),
    kQTSampleTablePropertyID_TotalDecodeDuration = QT_FOURCC('t', 'd', 'e', 'd'),
    kQTSampleTablePropertyID_MinDisplayOffset = QT_FOURCC('<', 'd', 'd', 'd'),
    kQTSampleTablePropertyID_MaxDisplayOffset = QT_FOURCC('>', 'd', 'd', 'd'),
    kQTSampleTablePropertyID_MinRelativeDisplayTime = QT_FOURCC('<', 'd', 'i', 's'),
    kQTSampleTablePropertyID_MaxRelativeDisplayTime = QT_FOURCC('>', 'd', 'i', 's'),
    ATTR_DISCONTIGUOUS = 1 << 0,
    ATTR_SIZE = 1 << 1,
    ATTR_DURATION = 1 << 2,
    ATTR_OFFSET = 1 << 3,
    ATTR_DESCRIPTION = 1 << 4,
    ATTR_FLAGS = 1 << 5,
    mediaSampleEarlierDisplayTimesAllowed = 1 << 30,
};

struct sample {
    int64_t offset;
    uint32_t size;
    int64_t duration;
    int64_t display_offset;
    uint32_t flags;
    uint32_t desc;
};

struct desc {
    uint32_t id;
    int32_t media_index;
    struct qt_blob bytes;
};

struct table {
    struct qt_object o;
    int32_t scale;
    struct desc *descs;
    int ndescs;
    uint32_t next_id;
    struct sample *samples;
    int64_t count, capacity;
};

static void destroy(void *self)
{
    struct table *t = self;
    for (int k = 0; k < t->ndescs; ++k) free(t->descs[k].bytes.bytes);
    free(t->descs);
    free(t->samples);
}

static struct table *table_of(uint32_t handle) { return qt_object_of(handle, QT_KIND_SAMPLE_TABLE); }

static struct table *table_new(int32_t scale)
{
    struct table *t = qt_object_new(sizeof(*t), QT_KIND_SAMPLE_TABLE, destroy);
    t->scale = scale;
    t->next_id = 1;
    return t;
}

static uint32_t add_desc(struct table *t, const uint8_t *bytes, uint32_t size, int32_t media_index, uint32_t id)
{
    t->descs = realloc(t->descs, (size_t)(t->ndescs + 1) * sizeof(*t->descs));
    struct desc *d = &t->descs[t->ndescs++];
    memset(d, 0, sizeof(*d));
    d->id = id ? id : t->next_id;
    if (d->id >= t->next_id) t->next_id = d->id + 1;
    d->media_index = media_index;
    qt_blob_set(&d->bytes, bytes, size);
    return d->id;
}

static struct desc *find_desc(struct table *t, uint32_t id)
{
    for (int k = 0; k < t->ndescs; ++k)
        if (t->descs[k].id == id) return &t->descs[k];
    return NULL;
}

static void reserve(struct table *t, int64_t more)
{
    if (t->count + more <= t->capacity) return;
    int64_t want = t->capacity ? t->capacity : 16;
    while (want < t->count + more) want *= 2;
    t->samples = realloc(t->samples, (size_t)want * sizeof(*t->samples));
    t->capacity = want;
}

static struct table *table_copy(const struct table *from)
{
    struct table *t = table_new(from->scale);
    for (int k = 0; k < from->ndescs; ++k)
        add_desc(t, from->descs[k].bytes.bytes, from->descs[k].bytes.size, from->descs[k].media_index,
                 from->descs[k].id);
    t->next_id = from->next_id;
    reserve(t, from->count);
    if (from->count) memcpy(t->samples, from->samples, (size_t)from->count * sizeof(*t->samples));
    t->count = from->count;
    return t;
}

static void out_table(uint32_t out, struct table *t) { if (out) gw32(out, t ? t->o.handle : 0); }

BRIDGE(b_QTSampleTableCreateMutable)
{
    int32_t scale = (int32_t)A(c, 1);
    if (scale <= 0 || !A(c, 3)) {
        out_table(A(c, 3), NULL);
        R32(c, (uint32_t)paramErr);
        return;
    }
    out_table(A(c, 3), table_new(scale));
    R32(c, noErr);
}

BRIDGE(b_QTSampleTableCreateMutableCopy)
{
    struct table *from = table_of(A(c, 1));
    if (!from || !A(c, 3)) {
        out_table(A(c, 3), NULL);
        R32(c, (uint32_t)paramErr);
        return;
    }
    out_table(A(c, 3), table_copy(from));
    R32(c, noErr);
}

BRIDGE(b_QTSampleTableAddSampleDescription)
{
    struct table *t = table_of(A(c, 0));
    uint32_t h = A(c, 1), size = h ? s32_handle_size(h) : 0;
    if (!t || !h || !size || !qt_handle_data(h)) {
        qt_clear32(A(c, 3));
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t id = add_desc(t, qt_handle_data(h), size, (int32_t)A(c, 2), 0);
    if (A(c, 3)) gw32(A(c, 3), id);
    R32(c, noErr);
}

BRIDGE(b_QTSampleTableAddSampleReferences)
{
    struct table *t = table_of(A(c, 0));
    int64_t offset = AQ(c, 1), duration = AQ(c, 4), display = AQ(c, 6), n = AQ(c, 8);
    uint32_t size = A(c, 3), flags = A(c, 10), id = A(c, 11), out = A(c, 12);
    if (!t || n <= 0 || !find_desc(t, id)) {
        qt_clear64(out);
        R32(c, (uint32_t)paramErr);
        return;
    }
    reserve(t, n);
    int64_t first = t->count + 1;
    for (int64_t k = 0; k < n; ++k)
        t->samples[t->count++] = (struct sample){offset + k * (int64_t)size, size, duration, display, flags, id};
    if (out) gw64(out, (uint64_t)first);
    R32(c, noErr);
}

static const struct sample *sample_of(uint32_t handle, int64_t n)
{
    struct table *t = table_of(handle);
    return t && n >= 1 && n <= t->count ? &t->samples[n - 1] : NULL;
}

BRIDGE(b_QTSampleTableGetDataOffset)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R64(c, s ? (uint64_t)s->offset : 0);
}

BRIDGE(b_QTSampleTableGetDataSizePerSample)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R32(c, s ? s->size : 0);
}

BRIDGE(b_QTSampleTableGetDecodeDuration)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R64(c, s ? (uint64_t)s->duration : 0);
}

BRIDGE(b_QTSampleTableGetDisplayOffset)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R64(c, s ? (uint64_t)s->display_offset : 0);
}

BRIDGE(b_QTSampleTableGetSampleDescriptionID)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R32(c, s ? s->desc : 0);
}

BRIDGE(b_QTSampleTableGetSampleFlags)
{
    const struct sample *s = sample_of(A(c, 0), AQ(c, 1));
    R32(c, s ? s->flags : 0);
}

BRIDGE(b_QTSampleTableGetNumberOfSamples)
{
    struct table *t = table_of(A(c, 0));
    R64(c, t ? (uint64_t)t->count : 0);
}

BRIDGE(b_QTSampleTableGetTimeScale)
{
    struct table *t = table_of(A(c, 0));
    R32(c, t ? (uint32_t)t->scale : 0);
}

BRIDGE(b_QTSampleTableGetTypeID) { R32(c, qt_object_type(QT_KIND_SAMPLE_TABLE)); }
BRIDGE(b_QTSampleTableRetain) { R32(c, qt_object_retain(A(c, 0), QT_KIND_SAMPLE_TABLE)); }
BRIDGE(b_QTSampleTableRelease) { qt_object_release(A(c, 0), QT_KIND_SAMPLE_TABLE); }

static uint32_t differences(const struct sample *a, const struct sample *b)
{
    uint32_t d = 0;
    if (a->size != b->size) d |= ATTR_SIZE;
    if (a->duration != b->duration) d |= ATTR_DURATION;
    if (a->display_offset != b->display_offset) d |= ATTR_OFFSET;
    if (a->desc != b->desc) d |= ATTR_DESCRIPTION;
    if (a->flags != b->flags) d |= ATTR_FLAGS;
    return d;
}

BRIDGE(b_QTSampleTableGetNextAttributeChange)
{
    struct table *t = table_of(A(c, 0));
    int64_t start = AQ(c, 1);
    uint32_t mask = A(c, 3), out = A(c, 4);
    if (!t || start < 1 || start > t->count) {
        qt_clear64(out);
        R32(c, (uint32_t)(t ? invalidSampleNum : paramErr));
        return;
    }
    if (!mask) mask = ATTR_DISCONTIGUOUS | ATTR_SIZE | ATTR_DURATION | ATTR_OFFSET | ATTR_DESCRIPTION | ATTR_FLAGS;
    const struct sample *base = &t->samples[start - 1];
    int64_t found = 0;
    for (int64_t k = start; k < t->count && !found; ++k) {
        const struct sample *s = &t->samples[k], *p = &t->samples[k - 1];
        uint32_t d = differences(base, s);
        if (s->offset != p->offset + p->size) d |= ATTR_DISCONTIGUOUS;
        if (d & mask) found = k + 1;
    }
    if (out) gw64(out, (uint64_t)(found ? found : t->count + 1));
    R32(c, noErr);
}

static uint32_t desc_for(struct table *dest, const struct desc *d)
{
    for (int k = 0; k < dest->ndescs; ++k) {
        const struct desc *e = &dest->descs[k];
        if (e->bytes.size == d->bytes.size && !memcmp(e->bytes.bytes, d->bytes.bytes, d->bytes.size)) return e->id;
    }
    return add_desc(dest, d->bytes.bytes, d->bytes.size, d->media_index, 0);
}

BRIDGE(b_QTSampleTableReplaceRange)
{
    struct table *dest = table_of(A(c, 0)), *src = A(c, 5) ? table_of(A(c, 5)) : NULL;
    int64_t at = AQ(c, 1), remove = AQ(c, 3), from = AQ(c, 6), insert = AQ(c, 8);
    if (!src) insert = 0;
    if (!dest || (A(c, 5) && !src) || remove < 0 || insert < 0 || at < 1 || at - 1 + remove > dest->count ||
        (insert && (from < 1 || from - 1 + insert > src->count))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct sample *added = insert ? malloc((size_t)insert * sizeof(*added)) : NULL;
    for (int64_t k = 0; k < insert; ++k) {
        added[k] = src->samples[from - 1 + k];
        const struct desc *d = find_desc(src, added[k].desc);
        added[k].desc = d ? desc_for(dest, d) : 0;
    }
    reserve(dest, insert);
    int64_t tail = dest->count - (at - 1 + remove);
    memmove(dest->samples + at - 1 + insert, dest->samples + at - 1 + remove, (size_t)tail * sizeof(*dest->samples));
    if (insert) memcpy(dest->samples + at - 1, added, (size_t)insert * sizeof(*added));
    dest->count += insert - remove;
    free(added);
    R32(c, noErr);
}

static int64_t rescale_round(int64_t v, int32_t from, int32_t to)
{
    __int128 n = (__int128)v * to;
    if (n >= 0) return (int64_t)((n + from / 2) / from);
    return -(int64_t)((-n + from / 2) / from);
}

static int by_display(const void *a, const void *b)
{
    const int64_t *x = a, *y = b;
    if (x[0] != y[0]) return x[0] < y[0] ? -1 : 1;
    return x[1] < y[1] ? -1 : x[1] > y[1];
}

BRIDGE(b_QTSampleTableSetTimeScale)
{
    struct table *t = table_of(A(c, 0));
    int32_t scale = (int32_t)A(c, 1);
    if (!t || scale <= 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (scale == t->scale) {
        R32(c, noErr);
        return;
    }
    for (int64_t k = 0; k < t->count; ++k) {
        struct sample *s = &t->samples[k];
        s->duration = rescale_round(s->duration, t->scale, scale);
        if (s->duration < 1) s->duration = 1;
        s->display_offset = rescale_round(s->display_offset, t->scale, scale);
    }
    t->scale = scale;
    int moved = 1;
    while (moved && t->count > 1) {
        moved = 0;
        int64_t (*order)[2] = malloc((size_t)t->count * sizeof(*order));
        int64_t decode = 0;
        for (int64_t k = 0; k < t->count; ++k) {
            order[k][0] = decode + t->samples[k].display_offset;
            order[k][1] = k;
            decode += t->samples[k].duration;
        }
        qsort(order, (size_t)t->count, sizeof(*order), by_display);
        for (int64_t k = 1; k < t->count; ++k) {
            if (order[k][0] != order[k - 1][0]) continue;
            int64_t later = order[k][1] > order[k - 1][1] ? order[k][1] : order[k - 1][1];
            ++t->samples[later].display_offset;
            moved = 1;
            break;
        }
        free(order);
    }
    R32(c, noErr);
}

static int table_property(struct table *t, uint32_t cls, uint32_t id, int64_t *value)
{
    if (cls != kQTPropertyClass_SampleTable) return 0;
    int64_t total = 0, min_offset = 0, max_offset = 0, min_display = 0, max_display = 0;
    for (int64_t k = 0; k < t->count; ++k) {
        const struct sample *s = &t->samples[k];
        int64_t display = total + s->display_offset;
        if (!k || s->display_offset < min_offset) min_offset = s->display_offset;
        if (!k || s->display_offset > max_offset) max_offset = s->display_offset;
        if (!k || display < min_display) min_display = display;
        if (!k || display > max_display) max_display = display;
        total += s->duration;
    }
    switch (id) {
    case kQTSampleTablePropertyID_TotalDecodeDuration: *value = total; return 1;
    case kQTSampleTablePropertyID_MinDisplayOffset: *value = min_offset; return 1;
    case kQTSampleTablePropertyID_MaxDisplayOffset: *value = max_offset; return 1;
    case kQTSampleTablePropertyID_MinRelativeDisplayTime: *value = min_display; return 1;
    case kQTSampleTablePropertyID_MaxRelativeDisplayTime: *value = max_display; return 1;
    }
    return 0;
}

BRIDGE(b_QTSampleTableGetPropertyInfo)
{
    struct table *t = table_of(A(c, 0));
    int64_t v;
    if (!t || !table_property(t, A(c, 1), A(c, 2), &v)) {
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)(t ? kQTPropertyNotSupportedErr : paramErr));
        return;
    }
    qt_prop_info(A(c, 3), A(c, 4), A(c, 5), QT_PT_SI64, 8, QT_PF_GET_NOW);
    R32(c, noErr);
}

BRIDGE(b_QTSampleTableGetProperty)
{
    struct table *t = table_of(A(c, 0));
    int64_t v;
    if (!t || !table_property(t, A(c, 1), A(c, 2), &v)) {
        qt_clear32(A(c, 5));
        R32(c, (uint32_t)(t ? kQTPropertyNotSupportedErr : paramErr));
        return;
    }
    int32_t err = qt_prop_out(A(c, 3), A(c, 4), A(c, 5), &v, 8, 0);
    R32(c, (uint32_t)(err == kQTPropertyBadValueSizeErr ? buffersTooSmall : err));
}

BRIDGE(b_QTSampleTableSetProperty)
{
    struct table *t = table_of(A(c, 0));
    R32(c, (uint32_t)(t ? kQTPropertyNotSupportedErr : paramErr));
}

BRIDGE(b_QTSampleTableCopySampleDescription)
{
    struct table *t = table_of(A(c, 0));
    const struct desc *d = t ? find_desc(t, A(c, 1)) : NULL;
    if (!d) {
        qt_clear32(A(c, 2));
        qt_clear32(A(c, 3));
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)d->media_index);
    if (A(c, 3)) gw32(A(c, 3), qt_handle_from(d->bytes.bytes, d->bytes.size));
    R32(c, noErr);
}

BRIDGE(b_AddSampleTableToMedia)
{
    struct qt_media *md = qt_media_of(A(c, 0));
    struct table *t = table_of(A(c, 1));
    int64_t first = AQ(c, 2), n = AQ(c, 4);
    uint32_t out = A(c, 6);
    int32_t err = noErr;
    if (!md) err = invalidMedia;
    else if (!t || n < 1) err = paramErr;
    else if (first < 1 || first - 1 + n > t->count) err = invalidSampleNum;
    if (err) {
        if (out) gw64(out, (uint64_t)-1);
        qt_set_error(err);
        R32(c, (uint32_t)err);
        return;
    }
    int64_t start = md->duration;
    for (int64_t k = 0; k < n; ++k) {
        const struct sample *s = &t->samples[first - 1 + k];
        const struct desc *d = find_desc(t, s->desc);
        uint32_t desc = 0, dref = 1;
        if (d && d->bytes.size >= 16) {
            int16_t index;
            memcpy(&index, d->bytes.bytes + 14, 2);
            if (index >= 1 && index <= md->ndrefs) dref = (uint32_t)index;
            desc = qt_media_add_desc(md, d->bytes.bytes, d->bytes.size);
        }
        struct qt_run run = {s->offset, s->size, (int32_t)s->duration, 1, desc, dref, s->flags,
                             (int32_t)s->display_offset, 0, 0, 0};
        qt_media_append_run(md, &run);
    }
    qt_media_changed_samples(md);
    if (out) gw64(out, (uint64_t)start);
    qt_set_error(noErr);
    R32(c, noErr);
}

BRIDGE(b_CopyMediaMutableSampleTable)
{
    struct qt_media *md = qt_media_of(A(c, 0));
    int64_t start = AQ(c, 1), max_samples = AQ(c, 4), max_duration = AQ(c, 6);
    uint32_t start_out = A(c, 3), out = A(c, 8);
    int32_t err = noErr;
    if (!md) err = invalidMedia;
    else if (!out) err = paramErr;
    else if (start < 0 || start >= md->duration) err = timeNotInMedia;
    int run = -1;
    for (int k = 0; !err && k < md->nruns; ++k) {
        const struct qt_run *r = &md->runs[k];
        if (start < r->start + (int64_t)r->count * r->duration) {
            run = k;
            break;
        }
    }
    if (!err && run < 0) err = timeNotInMedia;
    if (err) {
        qt_clear64(start_out);
        qt_clear32(out);
        qt_set_error(err);
        R32(c, (uint32_t)err);
        return;
    }
    struct table *t = table_new(md->scale);
    uint32_t *ids = calloc((size_t)md->ndescs + 1, sizeof(*ids));
    const struct qt_run *r = &md->runs[run];
    int64_t index = r->duration > 0 ? (start - r->start) / r->duration : 0, total = 0, count = 0;
    if (index >= r->count) index = r->count - 1;
    int64_t actual = r->start + index * r->duration;
    for (int k = run; k < md->nruns; ++k, index = 0) {
        r = &md->runs[k];
        int stop = 0;
        for (int64_t i = index; i < r->count; ++i) {
            if (count && ((max_samples > 0 && count >= max_samples) ||
                          (max_duration > 0 && total + r->duration > max_duration))) {
                stop = 1;
                break;
            }
            uint32_t d = r->desc;
            if (d >= 1 && (int)d <= md->ndescs && !ids[d])
                ids[d] = add_desc(t, md->descs[d - 1].bytes, md->descs[d - 1].size, (int32_t)d, 0);
            reserve(t, 1);
            t->samples[t->count++] = (struct sample){r->offset + (int64_t)r->size * i, r->size, r->duration,
                                                     r->display_offset, r->flags, d <= (uint32_t)md->ndescs ? ids[d] : 0};
            total += r->duration;
            ++count;
        }
        if (stop) break;
    }
    free(ids);
    if (start_out) gw64(start_out, (uint64_t)actual);
    gw32(out, t->o.handle);
    qt_set_error(noErr);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_QTSampleTableCreateMutable", b_QTSampleTableCreateMutable),
    BFN("_QTSampleTableCreateMutableCopy", b_QTSampleTableCreateMutableCopy),
    BFN("_QTSampleTableAddSampleDescription", b_QTSampleTableAddSampleDescription),
    BFN("_QTSampleTableAddSampleReferences", b_QTSampleTableAddSampleReferences),
    BFN("_QTSampleTableCopySampleDescription", b_QTSampleTableCopySampleDescription),
    BFN("_QTSampleTableGetNextAttributeChange", b_QTSampleTableGetNextAttributeChange),
    BFN("_QTSampleTableReplaceRange", b_QTSampleTableReplaceRange),
    BFN("_QTSampleTableSetTimeScale", b_QTSampleTableSetTimeScale),
    BFN("_QTSampleTableGetProperty", b_QTSampleTableGetProperty),
    BFN("_QTSampleTableGetPropertyInfo", b_QTSampleTableGetPropertyInfo),
    BFN("_QTSampleTableSetProperty", b_QTSampleTableSetProperty),
    BFN("_QTSampleTableGetDataOffset", b_QTSampleTableGetDataOffset),
    BFN("_QTSampleTableGetDataSizePerSample", b_QTSampleTableGetDataSizePerSample),
    BFN("_QTSampleTableGetDecodeDuration", b_QTSampleTableGetDecodeDuration),
    BFN("_QTSampleTableGetDisplayOffset", b_QTSampleTableGetDisplayOffset),
    BFN("_QTSampleTableGetSampleDescriptionID", b_QTSampleTableGetSampleDescriptionID),
    BFN("_QTSampleTableGetSampleFlags", b_QTSampleTableGetSampleFlags),
    BFN("_QTSampleTableGetNumberOfSamples", b_QTSampleTableGetNumberOfSamples),
    BFN("_QTSampleTableGetTimeScale", b_QTSampleTableGetTimeScale),
    BFN("_QTSampleTableGetTypeID", b_QTSampleTableGetTypeID),
    BFN("_QTSampleTableRetain", b_QTSampleTableRetain),
    BFN("_QTSampleTableRelease", b_QTSampleTableRelease),
    BFN("_AddSampleTableToMedia", b_AddSampleTableToMedia),
    BFN("_CopyMediaMutableSampleTable", b_CopyMediaMutableSampleTable),
};

void qt_samples_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
