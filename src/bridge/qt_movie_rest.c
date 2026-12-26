#include "qt_rest.h"

#include <CoreFoundation/CoreFoundation.h>
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

enum {
    trackUsageInPoster = 8,
    findTextEdgeOK = 1 << 0,
    findTextCaseSensitive = 1 << 1,
    findTextReverseSearch = 1 << 2,
    findTextWrapAround = 1 << 3,
    findTextUseOffset = 1 << 4,
    searchTextDontGoToFoundTime = 1 << 16,
    searchTextOneTrackOnly = 1 << 18,
    searchTextEnabledTracksOnly = 1 << 19,
    kITextRemoveEverythingBut = 0,
    kITextRemoveLeaveSuggestedAlternate = 1 << 1,
    kITextStringAtomType = QT_FOURCC('t', 'e', 'x', 't'),
    TextMediaType = QT_FOURCC('t', 'e', 'x', 't'),
    VideoMediaType = QT_FOURCC('v', 'i', 'd', 'e'),
    MPRP = QT_FOURCC('m', 'p', 'r', 'p'),
    SLOC = QT_FOURCC('s', 'l', 'o', 'c'),
    kMovieAnchorDataRefIsDefault = 1,
    kQTPropertyClass_Visual = QT_FOURCC('v', 'i', 's', 'u'),
    kQTVisualPropertyID_HasApertureModeDimensions = QT_FOURCC('h', 'a', 'm', 'd'),
    kMediaSetSoundBalanceSelect = 0x0514,
    kMediaGetSoundBalanceSelect = 0x0515,
    kMediaSetGraphicsModeSelect = 0x0511,
    kMediaGetGraphicsModeSelect = 0x0512,
    kMediaTrackPropertyAtomChangedSelect = 0x0528,
    kMediaMakeMediaTimeTableSelect = 0x0545,
    kMediaGenerateApertureModeDimensionsSelect = 0x057c,
    kMediaSetTrackApertureModeDimensionsUsingSampleDescriptionSelect = 0x0579,
    kCharacteristicSupportsApertureModes = QT_FOURCC('a', 'p', 'm', 'd'),
};

static void finish(struct gcall *c, int32_t err)
{
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

static struct qt_movie *movie_arg(struct gcall *c, unsigned i)
{
    struct qt_movie *m = qt_movie_of(A(c, i));
    qt_set_error(m ? noErr : invalidMovie);
    return m;
}

static struct qt_track *track_arg(struct gcall *c, unsigned i)
{
    struct qt_track *t = qt_track_of(A(c, i));
    qt_set_error(t ? noErr : invalidTrack);
    return t;
}

static struct qt_media *media_arg(struct gcall *c, unsigned i)
{
    struct qt_media *md = qt_media_of(A(c, i));
    qt_set_error(md ? noErr : invalidMedia);
    return md;
}

static void read_rect(uint32_t a, int16_t r[4])
{
    for (int k = 0; k < 4; ++k) r[k] = (int16_t)gr16(a + 2 * (uint32_t)k);
}

static void write_rect(uint32_t a, const int16_t r[4])
{
    for (int k = 0; k < 4; ++k) gw16(a + 2 * (uint32_t)k, (uint16_t)r[k]);
}

static uint32_t copy_handle(uint32_t h)
{
    return h ? qt_handle_from(qt_handle_data(h), s32_handle_size(h)) : 0;
}

struct matte_copy {
    uint32_t pixmap, gworld;
    struct matte_copy *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct matte_copy *mattes;

void qt_track_rest_dispose(struct qt_track *t)
{
    if (t->matte) {
        qt_image_free(t->matte);
        free(t->matte);
        t->matte = NULL;
    }
    qt_listeners_free(&t->listeners);
    qt_metadata_forget(t->handle);
}

void qt_metadata_owner_gone(struct qt_movie *m);

void qt_movie_rest_dispose(struct qt_movie *m)
{
    if (m->errors.size) {
        uint32_t n = m->errors.size / 4;
        for (uint32_t k = 0; k < n; ++k) {
            int32_t code;
            memcpy(&code, m->errors.bytes + 4 * k, 4);
            fprintf(stderr, "quicktime: movie error %d\n", code);
        }
    }
    free(m->errors.bytes);
    m->errors.bytes = NULL;
    m->errors.size = 0;
    if (m->color_table) s32_handle_dispose(m->color_table);
    m->color_table = 0;
    free(m->anchor_ref.bytes);
    m->anchor_ref.bytes = NULL;
    qt_listeners_free(&m->listeners);
    qt_metadata_owner_gone(m);
}

static void track_movie_rect(const struct qt_track *t, int32_t out[4])
{
    int32_t w, h;
    qt_track_size(t, &w, &h);
    int32_t box[4] = {0, 0, w, h}, r[4];
    qt_matrix_transform_rect(t->matrix, box, r);
    qt_matrix_transform_rect(t->movie->matrix, r, out);
}

static void default_poster_box(struct qt_movie *m, int16_t out[4])
{
    int any = 0;
    int32_t u[4] = {0, 0, 0, 0};
    for (int k = 0; k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        int32_t w, h;
        qt_track_size(t, &w, &h);
        if (!t->enabled || !(t->usage & trackUsageInPoster) || !w || !h) continue;
        int32_t r[4];
        track_movie_rect(t, r);
        if (!any) {
            memcpy(u, r, sizeof(u));
            any = 1;
            continue;
        }
        if (r[0] < u[0]) u[0] = r[0];
        if (r[1] < u[1]) u[1] = r[1];
        if (r[2] > u[2]) u[2] = r[2];
        if (r[3] > u[3]) u[3] = r[3];
    }
    out[0] = (int16_t)lround(u[1] / 65536.0);
    out[1] = (int16_t)lround(u[0] / 65536.0);
    out[2] = (int16_t)lround(u[3] / 65536.0);
    out[3] = (int16_t)lround(u[2] / 65536.0);
}

BRIDGE(b_GetPosterBox)
{
    struct qt_movie *m = movie_arg(c, 0);
    int16_t r[4] = {0, 0, 0, 0};
    if (m) {
        if (m->poster_box_set) memcpy(r, m->poster_box, sizeof(r));
        else default_poster_box(m, r);
    }
    if (A(c, 1)) write_rect(A(c, 1), r);
}

BRIDGE(b_SetPosterBox)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m || !A(c, 1)) return;
    int16_t r[4];
    read_rect(A(c, 1), r);
    memcpy(m->poster_box, r, sizeof(r));
    m->poster_box_set = 1;
    m->changed = 1;
}

