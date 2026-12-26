#include "qt_internal.h"

void qt_task_sooner(void);

#include <pthread.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

enum {
    TIMEBASE_MAGIC = 0x71747462,
    CALLBACK_MAGIC = 0x71746362,
    loopTimeBase = 1,
    palindromeLoopTimeBase = 2,
    triggerTimeFwd = 0x0001,
    triggerTimeBwd = 0x0002,
    triggerRateLT = 0x0004,
    triggerRateGT = 0x0008,
    triggerRateEqual = 0x0010,
    triggerRateNotEqual = 0x001c,
    triggerAtStart = 0x0001,
    triggerAtStop = 0x0002,
    timeBaseBeforeStartTime = 1,
    timeBaseAfterStopTime = 2,
    callBackAtTime = 1,
    callBackAtRate = 2,
    callBackAtTimeJump = 3,
    callBackAtExtremes = 4,
    callBackAtTimeBaseDisposed = 5,
    callBackAtInterrupt = 0x8000,
    CALLBACK_KIND = 0x3fff,
    kClockGetTimeSelect = 0x0001,
    kClockNewCallBackSelect = 0x0002,
    kClockDisposeCallBackSelect = 0x0003,
    kClockCallMeWhenSelect = 0x0004,
    kClockCancelCallBackSelect = 0x0005,
    kClockRateChangedSelect = 0x0006,
    kClockTimeChangedSelect = 0x0007,
    kClockSetTimeBaseSelect = 0x0008,
    kClockStartStopChangedSelect = 0x0009,
    kClockGetRateSelect = 0x000a,
    kClockGetTimesForRateChangeSelect = 0x000b,
    kClockGetRateChangeConstraintsSelect = 0x000c,
    kClockRateIsLinear = 1,
};

struct callback;

struct timebase {
    uint32_t magic;
    uint32_t handle;
    int32_t scale;
    int64_t value;
    int32_t value_scale;
    int64_t anchor_us;
    int32_t rate;
    uint32_t flags;
    int has_start, has_stop;
    int64_t start, stop;
    int32_t start_scale, stop_scale;
    uint32_t master_clock;
    int owns_clock;
    struct timebase *master;
    struct callback *callbacks;
    struct timebase *offset_master;
    int64_t offset;
    int32_t offset_scale;
    uint64_t thread;
    struct timebase *next;
};

