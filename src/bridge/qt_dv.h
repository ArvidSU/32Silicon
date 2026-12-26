#ifndef S32_QT_DV_H
#define S32_QT_DV_H

#include <stddef.h>
#include <stdint.h>

struct qt_movie;
struct qt_track;

struct qt_dv_format {
    uint32_t type;
    int pal, dv25, audio, height;
    uint32_t frame_bytes;
};

struct qt_dv_settings {
    int ntsc, locked, video, sound;
    uint32_t format;
    unsigned dv;
};

int qt_dv_probe(const uint8_t *d, size_t n, struct qt_dv_format *out);
void qt_dv_put_audio(uint8_t *frame, int pal, const int16_t *stereo, uint32_t count);
int32_t qt_dv_import(const char *path, uint32_t movie, int64_t at, uint32_t *used, int64_t *added, int *need_audio);
int32_t qt_dv_export(struct qt_movie *m, struct qt_track *only, int64_t start, int64_t duration, const char *path,
                     const struct qt_dv_settings *s);
int16_t *qt_render_audio48(struct qt_movie *m, struct qt_track *only, int64_t start, int64_t duration, uint32_t frames);

#endif
