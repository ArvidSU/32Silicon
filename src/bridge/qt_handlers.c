#include "qd_internal.h"
#include "qt_music.h"
#include "qt_rest.h"

#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum { codecBadDataErr = -8969 };

enum {
    tcDropFrame = 1 << 0,
    tc24HourMax = 1 << 1,
    tcNegTimesOK = 1 << 2,
    tcCounter = 1 << 3,
    TC_OPTIONS = 20,
    TC_DESCRIPTION = 34,
    TEXT_DESCRIPTION = 60,
    kSMPTETimeValid = 1,
    tuneParseOSErr = -2087,
    kTextTextHandle = 1,
    kTextBackColor = 5,
    kTextForeColor = 6,
    kTextFace = 7,
    kTextFont = 8,
    kTextSize = 9,
    kTextAlignment = 10,
    kTextDisplayFlags = 13,
    dfDontDisplay = 1 << 0,
    dfUseMovieBGColor = 1 << 3,
    dfDropShadow = 1 << 12,
    dfKeyedText = 1 << 14,
    kTuneSetTimeScale = 0x0006,
    kTuneSetHeaderWithSize = 0x001c,
    kMusicMediaGetIndexedTunePlayer = 0x0101,
    kMediaGetName = 0x051d,
    kMediaCurrentMediaQueuedData = 0x0550,
    kMediaEmptySampleCache = 0x0564,
    kMediaGetEffectiveVolume = 0x0551,
    kMediaGetEffectiveSoundBalance = 0x0556,
    kMediaSetSoundBassAndTreble = 0x055e,
    kMediaGetSoundBassAndTreble = 0x055f,
    kMediaSetScreenLock = 0x0557,
    kMediaGetUserPreferredCodecs = 0x0567,
    kMediaSetUserPreferredCodecs = 0x0568,
    kMediaSetChunkManagementFlags = 0x0415,
    kMediaGetChunkManagementFlags = 0x0416,
    kMediaSetPurgeableChunkMemoryAllowance = 0x0417,
    kMediaGetPurgeableChunkMemoryAllowance = 0x0418,
};

struct text_change {
    int64_t start;
    uint32_t set;
    uint8_t back[6], fore[6];
    int32_t face, font, size, justify, flags;
};