struct callback {
    uint32_t magic;
    uint32_t handle;
    struct timebase *base;
    int16_t type;
    int armed;
    int pending;
    uint32_t proc;
    uint32_t refcon;
    int32_t param1, param2, param3;
    uint32_t pass;
    int fired_by_caller;
    struct callback *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static struct timebase *bases;
static int interrupts_running;
static uint32_t micro_clock;

uint64_t qt_microseconds(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000; }

int64_t qt_rescale(int64_t value, int32_t from, int32_t to)
{
    if (from == to || from <= 0 || to <= 0) return value;
    __int128 v = (__int128)value * to;
    __int128 half = from / 2;
    return (int64_t)(v >= 0 ? (v + half) / from : -((-v + half) / from));
}

static int64_t in_scale(int64_t value, int32_t from, int32_t to)
{
    return from == to || from <= 0 || to <= 0 ? value : (int64_t)((__int128)value * to / from);
}

static int64_t converted(int64_t value, int32_t from, int32_t to)
{
    int64_t v = in_scale(value, from, to);
    if (from == to || from <= 0 || to <= 0) return v;
    if (to > from) return v + ((__int128)value * to % from != 0);
    return value < 0 && !v ? -1 : v;
}

static int64_t floor_div(__int128 a, int64_t b)
{
    __int128 q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return (int64_t)q;
}

static struct timebase *base_of(uint32_t handle)
{
    struct timebase *t = handle ? handle_host(handle) : NULL;
    return t && t->magic == TIMEBASE_MAGIC ? t : NULL;
}

static struct callback *callback_of(uint32_t handle)
{
    struct callback *cb = handle ? handle_host(handle) : NULL;
    return cb && cb->magic == CALLBACK_MAGIC ? cb : NULL;
}

static int64_t read_time_record(uint32_t tr, int32_t *scale)
{
    *scale = (int32_t)gr32(tr + 8);
    return (int64_t)gr64(tr);
}

static void write_time_record(uint32_t tr, int64_t value, int32_t scale, uint32_t base)
{
    if (!tr) return;
    gw64(tr, (uint64_t)value);
    gw32(tr + 8, (uint32_t)scale);
    gw32(tr + 12, base);
}

static int64_t clock_us(struct timebase *t);

static int64_t raw_value_at(struct timebase *t, int32_t scale, int64_t now)
{
    int64_t base = in_scale(t->value, t->value_scale, scale);
    if (!t->rate) return base;
    return base + floor_div((__int128)(now - t->anchor_us) * t->rate * scale, (int64_t)65536 * 1000000);
}

static int64_t raw_value(struct timebase *t, int32_t scale) { return raw_value_at(t, scale, clock_us(t)); }

static int64_t pin(struct timebase *t, int64_t v, int32_t scale, int *status)
{
    int64_t start = t->has_start ? in_scale(t->start, t->start_scale, scale) : INT64_MIN;
    int64_t stop = t->has_stop ? in_scale(t->stop, t->stop_scale, scale) : INT64_MAX;
    if (status) *status = 0;
    if ((t->flags & (loopTimeBase | palindromeLoopTimeBase)) && t->has_start && t->has_stop && stop > start) {
        int64_t span = stop - start;
        int64_t offset = v - start;
        if (t->flags & palindromeLoopTimeBase) {
            int64_t period = 2 * span;
            int64_t m = ((offset % period) + period) % period;
            return start + (m <= span ? m : period - m);
        }
        return start + ((offset % span) + span) % span;
    }
    if (v < start) {
        if (status) *status = timeBaseBeforeStartTime;
        return start;
    }
    if (v >= stop) {
        if (status) *status = timeBaseAfterStopTime;
        return stop;
    }
    return v;
}

static int64_t current(struct timebase *t, int32_t scale, int *status)
{
    if (scale <= 0) scale = t->scale;
    if (t->offset_master)
        return current(t->offset_master, scale, status) - in_scale(t->offset, t->offset_scale, scale);
    return pin(t, raw_value(t, scale), scale, status);
}

static int64_t clock_us(struct timebase *t)
{
    if (t->master) return current(t->master, 1000000, NULL);
    if (t->master_clock && t->master_clock != micro_clock && qt_instance_of(t->master_clock)) {
        uint32_t tr = gcalloc(1, 16);
        int64_t value = 0;
        int32_t scale = 0;
        if (!qt_component_call(t->master_clock, kClockGetTimeSelect, &tr, 1)) value = read_time_record(tr, &scale);
        gfree(tr);
        if (scale > 0) return qt_rescale(value, scale, 1000000);
    }
    return (int64_t)qt_microseconds();
}

static int32_t fine_scale(const struct timebase *t) { return t->scale > 1000000 ? t->scale : 1000000; }

static int loops(const struct timebase *t)
{
    return (t->flags & (loopTimeBase | palindromeLoopTimeBase)) && t->has_start && t->has_stop &&
           in_scale(t->stop, t->stop_scale, 1000000) > in_scale(t->start, t->start_scale, 1000000);
}

static int has_passed(const struct timebase *t, const struct callback *cb, int64_t raw, int32_t scale)
{
    int64_t start = in_scale(t->start, t->start_scale, scale), stop = in_scale(t->stop, t->stop_scale, scale);
    switch (cb->type & CALLBACK_KIND) {
    case callBackAtTime: {
        int64_t target = qt_rescale(cb->param2, cb->param3, scale);
        if (loops(t) && (target < start || target > stop)) return 0;
        return ((cb->param1 & triggerTimeFwd) && t->rate > 0 && raw >= target) ||
               ((cb->param1 & triggerTimeBwd) && t->rate < 0 && raw <= target);
    }
    case callBackAtExtremes:
        return ((cb->param1 & triggerAtStop) && t->has_stop && t->rate > 0 && raw >= stop) ||
               ((cb->param1 & triggerAtStart) && t->has_start && t->rate < 0 && raw <= start);
    }
    return 0;
}

static void settle(struct timebase *t)
{
    if (!t->rate || t->offset_master) return;
    int32_t scale = fine_scale(t);
    int64_t now = clock_us(t), raw = raw_value_at(t, scale, now);
    for (struct callback *cb = t->callbacks; cb; cb = cb->next)
        if (cb->armed && !cb->pending) cb->pending = has_passed(t, cb, raw, scale);
    if (!loops(t)) return;
    int64_t start = in_scale(t->start, t->start_scale, scale), stop = in_scale(t->stop, t->stop_scale, scale);
    if (raw >= start && raw <= stop) return;
    int64_t span = stop - start, period = 2 * span;
    int turned = (t->flags & palindromeLoopTimeBase) && ((raw - start) % period + period) % period > span;
    t->value = pin(t, raw, scale, NULL);
    t->value_scale = scale;
    t->anchor_us = now;
    if (turned) t->rate = -t->rate;
}

static void reanchor(struct timebase *t)
{
    settle(t);
    int64_t now = clock_us(t);
    if (t->rate) {
        int32_t scale = fine_scale(t);
        t->value = pin(t, raw_value_at(t, scale, now), scale, NULL);
        t->value_scale = scale;
    }
    t->anchor_us = now;
}

static void set_pending(struct callback *cb)
{
    cb->pending = 1;
    cb->fired_by_caller = gthread_current() != NULL;
}

static void mark(struct timebase *t, int16_t type)
{
    for (struct callback *cb = t->callbacks; cb; cb = cb->next) {
        if (cb->armed && (cb->type & CALLBACK_KIND) == type) set_pending(cb);
    }
}

static void rate_changed(struct timebase *t)
{
    for (struct callback *cb = t->callbacks; cb; cb = cb->next) {
        if (!cb->armed || (cb->type & CALLBACK_KIND) != callBackAtRate) continue;
        int32_t target = cb->param2, flags = cb->param1 & triggerRateNotEqual, rate = t->rate;
        if (!flags || (flags == triggerRateNotEqual
                           ? rate != target
                           : ((flags & triggerRateLT) && rate < target) || ((flags & triggerRateGT) && rate > target) ||
                                 ((flags & triggerRateEqual) && rate == target)))
            set_pending(cb);
    }
}

static int is_interrupt(const struct callback *cb) { return (cb->type & callBackAtInterrupt) != 0; }

static void call_proc(uint32_t proc, uint32_t handle, uint32_t refcon)
{
    if (!proc) return;
    uint32_t args[2] = {handle, refcon};
    cpu_call(proc, args, 2);
}

static uint32_t passes;

static int fire_next(struct timebase *only, int interrupt, uint32_t pass)
{
    struct callback *due = NULL;
    pthread_mutex_lock(&lock);
    for (struct timebase *t = only ? only : bases; t && !due; t = only ? NULL : t->next) {
        settle(t);
        for (struct callback *cb = t->callbacks; cb && !due; cb = cb->next) {
            if (cb->armed && cb->pending && is_interrupt(cb) == interrupt && cb->pass != pass &&
                (only || !interrupt || !cb->fired_by_caller))
                due = cb;
        }
    }
    uint32_t proc = 0, handle = 0, refcon = 0;
    if (due) {
        due->armed = due->pending = 0;
        due->pass = pass;
        proc = due->proc;
        handle = due->handle;
        refcon = due->refcon;
    }
    pthread_mutex_unlock(&lock);
    if (due) call_proc(proc, handle, refcon);
    return due != NULL;
}

static uint32_t next_pass(void)
{
    pthread_mutex_lock(&lock);
    uint32_t pass = ++passes ? passes : ++passes;
    pthread_mutex_unlock(&lock);
    return pass;
}

static void fire_interrupts(struct timebase *t)
{
    if (!interrupts_running) return;
    if (gthread_current()) {
        uint32_t pass = next_pass();
        while (base_of(t->handle) == t && fire_next(t, 1, pass)) {}
    }
    pthread_cond_signal(&changed);
}

uint64_t qt_this_thread(void)
{
    uint64_t id = 0;
    pthread_threadid_np(NULL, &id);
    return id;
}

int32_t qt_change_thread(uint64_t *thread, int attach)
{
    if (attach ? *thread != 0 : *thread != qt_this_thread()) return paramErr;
    *thread = attach ? qt_this_thread() : 0;
    return noErr;
}

void qt_tell_thread(uint64_t thread, uint32_t here, uint32_t anywhere)
{
    if (here) gw8(here, thread == qt_this_thread());
    if (anywhere) gw8(anywhere, thread != 0);
}

uint32_t qt_new_timebase(void)
{
    struct timebase *t = calloc(1, sizeof(*t));
    t->magic = TIMEBASE_MAGIC;
    t->scale = 600;
    t->value_scale = 600;
    t->master_clock = micro_clock;
    t->anchor_us = (int64_t)qt_microseconds();
    t->thread = qt_this_thread();
    t->handle = handle_for_opaque(t);
    pthread_mutex_lock(&lock);
    t->next = bases;
    bases = t;
    pthread_mutex_unlock(&lock);
    return t->handle;
}

static void fire(struct callback *cb)
{
    cb->armed = 0;
    cb->pending = 0;
    call_proc(cb->proc, cb->handle, cb->refcon);
}

void qt_dispose_timebase(uint32_t handle)
{
    struct timebase *t = base_of(handle);
    if (!t) return;
    for (struct callback *cb = t->callbacks; cb; cb = cb->next) {
        if (cb->armed && (cb->type & CALLBACK_KIND) == callBackAtTimeBaseDisposed) fire(cb);
    }
    pthread_mutex_lock(&lock);
    for (struct timebase **p = &bases; *p; p = &(*p)->next) {
        if (*p == t) {
            *p = t->next;
            break;
        }
    }
    for (struct timebase *s = bases; s; s = s->next) {
        if (s->master == t) s->master = NULL;
        if (s->offset_master == t) s->offset_master = NULL;
    }
    pthread_mutex_unlock(&lock);
    for (struct callback *cb = t->callbacks; cb; cb = cb->next) cb->base = NULL;
    if (t->owns_clock) qt_close_component(t->master_clock);
    handle_drop(t->handle);
    t->magic = 0;
    free(t);
}

int64_t qt_timebase_value(uint32_t handle, int32_t scale)
{
    struct timebase *t = base_of(handle);
    return t ? current(t, scale, NULL) : 0;
}

void qt_timebase_set_value(uint32_t handle, int64_t value, int32_t scale)
{
    struct timebase *t = base_of(handle);
    if (!t) return;
    pthread_mutex_lock(&lock);
    settle(t);
    t->value = value;
    t->value_scale = scale > 0 ? scale : t->scale;
    t->anchor_us = clock_us(t);
    mark(t, callBackAtTimeJump);
    pthread_mutex_unlock(&lock);
    fire_interrupts(t);
}

int32_t qt_timebase_rate(uint32_t handle)
{
    struct timebase *t = base_of(handle);
    while (t && t->offset_master) t = t->offset_master;
    if (!t) return 0;
    pthread_mutex_lock(&lock);
    settle(t);
    int32_t rate = t->rate;
    pthread_mutex_unlock(&lock);
    return rate;
}

void qt_timebase_set_rate(uint32_t handle, int32_t rate)
{
    struct timebase *t = base_of(handle);
    if (!t) return;
    pthread_mutex_lock(&lock);
    settle(t);
    if (t->rate != rate) {
        reanchor(t);
        t->rate = rate;
        rate_changed(t);
    }
    pthread_mutex_unlock(&lock);
    fire_interrupts(t);
}

void qt_timebase_set_bounds(uint32_t handle, int64_t start, int64_t stop, int32_t scale)
{
    struct timebase *t = base_of(handle);
    if (!t) return;
    pthread_mutex_lock(&lock);
    reanchor(t);
    t->has_start = t->has_stop = 1;
    t->start = start;
    t->stop = stop;
    t->start_scale = t->stop_scale = scale;
    t->scale = scale;
    pthread_mutex_unlock(&lock);
    pthread_cond_signal(&changed);
}

void qt_timebase_task(void)
{
    uint32_t pass = next_pass();
    while (fire_next(NULL, 0, pass)) {}
}

BRIDGE(b_NewTimeBase)
{
    qt_set_error(noErr);
    R32(c, qt_new_timebase());
}

BRIDGE(b_DisposeTimeBase)
{
    qt_dispose_timebase(A(c, 0));
    qt_set_error(noErr);
}

BRIDGE(b_GetTimeBaseTime)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) {
        qt_set_error(paramErr);
        R32(c, 0);
        return;
    }
    int32_t scale = (int32_t)A(c, 1) > 0 ? (int32_t)A(c, 1) : t->scale;
    int64_t v = current(t, scale, NULL);
    write_time_record(A(c, 2), v, scale, A(c, 0));
    qt_set_error(noErr);
    R32(c, (uint32_t)v);
}

