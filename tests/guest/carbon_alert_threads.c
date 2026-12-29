// sdk: 10.6
/* A second thread shows alerts and asks for events while the main one runs the application, as Feral's older games do. */
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

enum { ALERTS = 8, WIDTH = 474, HEIGHT = 144 };
static WindowRef windows[ALERTS];
static int second_events;

static ControlRef button(WindowRef window, HIViewRef content, CFStringRef title, int left)
{
    Rect small = {0, 0, 50, 50}, best;
    SInt16 base;
    ControlRef control = NULL;
    CreatePushButtonControl(window, &small, title, &control);
    HIViewAddSubview(content, control);
    GetBestControlRect(control, &best, &base);
    HIRect frame = {{left, -40}, {best.right - best.left, best.bottom - best.top}};
    HIViewSetFrame(control, &frame);
    HILayoutInfo layout = {kHILayoutInfoVersionZero};
    HIViewGetLayoutInfo(control, &layout);
    layout.binding.right.kind = kHILayoutBindRight;
    layout.binding.bottom.kind = kHILayoutBindBottom;
    HIViewSetLayoutInfo(control, &layout);
    return control;
}

static WindowRef alert(void)
{
    WindowRef window = NULL;
    Rect low = {100, 100, 110, 100 + WIDTH}, whole = {100, 100, 100 + HEIGHT, 100 + WIDTH}, area = {20, 100, 60, WIDTH - 20};
    ControlRef text = NULL;
    HIViewRef content = NULL;
    CreateNewWindow(kMovableModalWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, &low, &window);
    HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &content);
    ControlRef ok = button(window, content, CFSTR("OK"), 384);
    button(window, content, CFSTR("Cancel"), 294);
    SetWindowDefaultButton(window, ok);
    CreateStaticTextControl(window, &area, CFSTR("Are you sure you want to quit?"), NULL, &text);
    HIViewAddSubview(content, text);
    SetWindowBounds(window, kWindowContentRgn, &whole);
    ShowWindow(window);
    return window;
}

static void *game(void *unused)
{
    for (int k = 0; k < ALERTS; ++k) {
        windows[k] = alert();
        EventTime until = GetCurrentEventTime() + 0.05;
        while (GetCurrentEventTime() < until) {
            EventRef event = NULL;
            if (ReceiveNextEvent(0, NULL, 0.002, true, &event)) continue;
            ++second_events;
            SendEventToEventTarget(event, GetEventDispatcherTarget());
            ReleaseEvent(event);
        }
    }
    EventRef quit = NULL;
    CreateEvent(NULL, 'S32t', 1, 0, kEventAttributeNone, &quit);
    PostEventToQueue(GetMainEventQueue(), quit, kEventPriorityLow);
    ReleaseEvent(quit);
    return NULL;
}

static OSStatus done(EventHandlerCallRef next, EventRef event, void *user)
{
    QuitApplicationEventLoop();
    return noErr;
}

static int drawn(int left, int top, int right, int bottom)
{
    RGBColor plain, here;
    int count = 0;
    GetCPixel(4, 4, &plain);
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            GetCPixel(x, y, &here);
            count += abs((here.red >> 8) - (plain.red >> 8)) + abs((here.blue >> 8) - (plain.blue >> 8)) > 8;
        }
    return count > 40;
}

int main(void)
{
    pthread_t thread;
    EventTypeSpec ours = {'S32t', 1};
    InstallApplicationEventHandler(NewEventHandlerUPP(done), 1, &ours, NULL, NULL);
    pthread_create(&thread, NULL, game, NULL);
    RunApplicationEventLoop();
    pthread_join(thread, NULL);
    RunCurrentEventLoop(0.2);
    int whole = 0;
    for (int k = 0; k < ALERTS; ++k) {
        SetPortWindowPort(windows[k]);
        whole += drawn(100, 20, 300, 60) && drawn(384, 84, 430, 104) && drawn(294, 84, 362, 104);
    }
    printf("alerts %d, with text and both buttons %d, events of the second thread %d\n", ALERTS, whole, second_events);
    return 0;
}
