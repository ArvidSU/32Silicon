// sdk: 10.6
// How far the mouse may take a window: DragWindow keeps the mouse and the title bar inside its limit
// and the window below the menu bar. Expected results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static WindowRef window;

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
    Point p = {(short)((r.top + r.bottom) / 2), (short)(r.right - 12)};
    return p;
}

static void drag(const char *label, const Rect *limit, short dh, short dv)
{
    Point p = place(kWindowTitleBarRgn);
    press_and_drag(p, dh, dv);
    DragWindow(window, p, limit);
    pump_events(0.2);
    Rect r;
    GetWindowBounds(window, kWindowContentRgn, &r);
    printf("drag by %d %d, %s: moved %d %d\n", dh, dv, label, r.left - 200, r.top - 200);
}

int main(void)
{
    ui_settle();
    window = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 200, 200, 400, 500, 'W');
    ShowWindow(window);
    SelectWindow(window);
    SetPortWindowPort(window);
    pump_events(0.3);

    Rect corner = {0, 0, 50, 50}, middle = {100, 100, 700, 700}, screen = {4, 4, 740, 1000}, empty = {0, 0, 0, 0},
         below_menus = {24, 4, 700, 1000};
    drag("no limit", NULL, 40, 30);
    drag("no limit", NULL, 0, -185);
    drag("a limit elsewhere", &corner, 40, 30);
    drag("inside the limit", &middle, 40, 30);
    drag("past the right", &middle, 400, 30);
    drag("past the left and top", &middle, -450, -120);
    drag("the screen", &screen, 0, -185);
    drag("below the menu bar", &below_menus, 0, -185);
    drag("an empty limit", &empty, 40, 30);
    return 0;
}
