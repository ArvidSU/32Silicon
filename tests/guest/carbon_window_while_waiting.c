// sdk: 10.6
#include <Carbon/Carbon.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* A thread makes and changes a window while the main thread waits for that thread, as Unity 3.5 does when its render thread starts. */

enum { MACH, MACH_TIMED, MP, MP_TIMED, KINDS };
static const char *const names[] = {"mach semaphore", "mach semaphore, timed", "mp semaphore", "mp semaphore, timed"};
static semaphore_t mach;
static MPSemaphoreID mp;
static int ready, kind;
static OSStatus made;
static Rect seen;

static void *render(void *unused)
{
    WindowRef window = NULL;
    Rect bounds = {100, 100, 300, 420}, wider = {100, 100, 340, 500};
    usleep(50000);
    window = NewCWindow(NULL, &bounds, (ConstStr255Param)"", false, documentProc, (WindowRef)-1, true, 0);
    made = window ? noErr : memFullErr;
    SetWindowBounds(window, kWindowContentRgn, &wider);
    GetWindowBounds(window, kWindowContentRgn, &seen);
    DisposeWindow(window);
    ready = 1;
    if (kind == MACH || kind == MACH_TIMED) semaphore_signal(mach);
    if (kind == MP || kind == MP_TIMED) MPSignalSemaphore(mp);
    return NULL;
}

enum { ROUNDS = 3000 };
static semaphore_t many;
static MPSemaphoreID many_mp;
static WindowRef shared;

static void *signaller(void *step)
{
    for (int k = 0; k < ROUNDS; ++k) {
        if (k % 7 == (long)step) SizeWindow(shared, (short)(200 + k % 50), 150, false);
        semaphore_signal(many);
        MPSignalSemaphore(many_mp);
    }
    return NULL;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    semaphore_create(mach_task_self(), &mach, SYNC_POLICY_FIFO, 0);
    MPCreateSemaphore(1, 0, &mp);
    for (kind = 0; kind < KINDS; ++kind) {
        pthread_t thread;
        long result = -1;
        mach_timespec_t ten = {10, 0};
        ready = 0;
        made = -1;
        SetRect(&seen, 0, 0, 0, 0);
        pthread_create(&thread, NULL, render, NULL);
        if (kind == MACH) result = semaphore_wait(mach);
        if (kind == MACH_TIMED) result = semaphore_timedwait(mach, ten);
        if (kind == MP) result = MPWaitOnSemaphore(mp, kDurationForever);
        if (kind == MP_TIMED) result = MPWaitOnSemaphore(mp, 10 * kDurationMillisecond * 1000);
        printf("%s: result %ld, thread done %d, window made %d, %d x %d\n", names[kind], result, ready, (int)made, seen.right - seen.left, seen.bottom - seen.top);
        pthread_join(thread, NULL);
    }
    /* nothing the thread's work did may count as a signal */
    mach_timespec_t none = {0, 1000000};
    printf("left over: mach %d, mp %d\n", semaphore_timedwait(mach, none) == KERN_OPERATION_TIMED_OUT, (int)MPWaitOnSemaphore(mp, kDurationImmediate) == kMPTimeoutErr);
    pthread_t threads[2];
    Rect bounds = {100, 100, 300, 420};
    int taken = 0, taken_mp = 0;
    CreateNewWindow(kDocumentWindowClass, kWindowCloseBoxAttribute, &bounds, &shared);
    semaphore_create(mach_task_self(), &many, SYNC_POLICY_FIFO, 0);
    MPCreateSemaphore(2 * ROUNDS, 0, &many_mp);
    for (long k = 0; k < 2; ++k) pthread_create(&threads[k], NULL, signaller, (void *)k);
    for (int k = 0; k < 2 * ROUNDS; ++k) {
        taken += semaphore_wait(many) == KERN_SUCCESS;
        taken_mp += MPWaitOnSemaphore(many_mp, kDurationForever) == noErr;
    }
    for (int k = 0; k < 2; ++k) pthread_join(threads[k], NULL);
    printf("of %d signals: mach %d, mp %d, left over: mach %d, mp %d\n", 2 * ROUNDS, taken, taken_mp, semaphore_timedwait(many, none) != KERN_OPERATION_TIMED_OUT, (int)MPWaitOnSemaphore(many_mp, kDurationImmediate) != kMPTimeoutErr);
    return 0;
}