BRIDGE(b_ShowMoviePoster)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m || !m->gworld || !m->active) return;
    int16_t box[4];
    if (m->poster_box_set) memcpy(box, m->poster_box, sizeof(box));
    else default_poster_box(m, box);
    int width = box[3] - box[1], height = box[2] - box[0];
    struct qt_pixels dst;
    if (width <= 0 || height <= 0 || !qt_port_pixels(m->gworld, &dst)) return;
    struct qt_image img;
    if (qt_movie_frame_ex(m, m->poster, m->scale, width, height, &img, QT_SELECT_POSTER)) return;
    struct qt_pixels view;
    qt_image_view(&img, &view);
    qt_copy_pixels(&view, view.bounds, &dst, box, 0, m->display_clip);
    qt_port_drawn(m->gworld, box);
    qt_image_free(&img);
}

BRIDGE(b_GetMoviePreviewMode)
{
    struct qt_movie *m = movie_arg(c, 0);
    R32(c, m ? (uint32_t)m->preview_mode : 0);
}

static void set_preview(struct qt_movie *m, int on)
{
    if (on == m->preview_mode) return;
    if (on) {
        m->saved_active_start = m->active_start;
        m->saved_active_duration = m->active_duration;
        qt_movie_set_active_segment(m, m->preview_time, m->preview_duration);
    } else {
        qt_movie_set_active_segment(m, m->saved_active_start, m->saved_active_duration);
    }
    m->preview_mode = on;
    m->invalid = 1;
}

BRIDGE(b_SetMoviePreviewMode)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) return;
    set_preview(m, (uint8_t)A(c, 1) != 0);
    qt_playback_changed(m);
}

BRIDGE(b_PlayMoviePreview)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) return;
    uint32_t callout = A(c, 1), refcon = A(c, 2), handle = m->handle;
    if (m->preview_duration <= 0) return;
    set_preview(m, 1);
    int64_t end = (int64_t)m->preview_time + m->preview_duration;
    qt_timebase_set_value(m->timebase, m->preview_time, m->scale);
    qt_timebase_set_rate(m->timebase, m->preferred_rate ? m->preferred_rate : 0x10000);
    qt_playback_changed(m);
    for (;;) {
        qt_timebase_task();
        qt_playback_task(m);
        if (callout) {
            uint32_t args[1] = {refcon};
            int keep = (uint8_t)cpu_call(callout, args, 1) != 0;
            m = qt_movie_of(handle);
            if (!m) return;
            if (!keep) break;
        }
        int64_t now = qt_timebase_value(m->timebase, m->scale);
        if (now >= end || now >= qt_movie_duration(m)) break;
        usleep(1000000 / 120);
    }
    qt_timebase_set_rate(m->timebase, 0);
    set_preview(m, 0);
    qt_playback_changed(m);
}

static void compositing(struct gcall *c, int previous)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) {
        R32(c, 0);
        return;
    }
    struct qt_track **order = malloc(sizeof(*order) * (size_t)(m->ntracks + 1));
    int n = qt_compositing_order(m, order, QT_SELECT_ALL), at = -1;
    for (int k = 0; k < n; ++k)
        if (order[k]->handle == A(c, 1)) at = k;
    uint32_t result = 0;
    if (!A(c, 1)) result = n ? order[previous ? n - 1 : 0]->handle : 0;
    else if (at >= 0 && !previous && at + 1 < n) result = order[at + 1]->handle;
    else if (at > 0 && previous) result = order[at - 1]->handle;
    free(order);
    R32(c, result);
}

BRIDGE(b_GetNextTrackForCompositing) { compositing(c, 0); }
BRIDGE(b_GetPrevTrackForCompositing) { compositing(c, 1); }

BRIDGE(b_InvalidateMovieRegion)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (m) m->invalid = 1;
    finish(c, m ? noErr : invalidMovie);
}

BRIDGE(b_SetMovieDrawingCompleteProc)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) return;
    m->drawing_flags = (int32_t)A(c, 1);
    m->drawing_proc = A(c, 2);
    m->drawing_refcon = A(c, 3);
}

BRIDGE(b_SetTrackGWorld)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t) return;
    t->port = A(c, 1);
    t->port_device = A(c, 2);
    t->transfer_proc = A(c, 3);
    t->transfer_refcon = A(c, 4);
    if (t->movie) {
        t->movie->invalid = 1;
        qt_playback_changed(t->movie);
    }
}

BRIDGE(b_SetTrackMatte)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t) return;
    if (t->matte) {
        qt_image_free(t->matte);
        free(t->matte);
        t->matte = NULL;
    }
    struct qt_pixels src;
    if (A(c, 1) && qt_pixmap_pixels(A(c, 1), &src)) {
        int w = src.bounds[3] - src.bounds[1], h = src.bounds[2] - src.bounds[0];
        struct qt_image *img = calloc(1, sizeof(*img));
        if (w > 0 && h > 0 && qt_image_alloc(img, w, h)) {
            struct qt_pixels to;
            qt_image_view(img, &to);
            qt_copy_pixels(&src, src.bounds, &to, to.bounds, 0, 0);
            t->matte = img;
        } else {
            free(img);
        }
    }
    if (t->movie) {
        t->movie->invalid = 1;
        qt_movie_touch(t->movie);
    }
}

BRIDGE(b_GetTrackMatte)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t || !t->matte) {
        R32(c, 0);
        return;
    }
    const int16_t r[4] = {0, 0, (int16_t)t->matte->height, (int16_t)t->matte->width};
    uint32_t gw = qt_gworld_new(0, r, 0);
    struct qt_pixels to, from;
    if (!gw || !qt_port_pixels(gw, &to)) {
        R32(c, 0);
        return;
    }
    qt_image_view(t->matte, &from);
    qt_copy_pixels(&from, from.bounds, &to, to.bounds, 0, 0);
    struct matte_copy *mc = calloc(1, sizeof(*mc));
    mc->pixmap = qt_port_pixmap(gw);
    mc->gworld = gw;
    pthread_mutex_lock(&lock);
    mc->next = mattes;
    mattes = mc;
    pthread_mutex_unlock(&lock);
    R32(c, mc->pixmap);
}

