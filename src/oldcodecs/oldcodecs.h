#ifndef S32_OLDCODECS_H
#define S32_OLDCODECS_H

#include <stdint.h>

/* liboldcodecs.dylib: Sorenson Video 1 and 3 and QDesign Music 1 and 2 through FFmpeg's decoders, which are LGPL and so stay in
   a library of their own. EXTRA is what follows the fixed part of the QuickTime sample description. */
struct oldcodecs_picture {
    int width, height, chroma_x, chroma_y, full_range;
    const uint8_t *planes[3];
    int row_bytes[3];
};

struct oldcodecs_sound {
    int channels, rate;
    uint32_t packet_bytes, packet_frames;
};

typedef void *(*oldcodecs_video_open_fn)(uint32_t type, int width, int height, const uint8_t *extra, uint32_t size);
/* 1 = a picture, 0 = none yet, -1 = damaged data */
typedef int (*oldcodecs_video_decode_fn)(void *decoder, const uint8_t *data, uint32_t size, struct oldcodecs_picture *out);
typedef void *(*oldcodecs_sound_open_fn)(uint32_t type, const uint8_t *extra, uint32_t size, struct oldcodecs_sound *out);
/* One packet to interleaved samples. Damaged data is silence. */
typedef void (*oldcodecs_sound_decode_fn)(void *decoder, const uint8_t *data, int16_t *out);
typedef void (*oldcodecs_close_fn)(void *decoder);

#endif
