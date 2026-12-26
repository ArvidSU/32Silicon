#include "qt_movie.h"
#include "qt_dv.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    BLOCK = 80,
    SEQUENCE = 150 * BLOCK,
    VideoMediaType = QT_FOURCC('v', 'i', 'd', 'e'),
    SoundMediaType = QT_FOURCC('s', 'o', 'u', 'n'),
    kAliasRef = QT_FOURCC('a', 'l', 'i', 's'),
    movieProgressUpdatePercent = 1,
    progressOpExportMovie = 12,
    userCanceledErr = -128,
    kNoImporter = -2003,
    codecErr = -8960,
};

static uint32_t samples_in(int pal, uint32_t frame) { return pal ? 1920 : frame % 5 ? 1602 : 1600; }

static uint8_t *audio_block(uint8_t *frame, int ds, int da) { return frame + ds * SEQUENCE + (6 + 16 * da) * BLOCK; }

void qt_dv_put_audio(uint8_t *frame, int pal, const int16_t *stereo, uint32_t count)
{
    int S = pal ? 6 : 5;
    for (int ds = 0; ds < 2 * S; ++ds) {
        for (int da = 0; da < 9; ++da) {
            uint8_t *b = audio_block(frame, ds, da);
            memset(b + 3, 0xFF, 5);
            memset(b + 8, 0, BLOCK - 8);
            if (da == (ds % 2 ? 0 : 3)) {
                b[3] = 0x50;
                b[4] = (uint8_t)(0x40 | (count - (pal ? 1896 : 1580)));
                b[5] = ds < S ? 0x00 : 0x01;
                b[6] = pal ? 0xE0 : 0xC0;
                b[7] = 0xC0;
            }
        }
    }
    for (int c = 0; c < 2; ++c) {
        for (uint32_t n = 0; n < count; ++n) {
            int ds = (int)((n / 3 + 2 * (n % 3)) % (uint32_t)S) + S * c;
            int da = (int)(3 * (n % 3) + (n % (9 * (uint32_t)S)) / (3 * (uint32_t)S));
            uint8_t *b = audio_block(frame, ds, da) + 8 + 2 * (n / (9 * (uint32_t)S));
            uint16_t v = (uint16_t)stereo[2 * n + (uint32_t)c];
            b[0] = (uint8_t)(v >> 8);
            b[1] = (uint8_t)v;
        }
    }
}

static int get_audio(const uint8_t *frame, int pal, int16_t *stereo, uint32_t *count, uint32_t fallback)
{
    int S = pal ? 6 : 5;
    const uint8_t *pack = audio_block((uint8_t *)frame, 0, 3) + 3;
    *count = pack[0] == 0x50 ? (uint32_t)(pack[1] & 0x3F) + (pal ? 1896 : 1580) : fallback;
    if (*count > (uint32_t)(36 * 9 * S)) *count = fallback;
    for (int c = 0; c < 2; ++c) {
        for (uint32_t n = 0; n < *count; ++n) {
            int ds = (int)((n / 3 + 2 * (n % 3)) % (uint32_t)S) + S * c;
            int da = (int)(3 * (n % 3) + (n % (9 * (uint32_t)S)) / (3 * (uint32_t)S));
            const uint8_t *b = audio_block((uint8_t *)frame, ds, da) + 8 + 2 * (n / (9 * (uint32_t)S));
            stereo[2 * n + (uint32_t)c] = (int16_t)(b[0] << 8 | b[1]);
        }
    }
    return pack[0] == 0x50;
}

int qt_dv_probe(const uint8_t *d, size_t n, struct qt_dv_format *out)
{
    memset(out, 0, sizeof(*out));
    if (n < 6 * BLOCK || d[0] != 0x1F || (d[1] & 0xF8) != 0x00 || d[2] != 0x00) return 0;
    out->pal = (d[3] & 0x80) != 0;
    int apt = d[4] & 7, stype = 0;
    for (int block = 3; block <= 5; ++block) {
        for (int k = 0; k < 15; ++k) {
            const uint8_t *p = d + block * BLOCK + 3 + 5 * k;
            if (p[0] == 0x60) {
                stype = p[3] & 0x1F;
                block = 6;
                break;
            }
        }
    }
    if (stype != 0 && stype != 4) return 0;
    out->height = out->pal ? 576 : 480;
    out->frame_bytes = (out->pal ? 12 : 10) * SEQUENCE * (stype == 4 ? 2 : 1);
    out->type = stype == 4   ? (out->pal ? QT_FOURCC('d', 'v', '5', 'p') : QT_FOURCC('d', 'v', '5', 'n'))
                : out->pal ? (apt == 1 ? QT_FOURCC('d', 'v', 'p', 'p') : QT_FOURCC('d', 'v', 'c', 'p'))
                           : QT_FOURCC('d', 'v', 'c', ' ');
    out->dv25 = stype == 0;
    const uint8_t *pack = n >= SEQUENCE ? audio_block((uint8_t *)d, 0, 3) + 3 : NULL;
    out->audio = out->dv25 && pack && pack[0] == 0x50 && (pack[4] & 0x3F) == 0;
    return 1;
}