BRIDGE(b_DisposeMatte)
{
    pthread_mutex_lock(&lock);
    for (struct matte_copy **p = &mattes; *p; p = &(*p)->next) {
        if ((*p)->pixmap != A(c, 0)) continue;
        struct matte_copy *mc = *p;
        *p = mc->next;
        pthread_mutex_unlock(&lock);
        qt_gworld_dispose(mc->gworld);
        free(mc);
        return;
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_GetMovieColorTable)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (A(c, 1)) gw32(A(c, 1), m ? copy_handle(m->color_table) : 0);
    finish(c, m ? noErr : invalidMovie);
}

BRIDGE(b_SetMovieColorTable)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (m) {
        if (m->color_table) s32_handle_dispose(m->color_table);
        m->color_table = copy_handle(A(c, 1));
        m->changed = 1;
    }
    finish(c, m ? noErr : invalidMovie);
}

BRIDGE(b_SetMoviesErrorProc) { qt_set_error_proc(A(c, 0), A(c, 1)); }

BRIDGE(b_QTAddMovieError)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) {
        finish(c, noErr);
        return;
    }
    m->errors.bytes = realloc(m->errors.bytes, m->errors.size + 4);
    int32_t code = (int32_t)A(c, 2);
    memcpy(m->errors.bytes + m->errors.size, &code, 4);
    m->errors.size += 4;
    finish(c, noErr);
}

static int32_t get_user_atom(uint32_t ud, uint32_t out)
{
    if (!out) return paramErr;
    uint32_t h = s32_handle_new(0, 0);
    uint32_t args[4] = {ud, h, MPRP, 1};
    int32_t err = (int16_t)qt_toolbox("_GetUserData", args, 4);
    if (err) {
        uint32_t cell = qt_guest_cell();
        uint32_t a[1] = {cell};
        qt_toolbox("_QTNewAtomContainer", a, 1);
        s32_handle_dispose(h);
        h = gr32(cell);
    }
    gw32(out, h);
    return noErr;
}

static int32_t set_user_atom(uint32_t ud, uint32_t container)
{
    uint32_t rm[3] = {ud, MPRP, 1};
    while (!(int16_t)qt_toolbox("_RemoveUserData", rm, 3)) {
    }
    if (!container) return noErr;
    uint32_t args[3] = {ud, container, MPRP};
    return (int16_t)qt_toolbox("_AddUserData", args, 3);
}

BRIDGE(b_GetMoviePropertyAtom)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) {
        qt_clear32(A(c, 1));
        finish(c, invalidMovie);
        return;
    }
    finish(c, get_user_atom(m->userdata, A(c, 1)));
}

BRIDGE(b_SetMoviePropertyAtom)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    int32_t err = set_user_atom(m->userdata, A(c, 1));
    finish(c, err);
}

BRIDGE(b_GetMediaPropertyAtom)
{
    struct qt_media *md = media_arg(c, 0);
    if (!md) {
        qt_clear32(A(c, 1));
        finish(c, invalidMedia);
        return;
    }
    finish(c, get_user_atom(md->userdata, A(c, 1)));
}

BRIDGE(b_SetMediaPropertyAtom)
{
    struct qt_media *md = media_arg(c, 0);
    if (!md) {
        finish(c, invalidMedia);
        return;
    }
    int32_t err = set_user_atom(md->userdata, A(c, 1));
    if (md->handler) qt_component_call(md->handler, kMediaTrackPropertyAtomChangedSelect, NULL, 0);
    if (md->track && md->track->movie) md->track->movie->changed = 1;
    finish(c, err);
}

BRIDGE(b_GetMediaShadowSync)
{
    struct qt_media *md = qt_media_of(A(c, 0));
    int32_t sample = (int32_t)A(c, 1), sync = 0;
    for (int k = 0; md && k < md->nshadows; ++k)
        if (md->shadows[k][0] == sample) sync = md->shadows[k][1];
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)sync);
    finish(c, !md ? invalidMedia : sample < 1 || sample > md->samples ? invalidSampleNum : noErr);
}

BRIDGE(b_SetMediaShadowSync)
{
    struct qt_media *md = qt_media_of(A(c, 0));
    if (!md) {
        finish(c, invalidMedia);
        return;
    }
    int k = 0;
    while (k < md->nshadows && md->shadows[k][0] != (int32_t)A(c, 1)) ++k;
    if (k == md->nshadows) {
        md->shadows = realloc(md->shadows, sizeof(*md->shadows) * (size_t)(k + 1));
        ++md->nshadows;
    }
    md->shadows[k][0] = (int32_t)A(c, 1);
    md->shadows[k][1] = (int32_t)A(c, 2);
    finish(c, noErr);
}

static int32_t aperture_from(struct qt_track *t, uint32_t desc)
{
    int32_t clean[2], production[2], encoded[2];
    if (!qt_desc_dimensions(desc, QT_FOURCC('c', 'a', 'd', 'i'), clean) ||
        !qt_desc_dimensions(desc, QT_FOURCC('p', 'r', 'd', 'i'), production) ||
        !qt_desc_dimensions(desc, QT_FOURCC('e', 'n', 'd', 'i'), encoded))
        return paramErr;
    memcpy(t->clean, clean, sizeof(clean));
    memcpy(t->production, production, sizeof(production));
    memcpy(t->encoded, encoded, sizeof(encoded));
    t->has_aperture = 1;
    t->own_aperture_mode = 0;
    if (t->movie) qt_movie_touch(t->movie);
    return noErr;
}

static int32_t aperture_from_media(struct qt_track *t)
{
    if (!t->media || !t->media->ndescs) return noErr;
    uint32_t h = qt_handle_from(t->media->descs[0].bytes, t->media->descs[0].size);
    int32_t err = aperture_from(t, h);
    s32_handle_dispose(h);
    return err;
}

static int supports_apertures(struct qt_track *t)
{
    return t->media && qt_media_has_characteristic(t->media, kCharacteristicSupportsApertureModes);
}

BRIDGE(b_SetTrackApertureModeDimensionsUsingSampleDescription)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t) {
        finish(c, invalidTrack);
        return;
    }
    int32_t err = A(c, 1) ? aperture_from(t, A(c, 1)) : aperture_from_media(t);
    if (!err) qt_movie_property_changed(t->movie, t, kQTPropertyClass_Visual, kQTVisualPropertyID_HasApertureModeDimensions);
    finish(c, err);
}

static int32_t generate_track(struct qt_track *t)
{
    if (!supports_apertures(t)) return noErr;
    return aperture_from_media(t);
}

BRIDGE(b_GenerateTrackApertureModeDimensions)
{
    struct qt_track *t = track_arg(c, 0);
    finish(c, t ? generate_track(t) : invalidTrack);
}