BRIDGE(b_SetTimeBaseTime)
{
    if (!A(c, 1)) return;
    int32_t scale;
    int64_t value = read_time_record(A(c, 1), &scale);
    qt_timebase_set_value(A(c, 0), value, scale);
    qt_set_error(base_of(A(c, 0)) ? noErr : paramErr);
}

BRIDGE(b_SetTimeBaseValue)
{
    qt_timebase_set_value(A(c, 0), (int32_t)A(c, 1), (int32_t)A(c, 2));
    qt_set_error(base_of(A(c, 0)) ? noErr : paramErr);
}

BRIDGE(b_GetTimeBaseRate) { R32(c, (uint32_t)qt_timebase_rate(A(c, 0))); }

BRIDGE(b_SetTimeBaseRate)
{
    qt_timebase_set_rate(A(c, 0), (int32_t)A(c, 1));
    qt_set_error(base_of(A(c, 0)) ? noErr : paramErr);
}

static void get_bound(struct gcall *c, int stop)
{
    struct timebase *t = base_of(A(c, 0));
    int32_t scale = (int32_t)A(c, 1);
    int64_t v = 0;
    if (t) {
        if (scale <= 0) scale = t->scale;
        if (stop ? t->has_stop : t->has_start)
            v = in_scale(stop ? t->stop : t->start, stop ? t->stop_scale : t->start_scale, scale);
    }
    write_time_record(A(c, 2), v, scale, A(c, 0));
    qt_set_error(t ? noErr : paramErr);
    R32(c, (uint32_t)v);
}

