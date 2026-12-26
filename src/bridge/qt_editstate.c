#include "qt_rest.h"

#include <pthread.h>
#include <stdlib.h>

struct dref_snap {
    uint32_t type;
    struct qt_blob bytes;
    int owned;
};

struct media_snap {
    uint32_t handle;
    uint32_t type;
    int32_t scale;
    int16_t language, quality;
    struct dref_snap *drefs;
    int ndrefs, default_dref;
    struct qt_blob *descs;
    int ndescs;
    struct qt_run *runs;
    int nruns;
    struct qt_blob userdata;
};

struct track_snap {
    uint32_t id, handle;
    int enabled;
    struct qt_edit *edits;
    int nedits;
    struct qt_tref *trefs;
    int ntrefs;
    int32_t width, height, matrix[9];
    int16_t layer, alternate, volume;
    uint32_t clip, usage;
    float gain;
    int has_gain;
    int mute;
    struct qt_blob userdata;
    int has_media;
    struct media_snap media;
};

struct movie_state {
    struct qt_object o;
    uint32_t movie;
    int stale;
    int32_t scale, selection_time, selection_duration;
    struct track_snap *tracks;
    int ntracks;
    struct movie_state *next;
};

struct track_state {
    struct qt_object o;
    uint32_t track;
    int stale;
    int movie_gone;
    uint32_t movie;
    uint32_t media;
    struct qt_edit *edits;
    int nedits;
    struct track_state *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct movie_state *movie_states;
static struct track_state *track_states;

static void blob_copy(struct qt_blob *to, const void *bytes, uint32_t size)
{
    to->bytes = NULL;
    to->size = 0;
    qt_blob_set(to, bytes, size);
}

static uint32_t dref_memory(const struct dref_snap *d)
{
    uint32_t h = 0;
    if (d->owned && d->type == HandleDataHandlerSubType && d->bytes.size >= 4) memcpy(&h, d->bytes.bytes, 4);
    return h;
}

static void snap_media(struct media_snap *s, const struct qt_media *md)
{
    s->handle = md->handle;
    s->type = md->type;
    s->scale = md->scale;
    s->language = md->language;
    s->quality = md->quality;
    s->ndrefs = md->ndrefs;
    s->default_dref = md->default_dref;
    s->drefs = calloc((size_t)md->ndrefs + 1, sizeof(*s->drefs));
    for (int k = 0; k < md->ndrefs; ++k) {
        s->drefs[k].type = md->drefs[k].type;
        s->drefs[k].owned = md->drefs[k].owned;
        blob_copy(&s->drefs[k].bytes, md->drefs[k].bytes, md->drefs[k].size);
        qt_memref_retain(dref_memory(&s->drefs[k]));
    }
    s->ndescs = md->ndescs;
    s->descs = calloc((size_t)md->ndescs + 1, sizeof(*s->descs));
    for (int k = 0; k < md->ndescs; ++k) blob_copy(&s->descs[k], md->descs[k].bytes, md->descs[k].size);
    s->nruns = md->nruns;
    s->runs = malloc(sizeof(*s->runs) * ((size_t)md->nruns + 1));
    if (md->nruns) memcpy(s->runs, md->runs, sizeof(*s->runs) * (size_t)md->nruns);
    uint32_t size = 0;
    uint8_t *ud = qt_userdata_serialize(md->userdata, &size);
    blob_copy(&s->userdata, ud, size);
    free(ud);
}

static void free_media(struct media_snap *s)
{
    for (int k = 0; k < s->ndrefs; ++k) {
        uint32_t h = dref_memory(&s->drefs[k]);
        if (h) qt_memref_release(h);
        free(s->drefs[k].bytes.bytes);
    }
    free(s->drefs);
    for (int k = 0; k < s->ndescs; ++k) free(s->descs[k].bytes);
    free(s->descs);
    free(s->runs);
    free(s->userdata.bytes);
    memset(s, 0, sizeof(*s));
}

static struct qt_edit *copy_edits(const struct qt_edit *e, int n)
{
    struct qt_edit *out = malloc(sizeof(*out) * ((size_t)n + 1));
    if (n) memcpy(out, e, sizeof(*out) * (size_t)n);
    return out;
}

static struct qt_tref *copy_trefs(const struct qt_tref *r, int n)
{
    struct qt_tref *out = calloc((size_t)n + 1, sizeof(*out));
    for (int k = 0; k < n; ++k) {
        out[k].type = r[k].type;
        out[k].count = r[k].count;
        out[k].ids = malloc(sizeof(uint32_t) * ((size_t)r[k].count + 1));
        if (r[k].count) memcpy(out[k].ids, r[k].ids, sizeof(uint32_t) * (size_t)r[k].count);
    }
    return out;
}

static void free_trefs(struct qt_tref *r, int n)
{
    for (int k = 0; k < n; ++k) free(r[k].ids);
    free(r);
}

static void snap_track(struct track_snap *s, const struct qt_track *t)
{
    s->id = t->id;
    s->handle = t->handle;
    s->enabled = t->enabled;
    s->nedits = t->nedits;
    s->edits = copy_edits(t->edits, t->nedits);
    s->ntrefs = t->ntrefs;
    s->trefs = copy_trefs(t->trefs, t->ntrefs);
    s->width = t->width;
    s->height = t->height;
    memcpy(s->matrix, t->matrix, sizeof(s->matrix));
    s->layer = t->layer;
    s->alternate = t->alternate;
    s->volume = t->volume;
    if (t->clip) {
        s->clip = qt_new_region();
        qt_region_copy(t->clip, s->clip);
    }
    s->usage = t->usage;
    s->gain = t->gain;
    s->has_gain = t->has_gain;
    s->mute = t->mute;
    uint32_t size = 0;
    uint8_t *ud = qt_userdata_serialize(t->userdata, &size);
    blob_copy(&s->userdata, ud, size);
    free(ud);
    if (t->media) {
        s->has_media = 1;
        snap_media(&s->media, t->media);
    }
}

static void free_track_snap(struct track_snap *s)
{
    free(s->edits);
    free_trefs(s->trefs, s->ntrefs);
    if (s->clip) qt_dispose_region(s->clip);
    free(s->userdata.bytes);
    if (s->has_media) free_media(&s->media);
}

static void free_contents(struct movie_state *st)
{
    for (int k = 0; k < st->ntracks; ++k) free_track_snap(&st->tracks[k]);
    free(st->tracks);
    st->tracks = NULL;
    st->ntracks = 0;
}

static void unlink_movie_state(struct movie_state *st)
{
    for (struct movie_state **p = &movie_states; *p; p = &(*p)->next) {
        if (*p == st) {
            *p = st->next;
            return;
        }
    }
}

static void unlink_track_state(struct track_state *st)
{
    for (struct track_state **p = &track_states; *p; p = &(*p)->next) {
        if (*p == st) {
            *p = st->next;
            return;
        }
    }
}

static void destroy_movie_state(void *self)
{
    struct movie_state *st = self;
    unlink_movie_state(st);
    free_contents(st);
}

static void destroy_track_state(void *self)
{
    struct track_state *st = self;
    unlink_track_state(st);
    free(st->edits);
}

void qt_editstate_movie_gone(struct qt_movie *m)
{
    pthread_mutex_lock(&lock);
    for (struct movie_state *st = movie_states; st; st = st->next) {
        if (st->movie != m->handle || st->stale) continue;
        st->stale = 1;
        free_contents(st);
    }
    for (struct track_state *st = track_states; st; st = st->next)
        if (st->movie == m->handle) st->movie_gone = 1;
    pthread_mutex_unlock(&lock);
}

void qt_editstate_track_gone(struct qt_track *t)
{
    pthread_mutex_lock(&lock);
    for (struct track_state *st = track_states; st; st = st->next)
        if (st->track == t->handle) st->stale = 1;
    pthread_mutex_unlock(&lock);
}

static void restore_media_samples(struct qt_media *md, const struct media_snap *s)
{
    for (int k = 0; k < md->ndescs; ++k) free(md->descs[k].bytes);
    free(md->descs);
    md->descs = calloc((size_t)s->ndescs + 1, sizeof(*md->descs));
    md->ndescs = 0;
    for (int k = 0; k < s->ndescs; ++k) qt_media_add_desc_raw(md, s->descs[k].bytes, s->descs[k].size);
    free(md->runs);
    md->runs = malloc(sizeof(*md->runs) * ((size_t)s->nruns + 16));
    md->run_capacity = s->nruns + 16;
    md->nruns = s->nruns;
    if (s->nruns) memcpy(md->runs, s->runs, sizeof(*md->runs) * (size_t)s->nruns);
    md->duration = 0;
    md->samples = 0;
    for (int k = 0; k < md->nruns; ++k) {
        md->runs[k].first = md->samples;
        md->runs[k].start = md->duration;
        md->samples += md->runs[k].count;
        md->duration += (int64_t)md->runs[k].count * md->runs[k].duration;
    }
    qt_media_changed_samples(md);
}

static struct qt_media *recreate_media(struct qt_track *t, const struct media_snap *s)
{
    struct qt_media *md = qt_media_new(t, s->type, s->scale);
    md->language = s->language;
    md->quality = s->quality;
    for (int k = 0; k < s->ndrefs; ++k) {
        int index = qt_media_add_dref_raw(md, s->drefs[k].type, s->drefs[k].bytes.bytes, s->drefs[k].bytes.size);
        md->drefs[index - 1].owned = s->drefs[k].owned;
        qt_memref_retain(dref_memory(&s->drefs[k]));
    }
    md->default_dref = s->default_dref;
    qt_userdata_parse(md->userdata, s->userdata.bytes, s->userdata.size);
    restore_media_samples(md, s);
    return md;
}

static void restore_edits(struct qt_track *t, const struct qt_edit *edits, int n)
{
    free(t->edits);
    t->edits = copy_edits(edits, n);
    t->nedits = n;
}

static void restore_track(struct qt_track *t, const struct track_snap *s)
{
    t->enabled = s->enabled;
    restore_edits(t, s->edits, s->nedits);
    free_trefs(t->trefs, t->ntrefs);
    t->trefs = copy_trefs(s->trefs, s->ntrefs);
    t->ntrefs = s->ntrefs;
    if (!s->has_media) return;
    if (t->media && t->media->handle == s->media.handle && t->media->type == s->media.type) {
        restore_media_samples(t->media, &s->media);
        return;
    }
    if (t->media) qt_media_dispose(t->media);
    recreate_media(t, &s->media);
}

static struct qt_track *recreate_track(struct qt_movie *m, const struct track_snap *s)
{
    struct qt_track *t = qt_track_new(m, s->id);
    t->width = s->width;
    t->height = s->height;
    memcpy(t->matrix, s->matrix, sizeof(t->matrix));
    t->layer = s->layer;
    t->alternate = s->alternate;
    t->volume = s->volume;
    if (s->clip) {
        t->clip = qt_new_region();
        qt_region_copy(s->clip, t->clip);
    }
    t->usage = s->usage;
    t->gain = s->gain;
    t->has_gain = s->has_gain;
    t->mute = s->mute;
    qt_userdata_parse(t->userdata, s->userdata.bytes, s->userdata.size);
    restore_track(t, s);
    return t;
}

static struct qt_track *find_track(struct qt_movie *m, uint32_t id)
{
    for (int k = 0; k < m->ntracks; ++k)
        if (m->tracks[k]->id == id) return m->tracks[k];
    return NULL;
}

static void restore_movie(struct qt_movie *m, const struct movie_state *st)
{
    for (int k = m->ntracks - 1; k >= 0; --k) {
        struct qt_track *t = m->tracks[k];
        int kept = 0;
        for (int i = 0; i < st->ntracks && !kept; ++i) kept = st->tracks[i].id == t->id;
        if (!kept) qt_track_dispose(t);
    }
    struct qt_track **order = calloc((size_t)st->ntracks + 1, sizeof(*order));
    for (int i = 0; i < st->ntracks; ++i) {
        struct qt_track *t = find_track(m, st->tracks[i].id);
        if (t) restore_track(t, &st->tracks[i]);
        else t = recreate_track(m, &st->tracks[i]);
        order[i] = t;
        if (t->id >= m->next_track_id) m->next_track_id = t->id + 1;
    }
    if (m->ntracks == st->ntracks) memcpy(m->tracks, order, sizeof(*order) * (size_t)st->ntracks);
    free(order);
    if (st->scale > 0) m->scale = st->scale;
    m->selection_time = st->selection_time;
    m->selection_duration = st->selection_duration;
    qt_movie_touch(m);
}

static int32_t fail(struct gcall *c, int32_t err)
{
    qt_set_error(err);
    R32(c, (uint32_t)err);
    return err;
}

BRIDGE(b_NewMovieEditState)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    if (!m) {
        qt_set_error(invalidMovie);
        R32(c, 0);
        return;
    }
    struct movie_state *st = qt_object_new(sizeof(*st), QT_KIND_MOVIE_EDIT_STATE, destroy_movie_state);
    st->movie = m->handle;
    st->scale = m->scale;
    st->selection_time = m->selection_time;
    st->selection_duration = m->selection_duration;
    st->ntracks = m->ntracks;
    st->tracks = calloc((size_t)m->ntracks + 1, sizeof(*st->tracks));
    for (int k = 0; k < m->ntracks; ++k) snap_track(&st->tracks[k], m->tracks[k]);
    pthread_mutex_lock(&lock);
    st->next = movie_states;
    movie_states = st;
    pthread_mutex_unlock(&lock);
    qt_set_error(noErr);
    R32(c, st->o.handle);
}

