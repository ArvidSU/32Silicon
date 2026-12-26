// sdk: 10.6
// A window collapsed into the Dock: what it still answers, and drawing its Dock tile. Expected
// results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static WindowRef under, window;

static OSStatus record(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    printf(" %s", GetEventKind(event) == kEventWindowCollapsed ? "collapsed" : "expanded");
    return eventNotHandledErr;
}

static void state(const char *label)
{
    Rect r;
    pump_events(1.5);
    GetWindowBounds(window, kWindowContentRgn, &r);
    printf("\n%s: collapsed %d, visible %d, active %d, front %c, active window %c, at %d %d %d %d\n", label,
           IsWindowCollapsed(window), IsWindowVisible(window), IsWindowActive(window), ui_name(FrontWindow()),
           ui_name(ActiveNonFloatingWindow()), r.top, r.left, r.bottom, r.right);
}

static void tile(void)
{
    CGrafPtr port = NULL;
    Rect r = {1, 1, 1, 1}, part = {10, 10, 60, 60};
    RGBColor red = {0xffff, 0, 0}, seen = {1, 1, 1};
    printf("tile %d", (int)CreateQDContextForCollapsedWindowDockTile(window, &port));
    GetPortBounds(port, &r);
    printf(", %d %d %d %d, the window's own port %d", r.top, r.left, r.bottom, r.right, port == GetWindowPort(window));
    CGrafPtr old;
    GetPort(&old);
    SetPort(port);
    RGBForeColor(&red);
    PaintRect(&part);
    GetCPixel(20, 20, &seen);
    QDFlushPortBuffer(port, NULL);
    SetPort(old);
    printf(", painted %d", seen.red > 0xf000 && seen.green < 0x4000 && seen.blue < 0x4000);
    printf(", released %d\n", (int)ReleaseQDContextForCollapsedWindowDockTile(window, port));
}

int main(void)
{
    static const EventTypeSpec types[] = {{kEventClassWindow, kEventWindowCollapsed}, {kEventClassWindow, kEventWindowExpanded}};
    CGrafPtr port = NULL;
    ui_settle();
    under = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 100, 100, 300, 400, 'U');
    window = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 120, 120, 320, 420, 'W');
    InstallEventHandler(GetWindowEventTarget(window), NewEventHandlerUPP(record), 2, types, NULL, NULL);
    ShowWindow(under);
    ShowWindow(window);
    SelectWindow(window);
    state("shown");
    printf("tile of an expanded window %d %d, of no window %d\n", (int)CreateQDContextForCollapsedWindowDockTile(window, &port),
           port != NULL, (int)CreateQDContextForCollapsedWindowDockTile(NULL, &port));
    printf("collapse %d", (int)CollapseWindow(window, true));
    state("collapsed");
    tile();
    printf("expand %d", (int)CollapseWindow(window, false));
    state("expanded");
    printf("expand again %d", (int)CollapseWindow(window, false));
    state("again");
    return 0;
}