static void set_bound(struct gcall *c, int stop)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t || !A(c, 1)) return;
    pthread_mutex_lock(&lock);
    reanchor(t);
    int32_t scale;
    int64_t v = read_time_record(A(c, 1), &scale);
    if (scale <= 0) scale = t->scale;
    if (stop) {
        t->has_stop = 1;
        t->stop = v;
        t->stop_scale = scale;
    } else {
        t->has_start = 1;
        t->start = v;
        t->start_scale = scale;
    }
    pthread_mutex_unlock(&lock);
    pthread_cond_signal(&changed);
    qt_set_error(noErr);
}

BRIDGE(b_GetTimeBaseStartTime) { get_bound(c, 0); }
BRIDGE(b_GetTimeBaseStopTime) { get_bound(c, 1); }
BRIDGE(b_SetTimeBaseStartTime) { set_bound(c, 0); }
BRIDGE(b_SetTimeBaseStopTime) { set_bound(c, 1); }

BRIDGE(b_GetTimeBaseFlags)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, t ? t->flags : 0);
}

BRIDGE(b_SetTimeBaseFlags)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) return;
    pthread_mutex_lock(&lock);
    reanchor(t);
    t->flags = A(c, 1);
    pthread_mutex_unlock(&lock);
    pthread_cond_signal(&changed);
    qt_set_error(noErr);
}

BRIDGE(b_SetTimeBaseMasterClock)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) return;
    reanchor(t);
    uint32_t clock = A(c, 1);
    if (t->owns_clock) qt_close_component(t->master_clock);
    t->owns_clock = 0;
    t->master = NULL;
    if (clock && !qt_instance_of(clock)) {
        uint32_t instance = 0;
        if (!qt_open_component(clock, &instance)) {
            clock = instance;
            t->owns_clock = 1;
        } else {
            clock = micro_clock;
        }
    }
    t->master_clock = clock ? clock : micro_clock;
    t->anchor_us = clock_us(t);
    qt_set_error(noErr);
}

BRIDGE(b_GetTimeBaseMasterClock)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, t && !t->master ? t->master_clock : 0);
}

BRIDGE(b_SetTimeBaseMasterTimeBase)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) return;
    reanchor(t);
    struct timebase *m = base_of(A(c, 1));
    t->master = m != t ? m : NULL;
    t->anchor_us = clock_us(t);
    qt_set_error(noErr);
}

BRIDGE(b_GetTimeBaseMasterTimeBase)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, t && t->master ? t->master->handle : 0);
}