struct qt_handler_state {
    uint32_t tc_flags;
    uint8_t tc_options[TC_OPTIONS];
    int has_options;
    int16_t bass, treble;
    uint32_t chunk_flags, chunk_room, codecs;
    uint32_t text_proc, text_refcon;
    struct text_change change;
    uint32_t tune_player;
    int64_t text_shown;
    struct qt_handler_state *next;
    struct qt_media *media;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct qt_handler_state *readers;

static struct qt_handler_state *state_of(struct qt_media *md)
{
    if (!md->state) md->state = calloc(1, sizeof(*md->state));
    md->state->media = md;
    return md->state;
}

static void forget_reader(struct qt_handler_state *s)
{
    pthread_mutex_lock(&lock);
    for (struct qt_handler_state **p = &readers; *p; p = &(*p)->next) {
        if (*p != s) continue;
        *p = s->next;
        break;
    }
    pthread_mutex_unlock(&lock);
}

void qt_media_state_free(struct qt_media *md)
{
    if (!md->state) return;
    forget_reader(md->state);
    if (md->state->tune_player) qt_close_component(md->state->tune_player);
    if (md->state->codecs) s32_handle_dispose(md->state->codecs);
    free(md->state);
    md->state = NULL;
}

struct tc_def {
    uint32_t flags;
    int32_t scale, duration;
    int frames;
};

struct tc_time {
    int negative;
    int64_t hours, minutes, seconds, frames;
};

static struct tc_def def_at(uint32_t a)
{
    return (struct tc_def){gr32(a), (int32_t)gr32(a + 4), (int32_t)gr32(a + 8), gr8(a + 12)};
}

static int dropped(const struct tc_def *d) { return d->flags & tcDropFrame ? 2 * ((d->frames + 15) / 30) : 0; }

static struct tc_time split(const struct tc_def *d, int64_t n)
{
    struct tc_time t = {n < 0, 0, 0, 0, 0};
    int64_t fps = d->frames ? d->frames : 1, drop = dropped(d);
    if (n < 0) n = -n;
    if (drop) {
        int64_t minute = fps * 60 - drop, ten = minute * 10 + drop, rest = n % ten;
        n += n / ten * drop * 9;
        if (rest >= drop) n += (rest - drop) / minute * drop;
    }
    t.frames = n % fps;
    t.seconds = n / fps % 60;
    t.minutes = n / fps / 60 % 60;
    t.hours = n / fps / 3600;
    return t;
}

static int64_t join(const struct tc_def *d, struct tc_time t)
{
    int64_t minutes = t.hours * 60 + t.minutes;
    int64_t n = (minutes * 60 + t.seconds) * d->frames + t.frames - dropped(d) * (minutes - minutes / 10);
    return t.negative ? -n : n;
}

static int64_t in_day(const struct tc_def *d, int64_t n)
{
    int64_t day = join(d, (struct tc_time){0, 24, 0, 0, 0});
    if (d->flags & tc24HourMax) n %= day;
    if (n < 0 && !(d->flags & tcNegTimesOK)) n += day;
    return n;
}

static int tc_string(const struct tc_def *d, struct tc_time t, char *out, size_t size)
{
    return snprintf(out, size, "%c%02d:%02d:%02d%c%02d", t.negative ? '-' : ' ', (int)t.hours, (int)t.minutes, (int)t.seconds,
                    d->flags & tcDropFrame ? ';' : ':', (int)t.frames);
}

static uint32_t smpte_type(const struct tc_def *d)
{
    int drop = (d->flags & tcDropFrame) != 0, whole = d->duration > 0 && (int64_t)d->duration * d->frames == d->scale;
    switch (d->frames) {
    case 24: return whole ? 0 : 11;
    case 25: return 1;
    case 50: return 10;
    case 60: return whole ? (drop ? 8 : 6) : (drop ? 9 : 7);
    default: return whole ? (drop ? 2 : 3) : (drop ? 5 : 4);
    }
}

static struct tc_time record_time(uint32_t a)
{
    return (struct tc_time){gr8(a + 1) >> 7, gr8(a), gr8(a + 1) & 127, gr8(a + 2), gr8(a + 3)};
}

static struct tc_time smpte_time(uint32_t a)
{
    int64_t v[4];
    int negative = 0;
    for (uint32_t k = 0; k < 4; ++k) {
        v[k] = (int16_t)gr16(a + 16 + 2 * k);
        if (v[k] < 0) {
            negative = 1;
            v[k] = -v[k];
        }
    }
    return (struct tc_time){negative, v[0], v[1], v[2], v[3]};
}

static void put_record(const struct tc_def *d, int64_t n, uint32_t out)
{
    if (d->flags & tcCounter) {
        gw32(out, (uint32_t)(d->frames ? n / d->frames : n));
        return;
    }
    struct tc_time t = split(d, in_day(d, n));
    gw8(out, (uint8_t)t.hours);
    gw8(out + 1, (uint8_t)(t.minutes | (t.negative ? 128 : 0)));
    gw8(out + 2, (uint8_t)t.seconds);
    gw8(out + 3, (uint8_t)t.frames);
}

static int32_t tc_at(struct qt_media *md, int64_t time, int64_t *frame, uint32_t def_out, uint32_t record, uint32_t source)
{
    struct qt_sample_place at;
    if (!qt_media_place(md, time, &at) || at.size < 4 || at.desc < 1 || at.desc > (uint32_t)md->ndescs) return invalidTime;
    uint8_t bytes[4];
    int32_t err = qt_media_read(md, at.dref, at.offset, bytes, 4);
    if (err) return err;
    const struct qt_blob *desc = &md->descs[at.desc - 1];
    if (desc->size < TC_DESCRIPTION) return paramErr;
    uint32_t copy = gmemdup(desc->bytes + 20, 14);
    struct tc_def d = def_at(copy);
    *frame = (int32_t)qt_be32(bytes);
    if (d.duration > 0 && md->scale > 0) *frame += (time - at.start) * d.scale / ((int64_t)d.duration * md->scale);
    if (def_out) memcpy(g2h(def_out), g2h(copy), 14);
    if (record) put_record(&d, *frame, record);
    gfree(copy);
    if (source) {
        uint32_t h = qt_handle_from(desc->bytes + TC_DESCRIPTION, desc->size - TC_DESCRIPTION);
        const uint32_t args[] = {h, source};
        err = (int16_t)qt_toolbox("_NewUserDataFromHandle", args, 2);
        s32_handle_dispose(h);
    }
    return err;
}

static int64_t media_now(struct qt_media *md)
{
    if (!md->track || !md->track->movie) return -1;
    int64_t now = qt_timebase_value(md->track->movie->timebase, md->track->movie->scale);
    const uint32_t args[] = {(uint32_t)now, md->track->handle};
    return (int32_t)qt_toolbox("_TrackTimeToMediaTime", args, 2);
}

static int32_t string_out(const char *text, uint32_t out)
{
    if (!out) return paramErr;
    gw32(out, s32_cf_to_guest(CFStringCreateWithCString(NULL, text, kCFStringEncodingASCII)));
    return noErr;
}

static int32_t timecode(struct qt_media *md, int16_t selector, const uint32_t *a, unsigned words, int *handled)
{
    char text[40];
    int64_t frame = 0;
    *handled = 1;
    if (selector < 0x0101 || selector > 0x0113 || !md) {
        *handled = 0;
        return badComponentSelector;
    }
    struct qt_handler_state *s = state_of(md);
    struct tc_def d;
    switch (selector) {
    case 0x0101:
        if (words < 4) return paramErr;
        {
            int32_t err = tc_at(md, media_now(md), &frame, a[1], a[2], a[3]);
            if (!err && a[0]) gw32(a[0], (uint32_t)frame);
            return err;
        }
    case 0x0102: {
        if (words < 5) return paramErr;
        int32_t err = tc_at(md, (int32_t)a[0], &frame, a[2], a[3], a[4]);
        if (!err && a[1]) gw32(a[1], (uint32_t)frame);
        return err;
    }
    case 0x0103:
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        d = def_at(a[0]);
        if (d.flags & tcCounter) snprintf(text, sizeof(text), "%d", (int32_t)gr32(a[1]));
        else tc_string(&d, record_time(a[1]), text, sizeof(text));
        gw8(a[2], (uint8_t)strlen(text));
        memcpy(g2h(a[2] + 1), text, strlen(text));
        return noErr;
    case 0x0104:
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        d = def_at(a[0]);
        gw32(a[2], (uint32_t)(d.flags & tcCounter ? (int64_t)gr32(a[1]) * d.frames : join(&d, record_time(a[1]))));
        return noErr;
    case 0x0105:
        if (words < 3 || !a[1] || !a[2]) return paramErr;
        d = def_at(a[1]);
        put_record(&d, (int32_t)a[0], a[2]);
        return noErr;
    case 0x0106: {
        if (words < 2 || !a[0] || !a[1]) return paramErr;
        uint32_t size = s32_handle_size(a[0]);
        uint32_t h = size > TC_DESCRIPTION ? qt_handle_from((uint8_t *)qt_handle_data(a[0]) + TC_DESCRIPTION, size - TC_DESCRIPTION) : s32_handle_new(0, 0);
        const uint32_t args[] = {h, a[1]};
        int32_t err = (int16_t)qt_toolbox("_NewUserDataFromHandle", args, 2);
        s32_handle_dispose(h);
        return err;
    }
    case 0x0107: {
        if (words < 2 || !a[0] || s32_handle_size(a[0]) < TC_DESCRIPTION) return paramErr;
        uint32_t h = s32_handle_new(0, 0);
        const uint32_t args[] = {a[1], h};
        int32_t err = a[1] ? (int16_t)qt_toolbox("_PutUserDataIntoHandle", args, 2) : noErr;
        uint32_t extra = err ? 0 : s32_handle_size(h);
        if (!err && !s32_handle_resize(a[0], TC_DESCRIPTION + extra)) {
            if (extra) memcpy((uint8_t *)qt_handle_data(a[0]) + TC_DESCRIPTION, qt_handle_data(h), extra);
            gw32(gr32(a[0]), TC_DESCRIPTION + extra);
        }
        s32_handle_dispose(h);
        return err;
    }
    case 0x0108:
        if (words < 2) return paramErr;
        s->tc_flags = (s->tc_flags & ~a[1]) | (a[0] & a[1]);
        return noErr;
    case 0x0109:
        if (words && a[0]) gw32(a[0], s->tc_flags);
        return noErr;
    case 0x010a:
        if (!words || !a[0]) return paramErr;
        memcpy(s->tc_options, g2h(a[0]), TC_OPTIONS);
        s->has_options = 1;
        return noErr;
    case 0x010b:
        if (!words || !a[0]) return paramErr;
        if (!s->has_options) {
            const uint16_t size = 12;
            memset(s->tc_options, 0, TC_OPTIONS);
            memcpy(s->tc_options + 4, &size, 2);
            memset(s->tc_options + 14, 0xff, 6);
            s->has_options = 1;
        }
        memcpy(g2h(a[0]), s->tc_options, TC_OPTIONS);
        return noErr;
    case 0x010c:
    case 0x010d: {
        int now = selector == 0x010c;
        if (words < (now ? 2u : 3u) || (!now && !a[0])) return paramErr;
        int32_t err = tc_at(md, now ? media_now(md) : (int64_t)gr64(a[0]), &frame, a[now ? 1 : 2], 0, 0);
        if (!err && a[now ? 0 : 1]) gw64(a[now ? 0 : 1], (uint64_t)frame);
        return err;
    }
    case 0x010e: {
        if (words < 3 || !a[0] || !a[1]) return paramErr;
        d = def_at(a[0]);
        struct tc_time t = smpte_time(a[1]);
        if (t.negative && !(d.flags & tcNegTimesOK)) t = split(&d, in_day(&d, join(&d, t)));
        tc_string(&d, t, text, sizeof(text));
        return string_out(text, a[2]);
    }
    case 0x010f:
        if (words < 3 || !a[0] || !a[1]) return paramErr;
        snprintf(text, sizeof(text), "%lld", (long long)gr64(a[1]));
        return string_out(text, a[2]);
    case 0x0110:
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        d = def_at(a[0]);
        gw64(a[2], (uint64_t)join(&d, smpte_time(a[1])));
        return noErr;
    case 0x0111:
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        gw64(a[2], gr64(a[1]) * (uint64_t)gr8(a[0] + 12));
        return noErr;
    case 0x0112: {
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        d = def_at(a[1]);
        struct tc_time t = split(&d, (int64_t)gr64(a[0]));
        int sign = t.negative ? -1 : 1;
        memset(g2h(a[2]), 0, 24);
        gw32(a[2] + 8, smpte_type(&d));
        gw32(a[2] + 12, kSMPTETimeValid);
        gw16(a[2] + 16, (uint16_t)(sign * t.hours));
        gw16(a[2] + 18, (uint16_t)(sign * t.minutes));
        gw16(a[2] + 20, (uint16_t)(sign * t.seconds));
        gw16(a[2] + 22, (uint16_t)(sign * t.frames));
        return noErr;
    }
    case 0x0113:
        if (words < 3 || !a[0] || !a[1] || !a[2]) return paramErr;
        frame = (int64_t)gr64(a[0]);
        gw64(a[2], (uint64_t)(gr8(a[1] + 12) ? frame / gr8(a[1] + 12) : frame));
        return noErr;
    }
    *handled = 0;
    return badComponentSelector;
}

static uint32_t put_highlight(uint8_t *out, int16_t start, int16_t end, uint32_t color)
{
    uint8_t *p = out;
    if (start != end) {
        qt_put32(p, 16);
        qt_put32(p + 4, QT_FOURCC('h', 'l', 'i', 't'));
        qt_put32(p + 8, (uint32_t)(int32_t)start);
        qt_put32(p + 12, (uint32_t)(int32_t)end);
        p += 16;
    }
    if (color) {
        qt_put32(p, 14);
        qt_put32(p + 4, QT_FOURCC('h', 'c', 'l', 'r'));
        for (uint32_t k = 0; k < 3; ++k) qt_put16(p + 8 + 2 * k, gr16(color + 2 * k));
        p += 14;
    }
    return (uint32_t)(p - out);
}

static int32_t add_sample(struct qt_media *md, const uint8_t *bytes, uint32_t size, uint32_t desc, uint32_t duration, uint32_t time_out)
{
    uint32_t h = qt_handle_from(bytes, size);
    const uint32_t args[] = {md->handle, h, 0, size, duration, desc, 1, 0, time_out};
    int32_t err = (int16_t)qt_toolbox("_AddMediaSample", args, 9);
    s32_handle_dispose(h);
    return err;
}

struct text_look {
    uint16_t font, size;
    uint8_t face;
    uint32_t color, back, box, highlight;
    int16_t justify;
    uint32_t flags;
    int16_t start, end;
};

static int32_t add_text(struct qt_media *md, const uint8_t *text, uint32_t length, const struct text_look *k, uint32_t duration, uint32_t time_out)
{
    if (length > 0xffff) return paramErr;
    uint32_t desc = s32_handle_new(TEXT_DESCRIPTION, 1), d = gr32(desc);
    gw32(d, TEXT_DESCRIPTION);
    gw32(d + 4, QT_FOURCC('t', 'e', 'x', 't'));
    gw16(d + 14, 1);
    gw32(d + 16, k->flags);
    gw32(d + 20, (uint32_t)(int32_t)k->justify);
    for (uint32_t n = 0; n < 3; ++n) {
        gw16(d + 24 + 2 * n, k->back ? gr16(k->back + 2 * n) : 0xffff);
        gw16(d + 52 + 2 * n, k->color ? gr16(k->color + 2 * n) : 0);
    }
    if (k->box) {
        memcpy(g2h(d + 30), g2h(k->box), 8);
    } else if (md->track) {
        gw16(d + 34, (uint16_t)(md->track->height >> 16));
        gw16(d + 36, (uint16_t)(md->track->width >> 16));
    }
    uint32_t metrics = gcalloc(1, 8);
    qt_toolbox("_FetchFontInfo", (const uint32_t[]){k->font, k->size, k->face, metrics}, 4);
    gw16(d + 42, (uint16_t)(gr16(metrics) + gr16(metrics + 2)));
    gw16(d + 44, gr16(metrics));
    gfree(metrics);
    gw16(d + 46, k->font);
    gw8(d + 48, k->face);
    gw16(d + 50, k->size);
    uint8_t *bytes = malloc((size_t)length + 40);
    qt_put16(bytes, (uint16_t)length);
    if (length) memcpy(bytes + 2, text, length);
    uint32_t size = 2 + length + put_highlight(bytes + 2 + length, k->start, k->end, k->highlight);
    int32_t err = add_sample(md, bytes, size, desc, duration, time_out);
    free(bytes);
    s32_handle_dispose(desc);
    return err;
}

static uint8_t *text_sample(struct qt_media *md, int64_t time, struct qt_sample_place *at, uint32_t *length)
{
    if (time < 0 || !qt_media_place(md, time, at) || at->desc < 1 || at->desc > (uint32_t)md->ndescs || md->descs[at->desc - 1].size < 52) return NULL;
    uint8_t *bytes = malloc((size_t)at->size + 1);
    if (qt_media_read(md, at->dref, at->offset, bytes, at->size)) {
        free(bytes);
        return NULL;
    }
    *length = at->size >= 2 ? qt_be16(bytes) : 0;
    if (*length + 2 > at->size) *length = at->size >= 2 ? at->size - 2 : 0;
    memmove(bytes, bytes + 2, at->size >= 2 ? at->size - 2 : 0);
    return bytes;
}

static void sample_look(const struct qt_blob *desc, struct text_change *out)
{
    const uint8_t *d = desc->bytes;
    int16_t font, size;
    memset(out, 0, sizeof(*out));
    memcpy(&out->flags, d + 16, 4);
    memcpy(&out->justify, d + 20, 4);
    memcpy(out->back, d + 24, 6);
    memcpy(&font, d + 46, 2);
    memcpy(&size, d + 50, 2);
    if (desc->size >= 58) memcpy(out->fore, d + 52, 6);
    out->font = font;
    out->size = size;
    out->face = d[48];
}

static void apply_change(struct text_change *look, const struct text_change *c)
{
    if (c->set & 1u << kTextBackColor) memcpy(look->back, c->back, 6);
    if (c->set & 1u << kTextForeColor) memcpy(look->fore, c->fore, 6);
    if (c->set & 1u << kTextFace) look->face = c->face;
    if (c->set & 1u << kTextFont) look->font = c->font;
    if (c->set & 1u << kTextSize) look->size = c->size;
    if (c->set & 1u << kTextAlignment) look->justify = c->justify;
    if (c->set & 1u << kTextDisplayFlags) look->flags = c->flags;
}

static int32_t text_property(struct qt_media *md, const uint32_t *a, int set)
{
    struct qt_handler_state *s = state_of(md);
    struct qt_sample_place at;
    struct text_change look, *c = &s->change;
    uint32_t length;
    if (!a[2]) return paramErr;
    uint8_t *bytes = text_sample(md, (int32_t)a[0], &at, &length);
    if (!bytes) return invalidTime;
    if (set) {
        if (c->start != at.start) *c = (struct text_change){.start = at.start};
        if (a[1] < 32) c->set |= 1u << a[1];
    } else {
        sample_look(&md->descs[at.desc - 1], &look);
        c = &look;
    }
    int32_t err = noErr;
    switch (a[1]) {
    case kTextTextHandle:
        if (!set && !s32_handle_resize(a[2], length)) memcpy(qt_handle_data(a[2]), bytes, length);
        break;
    case kTextBackColor:
    case kTextForeColor: {
        uint8_t *color = a[1] == kTextBackColor ? c->back : c->fore;
        memcpy(set ? color : (uint8_t *)g2h(a[2]), set ? (const uint8_t *)g2h(a[2]) : color, 6);
        break;
    }
    case kTextAlignment:
        if (set) c->justify = (int16_t)gr16(a[2]);
        else gw16(a[2], (uint16_t)c->justify);
        break;
    case kTextFace:
    case kTextFont:
    case kTextSize:
    case kTextDisplayFlags: {
        int32_t *value = a[1] == kTextFace ? &c->face : a[1] == kTextFont ? &c->font : a[1] == kTextSize ? &c->size : &c->flags;
        if (set) *value = (int32_t)gr32(a[2]);
        else gw32(a[2], (uint32_t)*value);
        break;
    }
    default: err = paramErr;
    }
    free(bytes);
    if (set && md->track && md->track->movie) md->track->movie->invalid = 1;
    return err;
}

static uint8_t *as_mac_roman(uint8_t *text, uint32_t *length)
{
    int wide = *length >= 2 && ((text[0] == 0xfe && text[1] == 0xff) || (text[0] == 0xff && text[1] == 0xfe));
    if (!wide) return text;
    CFStringRef s = CFStringCreateWithBytes(NULL, text, *length, kCFStringEncodingUTF16, true);
    CFIndex n = 0;
    if (s) CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), kCFStringEncodingMacRoman, '?', false, text, *length, &n);
    if (s) CFRelease(s);
    *length = (uint32_t)n;
    return text;
}

