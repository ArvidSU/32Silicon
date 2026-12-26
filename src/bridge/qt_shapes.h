#ifndef S32_QT_SHAPES_H
#define S32_QT_SHAPES_H

#include "qt_rest.h"
#include "qd_internal.h"

void qt_region_transform(struct qrgn *r, const int32_t matrix[9]);
void qt_track_shape(const struct qt_track *t, struct qrgn *out);
void qt_track_movie_shape(const struct qt_track *t, struct qrgn *out);
void qt_movie_shape(const struct qt_movie *m, struct qrgn *out);
int qt_track_current(const struct qt_track *t, int64_t at);
int qt_track_in_segment(const struct qt_track *t, int64_t start, int64_t duration);
void qt_track_screen_shape(const struct qt_track *t, int64_t at, int behind, struct qrgn *out);
void qt_movie_screen_shape(const struct qt_movie *m, int64_t at, struct qrgn *out);
int qt_movie_clipped(const struct qt_movie *m);
uint32_t qt_movie_screen_clip(const struct qt_movie *m);

#endif