BRIDGE(b_SetTimeBaseZero)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t || !A(c, 1)) return;
    int32_t scale;
    int64_t zero = read_time_record(A(c, 1), &scale);
    pthread_mutex_lock(&lock);
    reanchor(t);
    int32_t fine = fine_scale(t);
    t->value = in_scale(t->value, t->value_scale, fine) - in_scale(zero, scale > 0 ? scale : t->scale, fine);
    t->value_scale = fine;
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_GetTimeBaseEffectiveRate)
{
    struct timebase *t = base_of(A(c, 0));
    int64_t rate = t ? t->rate : 0;
    for (struct timebase *m = t ? t->master : NULL; m; m = m->master) rate = rate * m->rate / 65536;
    R32(c, (uint32_t)(int32_t)rate);
}

BRIDGE(b_GetTimeBaseStatus)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) {
        R32(c, 0);
        return;
    }
    int status = 0;
    int32_t scale = fine_scale(t);
    int64_t raw = t->rate || t->value_scale == scale ? raw_value(t, scale) : converted(t->value, t->value_scale, scale);
    pin(t, raw, scale, &status);
    write_time_record(A(c, 1), raw, scale, A(c, 0));
    R32(c, (uint32_t)status);
}

uint32_t qt_wall_timebase(void)
{
    static uint32_t wall;
    pthread_mutex_lock(&lock);
    if (!wall) {
        wall = qt_new_timebase();
        qt_timebase_set_rate(wall, 0x10000);
    }
    pthread_mutex_unlock(&lock);
    return wall;
}

BRIDGE(b_QTGetWallClockTimeBase)
{
    if (A(c, 0)) gw32(A(c, 0), qt_wall_timebase());
    R32(c, noErr);
}

BRIDGE(b_SetTimeBaseOffsetTimeBase)
{
    struct timebase *master = base_of(A(c, 0)), *t = base_of(A(c, 1));
    if (!t || (A(c, 0) && !master) || master == t) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    if (master) t->offset_master = master;
    int32_t scale = 600;
    t->offset = A(c, 2) ? read_time_record(A(c, 2), &scale) : 0;
    t->offset_scale = scale > 0 ? scale : 600;
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_GetTimeBaseMasterOffsetTimeBase)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, t && t->offset_master ? t->offset_master->handle : 0);
}

static void clock_record(struct timebase *t, uint32_t out)
{
    while (t && t->offset_master) t = t->offset_master;
    write_time_record(out, t ? clock_us(t) : (int64_t)qt_microseconds(), 1000000, 0);
}

BRIDGE(b_GetTimeBaseRateChangeStatus)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) {
        if (A(c, 2)) gw32(A(c, 2), 0);
        if (A(c, 3)) gw32(A(c, 3), 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t scale = (int32_t)A(c, 1) > 0 ? (int32_t)A(c, 1) : t->scale;
    int status = 0;
    int64_t now = current(t, scale, &status);
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)qt_timebase_rate(t->handle));
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)status);
    write_time_record(A(c, 4), now, scale, t->handle);
    if (A(c, 5)) clock_record(t, A(c, 5));
    if (A(c, 6)) clock_record(t, A(c, 6));
    R32(c, noErr);
}

BRIDGE(b_ConvertTimeToClockTime)
{
    uint32_t tr = A(c, 0);
    if (!tr) return;
    struct timebase *t = base_of(gr32(tr + 12));
    int32_t rate = t ? qt_timebase_rate(t->handle) : 0;
    if (!t) return;
    int32_t scale;
    int64_t target = read_time_record(tr, &scale);
    if (scale <= 0) return;
    struct timebase *root = t;
    while (root->offset_master) root = root->offset_master;
    int64_t now = current(t, scale, NULL);
    double seconds = rate ? (double)(target - now) / scale * 65536.0 / rate : 0;
    int64_t clock = clock_us(root) + (int64_t)llround(seconds * 1000000.0);
    write_time_record(tr, clock, 1000000, 0);
}

BRIDGE(b_GetTimeBaseThreadAttachState)
{
    struct timebase *t = base_of(A(c, 0));
    qt_tell_thread(t ? t->thread : 0, A(c, 1), A(c, 2));
    R32(c, t ? noErr : (uint32_t)paramErr);
}

uint32_t qt_timebase_clock(uint32_t handle)
{
    struct timebase *t = base_of(handle);
    while (t && (t->offset_master || t->master)) t = t->offset_master ? t->offset_master : t->master;
    return t ? t->master_clock : 0;
}

static int64_t until_due_us(struct timebase *t, struct callback *cb)
{
    if (!cb->armed) return INT64_MAX;
    if (cb->pending) return 0;
    if (!t->rate) return INT64_MAX;
    int32_t scale = fine_scale(t);
    int64_t start = in_scale(t->start, t->start_scale, scale), stop = in_scale(t->stop, t->stop_scale, scale), target;
    int kind = cb->type & CALLBACK_KIND;
    if (kind == callBackAtTime && (cb->param1 & (t->rate > 0 ? triggerTimeFwd : triggerTimeBwd))) {
        target = qt_rescale(cb->param2, cb->param3, scale);
        if (loops(t) && (target < start || target > stop)) return INT64_MAX;
    } else if (kind == callBackAtExtremes && t->rate > 0 && (cb->param1 & triggerAtStop) && t->has_stop) {
        target = stop;
    } else if (kind == callBackAtExtremes && t->rate < 0 && (cb->param1 & triggerAtStart) && t->has_start) {
        target = start;
    } else {
        return INT64_MAX;
    }
    double wait = (double)(target - raw_value(t, scale)) / scale * 65536.0 / t->rate * 1000000.0;
    return wait <= 0 ? 0 : wait > 1e15 ? INT64_MAX : (int64_t)ceil(wait);
}