static uint32_t dv_description(const struct qt_dv_format *f)
{
    static const struct {
        uint32_t type;
        const char *name;
    } names[] = {{QT_FOURCC('d', 'v', 'c', ' '), "DV - NTSC"},
                 {QT_FOURCC('d', 'v', 'c', 'p'), "DV - PAL"},
                 {QT_FOURCC('d', 'v', 'p', 'p'), "DVCPRO - PAL"},
                 {QT_FOURCC('d', 'v', '5', 'n'), "DVCPRO50 - NTSC"},
                 {QT_FOURCC('d', 'v', '5', 'p'), "DVCPRO50 - PAL"}};
    uint32_t h = s32_handle_new(86, 1), p = gr32(h);
    gw32(p, 86);
    gw32(p + 4, f->type);
    gw16(p + 14, 1);
    gw32(p + 20, QT_FOURCC('a', 'p', 'p', 'l'));
    gw32(p + 28, 0x200);
    gw16(p + 32, 720);
    gw16(p + 34, (uint16_t)f->height);
    gw32(p + 36, 72 << 16);
    gw32(p + 40, 72 << 16);
    gw32(p + 44, f->frame_bytes);
    gw16(p + 48, 1);
    for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); ++k) {
        if (names[k].type != f->type) continue;
        size_t len = strlen(names[k].name);
        gw8(p + 50, (uint8_t)len);
        memcpy(g2h(p + 51), names[k].name, len);
    }
    gw16(p + 82, 24);
    gw16(p + 84, 0xffff);
    return h;
}

static void place(uint32_t track, uint32_t media, int64_t at, int64_t *added)
{
    struct qt_media *md = qt_media_of(media);
    if (!md || !md->duration) return;
    const uint32_t args[] = {track, (uint32_t)at, 0, (uint32_t)md->duration, 0x10000};
    qt_toolbox("_InsertMediaIntoTrack", args, 5);
    int64_t span = qt_rescale(md->duration, md->scale, md->track->movie->scale);
    if (span > *added) *added = span;
}

int32_t qt_dv_import(const char *path, uint32_t movie, int64_t at, uint32_t *used, int64_t *added, int *need_audio)
{
    *need_audio = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return fnfErr;
    struct stat st;
    fstat(fd, &st);
    struct qt_dv_format f;
    uint8_t *frame = malloc(2 * 12 * SEQUENCE);
    ssize_t got = pread(fd, frame, 2 * 12 * SEQUENCE, 0);
    if (got <= 0 || !qt_dv_probe(frame, (size_t)got, &f) || st.st_size < f.frame_bytes) {
        free(frame);
        close(fd);
        return kNoImporter;
    }
    uint32_t frames = (uint32_t)(st.st_size / f.frame_bytes);
    const uint32_t vt[] = {movie, 720u << 16, (uint32_t)f.height << 16, 0};
    uint32_t track = qt_toolbox("_NewMovieTrack", vt, 4);
    uint32_t ref = qt_dataref_for_path(path);
    const uint32_t vm[] = {track, VideoMediaType, f.pal ? 25u : 30000u, ref, kAliasRef};
    uint32_t media = track ? qt_toolbox("_NewTrackMedia", vm, 5) : 0;
    s32_handle_dispose(ref);
    struct qt_media *md = qt_media_of(media);
    qt_media_protect(md);
    if (!md) {
        free(frame);
        close(fd);
        return qt_last_error() ? qt_last_error() : paramErr;
    }
    qt_toolbox("_BeginMediaEdits", &media, 1);
    uint32_t desc = dv_description(&f);
    uint32_t index = qt_media_add_desc(md, g2h(gr32(desc)), s32_handle_size(desc));
    s32_handle_dispose(desc);
    struct qt_run run = {0, f.frame_bytes, f.pal ? 1 : 1001, frames, index, (uint32_t)md->default_dref, 0, 0, 0, 0, 0};
    qt_media_append_run(md, &run);
    md->modified = qt_mac_time();
    md->track->movie->changed = 1;
    qt_toolbox("_EndMediaEdits", &media, 1);
    *used = track;
    place(track, media, at, added);
    if (!f.audio) {
        *need_audio = 1;
        free(frame);
        close(fd);
        return noErr;
    }
    size_t capacity = (size_t)frames * 1944 + 1;
    int16_t *samples = malloc(capacity * 4);
    size_t total = 0;
    for (uint32_t k = 0; k < frames; ++k) {
        if (pread(fd, frame, f.frame_bytes, (off_t)k * f.frame_bytes) != (ssize_t)f.frame_bytes) break;
        uint32_t count = 0;
        get_audio(frame, f.pal, samples + 2 * total, &count, samples_in(f.pal, k));
        total += count;
    }
    free(frame);
    close(fd);
    const uint32_t st_args[] = {movie, 0, 0, 0x100};
    uint32_t sound = qt_toolbox("_NewMovieTrack", st_args, 4);
    const uint32_t sm_args[] = {sound, SoundMediaType, 48000, 0, 0};
    uint32_t smedia = sound ? qt_toolbox("_NewTrackMedia", sm_args, 5) : 0;
    struct qt_media *smd = qt_media_of(smedia);
    if (smd && total) {
        uint32_t h = s32_handle_new(0, 0);
        uint8_t bytes[4];
        memcpy(bytes, &h, 4);
        int dref = qt_media_add_dref(smd, HandleDataHandlerSubType, bytes, 4);
        smd->drefs[dref - 1].owned = 1;
        smd->default_dref = dref;
        uint32_t sd = s32_handle_new(36, 1), p = gr32(sd);
        gw32(p, 36);
        gw32(p + 4, QT_FOURCC('s', 'o', 'w', 't'));
        gw16(p + 14, 1);
        gw16(p + 24, 2);
        gw16(p + 26, 16);
        gw32(p + 32, 48000u << 16);
        uint32_t data = qt_handle_from(samples, (uint32_t)(total * 4));
        qt_toolbox("_BeginMediaEdits", &smedia, 1);
        const uint32_t add[] = {smedia, data, 0, (uint32_t)(total * 4), 1, sd, (uint32_t)total, 0, 0};
        qt_toolbox("_AddMediaSample", add, 9);
        qt_toolbox("_EndMediaEdits", &smedia, 1);
        s32_handle_dispose(data);
        s32_handle_dispose(sd);
        place(sound, smedia, at, added);
        *used = 0;
    }
    free(samples);
    return noErr;
}

