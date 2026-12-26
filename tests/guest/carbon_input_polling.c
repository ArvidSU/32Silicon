// sdk: 10.6
// Programs that look at the mouse and keyboard in a loop instead of handling events. The mouse, its
// button and the keys are read from the devices at once; the "current event" functions follow the
// events the program has taken, and StillDown needs both. Expected results are those of Mac OS X
// 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static WindowRef window;

static void key(CGKeyCode code, bool down)
{
    CGEventRef event = CGEventCreateKeyboardEvent(NULL, code, down);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    usleep(100000);
}

static void show(const char *label)
{
    Point local, global;
    HIPoint p;
    GetMouse(&local);
    GetGlobalMouse(&global);
    HIGetMousePosition(kHICoordSpaceScreenPixel, NULL, &p);
    CGEventRef event = CGEventCreate(NULL);
    CGPoint q = CGEventGetLocation(event);
    CFRelease(event);
    printf("%s: at %d %d, %d %d, %g %g, %g %g", label, local.h, local.v, global.h, global.v, p.x, p.y, q.x, q.y);
    printf("; button %d still down %d, buttons %u and in events %u, source %d", Button(), StillDown(),
           (unsigned)GetCurrentButtonState() & 7, (unsigned)GetCurrentEventButtonState() & 7,
           CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, kCGMouseButtonLeft));
    printf("; modifiers %x and in events %x, shift in source %d, keys", (unsigned)GetCurrentKeyModifiers(),
           (unsigned)GetCurrentEventKeyModifiers(),
           (CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) & kCGEventFlagMaskShift) != 0);
    KeyMap map;
    GetKeys(map);
    const UInt8 *bytes = (const UInt8 *)map;
    for (int k = 0; k < 128; ++k)
        if (bytes[k >> 3] >> (k & 7) & 1) printf(" %d in source %d", k, CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, k));
    printf("\n");
}

static void mouse(CGEventType type, float x, float y, const char *label)
{
    RealMouse step = {type, x, y};
    real_mouse(1, &step);
    usleep(150000);
    show(label);
    pump_events(0.1);
    show("  after its event");
}

static void positions(void)
{
    Point p;
    HIPoint q;
    HIGetMousePosition(kHICoordSpace72DPIGlobal, NULL, &q);
    printf("72 dpi %g %g", q.x, q.y);
    HIGetMousePosition(kHICoordSpaceWindow, window, &q);
    printf(", window %g %g", q.x, q.y);
    HIViewRef content = NULL;
    HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &content);
    HIGetMousePosition(kHICoordSpaceView, content, &q);
    printf(", view %g %g\n", q.x, q.y);
    SetOrigin(10, 20);
    GetMouse(&p);
    printf("with an origin %d %d", p.h, p.v);
    SetOrigin(0, 0);
    CGrafPtr port;
    GDHandle device;
    GWorldPtr world = NULL;
    Rect bounds = {0, 0, 20, 20};
    NewGWorld(&world, 32, &bounds, NULL, NULL, 0);
    GetGWorld(&port, &device);
    SetGWorld(world, NULL);
    GetMouse(&p);
    printf(", in an offscreen world %d %d\n", p.h, p.v);
    SetGWorld(port, device);
    DisposeGWorld(world);
}

int main(void)
{
    window = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    ShowWindow(window);
    SelectWindow(window);
    SetPortWindowPort(window);
    pump_events(0.3);
    mouse(kCGEventMouseMoved, 200, 200, "moved");
    positions();
    mouse(kCGEventLeftMouseDown, 200, 200, "pressed");
    mouse(kCGEventLeftMouseDragged, 210, 205, "dragged");
    mouse(kCGEventLeftMouseUp, 210, 205, "released");
    mouse(kCGEventRightMouseDown, 210, 205, "right pressed");
    mouse(kCGEventRightMouseUp, 210, 205, "right released");

    key(56, true);
    show("shift");
    pump_events(0.1);
    show("  after its event");
    key(0, true);
    show("shift and a");
    key(0, false);
    show("a released");
    key(56, false);
    show("shift released");
    pump_events(0.1);
    show("  after its event");

    RealMouse click[] = {{kCGEventLeftMouseDown, 210, 205}, {kCGEventLeftMouseUp, 210, 205}};
    real_mouse(2, click);
    usleep(200000);
    int button = Button(), still = StillDown(), wait = WaitMouseUp();
    printf("a click in the queue: button %d still down %d wait %d\n", button, still, wait);
    pump_events(0.2);

    RealMouse drag[] = {{kCGEventLeftMouseDown, 210, 205}, {kCGEventLeftMouseDragged, 220, 205},
                        {kCGEventLeftMouseDragged, 230, 205}, {kCGEventLeftMouseUp, 230, 205}};
    real_mouse(4, drag);
    EventTypeSpec down = {kEventClassMouse, kEventMouseDown};
    EventRef event = NULL;
    OSStatus err = ReceiveNextEvent(1, &down, 2, true, &event);
    printf("mouse down %d", (int)err);
    if (event) ReleaseEvent(event);
    EventTime until = GetCurrentEventTime() + 2;
    int farthest = 0;
    while (StillDown() && GetCurrentEventTime() < until) {
        Point p;
        GetMouse(&p);
        if (p.h > farthest) farthest = p.h;
    }
    printf(", followed to %d, let go in time %d", farthest, GetCurrentEventTime() < until);
    printf(", wait %d, still down %d\n", WaitMouseUp(), StillDown());
    pump_events(0.2);

    real_mouse(4, drag);
    usleep(30000);
    until = GetCurrentEventTime() + 2;
    int turns = 0;
    while (Button() && GetCurrentEventTime() < until) ++turns;
    printf("polled the button %d, ended by itself %d\n", turns > 0, GetCurrentEventTime() < until);
    return 0;
}
