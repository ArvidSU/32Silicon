// sdk: 10.6
// Hit testing and mouse tracking driven by the mouse (docs/specs/carbon-windows.md,
// Phase 3; docs/specs/carbon-ui.md, "Tracking loops"). Expected results come from documentation:
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 4: FindWindow's part codes (inContent 3,
//   inDrag 4, inGrow 5, inGoAway 6, inZoomIn 7 "window in standard state", inZoomOut 8 "window in
//   user state"; theWindow NIL outside windows); TrackGoAway and TrackBox ("TRUE if the cursor is
//   within the close region [zoom region]"); DragWindow (moves the window by the mouse's travel, and
//   keeps the mouse inside boundsRect); GrowWindow (height in the high-order word,
//   width in the low-order word, sizeRect holding minimum and maximum lengths; the caller then calls
//   SizeWindow); ZoomWindow (inZoomOut to the standard state, inZoomIn back to the user state);
//   DragGrayRgn (vertical difference in the high word, horizontal in the low word, both $8000 when
//   released outside slopRect, all points local to the current port); PinRect ("edge minus 1" past the right or bottom edge).
// - Carbon Window Manager Reference: inCollapseBox 11; ResizeWindow ("there is no need to follow
//   this call with a call to SizeWindow", outNewContentRect in global coordinates);
//   IsWindowInStandardState; DragWindow's boundsRect is obeyed in Mac OS X 10.3 and later.
// - CarbonEvents.h: TrackMouseLocation (location "in terms of local coordinates of this port", -1
//   for global coordinates), TrackMouseLocationWithOptions (kMouseTrackingTimedOut,
//   kTrackMouseLocationOptionDontConsumeMouseUp leaves the mouse-up in the queue), TrackMouseRegion
//   (kMouseTrackingMouseEntered/Exited without a pressed button, ioWasInRgn updated);
//   CreateMouseTrackingRegion (kEventMouseEntered/Exited; a NULL target means the owning window,
//   Carbon Event Manager Reference) and its ID and refcon accessors; kEventWindowClickCloseRgn ("The
//   standard window handler responds to this event by tracking the click in the close button. If the
//   mouse is released while still in the button, the standard window handler generates ...
//   kEventWindowClose"); kEventWindowClickDragRgn (the standard handler calls DragWindow);
//   kEventWindowZoomed ("sent by ZoomWindow and ZoomWindowIdeal").
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static void press(short h, short v)
{
    RealMouse down[] = {{kCGEventMouseMoved, h, v}, {kCGEventLeftMouseDown, h, v}};
    real_mouse(2, down);
    pump_events(0.25);
}

static void drag_to(short h, short v)
{
    RealMouse steps[] = {{kCGEventLeftMouseDragged, h, v}, {kCGEventLeftMouseDragged, h, v}, {kCGEventLeftMouseUp, h, v}};
    real_mouse(3, steps);
}

static void one(CGEventType type, short h, short v)
{
    RealMouse step[] = {{type, h, v}};
    real_mouse(1, step);
}

static Point centre(WindowRef w, WindowRegionCode code)
{
    Rect r;
    GetWindowBounds(w, code, &r);
    Point p = {(short)((r.top + r.bottom) / 2), (short)((r.left + r.right) / 2)};
    return p;
}

static void find(const char *label, Point p, WindowRef expect)
{
    WindowRef w = (WindowRef)1;
    WindowPartCode part = FindWindow(p, &w);
    printf("find %s: part %d, window %s\n", label, part, w == expect ? "right" : w ? "other" : "NULL");
}

static char events[64];
static int nevents;

static OSStatus recorder(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    UInt32 kind = GetEventKind(event);
    if (GetEventClass(event) == kEventClassMouse) {
        MouseTrackingRef ref = NULL;
        GetEventParameter(event, kEventParamMouseTrackingRef, typeMouseTrackingRef, NULL, sizeof(ref), NULL, &ref);
        if (nevents < 60) events[nevents++] = kind == kEventMouseEntered ? (ref ? 'E' : 'e') : (ref ? 'X' : 'x');
    } else if (nevents < 60) {
        events[nevents++] = kind == kEventWindowClickCloseRgn ? 'c'
                          : kind == kEventWindowClose        ? 'C'
                          : kind == kEventWindowClickDragRgn ? 'd'
                          : kind == kEventWindowZoomed       ? 'Z'
                                                             : '?';
    }
    events[nevents] = 0;
    return eventNotHandledErr;
}

