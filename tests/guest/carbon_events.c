#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int32_t OSStatus;
typedef void *EventRef;
typedef void *EventTargetRef;
typedef void *EventHandlerRef;
typedef void *EventHandlerCallRef;
typedef void *EventLoopTimerRef;
typedef void *WindowRef;
typedef struct { uint32_t eventClass, eventKind; } EventTypeSpec;
typedef struct { int16_t top, left, bottom, right; } Rect;
typedef OSStatus (*EventHandlerUPP)(EventHandlerCallRef, EventRef, void *);
typedef void (*EventLoopTimerUPP)(EventLoopTimerRef, void *);

extern EventTargetRef GetApplicationEventTarget(void);
extern EventTargetRef GetWindowEventTarget(WindowRef);
extern void *GetMainEventLoop(void);
extern void *GetMainEventQueue(void);
extern EventHandlerUPP NewEventHandlerUPP(EventHandlerUPP);
extern EventLoopTimerUPP NewEventLoopTimerUPP(EventLoopTimerUPP);
extern OSStatus InstallEventHandler(EventTargetRef, EventHandlerUPP, uint32_t, const EventTypeSpec *, void *,
                                    EventHandlerRef *);
extern OSStatus RemoveEventHandler(EventHandlerRef);
extern OSStatus CallNextEventHandler(EventHandlerCallRef, EventRef);
extern OSStatus CreateEvent(void *, uint32_t, uint32_t, double, uint32_t, EventRef *);
extern void ReleaseEvent(EventRef);
extern uint32_t GetEventClass(EventRef);
extern uint32_t GetEventKind(EventRef);
extern OSStatus SetEventParameter(EventRef, uint32_t, uint32_t, uint32_t, const void *);
extern OSStatus GetEventParameter(EventRef, uint32_t, uint32_t, uint32_t *, uint32_t, uint32_t *, void *);
extern OSStatus SendEventToEventTarget(EventRef, EventTargetRef);
extern OSStatus PostEventToQueue(void *, EventRef, int16_t);
extern OSStatus ReceiveNextEvent(uint32_t, const EventTypeSpec *, double, uint8_t, EventRef *);
extern OSStatus InstallEventLoopTimer(void *, double, double, EventLoopTimerUPP, void *, EventLoopTimerRef *);
extern OSStatus RemoveEventLoopTimer(EventLoopTimerRef);
extern OSStatus RunCurrentEventLoop(double);
extern OSStatus QuitEventLoop(void *);
extern OSStatus CreateNewWindow(uint32_t, uint32_t, const Rect *, WindowRef *);
extern void DisposeWindow(WindowRef);
extern OSStatus GetWindowBounds(WindowRef, uint16_t, Rect *);
extern Rect *GetWindowPortBounds(WindowRef, Rect *);
extern void SetWRefCon(WindowRef, long);
extern long GetWRefCon(WindowRef);
extern OSStatus SetWindowProperty(WindowRef, uint32_t, uint32_t, uint32_t, const void *);
extern OSStatus GetWindowProperty(WindowRef, uint32_t, uint32_t, uint32_t, uint32_t *, void *);
extern uint8_t IsValidWindowPtr(WindowRef);
extern uint8_t IsWindowVisible(WindowRef);
extern void ShowWindow(WindowRef);
extern void HideWindow(WindowRef);
extern void SetRect(Rect *, int16_t, int16_t, int16_t, int16_t);
extern uint8_t SectRect(const Rect *, const Rect *, Rect *);

static int order;

static OSStatus outer(EventHandlerCallRef call, EventRef event, void *user)
{
    uint32_t value = 0, type = 0, size = 0;
    GetEventParameter(event, 'parm', 'magn', &type, sizeof(value), &size, &value);
    printf("outer %d: user %s, param %u, size %u, type ok %d\n", ++order, (const char *)user, value, size,
           type == 'magn');
    OSStatus status = CallNextEventHandler(call, event);
    printf("outer: next returned %d\n", (int)status);
    return 0;
}

static OSStatus inner(EventHandlerCallRef call, EventRef event, void *user)
{
    printf("inner %d: user %s\n", ++order, (const char *)user);
    return -9874;
}

static OSStatus window_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    printf("window handler: class %.4s kind %u\n", (const char *)&(uint32_t){__builtin_bswap32(GetEventClass(event))},
           GetEventKind(event));
    return -9874;
}

static int fired;

static void tick(EventLoopTimerRef timer, void *user)
{
    ++fired;
    QuitEventLoop(user);
}