static int64_t next_due_us(int interrupt)
{
    int64_t best = INT64_MAX;
    for (struct timebase *t = bases; t; t = t->next) {
        if (!t->callbacks) continue;
        settle(t);
        for (struct callback *cb = t->callbacks; cb; cb = cb->next) {
            int64_t wait = is_interrupt(cb) == interrupt && !(interrupt && cb->fired_by_caller) ? until_due_us(t, cb) : INT64_MAX;
            if (wait < best) best = wait;
        }
    }
    return best;
}

int qt_callbacks_due(int64_t *us)
{
    pthread_mutex_lock(&lock);
    *us = next_due_us(0);
    pthread_mutex_unlock(&lock);
    return *us != INT64_MAX;
}

static void *interrupt_main(void *unused)
{
    (void)unused;
    pthread_setname_np("QuickTime callbacks");
    gthread_attach();
    for (;;) {
        pthread_mutex_lock(&lock);
        int64_t wait = next_due_us(1);
        if (wait == INT64_MAX) {
            pthread_cond_wait(&changed, &lock);
        } else if (wait > 0) {
            if (wait < 1000) wait = 1000;
            struct timespec ts = {wait / 1000000, wait % 1000000 * 1000};
            pthread_cond_timedwait_relative_np(&changed, &lock, &ts);
        }
        pthread_mutex_unlock(&lock);
        uint32_t pass = next_pass();
        int fired = 0;
        while (fire_next(NULL, 1, pass)) fired = 1;
        if (fired) usleep(1000);
    }
    return NULL;
}

static void start_interrupts(void)
{
    pthread_t thread;
    pthread_mutex_lock(&lock);
    if (!interrupts_running && !pthread_create(&thread, NULL, interrupt_main, NULL)) {
        pthread_detach(thread);
        interrupts_running = 1;
    }
    pthread_mutex_unlock(&lock);
}

static void convert_scale(uint32_t tr, int32_t scale)
{
    int32_t old;
    int64_t value = read_time_record(tr, &old);
    if (scale > 0 && old > 0) value = converted(value, old, scale);
    gw64(tr, (uint64_t)value);
    gw32(tr + 8, (uint32_t)scale);
}

BRIDGE(b_ConvertTimeScale)
{
    if (A(c, 0)) convert_scale(A(c, 0), (int32_t)A(c, 1));
}

static int driven_by(struct timebase *t, const struct timebase *master)
{
    while (t && t != master) t = t->master;
    return t != NULL;
}

static double rate_under(struct timebase *t, const struct timebase *master)
{
    double rate = 1;
    for (; t && t != master; t = t->master) rate *= t->rate / 65536.0;
    return rate;
}

BRIDGE(b_ConvertTime)
{
    uint32_t tr = A(c, 0);
    struct timebase *to = base_of(A(c, 1));
    if (!tr || !to) return;
    struct timebase *from = base_of(gr32(tr + 12));
    int32_t scale;
    int64_t value = read_time_record(tr, &scale);
    if (from && from != to && scale > 0) {
        int32_t fine = fine_scale(to);
        struct timebase *common = from;
        while (common && !driven_by(to, common)) common = common->master;
        double there = rate_under(from, common), here = rate_under(to, common);
        double delta = there ? (in_scale(value, scale, fine) - current(from, fine, NULL)) / there * here : 0;
        value = current(to, fine, NULL) + (int64_t)delta;
        scale = fine;
    }
    write_time_record(tr, value, scale, A(c, 1));
}

static void add_time(struct gcall *c, int sign)
{
    uint32_t dst = A(c, 0), src = A(c, 1);
    if (!dst || !src) return;
    int32_t dscale, sscale;
    int64_t d = read_time_record(dst, &dscale);
    int64_t s = read_time_record(src, &sscale);
    if (dscale <= 0) dscale = sscale;
    s = converted(s, sscale, dscale);
    gw64(dst, (uint64_t)(d + sign * s));
    gw32(dst + 8, (uint32_t)dscale);
}

BRIDGE(b_AddTime) { add_time(c, 1); }
BRIDGE(b_SubtractTime) { add_time(c, -1); }

BRIDGE(b_NewCallBack)
{
    struct timebase *t = base_of(A(c, 0));
    if (!t) {
        qt_set_error(paramErr);
        R32(c, 0);
        return;
    }
    int16_t type = (int16_t)A(c, 1);
    if ((type & CALLBACK_KIND) < callBackAtTime || (type & CALLBACK_KIND) > callBackAtTimeBaseDisposed) {
        qt_set_error(noErr);
        R32(c, 0);
        return;
    }
    struct callback *cb = calloc(1, sizeof(*cb));
    cb->magic = CALLBACK_MAGIC;
    cb->base = t;
    cb->type = type;
    cb->handle = handle_for_opaque(cb);
    pthread_mutex_lock(&lock);
    struct callback **at = &t->callbacks;
    while (*at) at = &(*at)->next;
    *at = cb;
    pthread_mutex_unlock(&lock);
    qt_set_error(noErr);
    R32(c, cb->handle);
}

