#include "fixes.h"

#include <pthread.h>
#include <string.h>
#include <time.h>

#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* The Source engine's bin/libvstdlib.dylib, in every one of Valve's Source games for the Mac.

   A worker of CThreadPool has three sources of work: the queue all workers share, a queue of its own, and calls to the
   thread. On Windows it sleeps on all three at once. The Mac version sleeps on one after the other, 10 or 100 ms each,
   and a queue only signals its event when it was empty. So a job often waits until the thread that asked for it gives
   up and does the work itself, and several jobs in a row wake one worker. The fix lets a worker sleep until any job is
   added, and wakes one for each. */

enum { RUN_LENGTH = 0xd0, PUSH_LENGTH = 0x280, SLEEP_MS = 10 };

struct sleeper {
    struct sleeper *next;
    pthread_cond_t wake;
    uint32_t event;
    int woken;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct sleeper *sleepers;
static uint64_t added;
static uint32_t set_event;
static __thread uint64_t seen;

BRIDGE(b_wait_for_work)
{
    const struct timespec rest = {0, SLEEP_MS * 1000000};
    pthread_mutex_lock(&lock);
    if (seen == added) {
        struct sleeper me = {.next = sleepers, .wake = PTHREAD_COND_INITIALIZER, .event = A(c, 0)};
        sleepers = &me;
        while (!me.woken && pthread_cond_timedwait_relative_np(&me.wake, &lock, &rest) == 0) {}
        struct sleeper **at = &sleepers;
        while (*at != &me) at = &(*at)->next;
        *at = me.next;
        pthread_cond_destroy(&me.wake);
    }
    seen = added;
    pthread_mutex_unlock(&lock);
    R32(c, 1);
}

static void wake(struct sleeper *s)
{
    s->woken = 1;
    pthread_cond_signal(&s->wake);
}

BRIDGE(b_job_added)
{
    uint32_t event = A(c, 0);
    int shared = 0;
    cpu_call(set_event, &event, 1);
    pthread_mutex_lock(&lock);
    ++added;
    for (struct sleeper *s = sleepers; s; s = s->next) {
        if (s->event != event) continue;
        shared = 1;
        if (s->woken) continue;
        wake(s);
        break;
    }
    if (!shared)
        for (struct sleeper *s = sleepers; s; s = s->next) wake(s);
    pthread_mutex_unlock(&lock);
    R32(c, 1);
}

/* where a call goes, if there is one to this library */
static uint32_t called(const struct gimage *image, uint32_t at)
{
    uint32_t to = gr8(at) == 0xe8 ? at + 5 + gr32(at + 1) : 0;
    return to >= image->low && to < image->high ? to : 0;
}

/* The wait for the shared queue: movl queue(%esi), %eax; addl $event, %eax; movl %eax, (%esp); movl $ms, 4(%esp); call.
   Returns the call. */
static uint32_t shared_wait(const struct gimage *image, uint32_t run, uint32_t *start)
{
    static const uint8_t rest[] = {0x89, 0x04, 0x24, 0xc7, 0x44, 0x24, 0x04};
    for (uint32_t at = run; at < run + RUN_LENGTH; ++at) {
        if (gr8(at) != 0x8b || gr8(at + 1) != 0x86) continue;
        uint32_t next = at + 6;
        if (gr8(next) == 0x83 && gr8(next + 1) == 0xc0) next += 3;
        else if (gr8(next) == 0x05) next += 5;
        else continue;
        if (memcmp(g2h(next), rest, sizeof(rest)) || !called(image, next + 11)) continue;
        *start = at;
        return next + 11;
    }
    return 0;
}

/* The call that signals the queue's event, and the jump around it for a queue that was not empty. */
static uint32_t signal_call(const struct gimage *image, uint32_t push, uint32_t *skip)
{
    for (uint32_t at = push + 11; at < push + PUSH_LENGTH; ++at) {
        if (called(image, at) != set_event) continue;
        for (*skip = at - 11; *skip < at - 7; *skip += 3)
            if (gr8(*skip) == 0x75 && *skip + 2 + gr8(*skip + 1) == at + 5) return at;
    }
    return 0;
}

static void apply(struct gimage *image)
{
    /* the oldest builds wait for the thread's own queue first */
    static const uint8_t own_wait[] = {0x89, 0x04, 0x24, 0xc7, 0x44, 0x24, 0x04, 0x0a, 0x00, 0x00, 0x00, 0xe8};
    static const uint8_t nops[] = {0x90, 0x90};
    uint32_t run = loader_local_symbol(image, "__ZN10CJobThread3RunEv"), start, skip;
    uint32_t push = loader_local_symbol(image, "__ZN9CJobQueue4PushEP4CJobi");
    if (!run || !push || !gmem_is_mapped(run, RUN_LENGTH + 32) || !gmem_is_mapped(push, PUSH_LENGTH + 32)) return;
    uint32_t sleep = shared_wait(image, run, &start);
    if (!sleep) return;
    const uint8_t *code = g2h(run), *own = memmem(code, start - run, own_wait, sizeof(own_wait));
    uint32_t loop = own ? run + (uint32_t)(own - code) - 3 : start;
    if (own && (gr8(loop) != 0x8b || gr8(loop + 1) != 0x45)) return;

    /* before the loop the thread signals that it is idle, with CThreadEvent::Set */
    set_event = 0;
    for (uint32_t at = loop - 5; at > run && !set_event; --at) set_event = called(image, at);
    uint32_t signal = set_event ? signal_call(image, push, &skip) : 0;
    if (!signal) return;
    const uint8_t go_on[] = {0xeb, (uint8_t)(start - loop - 2)};
    if (own && fixes_patch(loop, go_on, sizeof(go_on)) != 0) return;
    if (fixes_call(sleep, bridge_callback(b_wait_for_work, "Source engine fix: wait for work")) == 0 &&
        fixes_call(signal, bridge_callback(b_job_added, "Source engine fix: a job was added")) == 0 &&
        fixes_patch(skip, nops, sizeof(nops)) == 0)
        s32_debug("game fix: the Source engine's worker threads start at once");
}

const struct game_fix fix_source_workers = {"Source games (workers)", "libvstdlib.dylib", apply};
