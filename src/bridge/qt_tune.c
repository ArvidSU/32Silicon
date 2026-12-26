#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "qt_movie.h"
#include "qt_music.h"
#include "qt_rest.h"

enum {
    PARTS = 64,
    QUEUE = 8,
    SOUNDING = 128,
    MAX_WORDS = 1 << 22,
    kTuneStartNow = 1,
    kTuneDontClipNotes = 2,
    kTuneLoopUntil = 16,
    kTuneStopSustain = 2,
    kTuneStopReleaseChannels = 8,
    kTuneMixMute = 1,
    kTuneMixSolo = 2,
    STATUS_SIZE = 36,
    tunePlayerFull = (int32_t)(0x80000000u | (0xffff & -2086)),
};

struct part {
    int number, mine;
    uint32_t channel;
    int32_t volume, balance, flags, transpose, shift;
    uint8_t request[QT_REQUEST_SIZE];
};

struct tune {
    uint32_t guest, words, flags, callback, refcon;
    uint8_t *data;
    int32_t rate;
    uint32_t start, stop;
};

struct sounding {
    int part;
    int32_t pitch;
    int64_t off;
};

struct player {
    struct player *next;
    uint32_t timebase, allocator, last;
    int32_t scale, volume;
    int parts, count, has_header, busy, closed;
    struct part part[PARTS];
    struct tune queue[QUEUE];
    uint32_t at;
    int64_t when, began;
    int32_t before;
    struct sounding notes[SOUNDING];
    int sounding;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER, idle = PTHREAD_COND_INITIALIZER;
static pthread_t runner;
static struct player *players;
static int running;

int qt_tune_event(const uint8_t *at, uint32_t left, struct qt_tune_event *e)
{
    if (!left) return 0;
    uint32_t w = qt_be32(at), x = left > 1 ? qt_be32(at + 4) : 0;
    memset(e, 0, sizeof(*e));
    e->words = 1;
    if (w >> 31 == 0) {
        e->type = (int)(w >> 29);
        e->part = (int)(w >> 24 & 31);
        switch (e->type) {
        case kRestEvent: e->duration = (int32_t)(w & 0xffffff); break;
        case kNoteEvent:
            e->a = (int32_t)(w >> 18 & 63) + 32;
            e->b = (int32_t)(w >> 11 & 127);
            e->duration = (int32_t)(w & 2047);
            break;
        case kControlEvent:
            e->a = (int32_t)(w >> 16 & 255);
            e->b = (int16_t)w;
            break;
        default:
            e->a = (int32_t)(w >> 16 & 255);
            e->b = (int32_t)(w & 0xffff);
        }
        return 1;
    }
    e->type = (int)(w >> 28);
    e->part = (int)(w >> 16 & 0xfff);
    e->words = e->type >= 12 ? (int)(w & 0xffff) : 2;
    if (e->words < 2 || (uint32_t)e->words > left) return 0;
    if (e->type == kXNoteEvent) {
        e->a = (int32_t)(w & 0xffff);
        e->b = (int32_t)(x >> 22 & 127);
        e->duration = (int32_t)(x & 0x3fffff);
    } else if (e->type == kXControlEvent) {
        e->a = (int32_t)(x >> 16 & 0x3fff);
        e->b = (int32_t)(w << 16 | (x & 0xffff));
    } else if (e->type >= 12) {
        e->a = (int32_t)(qt_be32(at + 4 * (e->words - 1)) >> 16 & 0x3fff);
    }
    return 1;
}

static int is_end(const struct qt_tune_event *e) { return e->type == kMarkerEvent && e->a == kMarkerEnd && !e->b; }

static uint32_t tune_words(uint32_t guest)
{
    uint32_t n = 0;
    struct qt_tune_event e;
    while (n < MAX_WORDS && qt_tune_event(g2h(guest + 4 * n), MAX_WORDS - n, &e)) {
        n += (uint32_t)e.words;
        if (is_end(&e)) break;
    }
    return n;
}

const uint8_t *qt_tune_requests(const uint8_t *header, uint32_t words, int part, uint32_t *found)
{
    struct qt_tune_event e;
    const uint8_t *request = NULL;
    uint32_t count = 0;
    for (uint32_t n = 0; n < words && qt_tune_event(header + 4 * n, words - n, &e) && !is_end(&e); n += (uint32_t)e.words) {
        if (e.type != kGeneralEvent || e.a != kGeneralNoteRequest || (uint32_t)e.words * 4 < QT_REQUEST_SIZE + 8) continue;
        if (count++ != (uint32_t)part) continue;
        request = header + 4 * n + 4;
        *found = (uint32_t)e.part;
    }
    return request;
}

static struct part *part_of(struct player *p, int number)
{
    for (int k = 0; k < p->parts; ++k)
        if (p->part[k].number == number) return &p->part[k];
    return NULL;
}

static int silent(const struct player *p, const struct part *part)
{
    if (part->flags & kTuneMixMute) return 1;
    if (part->flags & kTuneMixSolo) return 0;
    for (int k = 0; k < p->parts; ++k)
        if (p->part[k].flags & kTuneMixSolo) return 1;
    return 0;
}

static void apply_volume(const struct player *p, const struct part *part)
{
    if (part->channel) qt_note_channel_volume(part->channel, (int32_t)((int64_t)p->volume * part->volume >> 16));
}

static void claim_channels(struct player *p)
{
    for (int k = 0; k < p->parts; ++k) {
        struct part *part = &p->part[k];
        if (part->channel) continue;
        part->channel = qt_note_channel_new((uint32_t)(uintptr_t)p, part->request);
        part->mine = 1;
        apply_volume(p, part);
    }
}

static void release_channels(struct player *p)
{
    for (int k = 0; k < p->parts; ++k) {
        if (p->part[k].mine && p->part[k].channel) qt_note_channel_free(p->part[k].channel);
        p->part[k].channel = 0;
        p->part[k].mine = 0;
    }
}

static void quiet(struct player *p, int64_t until)
{
    int kept = 0;
    for (int k = 0; k < p->sounding; ++k) {
        struct sounding n = p->notes[k];
        if (n.off > until) p->notes[kept++] = n;
        else if (n.part < p->parts && p->part[n.part].channel) qt_note_channel_play(p->part[n.part].channel, n.pitch, 0);
    }
    p->sounding = kept;
}

static void sound(struct player *p, const struct qt_tune_event *e, int64_t off)
{
    struct part *part = part_of(p, e->part);
    if (!part || !part->channel || silent(p, part) || p->sounding == SOUNDING) return;
    int32_t pitch = e->a + (e->a < 256 ? part->transpose >> 8 : part->transpose), velocity = e->b + (e->b ? part->shift : 0);
    velocity = velocity < 0 ? 0 : velocity > 127 ? 127 : velocity;
    qt_note_channel_play(part->channel, pitch, velocity);
    if (velocity) p->notes[p->sounding++] = (struct sounding){(int)(part - p->part), pitch, off};
}

static void control(struct player *p, const struct qt_tune_event *e)
{
    struct part *part = part_of(p, e->part);
    if (part && part->channel) qt_note_channel_control(part->channel, e->a, e->b);
}

static int64_t player_now(const struct player *p) { return qt_timebase_value(p->timebase, 1000000); }

static int64_t in_us(const struct player *p, const struct tune *t, int64_t ticks)
{
    return (int64_t)((double)ticks * 65536 * 1000000 / ((double)p->scale * t->rate));
}

static int32_t position(const struct player *p)
{
    const struct tune *t = &p->queue[0];
    if (!p->count || t->rate <= 0) return 0;
    double ticks = (double)(player_now(p) - p->began) * p->scale / 1000000 * t->rate / 65536;
    return ticks < 0 ? 0 : (int32_t)ticks;
}

static void begin(struct player *p, int64_t at)
{
    p->began = at;
    p->at = 0;
    p->when = 0;
}

static void drop_first(struct player *p)
{
    free(p->queue[0].data);
    memmove(p->queue, p->queue + 1, (size_t)--p->count * sizeof(p->queue[0]));
}

static void empty(struct player *p, int sustain)
{
    if (!sustain) quiet(p, INT64_MAX);
    while (p->count) drop_first(p);
}

/* Plays what is due; the first tune is over when it returns 1. */
static int advance(struct player *p, int64_t now, int64_t *next)
{
    struct tune *t = &p->queue[0];
    while (t->rate > 0) {
        struct qt_tune_event e;
        if (p->when > t->stop) p->when = t->stop;
        int more = p->when < t->stop && qt_tune_event(t->data + 4 * p->at, t->words - p->at, &e) && !is_end(&e);
        int64_t due = p->began + in_us(p, t, p->when > t->start ? p->when - t->start : 0);
        if (due > now) {
            *next = due < *next ? due : *next;
            return 0;
        }
        if (!more) return 1;
        p->at += (uint32_t)e.words;
        if (e.type == kRestEvent) p->when += e.duration;
        else if (e.type == kControlEvent || e.type == kXControlEvent) control(p, &e);
        else if ((e.type == kNoteEvent || e.type == kXNoteEvent) && p->when >= t->start) sound(p, &e, due + in_us(p, t, e.duration));
    }
    return 0;
}

static void fill_status(const struct player *p, uint8_t out[STATUS_SIZE])
{
    uint32_t words[STATUS_SIZE / 4] = {0}, left = 0;
    for (int k = 0; k < p->count; ++k) left += p->queue[k].stop - p->queue[k].start;
    words[0] = p->count ? p->queue[0].guest : p->last;
    words[1] = p->count ? words[0] + 4 * p->at : 0;
    words[2] = (uint32_t)(p->before + position(p));
    words[3] = (uint32_t)p->count | (uint32_t)(QUEUE - p->count) << 16;
    words[4] = left;
    memcpy(out, words, STATUS_SIZE);
}

static void finish_first(struct player *p, int64_t now)
{
    const struct tune t = p->queue[0];
    int64_t length = p->when > t.start ? p->when - t.start : 0, end = p->began + in_us(p, &t, length);
    p->last = t.guest;
    if (!(t.flags & kTuneDontClipNotes)) quiet(p, INT64_MAX);
    if (now - end > 100000) end = now;
    if (t.flags & kTuneLoopUntil && p->count == 1 && length) {
        begin(p, end);
        return;
    }
    p->before += (int32_t)length;
    uint8_t status[STATUS_SIZE];
    drop_first(p);
    begin(p, end);
    if (!t.callback) return;
    fill_status(p, status);
    memcpy(status, &t.guest, 4);
    /* The tune that ended is out of the count but still takes a place. */
    status[14] = (uint8_t)(QUEUE - 1 - p->count);
    p->busy = 1;
    pthread_mutex_unlock(&lock);
    uint32_t copy = gmemdup(status, STATUS_SIZE);
    const uint32_t args[] = {copy, t.refcon};
    cpu_call(t.callback, args, 2);
    gfree(copy);
    pthread_mutex_lock(&lock);
    p->busy = 0;
    pthread_cond_broadcast(&idle);
    if (p->closed) free(p);
}

static void *run(void *unused)
{
    (void)unused;
    pthread_setname_np("QuickTime tunes");
    gthread_attach();
    pthread_mutex_lock(&lock);
    for (;;) {
        int64_t wait = INT64_MAX;
        int finished = 0;
        for (struct player *p = players; p && !finished; p = p->next) {
            if (!p->count && !p->sounding) continue;
            int64_t now = player_now(p), next = now + 50000;
            quiet(p, now);
            for (int k = 0; k < p->sounding; ++k)
                if (p->notes[k].off < next) next = p->notes[k].off;
            if (p->count && advance(p, now, &next)) {
                finished = 1;
                finish_first(p, now);
                break;
            }
            if (next - now < wait) wait = next - now;
        }
        if (finished) continue;
        if (wait == INT64_MAX) {
            pthread_cond_wait(&changed, &lock);
        } else {
            if (wait < 500) wait = 500;
            struct timespec ts = {wait / 1000000, wait % 1000000 * 1000};
            pthread_cond_timedwait_relative_np(&changed, &lock, &ts);
        }
    }
    return NULL;
}

static int32_t queue_tune(struct player *p, const uint32_t *a)
{
    if (!p->has_header || (p->count == QUEUE && !(a[4] & kTuneStartNow))) return tunePlayerFull;
    if (!a[0]) return paramErr;
    if (a[4] & kTuneStartNow) empty(p, 0);
    struct tune t = {.guest = a[0], .words = tune_words(a[0]), .rate = (int32_t)a[1], .start = a[2], .stop = a[3], .flags = a[4], .callback = a[5], .refcon = a[6]};
    t.data = malloc((size_t)t.words * 4 + 4);
    memcpy(t.data, g2h(a[0]), (size_t)t.words * 4);
    claim_channels(p);
    if (!p->count) {
        p->before = 0;
        begin(p, player_now(p));
    }
    p->queue[p->count++] = t;
    if (!running && !pthread_create(&runner, NULL, run, NULL)) {
        pthread_detach(runner);
        running = 1;
    }
    pthread_cond_signal(&changed);
    return noErr;
}

static void play_instant(struct player *p, uint32_t tune, uint32_t position)
{
    uint32_t words = tune ? tune_words(tune) : 0;
    int64_t when = 0;
    struct qt_tune_event e;
    quiet(p, INT64_MAX);
    claim_channels(p);
    for (uint32_t n = 0; n < words && when <= position && qt_tune_event(g2h(tune + 4 * n), words - n, &e) && !is_end(&e); n += (uint32_t)e.words) {
        if (e.type == kRestEvent) when += e.duration;
        else if (e.type == kControlEvent || e.type == kXControlEvent) control(p, &e);
        else if ((e.type == kNoteEvent || e.type == kXNoteEvent) && when + e.duration > position) sound(p, &e, INT64_MAX - 1);
    }
}

static int32_t set_header(struct player *p, uint32_t header, uint32_t words)
{
    release_channels(p);
    p->parts = 0;
    p->sounding = 0;
    p->has_header = header != 0;
    if (!header) return noErr;
    const uint8_t *at = g2h(header), *request;
    uint32_t number = 0;
    while (p->parts < PARTS && (request = qt_tune_requests(at, words, p->parts, &number))) {
        struct part *part = &p->part[p->parts++];
        *part = (struct part){.number = (int)number, .volume = 65536};
        memcpy(part->request, request, QT_REQUEST_SIZE);
    }
    claim_channels(p);
    return noErr;
}

static int32_t call(struct player *p, int16_t selector, const uint32_t *a)
{
    struct part *part = a[0] >= 1 && a[0] <= (uint32_t)p->parts ? &p->part[a[0] - 1] : NULL;
    switch (selector) {
    case 0x0004: return set_header(p, a[0], a[0] ? tune_words(a[0]) : 0);
    case 0x001c: return set_header(p, a[0], a[1] / 4);
    case 0x0005:
        if (!a[0]) return paramErr;
        gw32(a[0], p->timebase);
        return noErr;
    case 0x0006:
        if ((int32_t)a[0] <= 0) return paramErr;
        p->scale = (int32_t)a[0];
        return noErr;
    case 0x0007:
        if (!a[0]) return paramErr;
        gw32(a[0], (uint32_t)p->scale);
        return noErr;
    case 0x0008:
        if (a[1]) gw32(a[1], part ? part->channel : 0);
        return p->parts;
    case 0x000a: return queue_tune(p, a);
    case 0x000b: play_instant(p, a[0], a[1]); return noErr;
    case 0x000c: {
        uint8_t status[STATUS_SIZE];
        if (!a[0]) return paramErr;
        fill_status(p, status);
        memcpy(g2h(a[0]), status, STATUS_SIZE);
        return noErr;
    }
    case 0x000d:
        if (p->count) p->last = p->queue[0].guest;
        p->before = 0;
        empty(p, (a[0] & kTuneStopSustain) != 0);
        return noErr;
    case 0x0010:
        p->volume = (int32_t)a[0];
        for (int k = 0; k < p->parts; ++k) apply_volume(p, &p->part[k]);
        return noErr;
    case 0x0011: return p->volume;
    case 0x0012: claim_channels(p); return noErr;
    case 0x0013:
    case 0x0018:
    case 0x0019:
    case 0x001a:
    case 0x001b: return noErr;
    case 0x0014:
        release_channels(p);
        p->parts = 0;
        p->sounding = 0;
        for (uint32_t k = 0; a[1] && k < a[0] && k < PARTS; ++k)
            p->part[p->parts++] = (struct part){.number = (int)k, .volume = 65536, .channel = gr32(a[1] + 4 * k)};
        p->has_header = p->parts > 0;
        return noErr;
    case 0x0015: {
        struct part *moved = part_of(p, (int)a[0]);
        if (!moved) return noErr;
        moved->transpose = (int32_t)a[1];
        moved->shift = (int32_t)a[2];
        return noErr;
    }
    case 0x0017: return p->has_header ? (int32_t)p->allocator : 0;
    case 0x001d:
        if (!part) return paramErr;
        part->volume = (int32_t)a[1];
        part->balance = (int32_t)a[2];
        part->flags = (int32_t)a[3];
        apply_volume(p, part);
        return noErr;
    case 0x001e:
        if (!part) return paramErr;
        if (a[1]) gw32(a[1], (uint32_t)part->volume);
        if (a[2]) gw32(a[2], (uint32_t)part->balance);
        if (a[3]) gw32(a[3], (uint32_t)part->flags);
        return noErr;
    }
    return badComponentSelector;
}

static struct player *open_player(void)
{
    struct player *p = calloc(1, sizeof(*p));
    p->timebase = qt_new_timebase();
    qt_timebase_set_rate(p->timebase, 65536);
    p->allocator = qt_open_default(QT_FOURCC('n', 'o', 't', 'a'), 0);
    p->scale = 600;
    p->volume = 65536;
    pthread_mutex_lock(&lock);
    p->next = players;
    players = p;
    pthread_mutex_unlock(&lock);
    return p;
}

static void close_player(struct player *p)
{
    pthread_mutex_lock(&lock);
    while (p->busy && !pthread_equal(runner, pthread_self())) pthread_cond_wait(&idle, &lock);
    for (struct player **at = &players; *at; at = &(*at)->next) {
        if (*at != p) continue;
        *at = p->next;
        break;
    }
    empty(p, 0);
    release_channels(p);
    int later = p->closed = p->busy;
    uint32_t allocator = p->allocator, timebase = p->timebase;
    pthread_mutex_unlock(&lock);
    qt_close_component(allocator);
    qt_dispose_timebase(timebase);
    if (!later) free(p);
}

static int32_t tune_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    uint32_t a[8] = {0};
    for (unsigned k = 0; k < words && k < 8; ++k) a[k] = args[k];
    switch (selector) {
    case kComponentOpenSelect: self->state = open_player(); return noErr;
    case kComponentCloseSelect:
        if (self->state) close_player(self->state);
        self->state = NULL;
        return noErr;
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00020000;
    case kComponentCanDoSelect: return (int16_t)a[0] < 0 || ((int16_t)a[0] >= 0x0004 && (int16_t)a[0] <= 0x001e);
    }
    if (!self->state) return paramErr;
    pthread_mutex_lock(&lock);
    int32_t err = call(self->state, selector, a);
    pthread_mutex_unlock(&lock);
    return err;
}

void qt_tune_init(void)
{
    qt_register_builtin(QT_FOURCC('t', 'u', 'n', 'e'), 0, QT_FOURCC('a', 'p', 'p', 'l'), 0, "Tune Player", "Plays tunes", tune_component);
}