BRIDGE(b_UseMovieEditState)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    struct movie_state *st = qt_object_of(A(c, 1), QT_KIND_MOVIE_EDIT_STATE);
    if (!st) {
        fail(c, invalidEditState);
        return;
    }
    if (!m) {
        fail(c, st->stale ? staleEditState : invalidMovie);
        return;
    }
    if (st->movie != m->handle) {
        fail(c, nonMatchingEditState);
        return;
    }
    pthread_mutex_lock(&lock);
    restore_movie(m, st);
    pthread_mutex_unlock(&lock);
    fail(c, noErr);
}

BRIDGE(b_DisposeMovieEditState)
{
    struct movie_state *st = qt_object_of(A(c, 0), QT_KIND_MOVIE_EDIT_STATE);
    if (!st) {
        fail(c, invalidEditState);
        return;
    }
    int stale = st->stale;
    pthread_mutex_lock(&lock);
    qt_object_free(st);
    pthread_mutex_unlock(&lock);
    fail(c, stale ? staleEditState : noErr);
}

BRIDGE(b_NewTrackEditState)
{
    struct qt_track *t = qt_track_of(A(c, 0));
    if (!t || !t->movie) {
        qt_set_error(invalidTrack);
        R32(c, 0);
        return;
    }
    struct track_state *st = qt_object_new(sizeof(*st), QT_KIND_TRACK_EDIT_STATE, destroy_track_state);
    st->track = t->handle;
    st->movie = t->movie ? t->movie->handle : 0;
    st->media = t->media ? t->media->handle : 0;
    st->nedits = t->nedits;
    st->edits = copy_edits(t->edits, t->nedits);
    pthread_mutex_lock(&lock);
    st->next = track_states;
    track_states = st;
    pthread_mutex_unlock(&lock);
    qt_set_error(noErr);
    R32(c, st->o.handle);
}

