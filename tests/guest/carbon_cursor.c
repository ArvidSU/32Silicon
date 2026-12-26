// sdk: 10.6
// The mouse cursor as a program sees it: moving it, taking the mouse away from it, how far the mouse
// moved, and hiding and showing it with QuickDraw and with Quartz Display Services. Expected results
// are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static void where(const char *label)
{
    CGEventRef event = CGEventCreate(NULL);
    CGPoint at = CGEventGetLocation(event);
    int32_t x = 99, y = 99;
    Point global;
    CFRelease(event);
    CGGetLastMouseDelta(&x, &y);
    GetGlobalMouse(&global);
    printf("%s: at %g %g, %d %d, moved by %d %d\n", label, at.x, at.y, global.h, global.v, (int)x, (int)y);
}

static OSStatus record(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    HIPoint at = {0, 0}, delta = {0, 0};
    GetEventParameter(event, kEventParamMouseLocation, typeHIPoint, NULL, sizeof(at), NULL, &at);
    GetEventParameter(event, kEventParamMouseDelta, typeHIPoint, NULL, sizeof(delta), NULL, &delta);
    printf("%s %g %g by %g %g\n", GetEventKind(event) == kEventMouseMoved ? "moved to" : "dragged to", at.x, at.y, delta.x,
           delta.y);
    return eventNotHandledErr;
}

static void move(float h, float v, int dx, int dy)
{
    CGEventRef event = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved, CGPointMake(h, v), 0);
    CGEventSetIntegerValueField(event, kCGMouseEventDeltaX, dx);
    CGEventSetIntegerValueField(event, kCGMouseEventDeltaY, dy);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    pump_events(0.2);
}

static void moving(void)
{
    CGDirectDisplayID display = CGMainDisplayID();
    move(200, 200, 3, 4);
    where("after moving");
    where("asked again");
    move(230, 215, 0, 0);
    where("moved without a distance");
    printf("warp %d\n", (int)CGWarpMouseCursorPosition(CGPointMake(300, 310)));
    pump_events(0.2);
    where("warped");
    printf("move the cursor to a point %d", (int)CGDisplayMoveCursorToPoint(display, CGPointMake(250, 260)));
    pump_events(0.2);
    printf(", on an unknown display %d\n", (int)CGDisplayMoveCursorToPoint(12345, CGPointMake(1, 1)));
    where("there");
    CGWarpMouseCursorPosition(CGPointMake(-50, 99999));
    CGEventRef event = CGEventCreate(NULL);
    CGPoint at = CGEventGetLocation(event);
    CFRelease(event);
    printf("warped off the screen: left edge %d, bottom %d\n", at.x == 0, at.y == CGDisplayPixelsHigh(display) - 1);
    CGWarpMouseCursorPosition(CGPointMake(300, 300));

    printf("take the mouse away %d\n", (int)CGAssociateMouseAndMouseCursorPosition(false));
    move(300, 300, 7, -4);
    where("moved while away");
    CGWarpMouseCursorPosition(CGPointMake(350, 360));
    where("warped while away");
    printf("back again %d\n", (int)CGAssociateMouseAndMouseCursorPosition(true));
    move(360, 350, 10, -10);
    where("moved again");
}

static void visible(const char *label)
{
    pump_events(0.15);
    printf("%s%s %d", *label == '\n' ? "\n" : ", ", *label == '\n' ? label + 1 : label, CGCursorIsVisible());
}

static void hiding(void)
{
    CGDirectDisplayID display = CGMainDisplayID();
    printf("quickdraw: at first %d", CGCursorIsVisible());
    HideCursor();
    visible("hidden");
    ShowCursor();
    visible("shown");
    ShowCursor();
    HideCursor();
    visible("hidden after a show too many");
    InitCursor();
    visible("reset");

    CGError hid = CGDisplayHideCursor(display);
    visible("\nquartz: hidden");
    CGError shown = CGDisplayShowCursor(display);
    visible("shown");
    CGDisplayShowCursor(display);
    CGDisplayHideCursor(display);
    visible("hidden after a show too many");
    InitCursor();
    visible("reset by quickdraw");
    printf(", errors %d %d, on an unknown display %d", (int)hid, (int)shown, (int)CGDisplayHideCursor(12345));
    visible("hidden");
    CGDisplayShowCursor(display);

    HideCursor();
    CGDisplayHideCursor(display);
    visible("\nboth: hidden");
    CGDisplayShowCursor(display);
    visible("shown by quartz");
    ShowCursor();
    visible("shown by both");
    Rect area = {0, 0, 10, 10};
    ShieldCursor(&area, (Point){0, 0});
    ShowCursor();
    visible("shielded and shown");

    HideCursor();
    SetThemeCursor(kThemeWatchCursor);
    visible("\nchanged while hidden");
    ShowCursor();
    visible("shown");
    SetThemeCursor(kThemeArrowCursor);
    ObscureCursor();
    visible("obscured");
    ShowCursor();
    visible("still obscured after a show");
    InitCursor();
    visible("reset");
    ObscureCursor();
    visible("\nobscured");
    printf("\n");
    move(200, 200, -10, -10);
    printf("shown when the mouse moves %d\n", CGCursorIsVisible());
    InitCursor();
    HideCursor();
    HideCursor();
    ShowCursor();
    pump_events(0.15);
    printf("hidden twice and shown once %d\n", CGCursorIsVisible());
    ShowCursor();
    pump_events(0.15);
    printf("hidden twice and shown twice %d\n", CGCursorIsVisible());
    InitCursor();
}

static void settings(void)
{
    CGEventRef event = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, CGPointMake(12.5, 34.25), 0);
    CGPoint at = CGEventGetLocation(event), up = CGEventGetUnflippedLocation(event);
    printf("event at %g %g, from the bottom %g %d", at.x, at.y, up.x, up.y == CGDisplayPixelsHigh(CGMainDisplayID()) - at.y);
    CGEventSetLocation(event, CGPointMake(-3, 7000));
    at = CGEventGetLocation(event);
    printf(", set to %g %g, type %d\n", at.x, at.y, (int)CGEventGetType(event));
    CFRelease(event);
    Boolean old = 9;
    printf("coalescing %d, off %d", IsMouseCoalescingEnabled(), (int)SetMouseCoalescingEnabled(false, &old));
    printf(" was %d, now %d", old, IsMouseCoalescingEnabled());
    SetMouseCoalescingEnabled(true, NULL);
    printf(", on again %d\n", IsMouseCoalescingEnabled());
    printf("suppression %d %d %d\n", (int)CGSetLocalEventsSuppressionInterval(0),
           (int)CGSetLocalEventsFilterDuringSuppressionState(kCGEventFilterMaskPermitAllEvents,
                                                             kCGEventSuppressionStateSuppressionInterval),
           (int)CGEnableEventStateCombining(true));
}

int main(void)
{
    ui_settle();
    WindowRef window = ui_window(kDocumentWindowClass, 0, 100, 100, 500, 700, 'W');
    ShowWindow(window);
    SelectWindow(window);
    pump_events(0.3);
    static const EventTypeSpec types[] = {{kEventClassMouse, kEventMouseMoved}, {kEventClassMouse, kEventMouseDragged}};
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(record), 2, types, NULL, NULL);
    moving();
    hiding();
    settings();
    return 0;
}