int32_t qt_picture_render(const uint8_t *bytes, uint32_t size, struct qt_image *out)
{
    int16_t frame[4];
    memset(out, 0, sizeof(*out));
    if (qt_picture_frame(bytes, size, frame) || frame[2] <= frame[0] || frame[3] <= frame[1]) return codecBadDataErr;
    const int w = frame[3] - frame[1], h = frame[2] - frame[0];
    uint32_t block = gcalloc(1, 16);
    int16_t box[4] = {0, 0, (int16_t)h, (int16_t)w};
    memcpy(g2h(block + 8), box, 8);
    const uint32_t make[] = {block, 32, block + 8, 0, 0, 0};
    int32_t err = (int16_t)qt_toolbox("_NewGWorld", make, 6);
    uint32_t port = gr32(block);
    if (!err) {
        struct qt_port_state saved;
        struct qt_pixels from, to;
        qt_port_save(&saved);
        qt_set_current_port(port);
        qt_toolbox("_EraseRect", (const uint32_t[]){block + 8}, 1);
        qt_play_picture(bytes, size, box);
        if (qt_port_pixels(port, &from) && qt_image_alloc(out, w, h)) {
            qt_image_view(out, &to);
            qt_copy_pixels(&from, from.bounds, &to, to.bounds, QD_SRC_COPY, 0);
            for (size_t k = 0; k < (size_t)out->row_bytes * (size_t)h; k += 4) out->argb[k] = 255;
        } else {
            err = memFullErr;
        }
        qt_port_restore(&saved);
        qt_toolbox("_DisposeGWorld", &port, 1);
    }
    gfree(block);
    return err;
}