int32_t qt_dv_export(struct qt_movie *m, struct qt_track *only, int64_t start, int64_t duration, const char *path,
                     const struct qt_dv_settings *s)
{
    int pal = !s->ntsc;
    uint32_t type = !pal ? QT_FOURCC('d', 'v', 'c', ' ')
                    : s->format == QT_FOURCC('d', 'v', 'p', ' ') ? QT_FOURCC('d', 'v', 'p', 'p')
                                                                 : QT_FOURCC('d', 'v', 'c', 'p');
    int height = pal ? 576 : 480;
    uint32_t frame_bytes = (pal ? 12 : 10) * SEQUENCE;
    int64_t num = pal ? 25 : 30000, den = pal ? 1 : 1001;
    uint32_t frames = (uint32_t)((duration * num + den * m->scale - 1) / (den * m->scale));
    uint32_t audio_frames = 0;
    for (uint32_t k = 0; k < frames; ++k) audio_frames += samples_in(pal, k);
    int16_t *audio = NULL;
    if (s->sound) audio = qt_render_audio48(m, only, start, duration, audio_frames);
    if (!audio) audio = calloc((size_t)audio_frames * 2 + 1, 2);
    FILE *out = fopen(path, "wb");
    if (!out) {
        free(audio);
        return permErr;
    }
    void *session = NULL;
    struct qt_image black;
    int have_black = 0;
    uint32_t offset = 0;
    int32_t err = noErr;
    for (uint32_t k = 0; k < frames && !err; ++k) {
        struct qt_image img;
        int64_t at = start * num + (int64_t)k * den * m->scale;
        int own = s->video && !qt_movie_frame_scaled(m, at, m->scale * num, 720, height, &img);
        if (!own && !have_black) {
            have_black = qt_image_alloc(&black, 720, height);
            if (have_black)
                for (size_t p = 0; p < (size_t)black.row_bytes * (size_t)height; p += 4) black.argb[p] = 255;
        }
        if (!own && !have_black) {
            err = memFullErr;
            break;
        }
        uint8_t *data = NULL;
        uint32_t size = 0;
        int sync = 1;
        err = qt_encode_image(type, own ? &img : &black, 24, 0x200, 0, &session, 1, &data, &size, 0, &sync, s->dv);
        if (own) qt_image_free(&img);
        if (!err && size != frame_bytes) err = codecErr;
        if (!err) {
            uint32_t count = samples_in(pal, k);
            qt_dv_put_audio(data, pal, audio + 2 * (size_t)offset, count);
            offset += count;
            if (fwrite(data, 1, size, out) != size) err = ioErr;
        }
        free(data);
        if (!err && qt_movie_progress(m, movieProgressUpdatePercent, progressOpExportMovie,
                                      (int32_t)((int64_t)(k + 1) * 0x10000 / frames)))
            err = userCanceledErr;
    }
    qt_encode_end(session);
    if (have_black) qt_image_free(&black);
    free(audio);
    if (fclose(out) && !err) err = ioErr;
    return err;
}