int main(void)
{
    ui_settle();
    WindowRef w = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 100, 100, 300, 400, 'W');
    ShowWindow(w);
    EventTypeSpec kinds[] = {{kEventClassWindow, kEventWindowZoomed},
                             {kEventClassMouse, kEventMouseEntered},
                             {kEventClassMouse, kEventMouseExited}};
    InstallEventHandler(GetWindowEventTarget(w), NewEventHandlerUPP(recorder), 3, kinds, NULL, NULL);
    SelectWindow(w);
    pump_events(0.3);

    Point p = {150, 150};
    find("content", p, w);
    find("close box", centre(w, kWindowCloseBoxRgn), w);
    find("zoom box", centre(w, kWindowZoomBoxRgn), w);
    find("collapse box", centre(w, kWindowCollapseBoxRgn), w);
    find("grow box", centre(w, kWindowGrowRgn), w);
    Rect title;
    GetWindowBounds(w, kWindowTitleBarRgn, &title);
    Point drag = {(short)((title.top + title.bottom) / 2), (short)(title.right - 12)};
    find("title bar", drag, w);
    Point desk = {500, 20};
    find("desk", desk, NULL);

    Point close = centre(w, kWindowCloseBoxRgn);
    press(close.h, close.v);
    drag_to(close.h, close.v);
    printf("track go away released inside %d\n", TrackGoAway(w, close));
    press(close.h, close.v);
    drag_to(close.h + 40, close.v + 40);
    printf("track go away released outside %d, button %d\n", TrackGoAway(w, close), Button());
    Point zoom = centre(w, kWindowZoomBoxRgn);
    press(zoom.h, zoom.v);
    drag_to(zoom.h, zoom.v);
    printf("track box released inside %d\n", TrackBox(w, zoom, inZoomOut));

    press(drag.h, drag.v);
    drag_to(drag.h + 30, drag.v + 20);
    DragWindow(w, drag, NULL);
    pump_events(0.2);
    Rect r;
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect("dragged", &r);
    GetWindowBounds(w, kWindowTitleBarRgn, &title);
    drag.v = (short)((title.top + title.bottom) / 2);
    drag.h = (short)(title.right - 12);
    Rect limit;
    SetRect(&limit, 100, 100, 400, 700);
    press(drag.h, drag.v);
    drag_to(drag.h - 380, drag.v - 60);
    DragWindow(w, drag, &limit);
    pump_events(0.2);
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect("dragged beyond the limit", &r);
    drag.v = (short)(r.top - 11);
    drag.h = (short)(r.right - 12);
    press(drag.h, drag.v);
    drag_to(drag.h + 200, 5);
    DragWindow(w, drag, NULL);
    pump_events(0.2);
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect("dragged over the menu bar", &r);

    Point grow = centre(w, kWindowGrowRgn);
    Rect size;
    SetRect(&size, 100, 100, 1000, 1000);
    press(grow.h, grow.v);
    drag_to(grow.h + 50, grow.v + 40);
    long grown = GrowWindow(w, grow, &size);
    GetWindowBounds(w, kWindowContentRgn, &r);
    printf("grow: width %ld height %ld, window unchanged %d\n", grown & 0xFFFF, (grown >> 16) & 0xFFFF,
           r.right - r.left == 300 && r.bottom - r.top == 200);
    press(grow.h, grow.v);
    drag_to(grow.h, grow.v);
    printf("grow without moving %ld\n", GrowWindow(w, grow, &size));
    press(grow.h, grow.v);
    drag_to(grow.h - 250, grow.v - 180);
    grown = GrowWindow(w, grow, &size);
    printf("grow to the minimum: width %ld height %ld\n", grown & 0xFFFF, (grown >> 16) & 0xFFFF);
    Rect resized;
    press(grow.h, grow.v);
    drag_to(grow.h - 20, grow.v - 10);
    Boolean changed = ResizeWindow(w, grow, &size, &resized);
    GetWindowBounds(w, kWindowContentRgn, &r);
    printf("resize %d, new content matches %d:", changed, EqualRect(&r, &resized));
    ui_rect("", &r);

    Rect before = r, standard;
    SetRect(&standard, 50, 50, 650, 450);
    SetWindowStandardState(w, &standard);
    printf("in standard state %d\n", IsWindowInStandardState(w, NULL, NULL));
    nevents = 0;
    ZoomWindow(w, inZoomOut, false);
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect("zoomed out", &r);
    printf("zoomed event %d, in standard state %d\n", strchr(events, 'Z') != NULL, IsWindowInStandardState(w, NULL, NULL));
    find("zoom box when zoomed out", centre(w, kWindowZoomBoxRgn), w);
    ZoomWindow(w, inZoomIn, false);
    GetWindowBounds(w, kWindowContentRgn, &r);
    printf("zoomed back to the user state %d", EqualRect(&r, &before));
    ui_rect("", &r);

    SetPortWindowPort(w);
    Point local = {0, 0};
    MouseTrackingResult result = 0;
    press(r.left + 20, r.top + 20);
    one(kCGEventLeftMouseDragged, r.left + 25, r.top + 15);
    TrackMouseLocation(NULL, &local, &result);
    printf("track mouse location: result %d at %d %d\n", (int)result, local.v, local.h);
    one(kCGEventLeftMouseUp, r.left + 30, r.top + 20);
    TrackMouseLocation((GrafPtr)-1, &local, &result);
    printf("track mouse location global: result %d at %d %d\n", (int)result, local.v - r.top, local.h - r.left);
    OSStatus err = TrackMouseLocationWithOptions(NULL, 0, 0.1, &local, NULL, &result);
    printf("with a timeout %d result %d\n", (int)err, (int)result);
    press(r.left + 5, r.top + 5);
    err = TrackMouseLocationWithOptions(NULL, 0, 0.1, &local, NULL, &result);
    printf("with a timeout and the button down %d result %d\n", (int)err, (int)result);
    one(kCGEventLeftMouseUp, r.left + 5, r.top + 5);
    TrackMouseLocationWithOptions(NULL, kTrackMouseLocationOptionDontConsumeMouseUp, 1.0, &local, NULL, &result);
    EventTypeSpec up = {kEventClassMouse, kEventMouseUp};
    EventRef kept = NULL;
    printf("mouse up kept: result %d, queued %d\n", (int)result, ReceiveNextEvent(1, &up, 0, true, &kept) == noErr);
    if (kept) ReleaseEvent(kept);
    RgnHandle area = NewRgn();
    SetRectRgn(area, 600, 600, 700, 700);
    Boolean was_in = false;
    one(kCGEventMouseMoved, 650, 650);
    TrackMouseRegion((GrafPtr)-1, area, &was_in, &result);
    printf("track mouse region: result %d, in %d\n", (int)result, was_in);
    one(kCGEventMouseMoved, 800, 800);
    TrackMouseRegion((GrafPtr)-1, area, &was_in, &result);
    printf("track mouse region: result %d, in %d\n", (int)result, was_in);

    RgnHandle zone = NewRgn();
    SetRectRgn(zone, 10, 10, 50, 50);
    MouseTrackingRegionID id = {'S32t', 7};
    MouseTrackingRef tracking = NULL;
    err = CreateMouseTrackingRegion(w, zone, NULL, kMouseTrackingOptionsLocalClip, id, (void *)0x1234, NULL, &tracking);
    MouseTrackingRegionID got_id = {0, 0};
    void *refcon = NULL;
    GetMouseTrackingRegionID(tracking, &got_id);
    GetMouseTrackingRegionRefCon(tracking, &refcon);
    printf("tracking region %d: id %d %d, refcon %p\n", (int)err, got_id.signature == 'S32t', (int)got_id.id, refcon);
    nevents = 0;
    one(kCGEventMouseMoved, r.left + 20, r.top + 20);
    pump_events(0.2);
    one(kCGEventMouseMoved, r.left + 120, r.top + 120);
    pump_events(0.2);
    SetMouseTrackingRegionEnabled(tracking, false);
    one(kCGEventMouseMoved, r.left + 20, r.top + 20);
    pump_events(0.2);
    printf("tracking events %s\n", events);
    printf("release tracking region %d\n", (int)ReleaseMouseTrackingRegion(tracking));

    Rect pin;
    SetRect(&pin, 0, 0, 100, 100);
    Point outside = {150, -20}, inside = {50, 60};
    long pinned = PinRect(&pin, outside);
    printf("pin outside %ld %ld, inside %ld %ld\n", (pinned >> 16) & 0xFFFF, pinned & 0xFFFF, (PinRect(&pin, inside) >> 16) & 0xFFFF,
           PinRect(&pin, inside) & 0xFFFF);
    RgnHandle outline = NewRgn();
    SetRectRgn(outline, 40, 40, 80, 80);
    Point start = {50, 60};
    Rect bounds, slop;
    SetRect(&bounds, 0, 0, 2000, 2000);
    SetRect(&slop, 0, 0, 2000, 2000);
    Point released_at = {(short)(start.v + 25), (short)(start.h + 15)};
    LocalToGlobal(&released_at);
    Point pressed_at = start;
    LocalToGlobal(&pressed_at);
    press(pressed_at.h, pressed_at.v);
    drag_to(released_at.h, released_at.v);
    long moved = DragGrayRgn(outline, start, &bounds, &slop, noConstraint, NULL);
    printf("drag gray region %ld %ld\n", (moved >> 16) & 0xFFFF, moved & 0xFFFF);
    SetRect(&bounds, 0, 0, 100, 100);
    SetRect(&slop, 0, 0, 120, 120);
    press(pressed_at.h, pressed_at.v);
    drag_to(900, 700);
    printf("drag gray region outside the slop %08lx\n", (unsigned long)DragGrayRgn(outline, start, &bounds, &slop,
                                                                                 noConstraint, NULL));

    WindowRef s = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute,
                            400, 500, 600, 800, 'S');
    EventTypeSpec clicks[] = {{kEventClassWindow, kEventWindowClickCloseRgn},
                              {kEventClassWindow, kEventWindowClose},
                              {kEventClassWindow, kEventWindowClickDragRgn}};
    InstallEventHandler(GetWindowEventTarget(s), NewEventHandlerUPP(recorder), 3, clicks, NULL, NULL);
    ShowWindow(s);
    SelectWindow(s);
    pump_events(0.3);
    GetWindowBounds(s, kWindowTitleBarRgn, &title);
    drag.v = (short)((title.top + title.bottom) / 2);
    drag.h = (short)(title.right - 12);
    nevents = 0;
    RealMouse dragging[] = {{kCGEventMouseMoved, drag.h, drag.v}, {kCGEventLeftMouseDown, drag.h, drag.v},
                            {kCGEventLeftMouseDragged, drag.h + 5, drag.v + 5},
                            {kCGEventLeftMouseDragged, drag.h + 10, drag.v + 10},
                            {kCGEventLeftMouseUp, drag.h + 10, drag.v + 10}};
    real_mouse(5, dragging);
    pump_events(0.6);
    GetWindowBounds(s, kWindowContentRgn, &r);
    printf("standard handler drag %s:", events);
    ui_rect("", &r);
    close = centre(s, kWindowCloseBoxRgn);
    nevents = 0;
    RealMouse click[] = {{kCGEventMouseMoved, close.h, close.v}, {kCGEventLeftMouseDown, close.h, close.v},
                         {kCGEventLeftMouseUp, close.h, close.v}};
    real_mouse(3, click);
    pump_events(0.5);
    printf("standard handler close %s, window gone %d\n", events, !IsValidWindowPtr(s));
    return 0;
}