uint8_t *qt_text_words(const struct qt_track *t, int64_t media_time, int64_t *start, uint32_t *length)
{
    struct qt_sample_place at;
    uint8_t *bytes = text_sample(t->media, media_time, &at, length);
    if (!bytes) return NULL;
    *start = at.start;
    return as_mac_roman(bytes, length);
}

int32_t qt_text_frame(const struct qt_track *t, int64_t media_time, struct qt_image *out)
{
    struct qt_media *md = t->media;
    struct qt_sample_place at;
    uint32_t length = 0, cell;
    int32_t w, h;
    memset(out, 0, sizeof(*out));
    qt_track_size(t, &w, &h);
    w >>= 16;
    h >>= 16;
    if (w <= 0 || h <= 0) return invalidTrack;
    uint8_t *bytes = text_sample(md, media_time, &at, &length);
    if (!bytes) return invalidTime;
    struct text_change look;
    const struct qt_blob *desc = &md->descs[at.desc - 1];
    sample_look(desc, &look);
    if (md->state && md->state->change.set && md->state->change.start == at.start) apply_change(&look, &md->state->change);
    as_mac_roman(bytes, &length);

    uint32_t block = gcalloc(1, 32), text = gmemdup(bytes, length ? length : 1), rect = block, box = block + 8;
    struct qt_port_state saved;
    free(bytes);
    cell = block + 16;
    gw16(rect + 4, (uint16_t)h);
    gw16(rect + 6, (uint16_t)w);
    memcpy(g2h(box), desc->bytes + 30, 8);
    if ((int16_t)gr16(box) >= (int16_t)gr16(box + 4) || (int16_t)gr16(box + 2) >= (int16_t)gr16(box + 6)) memcpy(g2h(box), g2h(rect), 8);
    const uint32_t make[] = {cell, 32, rect, 0, 0, 0};
    int32_t err = (int16_t)qt_toolbox("_NewGWorld", make, 6);
    uint32_t port = gr32(cell);
    if (!err) {
        qt_port_save(&saved);
        qt_set_current_port(port);
#define SAY(name, ...) qt_toolbox(name, (const uint32_t[]){__VA_ARGS__}, sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
        memcpy(g2h(cell + 4), look.back, 6);
        SAY("_RGBBackColor", cell + 4);
        SAY("_EraseRect", rect);
        if (!(look.flags & dfDontDisplay) && length) {
            SAY("_TextFont", (uint32_t)look.font);
            SAY("_TextSize", (uint32_t)(look.size ? look.size : 12));
            SAY("_TextFace", (uint32_t)look.face);
            if (look.flags & dfDropShadow) {
                memset(g2h(cell + 4), 0, 6);
                SAY("_RGBForeColor", cell + 4);
                SAY("_OffsetRect", box, 1, 1);
                SAY("_TETextBox", text, length, box, (uint32_t)look.justify);
                SAY("_OffsetRect", box, (uint32_t)-1, (uint32_t)-1);
                SAY("_TextMode", QD_SRC_OR);
            }
            memcpy(g2h(cell + 4), look.fore, 6);
            SAY("_RGBForeColor", cell + 4);
            SAY("_TETextBox", text, length, box, (uint32_t)look.justify);
        }
        struct qt_pixels from, to;
        if (qt_port_pixels(port, &from) && qt_image_alloc(out, w, h)) {
            qt_image_view(out, &to);
            qt_copy_pixels(&from, from.bounds, &to, to.bounds, QD_SRC_COPY, 0);
            int keyed = (look.flags & (dfKeyedText | dfUseMovieBGColor)) != 0;
            uint16_t back[3];
            memcpy(back, look.back, 6);
            for (size_t k = 0; k < (size_t)out->row_bytes * (size_t)h; k += 4) {
                uint8_t *p = out->argb + k;
                p[0] = keyed && p[1] == back[0] >> 8 && p[2] == back[1] >> 8 && p[3] == back[2] >> 8 ? 0 : 255;
                if (keyed && !p[0]) p[1] = p[2] = p[3] = 0;
            }
            out->alpha = keyed;
        } else {
            err = memFullErr;
        }
        qt_port_restore(&saved);
        SAY("_DisposeGWorld", port);
#undef SAY
    }
    gfree(text);
    gfree(block);
    return err;
}