BRIDGE(b_GenerateMovieApertureModeDimensions)
{
    struct qt_movie *m = movie_arg(c, 0);
    int32_t err = m ? noErr : invalidMovie;
    for (int k = 0; m && k < m->ntracks && !err; ++k) err = generate_track(m->tracks[k]);
    finish(c, err);
}

static void remove_track(struct qt_track *t)
{
    t->has_aperture = 0;
    t->own_aperture_mode = 0;
    memset(t->clean, 0, sizeof(t->clean));
    memset(t->production, 0, sizeof(t->production));
    memset(t->encoded, 0, sizeof(t->encoded));
    if (t->movie) qt_movie_touch(t->movie);
}

BRIDGE(b_RemoveTrackApertureModeDimensions)
{
    struct qt_track *t = track_arg(c, 0);
    if (t) remove_track(t);
    finish(c, t ? noErr : invalidTrack);
}

BRIDGE(b_RemoveMovieApertureModeDimensions)
{
    struct qt_movie *m = movie_arg(c, 0);
    for (int k = 0; m && k < m->ntracks; ++k) remove_track(m->tracks[k]);
    finish(c, m ? noErr : invalidMovie);
}

BRIDGE(b_QTCreateUUID)
{
    if (!A(c, 0)) {
        finish(c, paramErr);
        return;
    }
    uint8_t *u = AP(c, 0);
    arc4random_buf(u, 16);
    u[8] = (uint8_t)((u[8] & 0x3F) | 0x80);
    finish(c, noErr);
}

BRIDGE(b_QTEqualUUIDs)
{
    R32(c, A(c, 0) && A(c, 1) && !memcmp(AP(c, 0), AP(c, 1), 16));
}

static int64_t to_movie_units(int64_t media, const struct qt_track *t, int32_t rate)
{
    if (!rate) rate = 0x10000;
    if (rate < 0) rate = -rate;
    return (int64_t)llround((double)media * t->movie->scale * 65536.0 / ((double)t->media->scale * rate));
}

struct text_entry {
    int64_t time;
    int run;
    int64_t index;
};

static int text_entries(const struct qt_track *t, struct text_entry **out)
{
    int n = 0, capacity = 0;
    *out = NULL;
    const struct qt_media *md = t->media;
    int64_t position = 0;
    for (int e = 0; e < t->nedits; ++e) {
        const struct qt_edit *ed = &t->edits[e];
        int64_t edit_start = position;
        position += ed->duration;
        if (ed->media_time < 0) continue;
        int64_t m0 = ed->media_time;
        int64_t m1 = m0 + (int64_t)llround((double)ed->duration * md->scale * (ed->rate ? fabs(ed->rate / 65536.0) : 1) /
                                           t->movie->scale);
        for (int k = 0; k < md->nruns; ++k) {
            const struct qt_run *r = &md->runs[k];
            for (uint32_t i = 0; i < r->count; ++i) {
                int64_t s = r->start + (int64_t)i * r->duration, f = s + r->duration;
                if (f <= m0 || s >= m1) continue;
                if (n == capacity) {
                    capacity = capacity ? capacity * 2 : 16;
                    *out = realloc(*out, sizeof(**out) * (size_t)capacity);
                }
                int64_t at = s > m0 ? edit_start + to_movie_units(s - m0, t, ed->rate) : edit_start;
                (*out)[n++] = (struct text_entry){at, k, i};
            }
        }
    }
    return n;
}

static uint8_t *sample_text(struct qt_media *md, const struct text_entry *e, uint32_t *length)
{
    const struct qt_run *r = &md->runs[e->run];
    *length = 0;
    if (r->size < 2) return NULL;
    uint8_t *data = malloc(r->size);
    if (qt_media_read(md, r->dref, r->offset + (int64_t)r->size * e->index, data, r->size)) {
        free(data);
        return NULL;
    }
    uint32_t n = qt_be16(data);
    if (n > r->size - 2) n = r->size - 2;
    memmove(data, data + 2, n);
    *length = n;
    return data;
}

static uint8_t fold(uint8_t ch)
{
    if (ch < 128) return (uint8_t)tolower(ch);
    static const char *upper = "\x80\x81\x82\x83\x84\x85\x86\xCB\xCC\xCD\xAE\xAF\xCE";
    static const char *lower = "\x8A\x8C\x8D\x8E\x96\x9A\x9F\x88\x8B\x9B\xBE\xBF\xCF";
    const char *at = strchr(upper, (char)ch);
    return at ? (uint8_t)lower[at - upper] : ch;
}

static int matches(const uint8_t *text, uint32_t at, const uint8_t *pattern, uint32_t size, int sensitive)
{
    for (uint32_t k = 0; k < size; ++k) {
        uint8_t a = text[at + k], b = pattern[k];
        if (sensitive ? a != b : fold(a) != fold(b)) return 0;
    }
    return 1;
}

static int64_t find_in(const uint8_t *text, uint32_t n, const uint8_t *pattern, uint32_t size, int64_t from,
                       int reverse, int edge, int sensitive)
{
    if (size > n) return -1;
    if (!reverse) {
        for (int64_t k = from < 0 ? 0 : from; k + size <= n; ++k) {
            if (k == from && !edge) continue;
            if (matches(text, (uint32_t)k, pattern, size, sensitive)) return k;
        }
        return -1;
    }
    int64_t k = from < 0 || from > (int64_t)(n - size) ? (int64_t)(n - size) : from;
    for (; k >= 0; --k) {
        if (k == from && !edge) continue;
        if (matches(text, (uint32_t)k, pattern, size, sensitive)) return k;
    }
    return -1;
}

static int text_track(const struct qt_track *t, int enabled_only)
{
    return t->media && t->media->type == TextMediaType && (!enabled_only || t->enabled);
}

