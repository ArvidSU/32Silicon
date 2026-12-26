#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int in_timer;

static pascal OSStatus app_event(EventHandlerCallRef next, EventRef event, void *context)
{
    UInt32 cls = GetEventClass(event), kind = GetEventKind(event);
    if (cls == kEventClassAppleEvent) printf("%s: apple event\n", in_timer ? "in the timer" : "before the timer");
    else if (kind == kEventAppActivated) printf("%s: activated\n", in_timer ? "in the timer" : "before the timer");
    return eventNotHandledErr;
}

static pascal void fired(EventLoopTimerRef timer, void *context)
{
    ProcessSerialNumber me = {0, kCurrentProcess};
    Rect bounds = {100, 100, 300, 400};
    WindowRef window = NULL;
    double end;

    in_timer = 1;
    printf("the timer fires\n");
    SetFrontProcess(&me);
    usleep(300000);
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, &bounds, &window);
    printf("focus window before it is shown: %s\n", GetUserFocusWindow() ? "yes" : "no");
    ShowWindow(window);
    printf("focus window once it is shown: %s\n", GetUserFocusWindow() == window ? "yes" : "no");
    for (end = GetCurrentEventTime() + 1.5; GetCurrentEventTime() < end;) {
        EventRef event;
        if (ReceiveNextEvent(0, NULL, 0.05, true, &event) != noErr) continue;
        SendEventToEventTarget(event, GetEventDispatcherTarget());
        ReleaseEvent(event);
    }
    printf("focus window at the end: %s\n", GetUserFocusWindow() == window ? "yes" : "no");
    exit(0);
}

int main(int argc, char **argv)
{
    const EventTypeSpec types[] = {{kEventClassApplication, kEventAppActivated}, {kEventClassAppleEvent, kEventAppleEvent}};
    InstallApplicationEventHandler(NewEventHandlerUPP(app_event), 2, types, NULL, NULL);
    InstallEventLoopTimer(GetMainEventLoop(), 0, 0, NewEventLoopTimerUPP(fired), NULL, NULL);
#ifdef POLLS
    for (;;) {
        EventRef event;
        if (ReceiveNextEvent(0, NULL, 0, true, &event) != noErr) continue;
        SendEventToEventTarget(event, GetEventDispatcherTarget());
        ReleaseEvent(event);
    }
#else
    RunApplicationEventLoop();
#endif
    return 1;
}
