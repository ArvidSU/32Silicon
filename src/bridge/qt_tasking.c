#include "qt_rest.h"

#include <pthread.h>
#include <stdlib.h>

enum { kClockGetRateChangeConstraintsSelect = 0x000c };

struct sooner {
    uint32_t proc, refcon;
    int32_t scale;
    struct sooner *next;
};

struct idle_manager {
    struct qt_object o;
    int64_t next_us;
    uint32_t parent;
    struct idle_manager *link;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct sooner *sooners;
static struct idle_manager *managers;
static int64_t announced_us = INT64_MAX;

static int64_t wall_us(void) { return qt_timebase_value(qt_wall_timebase(), 1000000); }

static int64_t until_next_task_us(void)
{
    int64_t best = INT64_MAX, us;
    if (qt_callbacks_due(&us) && us < best) best = us;
    if (qt_playback_next_us(&us) && us < best) best = us;
    int64_t now = wall_us();
    pthread_mutex_lock(&lock);
    for (struct idle_manager *im = managers; im; im = im->link) {
        if (im->parent || im->next_us == INT64_MAX) continue;
        int64_t wait = im->next_us - now;
        if (wait < best) best = wait;
    }
    pthread_mutex_unlock(&lock);
    return best < 0 ? 0 : best;
}

static int64_t next_deadline_us(int64_t *wait)
{
    *wait = until_next_task_us();
    return *wait == INT64_MAX ? INT64_MAX : wall_us() + *wait;
}

static int32_t in_scale(int64_t us, int32_t scale)
{
    int64_t v = us == INT64_MAX ? INT32_MAX : qt_rescale(us, 1000000, scale);
    return v > INT32_MAX ? INT32_MAX : (int32_t)v;
}

void qt_tasks_done(void)
{
    int64_t wait;
    announced_us = next_deadline_us(&wait);
}

void qt_task_sooner(void)
{
    if (!gthread_current()) return;
    int64_t us, deadline = next_deadline_us(&us);
    if (deadline >= announced_us) return;
    announced_us = deadline;
    pthread_mutex_lock(&lock);
    int n = 0;
    for (struct sooner *s = sooners; s; s = s->next) ++n;
    struct sooner *copy = calloc((size_t)n + 1, sizeof(*copy));
    n = 0;
    for (struct sooner *s = sooners; s; s = s->next) copy[n++] = *s;
    pthread_mutex_unlock(&lock);
    for (int k = 0; k < n; ++k) {
        uint32_t args[3] = {(uint32_t)in_scale(us, copy[k].scale), 0, copy[k].refcon};
        cpu_call(copy[k].proc, args, 3);
    }
    free(copy);
}

BRIDGE(b_QTGetTimeUntilNextTask)
{
    int32_t scale = (int32_t)A(c, 1);
    if (scale <= 0 || !A(c, 0)) {
        qt_clear32(A(c, 0));
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(A(c, 0), (uint32_t)in_scale(until_next_task_us(), scale));
    R32(c, noErr);
}

BRIDGE(b_QTInstallNextTaskNeededSoonerCallback)
{
    uint32_t proc = A(c, 0), refcon = A(c, 3);
    int32_t scale = (int32_t)A(c, 1);
    if (!proc || scale <= 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct sooner **p = &sooners;
    int known = 0;
    for (; *p; p = &(*p)->next) known |= (*p)->proc == proc && (*p)->refcon == refcon;
    if (!known) {
        struct sooner *s = calloc(1, sizeof(*s));
        *s = (struct sooner){proc, refcon, scale, NULL};
        *p = s;
    }
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_QTUninstallNextTaskNeededSoonerCallback)
{
    uint32_t proc = A(c, 0), refcon = A(c, 1);
    pthread_mutex_lock(&lock);
    for (struct sooner **p = &sooners; *p; p = &(*p)->next) {
        if ((*p)->proc == proc && (*p)->refcon == refcon) {
            struct sooner *s = *p;
            *p = s->next;
            free(s);
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

static struct idle_manager *manager_of(uint32_t h) { return qt_object_of(h, QT_KIND_IDLE_MANAGER); }

static void destroy_manager(void *self)
{
    struct idle_manager *im = self;
    pthread_mutex_lock(&lock);
    for (struct idle_manager **p = &managers; *p; p = &(*p)->link) {
        if (*p == im) {
            *p = im->link;
            break;
        }
    }
    for (struct idle_manager *other = managers; other; other = other->link)
        if (other->parent == im->o.handle) other->parent = 0;
    pthread_mutex_unlock(&lock);
}

static void set_next(struct idle_manager *im, int64_t next)
{
    int sooner = next < im->next_us;
    im->next_us = next;
    for (struct idle_manager *p = manager_of(im->parent); p; p = manager_of(p->parent)) {
        if (next < p->next_us) p->next_us = next;
    }
    if (sooner) qt_task_sooner();
}

BRIDGE(b_QTIdleManagerOpen)
{
    struct idle_manager *im = qt_object_new(sizeof(*im), QT_KIND_IDLE_MANAGER, destroy_manager);
    im->next_us = wall_us();
    pthread_mutex_lock(&lock);
    im->link = managers;
    managers = im;
    pthread_mutex_unlock(&lock);
    R32(c, im->o.handle);
}

BRIDGE(b_QTIdleManagerClose)
{
    struct idle_manager *im = manager_of(A(c, 0));
    if (!im) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    qt_object_free(im);
    R32(c, noErr);
}

BRIDGE(b_QTIdleManagerGetNextIdleTime)
{
    struct idle_manager *im = manager_of(A(c, 0));
    uint32_t tr = A(c, 1);
    if (!im || !tr) {
        if (tr) memset(g2h(tr), 0, 16);
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw64(tr, (uint64_t)im->next_us);
    gw32(tr + 8, 1000000);
    gw32(tr + 12, qt_wall_timebase());
    R32(c, noErr);
}

BRIDGE(b_QTIdleManagerSetNextIdleTime)
{
    struct idle_manager *im = manager_of(A(c, 0));
    uint32_t tr = A(c, 1);
    if (!im || !tr || (int32_t)gr32(tr + 8) <= 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int64_t value = (int64_t)gr64(tr);
    int32_t scale = (int32_t)gr32(tr + 8);
    uint32_t base = gr32(tr + 12);
    int64_t next = qt_rescale(value, scale, 1000000);
    if (base && base != qt_wall_timebase()) {
        int64_t there = qt_timebase_value(base, scale), rate = qt_timebase_rate(base);
        next = rate ? wall_us() + (int64_t)((double)(value - there) / scale * 65536.0 / (double)rate * 1000000.0) : INT64_MAX;
    }
    set_next(im, next);
    R32(c, noErr);
}

BRIDGE(b_QTIdleManagerSetNextIdleTimeNever)
{
    struct idle_manager *im = manager_of(A(c, 0));
    if (im) im->next_us = INT64_MAX;
    R32(c, im ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_QTIdleManagerSetNextIdleTimeNow)
{
    struct idle_manager *im = manager_of(A(c, 0));
    if (im) set_next(im, wall_us());
    R32(c, im ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_QTIdleManagerSetNextIdleTimeDelta)
{
    struct idle_manager *im = manager_of(A(c, 0));
    int32_t scale = (int32_t)A(c, 2);
    if (!im || scale <= 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    set_next(im, wall_us() + qt_rescale((int32_t)A(c, 1), scale, 1000000));
    R32(c, noErr);
}

BRIDGE(b_QTIdleManagerSetParent)
{
    struct idle_manager *im = manager_of(A(c, 0)), *parent = A(c, 1) ? manager_of(A(c, 1)) : NULL;
    if (!im || (A(c, 1) && !parent) || parent == im) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    im->parent = parent ? parent->o.handle : 0;
    if (parent && im->next_us < parent->next_us) parent->next_us = im->next_us;
    R32(c, noErr);
}

BRIDGE(b_QTIdleManagerNeedsAnIdle)
{
    struct idle_manager *im = manager_of(A(c, 0));
    if (A(c, 1)) gw8(A(c, 1), (uint8_t)(im && im->next_us != INT64_MAX && wall_us() >= im->next_us));
    R32(c, im ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_GetMovieRateChangeConstraints)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    uint32_t min = A(c, 1), max = A(c, 2);
    if (min) memset(g2h(min), 0, 16);
    if (max) memset(g2h(max), 0, 16);
    if (!m) {
        qt_set_error(invalidMovie);
        R32(c, (uint32_t)invalidMovie);
        return;
    }
    uint32_t clock = qt_timebase_clock(m->timebase);
    int32_t err = noErr;
    if (clock) {
        uint32_t scratch = gcalloc(1, 32);
        uint32_t args[2] = {scratch, scratch + 16};
        err = qt_component_call(clock, kClockGetRateChangeConstraintsSelect, args, 2);
        if (!err) {
            if (min) memcpy(g2h(min), g2h(scratch), 16);
            if (max) memcpy(g2h(max), g2h(scratch + 16), 16);
        }
        gfree(scratch);
        if (err == badComponentSelector) err = noErr;
    }
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AbortPrePrerollMovie) { qt_set_error(qt_movie_of(A(c, 0)) ? noErr : invalidMovie); }

static const struct bridge_def defs[] = {
    BFN("_QTGetTimeUntilNextTask", b_QTGetTimeUntilNextTask),
    BFN("_QTInstallNextTaskNeededSoonerCallback", b_QTInstallNextTaskNeededSoonerCallback),
    BFN("_QTUninstallNextTaskNeededSoonerCallback", b_QTUninstallNextTaskNeededSoonerCallback),
    BFN("_QTIdleManagerOpen", b_QTIdleManagerOpen),
    BFN("_QTIdleManagerClose", b_QTIdleManagerClose),
    BFN("_QTIdleManagerGetNextIdleTime", b_QTIdleManagerGetNextIdleTime),
    BFN("_QTIdleManagerSetNextIdleTime", b_QTIdleManagerSetNextIdleTime),
    BFN("_QTIdleManagerSetNextIdleTimeNever", b_QTIdleManagerSetNextIdleTimeNever),
    BFN("_QTIdleManagerSetNextIdleTimeNow", b_QTIdleManagerSetNextIdleTimeNow),
    BFN("_QTIdleManagerSetNextIdleTimeDelta", b_QTIdleManagerSetNextIdleTimeDelta),
    BFN("_QTIdleManagerSetParent", b_QTIdleManagerSetParent),
    BFN("_QTIdleManagerNeedsAnIdle", b_QTIdleManagerNeedsAnIdle),
    BFN("_GetMovieRateChangeConstraints", b_GetMovieRateChangeConstraints),
    BFN("_AbortPrePrerollMovie", b_AbortPrePrerollMovie),
};

void qt_tasking_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