static int32_t text(struct qt_media *md, int16_t selector, const uint32_t *a, unsigned words, int *handled)
{
    *handled = 1;
    switch (selector) {
    case 0x0101:
        if (!md || words < 2) return paramErr;
        {
            struct qt_handler_state *s = state_of(md);
            forget_reader(s);
            s->text_proc = a[0];
            s->text_refcon = a[1];
            s->text_shown = -1;
            if (a[0]) {
                pthread_mutex_lock(&lock);
                s->next = readers;
                readers = s;
                pthread_mutex_unlock(&lock);
            }
        }
        return noErr;
    case 0x0102: {
        if (!md || words < 16 || (!a[0] && a[1])) return paramErr;
        const struct text_look k = {(uint16_t)a[2], (uint16_t)a[3], (uint8_t)a[4], a[5], a[6], a[8], a[13], (int16_t)a[7], a[9], (int16_t)a[11], (int16_t)a[12]};
        return add_text(md, a[0] ? g2h(a[0]) : NULL, a[1], &k, a[14], a[15]);
    }
    case 0x0103: {
        if (!md || words < 11 || !a[0] || !gr32(a[0])) return paramErr;
        uint32_t te = gr32(a[0]), h = gr32(te + 62), length = gr16(te + 60);
        const struct text_look k = {gr16(te + 74), gr16(te + 80), gr8(te + 76), 0, a[1], a[3], a[8], (int16_t)a[2], a[4], (int16_t)a[6], (int16_t)a[7]};
        return add_text(md, h ? qt_handle_data(h) : NULL, h ? length : 0, &k, a[9], a[10]);
    }
    case 0x0104: {
        if (!md || words < 5) return paramErr;
        if (!md->ndescs) return invalidMedia;
        uint8_t bytes[40] = {0};
        uint32_t size = 2 + put_highlight(bytes + 2, (int16_t)a[0], (int16_t)a[1], a[2]);
        const struct qt_blob *last = &md->descs[md->ndescs - 1];
        uint32_t desc = qt_handle_from(last->bytes, last->size);
        int32_t err = add_sample(md, bytes, size, desc, a[3], a[4]);
        s32_handle_dispose(desc);
        return err;
    }
    case 0x0106:
        return noErr;
    case 0x0107: return paramErr;
    case 0x010a:
    case 0x010d: return md && words >= 4 ? text_property(md, a, selector == 0x010a) : paramErr;
    }
    *handled = 0;
    return badComponentSelector;
}