BRIDGE(b_MovieSearchText)
{
    struct qt_movie *m = movie_arg(c, 0);
    const uint8_t *pattern = AP(c, 1);
    uint32_t size = A(c, 2), flags = A(c, 3), track_at = A(c, 4), time_at = A(c, 5), offset_at = A(c, 6);
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    if (!pattern || !size) {
        finish(c, paramErr);
        return;
    }
    int reverse = (flags & findTextReverseSearch) != 0, edge = (flags & findTextEdgeOK) != 0;
    int sensitive = (flags & findTextCaseSensitive) != 0, enabled_only = (flags & searchTextEnabledTracksOnly) != 0;
    struct qt_track **tracks = malloc(sizeof(*tracks) * (size_t)(m->ntracks + 1));
    int ntracks = 0, start_track = 0;
    uint32_t wanted = track_at ? gr32(track_at) : 0;
    for (int k = 0; k < m->ntracks; ++k) {
        if (!text_track(m->tracks[k], enabled_only)) continue;
        if (m->tracks[k]->handle == wanted) start_track = ntracks;
        tracks[ntracks++] = m->tracks[k];
    }
    int64_t start_time = time_at ? (int32_t)gr32(time_at) : -1;
    if (start_time == -1) start_time = qt_timebase_value(m->timebase, m->scale);
    int32_t offset = offset_at ? (int32_t)gr32(offset_at) : 0;
    int64_t start_offset = (flags & findTextUseOffset) || (offset < 0 && !reverse) ? offset : 0;
    int found = 0;
    struct qt_track *hit_track = NULL;
    int64_t hit_time = 0, hit_offset = 0, hit_end = 0;
    int limit = (flags & searchTextOneTrackOnly) ? 1 : ntracks;
    int wrap = (flags & findTextWrapAround) != 0;
    for (int pass = 0; pass < (wrap ? 2 : 1) && !found && ntracks; ++pass) {
        for (int step = 0; step < limit && !found; ++step) {
            int ti = reverse ? start_track - step : start_track + step;
            if (pass == 0 && (ti < 0 || ti >= ntracks)) break;
            ti = ((ti % ntracks) + ntracks) % ntracks;
            struct qt_track *t = tracks[ti];
            struct text_entry *entries;
            int n = text_entries(t, &entries);
            int first = 0;
            if (step == 0 && pass == 0) {
                first = reverse ? n - 1 : 0;
                for (int e = 0; e < n; ++e) {
                    int64_t end = e + 1 < n ? entries[e + 1].time : qt_track_duration(t);
                    if (entries[e].time <= start_time && start_time < end) first = e;
                    else if (!reverse && entries[e].time < start_time) first = e + 1;
                }
            } else if (reverse) {
                first = n - 1;
            }
            for (int e = first; e >= 0 && e < n && !found; e += reverse ? -1 : 1) {
                uint32_t length;
                uint8_t *text = sample_text(t->media, &entries[e], &length);
                if (!text) continue;
                int at_start = step == 0 && pass == 0 && e == first;
                int64_t from = at_start ? start_offset : reverse ? -1 : 0;
                int64_t k = at_start && !reverse && from < 0 ? -1 : find_in(text, length, pattern, size, from, reverse, at_start ? edge : 1, sensitive);
                if (k >= 0) {
                    found = 1;
                    hit_track = t;
                    hit_time = entries[e].time;
                    hit_end = e + 1 < n ? entries[e + 1].time : qt_track_duration(t);
                    hit_offset = k;
                }
                free(text);
            }
            free(entries);
        }
        if (pass == 0 && wrap) {
            start_track = reverse ? ntracks - 1 : 0;
            start_time = reverse ? INT64_MAX : -1;
            start_offset = reverse ? -1 : 0;
        }
    }
    free(tracks);
    if (!found) {
        finish(c, movieTextNotFoundErr);
        return;
    }
    if (track_at) gw32(track_at, hit_track->handle);
    if (time_at) gw32(time_at, (uint32_t)hit_time);
    if (offset_at) gw32(offset_at, (uint32_t)hit_offset);
    if (!(flags & searchTextDontGoToFoundTime)) {
        qt_timebase_set_value(m->timebase, reverse && hit_end > hit_time ? hit_end - 1 : hit_time, m->scale);
        qt_playback_changed(m);
    }
    finish(c, noErr);
}

static uint32_t atom_call(const char *name, const uint32_t *args, unsigned n) { return qt_toolbox(name, args, n); }

BRIDGE(b_ITextAddString)
{
    uint32_t container = A(c, 0), parent = A(c, 1), string = A(c, 3);
    int16_t region = (int16_t)A(c, 2);
    if (!container || !string) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t id = (uint32_t)(region + 1), n = gr8(string);
    uint32_t find[5] = {container, parent, kITextStringAtomType, id, 0};
    if (atom_call("_QTFindChildByID", find, 5)) {
        R32(c, noErr);
        return;
    }
    uint32_t ins[8] = {container, parent, kITextStringAtomType, id, 0, n, string + 1, 0};
    R32(c, (uint32_t)(int16_t)atom_call("_QTInsertChild", ins, 8));
}

static uint32_t string_atom(uint32_t container, uint32_t atom, int16_t region)
{
    uint32_t find[5] = {container, atom, kITextStringAtomType, (uint32_t)(region + 1), 0};
    return atom_call("_QTFindChildByID", find, 5);
}