static void unlink_callback(struct callback *cb)
{
    if (!cb->base) return;
    pthread_mutex_lock(&lock);
    for (struct callback **p = &cb->base->callbacks; *p; p = &(*p)->next) {
        if (*p == cb) {
            *p = cb->next;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    cb->base = NULL;
}

BRIDGE(b_DisposeCallBack)
{
    struct callback *cb = callback_of(A(c, 0));
    if (!cb) return;
    unlink_callback(cb);
    handle_drop(cb->handle);
    cb->magic = 0;
    free(cb);
}

BRIDGE(b_CallMeWhen)
{
    struct callback *cb = callback_of(A(c, 0));
    if (!cb || !cb->base || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (is_interrupt(cb)) start_interrupts();
    pthread_mutex_lock(&lock);
    if (cb->armed) {
        pthread_mutex_unlock(&lock);
        R32(c, (uint32_t)paramErr);
        return;
    }
    cb->proc = A(c, 1);
    cb->refcon = A(c, 2);
    cb->param1 = (int32_t)A(c, 3);
    cb->param2 = (int32_t)A(c, 4);
    cb->param3 = (int32_t)A(c, 5) > 0 ? (int32_t)A(c, 5) : cb->base->scale;
    cb->armed = 1;
    cb->pending = cb->fired_by_caller = 0;
    pthread_mutex_unlock(&lock);
    if (is_interrupt(cb)) pthread_cond_signal(&changed);
    else qt_task_sooner();
    qt_set_error(noErr);
    R32(c, noErr);
}

BRIDGE(b_CancelCallBack)
{
    struct callback *cb = callback_of(A(c, 0));
    if (!cb) return;
    pthread_mutex_lock(&lock);
    cb->armed = cb->pending = 0;
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_GetCallBackType)
{
    struct callback *cb = callback_of(A(c, 0));
    R32(c, cb ? (uint32_t)(int32_t)cb->type : 0);
}

BRIDGE(b_GetCallBackTimeBase)
{
    struct callback *cb = callback_of(A(c, 0));
    R32(c, cb && cb->base ? cb->base->handle : 0);
}

static uint32_t first_armed(const struct callback *cb)
{
    while (cb && !cb->armed) cb = cb->next;
    return cb ? cb->handle : 0;
}

BRIDGE(b_GetFirstCallBack)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, first_armed(t ? t->callbacks : NULL));
}

BRIDGE(b_GetNextCallBack)
{
    struct callback *cb = callback_of(A(c, 0));
    R32(c, first_armed(cb ? cb->next : NULL));
}

BRIDGE(b_ExecuteCallBack)
{
    struct callback *cb = callback_of(A(c, 0));
    if (!cb || !cb->base || !cb->proc) return;
    pthread_mutex_lock(&lock);
    cb->armed = 1;
    set_pending(cb);
    pthread_mutex_unlock(&lock);
    if (is_interrupt(cb)) fire_interrupts(cb->base);
    else qt_task_sooner();
}

BRIDGE(b_CallBackNoErr) { R32(c, callback_of(A(c, 0)) ? noErr : (uint32_t)paramErr); }

static void change_thread(struct gcall *c, int attach)
{
    struct timebase *t = base_of(A(c, 0));
    R32(c, (uint32_t)(t ? qt_change_thread(&t->thread, attach) : paramErr));
}

BRIDGE(b_AttachTimeBaseToCurrentThread) { change_thread(c, 1); }
BRIDGE(b_DetachTimeBaseFromCurrentThread) { change_thread(c, 0); }

BRIDGE(b_InvokeQTCallBackUPP)
{
    uint32_t args[2] = {A(c, 0), A(c, 1)};
    if (A(c, 2)) cpu_call(A(c, 2), args, 2);
}

static int32_t clock_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    switch (selector) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
    case kComponentTargetSelect:
        return noErr;
    case kComponentVersionSelect:
        return 0x00010000;
    case kComponentCanDoSelect:
        if (!words) return 0;
        switch ((int16_t)args[0]) {
        case kComponentOpenSelect:
        case kComponentCloseSelect:
        case kComponentCanDoSelect:
        case kComponentVersionSelect:
        case kClockGetTimeSelect:
        case kClockGetRateChangeConstraintsSelect:
        case kClockGetTimesForRateChangeSelect:
        case kClockSetTimeBaseSelect:
        case kClockRateChangedSelect:
        case kClockTimeChangedSelect:
        case kClockStartStopChangedSelect:
            return 1;
        }
        return 0;
    case kClockGetTimeSelect: {
        if (!words || !args[0]) return paramErr;
        uint32_t desc[5];
        qt_instance_description(self, desc);
        uint32_t subtype = desc[1];
        uint64_t us = qt_microseconds();
        int64_t value = (int64_t)us;
        int32_t s = 1000000;
        if (subtype == QT_FOURCC('m', 'i', 'l', 'l')) {
            value = (int64_t)(us / 1000);
            s = 1000;
        } else if (subtype == QT_FOURCC('t', 'i', 'c', 'k')) {
            value = (int64_t)(us * 60 / 1000000);
            s = 60;
        } else if (subtype == QT_FOURCC('s', 'e', 'c', 'o')) {
            value = (int64_t)time(NULL) + 2082844800;
            s = 1;
        }
        write_time_record(args[0], value, s, 0);
        return noErr;
    }
    case kClockGetRateSelect:
        if (words && args[0]) gw32(args[0], 0xffffffff);
        return badComponentSelector;
    case kClockGetRateChangeConstraintsSelect:
        for (unsigned k = 0; k < words && k < 2; ++k) write_time_record(args[k], 0, 1000000, 0);
        return noErr;
    case kClockGetTimesForRateChangeSelect:
        if (words >= 5) {
            int64_t now = (int64_t)qt_microseconds();
            write_time_record(args[2], now, 1000000, 0);
            write_time_record(args[3], now, 1000000, 0);
            write_time_record(args[4], 0, 1000000, 0);
        }
        return noErr;
    case kClockSetTimeBaseSelect:
    case kClockRateChangedSelect:
    case kClockTimeChangedSelect:
    case kClockStartStopChangedSelect:
        return noErr;
    case kQTGetComponentPropertyInfoSelect:
    case kQTGetComponentPropertySelect:
    case kQTSetComponentPropertySelect:
        return kQTPropertyNotSupportedErr;
    }
    return badComponentSelector;
}

