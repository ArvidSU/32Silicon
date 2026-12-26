#ifndef S32_BRIDGE_OLDCODECS_H
#define S32_BRIDGE_OLDCODECS_H

#include "../oldcodecs/oldcodecs.h"

struct oldcodecs {
    oldcodecs_video_open_fn video_open;
    oldcodecs_video_decode_fn video_decode;
    oldcodecs_sound_open_fn sound_open;
    oldcodecs_sound_decode_fn sound_decode;
    oldcodecs_close_fn close;
};

/* NULL when the library is not there */
const struct oldcodecs *s32_oldcodecs(void);

struct qdesign {
    struct oldcodecs_sound format;
    void *decoder;
    uint32_t type, size;
    uint8_t *extra;
    int16_t *samples;
};

int qdesign_knows(uint32_t type);
struct qdesign *qdesign_open(uint32_t type, const uint8_t *extra, uint32_t size);
const int16_t *qdesign_decode(struct qdesign *q, const uint8_t *packet);
void qdesign_reset(struct qdesign *q);
void qdesign_close(struct qdesign *q);

#endif