BRIDGE(b_ITextGetString)
{
    uint32_t container = A(c, 0), atom = A(c, 1), found_at = A(c, 3), out = A(c, 4);
    int16_t region = (int16_t)A(c, 2);
    uint32_t s = 0;
    int16_t found = region;
    if (container) {
        s = string_atom(container, atom, region);
        if (!s && (s = string_atom(container, atom, 0))) found = 0;
        if (!s) {
            uint32_t index[5] = {container, atom, kITextStringAtomType, 1, 0};
            s = atom_call("_QTFindChildByIndex", index, 5);
            if (s) {
                uint32_t cell = qt_guest_cell();
                uint32_t ti[4] = {container, s, 0, cell};
                atom_call("_QTGetAtomTypeAndID", ti, 4);
                found = (int16_t)(gr32(cell) - 1);
            }
        }
    }
    if (!s) {
        if (found_at) gw16(found_at, 0);
        if (out) gw8(out, 0);
        R32(c, (uint32_t)cannotFindAtomErr);
        return;
    }
    uint32_t cell = qt_guest_cell();
    uint32_t args[6] = {container, s, 1, 255, out ? out + 1 : 0, cell};
    gw32(cell, 0);
    int32_t err = out ? (int16_t)atom_call("_QTCopyAtomDataToPtr", args, 6) : 0;
    if (out) gw8(out, (uint8_t)gr32(cell));
    if (found_at) gw16(found_at, (uint16_t)found);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ITextRemoveString)
{
    uint32_t container = A(c, 0);
    uint32_t atom = container ? string_atom(container, A(c, 1), (int16_t)A(c, 2)) : 0;
    uint32_t args[2] = {container, atom};
    if (atom) atom_call("_QTRemoveAtom", args, 2);
    R32(c, container ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_QTTextToNativeText) { R32(c, A(c, 0) ? noErr : (uint32_t)paramErr); }

static int32_t insert_leaf(uint32_t container, uint32_t type, const void *bytes, uint32_t size)
{
    uint32_t data = size ? gmemdup(bytes, size) : 0;
    uint32_t ins[8] = {container, 0, type, 1, 0, size, data, 0};
    int32_t err = (int16_t)atom_call("_QTInsertChild", ins, 8);
    if (data) gfree(data);
    return err;
}

BRIDGE(b_QTParseTextHREF)
{
    const char *href = AS(c, 0);
    int32_t n = (int32_t)A(c, 1);
    uint32_t in = A(c, 2), out = A(c, 3);
    if (out) gw32(out, 0);
    if (!href || n <= 0 || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t at = 0;
    while (at < n && isspace((unsigned char)href[at])) ++at;
    int automatic = 0;
    if (at < n && (href[at] == 'A' || href[at] == 'a')) {
        automatic = 1;
        ++at;
    }
    if (at >= n || href[at] != '<') {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t close = at + 1;
    while (close < n && href[close] != '>') ++close;
    if (close >= n) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    char *url = strndup(href + at + 1, (size_t)(close - at - 1));
    const char *target = NULL;
    int32_t target_size = 0, t = close + 1;
    while (t < n && isspace((unsigned char)href[t])) ++t;
    if (t < n && (href[t] == 'T' || href[t] == 't')) {
        target = href + t + 1;
        target_size = n - t - 1;
        while (target_size > 0 && isspace((unsigned char)target[target_size - 1])) --target_size;
    }
    if (in && !strstr(url, "://")) {
        uint32_t args[5] = {in, 0, QT_FOURCC('b', 'u', 'r', 'l'), 1, 0};
        uint32_t base_atom = atom_call("_QTFindChildByID", args, 5);
        if (base_atom) {
            uint32_t size_cell = qt_guest_cell(), ptr_cell = size_cell + 8;
            uint32_t lk[1] = {in};
            atom_call("_QTLockContainer", lk, 1);
            uint32_t dp[4] = {in, base_atom, size_cell, ptr_cell};
            atom_call("_QTGetAtomDataPtr", dp, 4);
            char *base = strndup(gp(gr32(ptr_cell)), gr32(size_cell));
            atom_call("_QTUnlockContainer", lk, 1);
            CFStringRef bs = CFStringCreateWithCString(NULL, base, kCFStringEncodingUTF8);
            CFURLRef bu = bs ? CFURLCreateWithString(NULL, bs, NULL) : NULL;
            CFStringRef rs = CFStringCreateWithCString(NULL, url, kCFStringEncodingUTF8);
            CFURLRef ru = bu && rs ? CFURLCreateWithString(NULL, rs, bu) : NULL;
            CFURLRef abs = ru ? CFURLCopyAbsoluteURL(ru) : NULL;
            if (abs) {
                char buffer[2048];
                if (CFStringGetCString(CFURLGetString(abs), buffer, sizeof(buffer), kCFStringEncodingUTF8)) {
                    free(url);
                    url = strdup(buffer);
                }
            }
            if (abs) CFRelease(abs);
            if (ru) CFRelease(ru);
            if (rs) CFRelease(rs);
            if (bu) CFRelease(bu);
            if (bs) CFRelease(bs);
            free(base);
        }
    }
    uint32_t cell = qt_guest_cell();
    uint32_t args[1] = {cell};
    atom_call("_QTNewAtomContainer", args, 1);
    uint32_t container = gr32(cell);
    insert_leaf(container, QT_FOURCC('u', 'r', 'l', ' '), url, (uint32_t)strlen(url));
    if (target) insert_leaf(container, QT_FOURCC('t', 'a', 'r', 'g'), target, (uint32_t)target_size);
    if (automatic) insert_leaf(container, QT_FOURCC('a', 'u', 't', 'o'), NULL, 0);
    free(url);
    gw32(out, container);
    R32(c, noErr);
}

BRIDGE(b_GetTrackSoundLocalizationSettings)
{
    struct qt_track *t = track_arg(c, 0);
    if (!A(c, 1)) {
        finish(c, t ? paramErr : invalidTrack);
        return;
    }
    gw32(A(c, 1), 0);
    if (!t) {
        finish(c, invalidTrack);
        return;
    }
    uint32_t h = s32_handle_new(0, 0);
    uint32_t args[4] = {t->userdata, h, SLOC, 1};
    if ((int16_t)qt_toolbox("_GetUserData", args, 4)) {
        s32_handle_dispose(h);
        h = 0;
    }
    gw32(A(c, 1), h);
    finish(c, noErr);
}

BRIDGE(b_SetTrackSoundLocalizationSettings)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t) {
        finish(c, invalidTrack);
        return;
    }
    uint32_t rm[3] = {t->userdata, SLOC, 1};
    while (!(int16_t)qt_toolbox("_RemoveUserData", rm, 3)) {
    }
    int32_t err = noErr;
    if (A(c, 1)) {
        uint32_t args[3] = {t->userdata, A(c, 1), SLOC};
        err = (int16_t)qt_toolbox("_AddUserData", args, 3);
    }
    if (t->movie) t->movie->changed = 1;
    finish(c, err);
}

BRIDGE(b_SetMovieAnchorDataRef)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    uint32_t ref = A(c, 1);
    m->has_anchor = ref != 0;
    m->anchor_type = ref ? A(c, 2) : 0;
    qt_blob_set(&m->anchor_ref, ref ? qt_handle_data(ref) : NULL, ref ? s32_handle_size(ref) : 0);
    finish(c, noErr);
}

BRIDGE(b_GetMovieAnchorDataRef)
{
    struct qt_movie *m = movie_arg(c, 0);
    uint32_t ref_out = A(c, 1), type_out = A(c, 2), flags_out = A(c, 3);
    if (!m) {
        qt_clear32(ref_out);
        qt_clear32(type_out);
        qt_clear32(flags_out);
        finish(c, invalidMovie);
        return;
    }
    uint32_t h = 0, type = 0, flags = 0;
    if (m->has_anchor) {
        h = qt_handle_from(m->anchor_ref.bytes, m->anchor_ref.size);
        type = m->anchor_type;
    } else if (m->default_ref.size) {
        h = qt_handle_from(m->default_ref.bytes, m->default_ref.size);
        type = m->default_type;
        flags = kMovieAnchorDataRefIsDefault;
    }
    if (ref_out) gw32(ref_out, h);
    else if (h) s32_handle_dispose(h);
    if (type_out) gw32(type_out, type);
    if (flags_out) gw32(flags_out, flags);
    finish(c, noErr);
}

