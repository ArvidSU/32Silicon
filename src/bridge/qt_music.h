#ifndef S32_QT_MUSIC_H
#define S32_QT_MUSIC_H

#include <stdint.h>

struct qt_media;

enum {
    QT_REQUEST_SIZE = 84,
    QT_MUSIC_RATE = 44100,
    kRestEvent = 0,
    kNoteEvent = 1,
    kControlEvent = 2,
    kMarkerEvent = 3,
    kXNoteEvent = 9,
    kXControlEvent = 10,
    kKnobEvent = 11,
    kGeneralEvent = 15,
    kGeneralNoteRequest = 1,
    kGeneralPartMix = 12,
    kMarkerEnd = 0,
};

struct qt_tune_event {
    int type, part, words;
    int32_t a, b, duration;
};

int qt_tune_event(const uint8_t *at, uint32_t left, struct qt_tune_event *e);
const uint8_t *qt_tune_requests(const uint8_t *header, uint32_t words, int part, uint32_t *found);
uint32_t qt_note_channel_new(uint32_t owner, const uint8_t *request);
void qt_note_channel_free(uint32_t channel);
void qt_note_channel_play(uint32_t channel, int32_t pitch, int32_t velocity);
void qt_note_channel_control(uint32_t channel, int32_t controller, int32_t value);
void qt_note_channel_volume(uint32_t channel, int32_t volume);
float *qt_music_render(struct qt_media *md, uint32_t *frames);
void qt_note_channel_reset(uint32_t channel);
int32_t qt_tone_instrument(const uint8_t *tone);

#endif
