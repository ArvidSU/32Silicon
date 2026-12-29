// sdk: 10.6
/* Modal and application loops on a second thread: each ends when the main thread says so, and not before. */
#include <Carbon/Carbon.h>
#include <mach/mach.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <unistd.h>

enum { kOurs = 'S32t', kDone = 1, kPress = 2 };
static WindowRef window, outer;
static ControlRef text;
static EventLoopRef volatile thread_loop;
static volatile int polls, busy = 1, failures;

static double processor_time(void)
{
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    return r.ru_utime.tv_sec + r.ru_stime.tv_sec + (r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
}

static double memory(void)
{
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    return r.ru_maxrss / 1048576.0;
}

static void post(EventQueueRef queue, UInt32 kind)
{
    EventRef e = NULL;
    CreateEvent(NULL, kOurs, kind, GetCurrentEventTime(), kEventAttributeNone, &e);
    PostEventToQueue(queue, e, kEventPriorityStandard);
    ReleaseEvent(e);
}

static OSStatus application(EventHandlerCallRef next, EventRef event, void *user)
{
    if (GetEventKind(event) == kDone) QuitApplicationEventLoop();
    else printf("quit from the second thread's handler %d %d\n", !pthread_main_np(), (int)QuitAppModalLoopForWindow(window));
    return noErr;
}

static WindowRef notice(void)
{
    Rect r = {100, 100, 300, 500}, b = {20, 20, 60, 200};
    WindowRef w = NULL;
    HIViewRef content;
    CreateNewWindow(kMovableModalWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, &r, &w);
    HIViewFindByID(HIViewGetRoot(w), kHIViewWindowContentID, &content);
    CreateStaticTextControl(w, &b, CFSTR("Loading"), NULL, &text);
    HIViewAddSubview(content, text);
    ShowWindow(w);
    return w;
}

static void quit_modal(EventLoopTimerRef timer, void *user)
{
    printf("quit from the main thread %d\n", pthread_main_np());
    failures += QuitAppModalLoopForWindow(user) != noErr;
}

static void dispose(EventLoopTimerRef timer, void *user)
{
    printf("window disposed\n");
    DisposeWindow(user);
}

static void later(double wait, EventLoopTimerProcPtr what, void *user)
{
    InstallEventLoopTimer(GetMainEventLoop(), wait, 0, NewEventLoopTimerUPP(what), user, NULL);
}

static void *modal(void *unused)
{
    window = notice();
    later(0.05, quit_modal, window);
    printf("modal loop ended %d\n", (int)RunAppModalLoopForWindow(window));
    post(GetCurrentEventQueue(), kPress);
    printf("modal loop ended %d\n", (int)RunAppModalLoopForWindow(window));
    later(0.05, dispose, window);
    printf("modal loop ended %d\n", (int)RunAppModalLoopForWindow(window));
    post(GetMainEventQueue(), kDone);
    return NULL;
}

static void quit_outer(EventLoopTimerRef timer, void *user)
{
    printf("quit of the outer window %d\n", (int)QuitAppModalLoopForWindow(outer));
    later(0.05, quit_modal, window);
}

static void inner(EventLoopTimerRef timer, void *user)
{
    window = notice();
    later(0.05, quit_outer, NULL);
    printf("inner loop ended %d\n", (int)RunAppModalLoopForWindow(window));
}

static void *run_application(void *unused)
{
    thread_loop = GetCurrentEventLoop();
    RunApplicationEventLoop();
    printf("application loop of the second thread ended\n");
    return NULL;
}

static void *poll(void *unused)
{
    while (polls < 400000) {
        EventRef e = NULL;
        if (!ReceiveNextEvent(0, NULL, 0, true, &e)) ReleaseEvent(e);
        ++polls;
    }
    busy = 0;
    return NULL;
}

static void late(int signal)
{
    write(1, "a loop does not end\n", 20);
    _exit(1);
}

int main(void)
{
    pthread_t thread;
    EventTypeSpec ours[] = {{kOurs, kDone}, {kOurs, kPress}};
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGALRM, late);
    alarm(20);
    InstallApplicationEventHandler(NewEventHandlerUPP(application), 2, ours, NULL, NULL);

    pthread_create(&thread, NULL, modal, NULL);
    RunApplicationEventLoop();
    pthread_join(thread, NULL);

    outer = notice();
    later(0.05, inner, NULL);
    printf("outer loop ended %d\n", (int)RunAppModalLoopForWindow(outer));
    printf("quits that failed %d\n", failures);

    pthread_create(&thread, NULL, run_application, NULL);
    while (!thread_loop) usleep(1000);
    usleep(100000);
    QuitEventLoop(thread_loop);
    usleep(50000);
    double before = processor_time();
    usleep(400000);
    printf("still waiting, at rest %d\n", processor_time() - before < 0.04);
    QuitApplicationEventLoop();
    pthread_join(thread, NULL);

    RunCurrentEventLoop(0.1);
    HIViewSetNeedsDisplay(text, true);
    before = memory();
    pthread_create(&thread, NULL, poll, NULL);
    while (busy) usleep(1000);
    pthread_join(thread, NULL);
    printf("polls while the main thread is busy %d, little memory %d\n", polls, memory() - before < 12);
    return 0;
}
