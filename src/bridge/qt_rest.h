#ifndef S32_QT_REST_H
#define S32_QT_REST_H

#include "qt_movie.h"

enum {
    QT_PF_SET_LATER = 1 << 0,
    QT_PF_SET_NOW = 1 << 1,
    QT_PF_GET_LATER = 1 << 2,
    QT_PF_GET_NOW = 1 << 3,
    QT_PF_RELEASE = 1 << 5,
    QT_PF_CF = 1 << 6,
    QT_PF_LISTEN = 1 << 8,
    QT_PT_BOOL = QT_FOURCC('b', 'o', 'o', 'l'),
    QT_PT_SI32 = QT_FOURCC('s', 'i', '3', '2'),
    QT_PT_LONG = QT_FOURCC('l', 'o', 'n', 'g'),
    QT_PT_COMP = QT_FOURCC('c', 'o', 'm', 'p'),
    QT_PT_COMPONENT = QT_FOURCC('c', 'n', 's', 't'),
    QT_PT_CTAB = QT_FOURCC('c', 't', 'a', 'b'),
    QT_PT_UI32 = QT_FOURCC('u', 'i', '3', '2'),
    QT_PT_SI64 = QT_FOURCC('s', 'i', '6', '4'),
    QT_PT_UI64 = QT_FOURCC('u', 'i', '6', '4'),
    QT_PT_FIXED = QT_FOURCC('f', 'i', 'x', 'd'),
    QT_PT_FLT4 = QT_FOURCC('f', 'l', 't', '4'),
    QT_PT_FLT8 = QT_FOURCC('f', 'l', 't', '8'),
    QT_PT_CODE = QT_FOURCC('c', 'o', 'd', 'e'),
    QT_PT_CF = QT_FOURCC('c', 'f', 't', 'y'),
    QT_PT_HANDLE = QT_FOURCC('h', 'n', 'd', 'l'),
    QT_PT_PTR = QT_FOURCC('p', 't', 'r', ' '),
    QT_PT_DATA = QT_FOURCC('d', 'a', 't', 'a'),
    QT_PT_STRUCT = QT_FOURCC('s', 't', 'r', 'c'),
    QT_PT_FLOAT32 = QT_FOURCC('s', 'i', 'n', 'g'),
    QT_PT_LAYOUT = QT_FOURCC('a', 'c', 'l', 'o'),
    QT_PT_ASBD = QT_FOURCC('a', 's', 'b', 'd'),
    QT_PT_POINT = QT_FOURCC('f', 'p', 'n', 't'),
    QT_PT_TIME = QT_FOURCC('t', 'r', 'c', 'd'),
};

#ifndef __MACERRORS__
enum {
    invalidEditState = -2023,
    nonMatchingEditState = -2024,
    staleEditState = -2025,
    invalidRect = -2036,
    featureUnsupported = -2053,
    movieTextNotFoundErr = -2062,
    invalidSpritePropertyErr = -2065,
    gWorldsNotSameDepthAndSizeErr = -2066,
    noCodecErr = -8961,
    codecAbortErr = -8967,
    codecSpoolErr = -8966,
    controlErr = -17,
    unimpErr = -4,
    userCanceledErr = -128,
    wrPermErr = -61,
};
#endif

enum {
    QT_OBJ_MAGIC = 0x51544f42,
    QT_KIND_SAMPLE_TABLE = 1,
    QT_KIND_METADATA,
    QT_KIND_AUDIO_CONTEXT,
    QT_KIND_EXTRACTION,
    QT_KIND_MULTIPASS,
    QT_KIND_SOURCE_FRAME,
    QT_KIND_MUTEX,
    QT_KIND_TWEEN,
    QT_KIND_IDLE_MANAGER,
    QT_KIND_MOVIE_EDIT_STATE,
    QT_KIND_TRACK_EDIT_STATE,
    QT_KIND_SPRITE_WORLD,
    QT_KIND_SPRITE,
    QT_KIND_BANDWIDTH,
    QT_KIND_FIELD_SEQUENCE,
    QT_KIND_COMPRESSOR_SESSION,
};

struct qt_object {
    uint32_t magic;
    int kind;
    int refs;
    uint32_t handle;
    void (*destroy)(void *self);
};

void *qt_object_new(size_t size, int kind, void (*destroy)(void *self));
void *qt_object_of(uint32_t handle, int kind);
uint32_t qt_object_retain(uint32_t handle, int kind);
void qt_object_release(uint32_t handle, int kind);
void qt_object_free(void *object);
static inline uint32_t qt_object_type(int kind) { return 0x5200 + (uint32_t)kind; }

void qt_prop_info(uint32_t type_out, uint32_t size_out, uint32_t flags_out, uint32_t type, uint32_t size,
                  uint32_t flags);
int32_t qt_prop_out(uint32_t size, uint32_t out, uint32_t used_out, const void *value, uint32_t value_size,
                    int variable);
void qt_clear32(uint32_t address);
void qt_clear64(uint32_t address);
void qt_clear_outputs(const struct gcall *c, const char *spec);
uint32_t qt_guest_cell(void);

int qt_media_has_characteristic(struct qt_media *md, uint32_t characteristic);
void qt_media_changed_samples(struct qt_media *md);
void qt_track_dispose(struct qt_track *t);
void qt_media_dispose(struct qt_media *md);
void qt_memref_retain(uint32_t h);
int qt_memref_release(uint32_t h);
void qt_editstate_movie_gone(struct qt_movie *m);
void qt_editstate_track_gone(struct qt_track *t);
int64_t qt_media_sample_display(struct qt_media *md, int64_t sample, int64_t *duration);

void qt_movie_rest_dispose(struct qt_movie *m);
void qt_track_rest_dispose(struct qt_track *t);
void qt_track_size(const struct qt_track *t, int32_t *width, int32_t *height);
void qt_task_sooner(void);
void qt_tasks_done(void);
int qt_playback_next_us(int64_t *us);
int qt_meter_levels(struct qt_movie *m, struct qt_track *t, float *avg, float *peak, int max);
int qt_meter_spectrum(struct qt_movie *m, int bands, const float *edges, int mono, float *out, int max_channels);
uint32_t qt_audio_context_device(uint32_t context);
void qt_movie_property_changed(struct qt_movie *m, struct qt_track *t, uint32_t cls, uint32_t id);
void qt_listeners_free(struct qt_listener **list);
int qt_movie_summary_format(struct qt_movie *m, double *rate, int *channels);
void qt_audio_device_format(double *rate, int *channels);

int32_t qt_media_handler_rest(struct qt_media *md, uint32_t media_type, int16_t selector, const uint32_t *args,
                              unsigned words, int *handled);
void qt_movie_rest_register(void);
void qt_tasking_register(void);
void qt_metadata_register(void);
void qt_services_register(void);
void qt_icm_rest_register(void);
void qt_sprites_register(void);
void qt_tweens_register(void);
void qt_vr_register(void);
void qt_qts_register(void);
void qt_movie_view_register(void);
void qt_tweens_init(void);
void qt_wired_movie_gone(struct qt_movie *m);

int32_t qt_sound_handler_meter(struct qt_media *md, int16_t selector, const uint32_t *args, unsigned words, int *handled);

void qt_rest_register(void);
void qt_samples_register(void);
void qt_editstate_register(void);
void qt_extract_register(void);
void qt_sounddesc_register(void);

uint32_t qt_sound_desc_create(const uint8_t *asbd, const uint8_t *layout, uint32_t layout_size, const uint8_t *cookie,
                              uint32_t cookie_size, uint32_t kind, int32_t *err);

#endif