BRIDGE(b_UseTrackEditState)
{
    struct qt_track *t = qt_track_of(A(c, 0));
    struct track_state *st = qt_object_of(A(c, 1), QT_KIND_TRACK_EDIT_STATE);
    if (!st) {
        fail(c, invalidEditState);
        return;
    }
    if (!t || !t->movie) {
        fail(c, st->stale ? staleEditState : invalidTrack);
        return;
    }
    if (st->track != t->handle) {
        fail(c, nonMatchingEditState);
        return;
    }
    restore_edits(t, st->edits, st->nedits);
    qt_movie_touch(t->movie);
    fail(c, noErr);
}

BRIDGE(b_DisposeTrackEditState)
{
    struct track_state *st = qt_object_of(A(c, 0), QT_KIND_TRACK_EDIT_STATE);
    if (!st) {
        fail(c, invalidEditState);
        return;
    }
    int movie_gone = st->movie_gone;
    pthread_mutex_lock(&lock);
    qt_object_free(st);
    pthread_mutex_unlock(&lock);
    fail(c, movie_gone ? staleEditState : noErr);
}

static const struct bridge_def defs[] = {
    BFN("_NewMovieEditState", b_NewMovieEditState),
    BFN("_UseMovieEditState", b_UseMovieEditState),
    BFN("_DisposeMovieEditState", b_DisposeMovieEditState),
    BFN("_NewTrackEditState", b_NewTrackEditState),
    BFN("_UseTrackEditState", b_UseTrackEditState),
    BFN("_DisposeTrackEditState", b_DisposeTrackEditState),
};

void qt_editstate_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