static void read_out(struct qt_handler_state *s)
{
    struct qt_media *md = s->media;
    struct qt_sample_place at;
    int64_t now = md->track && md->track->enabled ? media_now(md) : -1;
    if (now < 0 || !qt_media_place(md, now, &at)) {
        s->text_shown = -1;
        return;
    }
    if (s->text_shown == at.start) return;
    s->text_shown = at.start;
    uint8_t *bytes = malloc(at.size ? at.size : 1);
    if (!qt_media_read(md, at.dref, at.offset, bytes, at.size)) {
        uint32_t h = qt_handle_from(bytes, at.size), flag = gcalloc(1, 4);
        gw16(flag, 0);
        const uint32_t args[] = {h, md->track->movie->handle, flag, s->text_refcon};
        cpu_call(s->text_proc, args, 4);
        gfree(flag);
        s32_handle_dispose(h);
    }
    free(bytes);
}

void qt_handlers_task(struct qt_movie *m)
{
    uint32_t todo[32];
    int count = 0;
    pthread_mutex_lock(&lock);
    for (struct qt_handler_state *s = readers; s && count < 32; s = s->next) {
        struct qt_movie *of = s->media->track ? s->media->track->movie : NULL;
        if (of && of->active && (!m || of == m)) todo[count++] = s->media->handle;
    }
    pthread_mutex_unlock(&lock);
    for (int k = 0; k < count; ++k) {
        struct qt_media *md = qt_media_of(todo[k]);
        if (md && md->state && md->state->text_proc) read_out(md->state);
    }
}