void qt_time_init(void)
{
    const uint32_t clok = QT_FOURCC('c', 'l', 'o', 'k'), appl = QT_FOURCC('a', 'p', 'p', 'l');
    uint32_t micro = qt_register_builtin(clok, QT_FOURCC('m', 'i', 'c', 'r'), appl, kClockRateIsLinear,
                                         "Microsecond Clock", "Microseconds since startup", clock_component);
    qt_register_builtin(clok, QT_FOURCC('m', 'i', 'l', 'l'), appl, kClockRateIsLinear, "Millisecond Clock",
                        "Milliseconds since startup", clock_component);
    qt_register_builtin(clok, QT_FOURCC('t', 'i', 'c', 'k'), appl, kClockRateIsLinear, "Tick Clock",
                        "Ticks since startup", clock_component);
    qt_register_builtin(clok, QT_FOURCC('s', 'e', 'c', 'o'), appl, kClockRateIsLinear, "Second Clock",
                        "Seconds since 1904", clock_component);
    qt_open_component(micro, &micro_clock);
}

static const struct bridge_def defs[] = {
    BFN("_NewTimeBase", b_NewTimeBase),
    BFN("_DisposeTimeBase", b_DisposeTimeBase),
    BFN("_GetTimeBaseTime", b_GetTimeBaseTime),
    BFN("_SetTimeBaseTime", b_SetTimeBaseTime),
    BFN("_SetTimeBaseValue", b_SetTimeBaseValue),
    BFN("_GetTimeBaseRate", b_GetTimeBaseRate),
    BFN("_SetTimeBaseRate", b_SetTimeBaseRate),
    BFN("_GetTimeBaseStartTime", b_GetTimeBaseStartTime),
    BFN("_GetTimeBaseStopTime", b_GetTimeBaseStopTime),
    BFN("_SetTimeBaseStartTime", b_SetTimeBaseStartTime),
    BFN("_SetTimeBaseStopTime", b_SetTimeBaseStopTime),
    BFN("_GetTimeBaseFlags", b_GetTimeBaseFlags),
    BFN("_SetTimeBaseFlags", b_SetTimeBaseFlags),
    BFN("_SetTimeBaseMasterClock", b_SetTimeBaseMasterClock),
    BFN("_GetTimeBaseMasterClock", b_GetTimeBaseMasterClock),
    BFN("_SetTimeBaseMasterTimeBase", b_SetTimeBaseMasterTimeBase),
    BFN("_GetTimeBaseMasterTimeBase", b_GetTimeBaseMasterTimeBase),
    BFN("_SetTimeBaseZero", b_SetTimeBaseZero),
    BFN("_GetTimeBaseEffectiveRate", b_GetTimeBaseEffectiveRate),
    BFN("_GetTimeBaseStatus", b_GetTimeBaseStatus),
    BFN("_QTGetWallClockTimeBase", b_QTGetWallClockTimeBase),
    BFN("_SetTimeBaseOffsetTimeBase", b_SetTimeBaseOffsetTimeBase),
    BFN("_GetTimeBaseMasterOffsetTimeBase", b_GetTimeBaseMasterOffsetTimeBase),
    BFN("_GetTimeBaseRateChangeStatus", b_GetTimeBaseRateChangeStatus),
    BFN("_ConvertTimeToClockTime", b_ConvertTimeToClockTime),
    BFN("_GetTimeBaseThreadAttachState", b_GetTimeBaseThreadAttachState),
    BFN("_AttachTimeBaseToCurrentThread", b_AttachTimeBaseToCurrentThread),
    BFN("_DetachTimeBaseFromCurrentThread", b_DetachTimeBaseFromCurrentThread),
    BFN("_ConvertTimeScale", b_ConvertTimeScale),
    BFN("_ConvertTime", b_ConvertTime),
    BFN("_AddTime", b_AddTime),
    BFN("_SubtractTime", b_SubtractTime),
    BFN("_NewCallBack", b_NewCallBack),
    BFN("_DisposeCallBack", b_DisposeCallBack),
    BFN("_CallMeWhen", b_CallMeWhen),
    BFN("_CancelCallBack", b_CancelCallBack),
    BFN("_GetCallBackType", b_GetCallBackType),
    BFN("_GetCallBackTimeBase", b_GetCallBackTimeBase),
    BFN("_GetFirstCallBack", b_GetFirstCallBack),
    BFN("_GetNextCallBack", b_GetNextCallBack),
    BFN("_ExecuteCallBack", b_ExecuteCallBack),
    BFN("_AddCallBackToTimeBase", b_CallBackNoErr),
    BFN("_RemoveCallBackFromTimeBase", b_CallBackNoErr),
    BFN("_InvokeQTCallBackUPP", b_InvokeQTCallBackUPP),
};

void qt_time_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