BRIDGE(b_QTGetDataRefMaxFileOffset) { R32(c, (uint32_t)paramErr); }

BRIDGE(b_IsScrapMovie) { R32(c, 0); }

BRIDGE(b_GetMaxLoadedTimeInMovie)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (A(c, 1)) gw32(A(c, 1), m ? (uint32_t)qt_movie_duration(m) : 0);
    finish(c, m ? noErr : invalidMovie);
}

BRIDGE(b_QTMovieNeedsTimeTable)
{
    struct qt_movie *m = movie_arg(c, 0);
    if (A(c, 1)) gw8(A(c, 1), 0);
    finish(c, m ? noErr : invalidMovie);
}

static int32_t time_table(struct qt_media *md, const struct qt_track *t, uint32_t table, int32_t start, int32_t end,
                          int32_t step, int16_t first, int16_t last, uint32_t skew_out)
{
    if (!table || step <= 0 || end < start) return paramErr;
    if (first == -1) {
        first = 1;
        last = (int16_t)md->ndrefs;
    }
    if (first < 1 || last < first || last > md->ndrefs) return badDataRefIndex;
    int32_t columns = (int32_t)((end - start + step - 1) / step), rows = last - first + 1;
    if (s32_handle_resize(table, (uint32_t)(columns * rows * 4))) return memFullErr;
    uint8_t *out = qt_handle_data(table);
    for (int32_t col = 0; col < columns; ++col) {
        int64_t at = (int64_t)start + (int64_t)col * step;
        int64_t media = at;
        if (t) {
            double mt = qt_track_media_time(t, at);
            media = mt < 0 ? -1 : (int64_t)floor(mt);
        }
        for (int32_t row = 0; row < rows; ++row) {
            int64_t largest = 0;
            for (int k = 0; media >= 0 && k < md->nruns; ++k) {
                const struct qt_run *r = &md->runs[k];
                if ((int)r->dref != first + row || r->start > media) continue;
                int64_t count = r->duration > 0 ? (media - r->start) / r->duration + 1 : r->count;
                if (count > r->count) count = r->count;
                int64_t endp = r->offset + (int64_t)r->size * count;
                if (count > 0 && endp > largest) largest = endp;
            }
            int32_t v = (int32_t)largest;
            memcpy(out + 4 * ((size_t)row * (size_t)columns + (size_t)col), &v, 4);
        }
    }
    if (skew_out) gw32(skew_out, (uint32_t)columns);
    return noErr;
}

BRIDGE(b_MakeTrackTimeTable)
{
    struct qt_track *t = track_arg(c, 0);
    if (!t || !t->media) {
        finish(c, t ? invalidMedia : invalidTrack);
        return;
    }
    finish(c, time_table(t->media, t, A(c, 1), (int32_t)A(c, 2), (int32_t)A(c, 3), (int32_t)A(c, 4), (int16_t)A(c, 5),
                         (int16_t)A(c, 6), A(c, 7)));
}

BRIDGE(b_MakeMediaTimeTable)
{
    struct qt_media *md = media_arg(c, 0);
    if (!md) {
        finish(c, invalidMedia);
        return;
    }
    finish(c, time_table(md, NULL, A(c, 1), (int32_t)A(c, 2), (int32_t)A(c, 3), (int32_t)A(c, 4), (int16_t)A(c, 5),
                         (int16_t)A(c, 6), A(c, 7)));
}

static int32_t media_find_text(struct qt_media *md, const uint32_t *args, unsigned words)
{
    if (!md || words < 7 || !args[0] || !args[1]) return paramErr;
    const uint8_t *pattern = g2h(args[0]);
    uint32_t size = args[1], flags = (uint16_t)args[2];
    int32_t start = (int32_t)args[3];
    int reverse = (flags & findTextReverseSearch) != 0, sensitive = (flags & findTextCaseSensitive) != 0;
    int64_t total = md->samples;
    int64_t first = -1;
    for (int k = 0; k < md->nruns && first < 0; ++k) {
        const struct qt_run *r = &md->runs[k];
        if (start < r->start + (int64_t)r->count * r->duration)
            first = r->first + (r->duration > 0 && start > r->start ? (start - r->start) / r->duration : 0);
    }
    if (first < 0) first = reverse ? total - 1 : total;
    for (int64_t step = 0; step < total; ++step) {
        int64_t n = reverse ? first - step : first + step;
        if (n < 0 || n >= total) {
            if (!(flags & findTextWrapAround)) break;
            n = ((n % total) + total) % total;
        }
        int run = -1;
        for (int k = 0; k < md->nruns; ++k)
            if (n >= md->runs[k].first && n < md->runs[k].first + md->runs[k].count) run = k;
        if (run < 0) continue;
        struct text_entry e = {0, run, n - md->runs[run].first};
        uint32_t length;
        uint8_t *text = sample_text(md, &e, &length);
        if (!text) continue;
        int64_t k = find_in(text, length, pattern, size, reverse ? -1 : 0, reverse, 1, sensitive);
        free(text);
        if (k < 0) continue;
        const struct qt_run *r = &md->runs[run];
        if (args[4]) gw32(args[4], (uint32_t)(r->start + e.index * r->duration));
        int64_t end = r->start + (e.index + 1) * r->duration;
        struct qt_sample_place after;
        uint8_t count[2];
        while (qt_media_place(md, end, &after) && !qt_media_read(md, after.dref, after.offset, count, 2) && !qt_be16(count)) {
            int same = 0;
            for (int j = 0; j < md->nruns; ++j)
                if (after.start >= md->runs[j].start && after.start < md->runs[j].start + (int64_t)md->runs[j].count * md->runs[j].duration) {
                    end = after.start + md->runs[j].duration;
                    same = 1;
                }
            if (!same) break;
        }
        if (args[5]) gw32(args[5], (uint32_t)(end - r->start - e.index * r->duration));
        if (args[6]) gw32(args[6], (uint32_t)k);
        return noErr;
    }
    if (args[4]) gw32(args[4], (uint32_t)-1);
    return movieTextNotFoundErr;
}