static int32_t indexed_tune_player(struct qt_media *md, uint32_t index, uint32_t out)
{
    if (!out || index < 1 || index > (uint32_t)md->ndescs || md->descs[index - 1].size < 24) return paramErr;
    const struct qt_blob *desc = &md->descs[index - 1];
    struct qt_handler_state *s = state_of(md);
    uint32_t number;
    gw32(out, 0);
    if (!qt_tune_requests(desc->bytes + 20, (desc->size - 20) / 4, 0, &number)) return tuneParseOSErr;
    if (!s->tune_player) {
        s->tune_player = qt_open_default(QT_FOURCC('t', 'u', 'n', 'e'), 0);
        const uint32_t header = gmemdup(desc->bytes + 20, desc->size - 20), args[] = {header, desc->size - 20}, scale = (uint32_t)md->scale;
        qt_component_call(s->tune_player, kTuneSetTimeScale, &scale, 1);
        qt_component_call(s->tune_player, kTuneSetHeaderWithSize, args, 2);
        gfree(header);
    }
    gw32(out, s->tune_player);
    return noErr;
}

static const char *short_name(uint32_t type)
{
    static const struct {
        uint32_t type;
        const char *name;
    } names[] = {{QT_FOURCC('v', 'i', 'd', 'e'), "Video"},    {QT_FOURCC('s', 'o', 'u', 'n'), "Sound"},
                 {QT_FOURCC('t', 'e', 'x', 't'), "Text"},     {QT_FOURCC('s', 'p', 'r', 't'), "Sprite"},
                 {QT_FOURCC('t', 'm', 'c', 'd'), "Timecode"}, {QT_FOURCC('m', 'u', 's', 'i'), "Music"},
                 {QT_FOURCC('t', 'w', 'e', 'n'), "Tween"},    {QT_FOURCC('m', 'o', 'o', 'v'), "Movie"},
                 {QT_FOURCC('M', 'P', 'E', 'G'), "MPEG1 Muxed"}, {QT_FOURCC('g', 'n', 'r', 'c'), "Base"}};
    for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); ++k)
        if (names[k].type == type) return names[k].name;
    return qt_media_handler_name(type);
}

