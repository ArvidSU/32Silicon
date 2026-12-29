// sdk: 10.6
#include <Carbon/Carbon.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <unistd.h>

/* The main thread waits while another thread is inside a window's handler. What wakes it during that time must still count once,
   also the wakeups that leave no count behind. */

enum { ALL, MAIN, ANY, COUNT_ALL, COUNT_MAIN, ALL_COUNT, DESTROY, KINDS };
static const char *const names[] = {"all", "main thread", "any thread", "counted, then all", "counted, then main thread", "all, then counted", "destroyed"};
static semaphore_t sem, begin;
static thread_t main_port;
static WindowRef window;
static MPCriticalRegionID region;
static volatile int handling, signalled;
static int kind, width = 320;

static OSStatus changed(EventHandlerCallRef next, EventRef event, void *data)
{
    handling = 1;
    for (int k = 0; k < 5000 && !signalled; ++k) usleep(1000);
    return noErr;
}

static void resize(void)
{
    Rect wider = {100, 100, 300, (short)(100 + ++width)};
    SetWindowBounds(window, kWindowContentRgn, &wider);
}

static void *resizer(void *after)
{
    if (after) semaphore_wait(begin);
    else usleep(30000);
    resize();
    return NULL;
}

static void *waker(void *unused)
{
    int first = 0, second = 0;
    for (int k = 0; k < 5000 && !handling; ++k) usleep(1000);
    if (kind == COUNT_ALL || kind == COUNT_MAIN) first = semaphore_signal(sem);
    if (kind == ALL || kind == COUNT_ALL || kind == ALL_COUNT) second = semaphore_signal_all(sem);
    if (kind == MAIN || kind == COUNT_MAIN) second = semaphore_signal_thread(sem, main_port);
    if (kind == ANY) second = semaphore_signal_thread(sem, MACH_PORT_NULL);
    if (kind == ALL_COUNT) first = semaphore_signal(sem);
    if (kind == DESTROY) second = semaphore_destroy(mach_task_self(), sem);
    printf("%s: %d %d", names[kind], first, second);
    signalled = 1;
    return NULL;
}

static int left(semaphore_t s)
{
    mach_timespec_t none = {0, 0};
    int n = 0;
    while (semaphore_timedwait(s, none) == KERN_SUCCESS) ++n;
    return n;
}

static void *holder(void *unused)
{
    MPEnterCriticalRegion(region, kDurationForever);
    handling = 1;
    usleep(30000);
    signalled = 1;
    resize();
    MPExitCriticalRegion(region);
    return NULL;
}

enum { ROUNDS = 2000 };

static void *signaller(void *counted)
{
    for (int k = 0; k < ROUNDS; ++k) {
        if (k % 5 == 0) SizeWindow(window, (short)(200 + k % 50), 150, false);
        if (counted) semaphore_signal(sem);
        else
            while (semaphore_signal_thread(sem, main_port) == KERN_NOT_WAITING) sched_yield();
    }
    return NULL;
}

int main(void)
{
    mach_timespec_t limit = {10, 0};
    pthread_t a, b;
    Rect bounds = {100, 100, 300, 420};
    EventTypeSpec type = {kEventClassWindow, kEventWindowBoundsChanged};
    setvbuf(stdout, NULL, _IONBF, 0);
    main_port = mach_thread_self();
    CreateNewWindow(kDocumentWindowClass, kWindowCloseBoxAttribute, &bounds, &window);
    InstallWindowEventHandler(window, NewEventHandlerUPP(changed), 1, &type, NULL, NULL);
    semaphore_create(mach_task_self(), &begin, SYNC_POLICY_FIFO, 0);
    for (int after = 0; after < 2; ++after)
        for (kind = 0; kind < KINDS; ++kind) {
            int r;
            handling = signalled = 0;
            semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
            pthread_create(&a, NULL, resizer, after ? &begin : NULL);
            pthread_create(&b, NULL, waker, NULL);
            if (after) r = kind % 2 ? semaphore_wait_signal(sem, begin) : semaphore_timedwait_signal(sem, begin, limit);
            else r = kind % 2 ? semaphore_wait(sem) : semaphore_timedwait(sem, limit);
            pthread_join(b, NULL);
            pthread_join(a, NULL);
            printf(", waited %d, left %d %d\n", r, left(sem), left(begin));
        }

    int woken = 0;
    semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
    pthread_create(&a, NULL, signaller, &sem);
    pthread_create(&b, NULL, signaller, NULL);
    for (int k = 0; k < 2 * ROUNDS; ++k) woken += semaphore_wait(sem) == KERN_SUCCESS;
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    printf("many: %d of %d, left %d\n", woken, 2 * ROUNDS, left(sem));

    handling = signalled = 0;
    MPCreateCriticalRegion(&region);
    pthread_create(&a, NULL, holder, NULL);
    while (!handling) usleep(1000);
    int entered = (int)MPEnterCriticalRegion(region, 10 * 1000);
    pthread_join(a, NULL);
    printf("critical region: %d, left %d\n", entered, (int)MPExitCriticalRegion(region));

    mach_timespec_t whole = {0, 1000000000}, negative = {0, -5}, none = {0, 0};
    semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
    printf("times: %d %d %d", semaphore_timedwait(sem, whole), semaphore_timedwait(sem, negative), semaphore_timedwait(sem, none));
    printf(", with a signal %d", semaphore_timedwait_signal(sem, begin, whole));
    printf(" sent %d, %d", left(begin), semaphore_timedwait_signal(sem, begin, none));
    printf(" sent %d, to none %d\n", left(begin), semaphore_timedwait_signal(sem, MACH_PORT_NULL, none));
    return 0;
}
