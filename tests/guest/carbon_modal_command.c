/* A command that WaitNextEvent dispatches to a handler that runs a modal loop is handled once: the modal loop does not find it
 * again. (Carbon Event Manager Reference: a handler that returns noErr has handled the event.) */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

struct event_type { unsigned cls, kind; };
struct record { unsigned short what; unsigned message, when; short v, h; unsigned short modifiers; } __attribute__((packed));
extern int CreateNewWindow(unsigned cls, unsigned attributes, const short *bounds, void **window);
extern void ShowWindow(void *window);
extern int RunAppModalLoopForWindow(void *window);
extern int QuitAppModalLoopForWindow(void *window);
extern void *GetApplicationEventTarget(void);
extern void *GetMainEventQueue(void);
extern void *GetMainEventLoop(void);
extern int InstallEventHandler(void *target, void *handler, unsigned long n, const struct event_type *types, void *data, void **ref);
extern int InstallEventLoopTimer(void *loop, double delay, double interval, void *proc, void *data, void **timer);
extern int CreateEvent(CFAllocatorRef allocator, unsigned cls, unsigned kind, double when, unsigned attributes, void **event);
extern int PostEventToQueue(void *queue, void *event, short priority);
extern unsigned char IsEventInQueue(void *queue, void *event);
extern void ReleaseEvent(void *event);
extern unsigned char WaitNextEvent(unsigned short mask, struct record *event, unsigned sleep, void *region);

static void *window;
static int handled, depth, deepest, queued;

static void quit(void *timer, void *data)
{
    (void)timer;
    (void)data;
    QuitAppModalLoopForWindow(window);
}

static int command(void *call, void *event, void *data)
{
    (void)call;
    (void)data;
    ++handled;
    queued += IsEventInQueue(GetMainEventQueue(), event);
    if (++depth > deepest) deepest = depth;
    if (depth == 1) {
        void *timer = NULL;
        InstallEventLoopTimer(GetMainEventLoop(), 0.3, 0, quit, NULL, &timer);
        RunAppModalLoopForWindow(window);
    }
    --depth;
    return 0;
}

int main(void)
{
    static const short bounds[4] = {100, 100, 200, 300};
    static const struct event_type type = {'cmds', 1};
    void *event = NULL;
    struct record record;
    CreateNewWindow(4, 0, bounds, &window);
    ShowWindow(window);
    InstallEventHandler(GetApplicationEventTarget(), command, 1, &type, NULL, NULL);
    CreateEvent(NULL, 'cmds', 1, 0, 0, &event);
    PostEventToQueue(GetMainEventQueue(), event, 1);
    ReleaseEvent(event);
    for (int k = 0; k < 20 && !handled; ++k) WaitNextEvent(0xFFFF, &record, 3, NULL);
    for (int k = 0; k < 3; ++k) WaitNextEvent(0xFFFF, &record, 1, NULL);
    printf("handled %d, nested %d, in the queue meanwhile %d\n", handled, deepest, queued);
    return 0;
}