int32_t qt_media_handler_calls(struct qt_media *md, uint32_t type, int16_t selector, const uint32_t *a, unsigned words, int *handled)
{
    if (type == QT_FOURCC('t', 'm', 'c', 'd') || type == QT_FOURCC('t', 'e', 'x', 't')) {
        int32_t err = type == QT_FOURCC('t', 'm', 'c', 'd') ? timecode(md, selector, a, words, handled) : text(md, selector, a, words, handled);
        if (*handled) return err;
    }
    if (type == QT_FOURCC('m', 'u', 's', 'i') && selector == kMusicMediaGetIndexedTunePlayer && md && words >= 2) {
        *handled = 1;
        return indexed_tune_player(md, a[0], a[1]);
    }
    if (type == QT_FOURCC('s', 'p', 'r', 't') && selector > 0x0100 && selector < 0x0200 && md) {
        int32_t err = qt_sprite_media_calls(md, selector, a, words, handled);
        if (*handled) return err;
    }
    int video = type == QT_FOURCC('v', 'i', 'd', 'e'), sound = type == QT_FOURCC('s', 'o', 'u', 'n');
    struct qt_handler_state *s = md ? state_of(md) : NULL;
    *handled = 1;
    switch (selector) {
    case kMediaGetName: {
        const char *name = short_name(type);
        if (words < 1 || !a[0] || !name) break;
        gw8(a[0], (uint8_t)strlen(name));
        memcpy(g2h(a[0] + 1), name, strlen(name));
        if (words > 2 && a[2]) gw32(a[2], 0);
        return noErr;
    }
    case kMediaSetChunkManagementFlags:
        if (!s || words < 2) break;
        s->chunk_flags = (s->chunk_flags & ~a[1]) | (a[0] & a[1]);
        return noErr;
    case kMediaGetChunkManagementFlags:
        if (!s || !words) break;
        if (a[0]) gw32(a[0], s->chunk_flags);
        return noErr;
    case kMediaSetPurgeableChunkMemoryAllowance:
        if (!s || !words) break;
        s->chunk_room = a[0];
        return noErr;
    case kMediaGetPurgeableChunkMemoryAllowance:
        if (!s || !words) break;
        if (a[0]) gw32(a[0], s->chunk_room);
        return noErr;
    case kMediaSetScreenLock:
        if (!video) break;
        return noErr;
    case kMediaSetUserPreferredCodecs:
        if (!video || !s || !words) break;
        if (s->codecs) s32_handle_dispose(s->codecs);
        s->codecs = a[0] ? qt_handle_from(qt_handle_data(a[0]), s32_handle_size(a[0])) : 0;
        return noErr;
    case kMediaGetUserPreferredCodecs:
        if (!video || !s || !words) break;
        if (a[0]) gw32(a[0], s->codecs ? qt_handle_from(qt_handle_data(s->codecs), s32_handle_size(s->codecs)) : 0);
        return noErr;
    case 0x0105:
    case 0x0106:
        if (!video) break;
        return noErr;
    case 0x0110:
        if (!video) break;
        return -1;
    case kMediaEmptySampleCache:
        if (!video) break;
        return noErr;
    case kMediaCurrentMediaQueuedData:
    case 0x010e:
        if (!video) break;
        if (words && a[0]) gw32(a[0], 0);
        return noErr;
    case kMediaGetEffectiveSoundBalance:
        if (!sound || !s || !words) break;
        if (a[0]) gw16(a[0], (uint16_t)md->balance);
        return noErr;
    case kMediaGetEffectiveVolume:
        if (!sound || !md || !md->track || !md->track->movie || !words) break;
        if (a[0]) {
            int movie = qt_movie_volume(md->track->movie), track = md->track->volume;
            gw16(a[0], (uint16_t)(movie <= 0 || track <= 0 ? 0 : movie * track / 256));
        }
        return noErr;
    case kMediaSetSoundBassAndTreble:
        if (!sound || !s || words < 2) break;
        s->bass = (int16_t)a[0];
        s->treble = (int16_t)a[1];
        return noErr;
    case kMediaGetSoundBassAndTreble:
        if (!sound || !s || words < 2) break;
        if (a[0]) gw16(a[0], (uint16_t)s->bass);
        if (a[1]) gw16(a[1], (uint16_t)s->treble);
        return noErr;
    }
    *handled = 0;
    return badComponentSelector;
}