int main(void)
{
    EventTypeSpec spec = {'test', 1};
    EventHandlerRef first, second;
    printf("install: %d\n", (int)InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(inner), 1, &spec,
                                                    "inner", &first));
    printf("install: %d\n", (int)InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(outer), 1, &spec,
                                                    "outer", &second));
    EventRef event;
    printf("create: %d\n", (int)CreateEvent(NULL, 'test', 1, 0, 0, &event));
    uint32_t value = 42;
    SetEventParameter(event, 'parm', 'magn', sizeof(value), &value);
    printf("missing param: %d\n", (int)GetEventParameter(event, 'none', 'magn', NULL, 4, NULL, &value));
    printf("send: %d\n", (int)SendEventToEventTarget(event, GetApplicationEventTarget()));
    RemoveEventHandler(second);
    order = 0;
    printf("send after remove: %d\n", (int)SendEventToEventTarget(event, GetApplicationEventTarget()));

    EventRef received = NULL;
    printf("receive empty: %d\n", (int)ReceiveNextEvent(1, &spec, 0, 1, &received));
    printf("post: %d\n", (int)PostEventToQueue(GetMainEventQueue(), event, 1));
    ReleaseEvent(event);
    OSStatus status = ReceiveNextEvent(1, &spec, 0, 1, &received);
    printf("receive: %d, class ok %d, kind %u\n", (int)status, received && GetEventClass(received) == 'test',
           received ? GetEventKind(received) : 0);
    if (received) ReleaseEvent(received);
    printf("receive drained: %d\n", (int)ReceiveNextEvent(1, &spec, 0, 1, &received));

    EventLoopTimerRef timer;
    InstallEventLoopTimer(GetMainEventLoop(), 0.01, 0, NewEventLoopTimerUPP(tick), GetMainEventLoop(), &timer);
    status = RunCurrentEventLoop(2.0);
    printf("run loop: %d, fired %d\n", (int)status, fired);
    RemoveEventLoopTimer(timer);

    Rect bounds = {100, 120, 340, 440}, out;
    WindowRef window;
    printf("create window: %d\n", (int)CreateNewWindow(6, (1u << 0) | (1u << 4), &bounds, &window));
    GetWindowBounds(window, 33, &out);
    printf("content bounds: %d %d %d %d\n", out.top, out.left, out.bottom, out.right);
    GetWindowPortBounds(window, &out);
    printf("port bounds: %d %d %d %d\n", out.top, out.left, out.bottom, out.right);
    GetWindowBounds(window, 32, &out);
    printf("structure contains content: %d\n",
           out.top <= bounds.top && out.left <= bounds.left && out.bottom >= bounds.bottom && out.right >= bounds.right);
    SetWRefCon(window, 0x1234);
    printf("refcon: %lx\n", GetWRefCon(window));
    char note[] = "hello";
    char back[8] = {0};
    uint32_t size = 0;
    SetWindowProperty(window, 'S32x', 'note', sizeof(note), note);
    printf("property: %d %s %u\n", (int)GetWindowProperty(window, 'S32x', 'note', sizeof(back), &size, back), back,
           size);
    printf("missing property: %d\n", (int)GetWindowProperty(window, 'S32x', 'none', sizeof(back), &size, back));
    printf("visible: %d\n", IsWindowVisible(window));
    ShowWindow(window);
    printf("visible after show: %d\n", IsWindowVisible(window));
    HideWindow(window);
    printf("visible after hide: %d\n", IsWindowVisible(window));

    EventTypeSpec closed = {'wind', 73};
    InstallEventHandler(GetWindowEventTarget(window), NewEventHandlerUPP(window_handler), 1, &closed, NULL, NULL);
    InstallEventHandler(GetWindowEventTarget(window), NewEventHandlerUPP(window_handler), 1, &spec, NULL, NULL);
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(outer), 1, &spec, "app", &second);
    CreateEvent(NULL, 'test', 1, 0, 0, &event);
    order = 0;
    printf("send to window: %d\n", (int)SendEventToEventTarget(event, GetWindowEventTarget(window)));
    ReleaseEvent(event);
    DisposeWindow(window);
    printf("valid after dispose: %d\n", IsValidWindowPtr(window));

    Rect a, b, c;
    SetRect(&a, 0, 0, 100, 50);
    SetRect(&b, 50, 25, 200, 80);
    printf("sect: %d -> %d %d %d %d\n", SectRect(&a, &b, &c), c.top, c.left, c.bottom, c.right);
    return 0;
}