int32_t qt_media_handler_rest(struct qt_media *md, uint32_t media_type, int16_t selector, const uint32_t *args,
                              unsigned words, int *handled)
{
    if (media_type == TextMediaType && selector == 0x0105) {
        *handled = 1;
        return media_find_text(md, args, words);
    }
    if (media_type == QT_FOURCC('s', 'o', 'u', 'n')) {
        int32_t r = qt_sound_handler_meter(md, selector, args, words, handled);
        if (*handled) return r;
        *handled = 1;
        if (selector == kMediaSetSoundBalanceSelect && md && words) {
            if ((int16_t)args[0] < -0x80 || (int16_t)args[0] > 0x80) return paramErr;
            md->balance = (int16_t)args[0];
            qt_movie_touch(md->track ? md->track->movie : NULL);
            return noErr;
        }
        if (selector == kMediaGetSoundBalanceSelect && md && words) {
            if (!args[0]) return paramErr;
            gw16(args[0], (uint16_t)md->balance);
            return noErr;
        }
    }
    *handled = 1;
    switch (selector) {
    case kMediaSetGraphicsModeSelect:
    case kMediaGetGraphicsModeSelect:
        if (!md || media_type == QT_FOURCC('s', 'o', 'u', 'n')) break;
        if (words < 2) return paramErr;
        if (selector == kMediaGetGraphicsModeSelect) {
            if (args[0]) gw32(args[0], (uint32_t)(int32_t)md->graphics_mode);
            for (int k = 0; args[1] && k < 3; ++k) gw16(args[1] + 2 * (uint32_t)k, md->op_color[k]);
            return noErr;
        }
        md->graphics_mode = (int16_t)args[0];
        for (int k = 0; args[1] && k < 3; ++k) md->op_color[k] = gr16(args[1] + 2 * (uint32_t)k);
        if (md->track && md->track->movie) {
            md->track->movie->invalid = 1;
            qt_movie_touch(md->track->movie);
        }
        return noErr;
    case kMediaTrackPropertyAtomChangedSelect: return noErr;
    case kMediaMakeMediaTimeTableSelect:
        if (!md || words < 7) return paramErr;
        return time_table(md, NULL, args[0], (int32_t)args[1], (int32_t)args[2], (int32_t)args[3], (int16_t)args[4],
                          (int16_t)args[5], args[6]);
    case kMediaGenerateApertureModeDimensionsSelect:
        return md && md->track && media_type == VideoMediaType ? aperture_from_media(md->track) : noErr;
    case kMediaSetTrackApertureModeDimensionsUsingSampleDescriptionSelect:
        if (!md || !md->track) return noErr;
        return words && args[0] ? aperture_from(md->track, args[0]) : aperture_from_media(md->track);
    }
    *handled = 0;
    return badComponentSelector;
}

static const struct bridge_def defs[] = {
    BFN("_GetPosterBox", b_GetPosterBox),
    BFN("_SetPosterBox", b_SetPosterBox),
    BFN("_ShowMoviePoster", b_ShowMoviePoster),
    BFN("_SetMoviePreviewMode", b_SetMoviePreviewMode),
    BFN("_GetMoviePreviewMode", b_GetMoviePreviewMode),
    BFN("_PlayMoviePreview", b_PlayMoviePreview),
    BFN("_GetNextTrackForCompositing", b_GetNextTrackForCompositing),
    BFN("_GetPrevTrackForCompositing", b_GetPrevTrackForCompositing),
    BFN("_InvalidateMovieRegion", b_InvalidateMovieRegion),
    BFN("_SetMovieDrawingCompleteProc", b_SetMovieDrawingCompleteProc),
    BFN("_SetTrackGWorld", b_SetTrackGWorld),
    BFN("_GetTrackMatte", b_GetTrackMatte),
    BFN("_SetTrackMatte", b_SetTrackMatte),
    BFN("_DisposeMatte", b_DisposeMatte),
    BFN("_GetMovieColorTable", b_GetMovieColorTable),
    BFN("_SetMovieColorTable", b_SetMovieColorTable),
    BFN("_SetMoviesErrorProc", b_SetMoviesErrorProc),
    BFN("_QTAddMovieError", b_QTAddMovieError),
    BFN("_GetMoviePropertyAtom", b_GetMoviePropertyAtom),
    BFN("_SetMoviePropertyAtom", b_SetMoviePropertyAtom),
    BFN("_GetMediaPropertyAtom", b_GetMediaPropertyAtom),
    BFN("_SetMediaPropertyAtom", b_SetMediaPropertyAtom),
    BFN("_GetMediaShadowSync", b_GetMediaShadowSync),
    BFN("_SetMediaShadowSync", b_SetMediaShadowSync),
    BFN("_SetTrackApertureModeDimensionsUsingSampleDescription", b_SetTrackApertureModeDimensionsUsingSampleDescription),
    BFN("_GenerateTrackApertureModeDimensions", b_GenerateTrackApertureModeDimensions),
    BFN("_GenerateMovieApertureModeDimensions", b_GenerateMovieApertureModeDimensions),
    BFN("_RemoveTrackApertureModeDimensions", b_RemoveTrackApertureModeDimensions),
    BFN("_RemoveMovieApertureModeDimensions", b_RemoveMovieApertureModeDimensions),
    BFN("_QTCreateUUID", b_QTCreateUUID),
    BFN("_QTEqualUUIDs", b_QTEqualUUIDs),
    BFN("_MovieSearchText", b_MovieSearchText),
    BFN("_ITextAddString", b_ITextAddString),
    BFN("_ITextGetString", b_ITextGetString),
    BFN("_ITextRemoveString", b_ITextRemoveString),
    BFN("_QTTextToNativeText", b_QTTextToNativeText),
    BFN("_QTParseTextHREF", b_QTParseTextHREF),
    BFN("_GetTrackSoundLocalizationSettings", b_GetTrackSoundLocalizationSettings),
    BFN("_SetTrackSoundLocalizationSettings", b_SetTrackSoundLocalizationSettings),
    BFN("_SetMovieAnchorDataRef", b_SetMovieAnchorDataRef),
    BFN("_GetMovieAnchorDataRef", b_GetMovieAnchorDataRef),
    BFN("_QTGetDataRefMaxFileOffset", b_QTGetDataRefMaxFileOffset),
    BFN("_IsScrapMovie", b_IsScrapMovie),
    BFN("_GetMaxLoadedTimeInMovie", b_GetMaxLoadedTimeInMovie),
    BFN("_QTMovieNeedsTimeTable", b_QTMovieNeedsTimeTable),
    BFN("_MakeTrackTimeTable", b_MakeTrackTimeTable),
    BFN("_MakeMediaTimeTable", b_MakeMediaTimeTable),
};

void qt_movie_rest_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
