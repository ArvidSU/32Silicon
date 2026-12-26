// sdk: 10.6
// How far the mouse may take a window's size or an outline: GrowWindow keeps a changed size inside
// its limits, DragGrayRgn pins the mouse to its limit until it leaves the slop, and points are local
// to a port whose origin was moved. Expected results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static WindowRef window;
static int actions;

static pascal void action(void) { ++actions; }

static void press_and_drag(Point p, short dh, short dv)
{
    RealMouse down[] = {{kCGEventMouseMoved, p.h, p.v}, {kCGEventLeftMouseDown, p.h, p.v}};
    real_mouse(2, down);
    pump_events(0.15);
    RealMouse drag[] = {{kCGEventLeftMouseDragged, p.h + dh, p.v + dv}, {kCGEventLeftMouseDragged, p.h + dh, p.v + dv},
                        {kCGEventLeftMouseUp, p.h + dh, p.v + dv}};
    real_mouse(3, drag);
}

static Point place(WindowRegionCode region)
{
    Rect r = {200, 200, 400, 500};
    SetWindowBounds(window, kWindowContentRgn, &r);
    pump_events(0.1);
    GetWindowBounds(window, region, &r);
    Point p = {(short)((r.top + r.bottom) / 2),
               region == kWindowGrowRgn ? (short)((r.left + r.right) / 2) : (short)(r.right - 12)};
    return p;
}

static void grow(const char *label, const Rect *limits, short dh, short dv)
{
    Point p = place(kWindowGrowRgn);
    press_and_drag(p, dh, dv);
    long size = GrowWindow(window, p, limits);
    pump_events(0.2);
    printf("grow by %d %d, %s: %ld x %ld\n", dh, dv, label, size & 0xFFFF, size >> 16);
}

static void drag_outline(const char *label, short dh, short dv, const Rect *limit, const Rect *slop, short axis,
                         DragGrayRgnUPP proc)
{
    RgnHandle region = NewRgn();
    SetRectRgn(region, 60, 60, 120, 100);
    Point start = {80, 90}, p = start;
    LocalToGlobal(&p);
    press_and_drag(p, dh, dv);
    actions = 0;
    long moved = DragGrayRgn(region, start, limit, slop, axis, proc);
    printf("outline by %d %d, %s: %d %d, action %d\n", dh, dv, label, (short)(moved & 0xFFFF), (short)(moved >> 16),
           actions > 0);
    pump_events(0.2);
    DisposeRgn(region);
}

int main(void)
{
    ui_settle();
    window = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 200, 200, 400, 500, 'W');
    ShowWindow(window);
    SelectWindow(window);
    SetPortWindowPort(window);
    pump_events(0.3);

    Rect sizes = {100, 100, 1000, 1000}, larger = {250, 350, 1000, 1000}, smaller = {100, 100, 300, 400};
    grow("not moved", &sizes, 0, 0);
    grow("inside the limits", &sizes, 20, 30);
    grow("below the minimum", &sizes, -250, -150);
    grow("not moved from below the minimum", &larger, 0, 0);
    grow("above the maximum", &smaller, 150, 150);
    grow("no limits", NULL, 20, 20);

    Rect all = {-1000, -1000, 2000, 2000}, limit = {0, 0, 150, 200}, slop = {-20, -20, 170, 220};
    place(kWindowTitleBarRgn);
    drag_outline("free", 15, 25, &all, &all, noConstraint, NULL);
    drag_outline("across", 15, 25, &all, &all, hAxisOnly, NULL);
    drag_outline("up and down", 15, 25, &all, &all, vAxisOnly, NewDragGrayRgnUPP(action));
    drag_outline("inside the limit", 95, 65, &limit, &all, noConstraint, NULL);
    drag_outline("in the slop", -100, -90, &limit, &slop, noConstraint, NULL);
    drag_outline("outside the slop", 180, 20, &limit, &slop, noConstraint, NULL);
    SetOrigin(10, 20);
    drag_outline("with an origin", 15, 25, &all, &all, noConstraint, NULL);

    Point point = {210, 230}, where = {0, 0};
    RealMouse down[] = {{kCGEventMouseMoved, point.h, point.v}, {kCGEventLeftMouseDown, point.h, point.v}},
              up[] = {{kCGEventLeftMouseUp, point.h, point.v}};
    real_mouse(2, down);
    pump_events(0.25);
    real_mouse(1, up);
    MouseTrackingResult result = 0;
    TrackMouseLocation(NULL, &where, &result);
    printf("tracked with an origin: result %d at %d %d\n", result, where.h, where.v);
    return 0;
}
