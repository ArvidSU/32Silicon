#include "qt_shapes.h"

#include <math.h>
#include <stdlib.h>

enum { VideoMediaType = QT_FOURCC('v', 'i', 'd', 'e') };

static void map_point(const int32_t m[9], int h, int v, double *x, double *y)
{
    double w = m[2] / 1073741824.0 * h + m[5] / 1073741824.0 * v + m[8] / 1073741824.0;
    if (w == 0) w = 1;
    *x = (m[0] / 65536.0 * h + m[3] / 65536.0 * v + m[6] / 65536.0) / w;
    *y = (m[1] / 65536.0 * h + m[4] / 65536.0 * v + m[7] / 65536.0) / w;
}

static int rounded(double v)
{
    v = floor(v + 0.5);
    return v < -32767 ? -32767 : v > 32767 ? 32767 : (int)v;
}

void qt_region_transform(struct qrgn *r, const int32_t matrix[9])
{
    int count, upright = !matrix[1] && !matrix[2] && !matrix[3] && !matrix[5];
    int16_t(*rects)[4] = qrgn_rects(r, &count);
    struct qrgn all, one, sum;
    qrgn_init(&all);
    qrgn_init(&one);
    qrgn_init(&sum);
    for (int k = 0; k < count; ++k) {
        const int16_t *q = rects[k];
        const int corners[4][2] = {{q[1], q[0]}, {q[3], q[0]}, {q[3], q[2]}, {q[1], q[2]}};
        int h[4], v[4];
        for (int i = 0; i < 4; ++i) {
            double x, y;
            map_point(matrix, corners[i][0], corners[i][1], &x, &y);
            h[i] = rounded(x);
            v[i] = rounded(y);
        }
        if (upright) {
            qrgn_rect(&one, v[0] < v[2] ? v[0] : v[2], h[0] < h[2] ? h[0] : h[2], v[0] < v[2] ? v[2] : v[0], h[0] < h[2] ? h[2] : h[0]);
        } else {
            struct qcross x = {0};
            for (int i = 0; i < 4; ++i) qcross_line(&x, h[i], v[i], h[(i + 1) & 3], v[(i + 1) & 3]);
            qcross_region(&x, &one);
            qcross_free(&x);
        }
        qrgn_op(&all, &one, RGN_UNION, &sum);
        qrgn_swap(&all, &sum);
    }
    free(rects);
    qrgn_swap(r, &all);
    qrgn_free(&all);
    qrgn_free(&one);
    qrgn_free(&sum);
}

static void clip_to(struct qrgn *r, uint32_t rgn)
{
    if (!rgn) return;
    struct qrgn clip, both;
    qrgn_init(&clip);
    qrgn_init(&both);
    if (qd_rgn_read(rgn, &clip)) {
        qrgn_op(r, &clip, RGN_SECT, &both);
        qrgn_swap(r, &both);
    }
    qrgn_free(&clip);
    qrgn_free(&both);
}

static void join(struct qrgn *r, const struct qrgn *more, int op)
{
    struct qrgn sum;
    qrgn_init(&sum);
    qrgn_op(r, more, op, &sum);
    qrgn_swap(r, &sum);
    qrgn_free(&sum);
}

void qt_track_shape(const struct qt_track *t, struct qrgn *out)
{
    int32_t w, h;
    qt_track_size(t, &w, &h);
    qrgn_rect(out, 0, 0, (h + 0x8000) >> 16, (w + 0x8000) >> 16);
    clip_to(out, t->clip);
}

void qt_track_movie_shape(const struct qt_track *t, struct qrgn *out)
{
    qt_track_shape(t, out);
    qt_region_transform(out, t->matrix);
}

void qt_movie_shape(const struct qt_movie *m, struct qrgn *out)
{
    struct qrgn one;
    qrgn_init(&one);
    qrgn_clear(out);
    for (int k = 0; k < m->ntracks; ++k) {
        if (!m->tracks[k]->enabled) continue;
        qt_track_movie_shape(m->tracks[k], &one);
        join(out, &one, RGN_UNION);
    }
    qrgn_free(&one);
}

int qt_track_current(const struct qt_track *t, int64_t at)
{
    if (!t->enabled) return 0;
    int64_t position = 0, end = qt_movie_duration(t->movie);
    for (int k = 0; k < t->nedits; ++k) {
        int64_t start = position;
        position += t->edits[k].duration;
        if (t->edits[k].media_time < 0) continue;
        if ((at >= start && at < position) || (at >= end && position == end)) return 1;
    }
    return 0;
}

int qt_track_in_segment(const struct qt_track *t, int64_t start, int64_t duration)
{
    int64_t position = 0;
    for (int k = 0; t->enabled && k < t->nedits; ++k) {
        int64_t from = position;
        position += t->edits[k].duration;
        if (t->edits[k].media_time >= 0 && from < start + duration && position > start) return 1;
    }
    return 0;
}

static int hides(const struct qt_track *t)
{
    return t->media && t->media->type == VideoMediaType && !t->matte && !qt_mode_blends(t->media->graphics_mode);
}

static void screen_shape(const struct qt_track *t, struct qrgn *out)
{
    qt_track_movie_shape(t, out);
    clip_to(out, t->movie->clip);
    qt_region_transform(out, t->movie->matrix);
}

void qt_track_screen_shape(const struct qt_track *t, int64_t at, int behind, struct qrgn *out)
{
    const struct qt_movie *m = t->movie;
    screen_shape(t, out);
    int own = 0;
    while (own < m->ntracks && m->tracks[own] != t) ++own;
    for (int k = 0; behind && k < m->ntracks; ++k) {
        const struct qt_track *f = m->tracks[k];
        if (k == own || f->layer > t->layer || (f->layer == t->layer && k < own)) continue;
        if (!hides(f) || !qt_track_current(f, at)) continue;
        struct qrgn front;
        qrgn_init(&front);
        screen_shape(f, &front);
        join(out, &front, RGN_DIFF);
        qrgn_free(&front);
    }
}

void qt_movie_screen_shape(const struct qt_movie *m, int64_t at, struct qrgn *out)
{
    struct qrgn one;
    qrgn_init(&one);
    qrgn_clear(out);
    for (int k = 0; k < m->ntracks; ++k) {
        if (!qt_track_current(m->tracks[k], at)) continue;
        screen_shape(m->tracks[k], &one);
        join(out, &one, RGN_UNION);
    }
    qrgn_free(&one);
}

int qt_movie_clipped(const struct qt_movie *m)
{
    for (int k = 0; k < m->ntracks; ++k)
        if (m->tracks[k]->clip && m->tracks[k]->enabled) return 1;
    return m->clip != 0;
}

uint32_t qt_movie_screen_clip(const struct qt_movie *m)
{
    if (!m->clip && !m->display_clip) return 0;
    struct qrgn r;
    qrgn_init(&r);
    if (m->clip && qd_rgn_read(m->clip, &r)) qt_region_transform(&r, m->matrix);
    else qrgn_rect(&r, -32767, -32767, 32767, 32767);
    clip_to(&r, m->display_clip);
    uint32_t rgn = qt_new_region();
    qd_rgn_write(rgn, &r);
    qrgn_free(&r);
    return rgn;
}
