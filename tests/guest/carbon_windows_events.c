// sdk: 10.6
// The Carbon events the Window Manager sends while windows are shown, hidden, moved, resized,
// collapsed, activated, focused, updated, closed and disposed, and the standard window handler's
// update path (docs/specs/carbon-windows.md, Phases 1 and 2; docs/specs/carbon-ui.md, "Event
// model"). Expected results come from documentation only:
// - CarbonEvents.h (10.6 SDK), the kEventClassWindow comments: kEventWindowUpdate ("The standard
//   window handler responds to this event by calling BeginUpdate and SetPort, sending a
//   kEventWindowDrawContent event, and calling EndUpdate"); kEventWindowDrawContent ("you will also
//   receive this event right before a window is made visible"); kEventWindowShowing/Shown,
//   Hiding/Hidden; "kEventWindowHidden first, then kEventWindowClosed" for a window being
//   destroyed; kEventWindowBoundsChanging ("sent before all changes to a window's bounds ... An
//   event handler may alter the kEventParamCurrentBounds parameter", "the
//   kWindowBoundsChangeUserDrag/Resize attribute bits will not be set" for API calls) and
//   kEventWindowBoundsChanged; kEventWindowCollapsing/Collapsed/Expanding/Expanded;
//   kEventWindowActivated/Deactivated ("sent to any window that is activated, regardless of whether
//   the window has the standard handler installed"); kEventWindowClose ("The standard window handler
//   responds to this event by calling DisposeWindow").
// - MacWindows.h: SetUserFocusWindow ("the kEventWindowFocusAcquired Carbon event will be sent to
//   the newly focused window, and the kEventWindowFocusRelinquish Carbon event will be sent to the
//   previously focused window"); ActivateWindow ("hiliting the window frame and sending an activate
//   event"); BeginUpdate ("copies the window's update region into the window's GrafPort's visible
//   region, and then clears the update region") and EndUpdate ("restores the original visible
//   region").
// - Carbon Window Manager Reference, ShowWindow: for non-compositing windows the Window Manager
//   sends kEventWindowDrawContent and, if it is not handled, generates an update event.
// - CarbonEvents.h, QuitApplicationEventLoop: "This routine is used to quit the
//   RunApplicationEventLoop function."
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static char seen[64];
static int nseen;
static int draw_visible = -1, draw_port_ok = -1, draw_handles = 1;
static Rect draw_vis;
static int force_width;

static char code(UInt32 kind)
{
    switch (kind) {
    case kEventWindowShowing: return 's';
    case kEventWindowShown: return 'S';
    case kEventWindowHiding: return 'h';
    case kEventWindowHidden: return 'H';
    case kEventWindowActivated: return 'A';
    case kEventWindowDeactivated: return 'D';
    case kEventWindowDrawContent: return 'd';
    case kEventWindowBoundsChanging: return 'b';
    case kEventWindowBoundsChanged: return 'B';
    case kEventWindowCollapsing: return 'c';
    case kEventWindowCollapsed: return 'C';
    case kEventWindowExpanding: return 'e';
    case kEventWindowExpanded: return 'E';
    case kEventWindowClosed: return 'X';
    case kEventWindowFocusAcquired: return 'F';
    case kEventWindowFocusRelinquish: return 'f';
    default: return '?';
    }
}

static UInt32 changing_attributes, changed_attributes;

static OSStatus recorder(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    UInt32 kind = GetEventKind(event);
    if (nseen < 60) {
        seen[nseen++] = (char)(long)user;
        seen[nseen++] = code(kind);
    }
    seen[nseen] = 0;
    if (kind == kEventWindowBoundsChanging) {
        GetEventParameter(event, kEventParamAttributes, typeUInt32, NULL, sizeof(changing_attributes), NULL,
                          &changing_attributes);
        if (force_width) {
            Rect r;
            GetEventParameter(event, kEventParamCurrentBounds, typeQDRectangle, NULL, sizeof(r), NULL, &r);
            r.right = (short)(r.left + force_width);
            SetEventParameter(event, kEventParamCurrentBounds, typeQDRectangle, sizeof(r), &r);
            return noErr;
        }
    }
    if (kind == kEventWindowBoundsChanged)
        GetEventParameter(event, kEventParamAttributes, typeUInt32, NULL, sizeof(changed_attributes), NULL,
                          &changed_attributes);
    if (kind == kEventWindowDrawContent) {
        WindowRef w = NULL;
        GetEventParameter(event, kEventParamDirectObject, typeWindowRef, NULL, sizeof(w), NULL, &w);
        GrafPtr port = NULL;
        GetPort(&port);
        draw_visible = IsWindowVisible(w);
        draw_port_ok = port == GetWindowPort(w);
        RgnHandle vis = NewRgn();
        GetPortVisibleRegion(GetWindowPort(w), vis);
        GetRegionBounds(vis, &draw_vis);
        DisposeRgn(vis);
        return draw_handles ? noErr : eventNotHandledErr;
    }
    return eventNotHandledErr;
}

static void watch(WindowRef w, char name)
{
    static const EventTypeSpec kinds[] = {
        {kEventClassWindow, kEventWindowShowing},     {kEventClassWindow, kEventWindowShown},
        {kEventClassWindow, kEventWindowHiding},      {kEventClassWindow, kEventWindowHidden},
        {kEventClassWindow, kEventWindowActivated},   {kEventClassWindow, kEventWindowDeactivated},
        {kEventClassWindow, kEventWindowDrawContent}, {kEventClassWindow, kEventWindowBoundsChanging},
        {kEventClassWindow, kEventWindowBoundsChanged}, {kEventClassWindow, kEventWindowCollapsing},
        {kEventClassWindow, kEventWindowCollapsed},   {kEventClassWindow, kEventWindowExpanding},
        {kEventClassWindow, kEventWindowExpanded},    {kEventClassWindow, kEventWindowClosed},
        {kEventClassWindow, kEventWindowFocusAcquired}, {kEventClassWindow, kEventWindowFocusRelinquish},
    };
    InstallEventHandler(GetWindowEventTarget(w), NewEventHandlerUPP(recorder), sizeof(kinds) / sizeof(kinds[0]),
                        kinds, (void *)(long)name, NULL);
}

static void reset(void)
{
    nseen = 0;
    seen[0] = 0;
}

static int before(char a, char b)
{
    const char *pa = NULL, *pb = NULL;
    for (int k = 1; k < nseen; k += 2) {
        if (seen[k] == a && !pa) pa = seen + k;
        if (seen[k] == b && !pb) pb = seen + k;
    }
    return pa && pb && pa < pb;
}

static int has(char who, char what)
{
    for (int k = 0; k + 1 < nseen; k += 2)
        if (seen[k] == who && seen[k + 1] == what) return 1;
    return 0;
}

static void quit_now(EventLoopTimerRef t, void *u)
{
    (void)t;
    (void)u;
    QuitApplicationEventLoop();
}

static void backup(EventLoopTimerRef t, void *u)
{
    (void)t;
    (void)u;
    EventRef e = NULL;
    CreateEvent(NULL, 'S32q', 1, 0, 0, &e);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
}

static OSStatus backup_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)event;
    (void)user;
    printf("the backup event ended the loop\n");
    QuitApplicationEventLoop();
    return noErr;
}

int main(void)
{
    WindowRef w = ui_window(kDocumentWindowClass, kWindowCollapseBoxAttribute, 100, 100, 300, 400, 'W');
    watch(w, 'W');
    reset();
    ShowWindow(w);
    printf("show: showing before draw content %d, draw content before shown %d, activated %d\n", before('s', 'd'),
           before('d', 'S'), has('W', 'A'));
    printf("draw content: visible %d, current port is the window's %d\n", draw_visible, draw_port_ok);
    printf("handled draw content leaves no update %d\n", !IsWindowUpdatePending(w));

    WindowRef v = ui_window(kDocumentWindowClass, 0, 120, 450, 220, 650, 'V');
    watch(v, 'V');
    draw_handles = 0;
    reset();
    ShowWindow(v);
    draw_handles = 1;
    printf("unhandled draw content leaves an update %d\n", IsWindowUpdatePending(v));
    printf("showing V deactivates W %d, activates V %d\n", has('W', 'D'), has('V', 'A'));

    reset();
    SelectWindow(w);
    printf("select W: V deactivated %d, W activated %d, deactivation first %d\n", has('V', 'D'), has('W', 'A'),
           before('D', 'A'));
    reset();
    SetUserFocusWindow(v);
    printf("focus to V: relinquish W %d, acquire V %d\n", has('W', 'f'), has('V', 'F'));
    reset();
    ActivateWindow(v, true);
    printf("activate window V sends activated %d\n", has('V', 'A'));

    reset();
    Rect r;
    SetRect(&r, 60, 50, 380, 280);
    SetWindowBounds(w, kWindowContentRgn, &r);
    printf("set bounds: %s, changing first %d\n", seen, before('b', 'B'));
    printf("changing attributes: size %d origin %d user drag %d\n", (changing_attributes & kWindowBoundsChangeSizeChanged) != 0,
           (changing_attributes & kWindowBoundsChangeOriginChanged) != 0,
           (changing_attributes & kWindowBoundsChangeUserDrag) != 0);
    reset();
    MoveWindow(w, 70, 80, false);
    printf("move: %s, size %d origin %d\n", seen, (changed_attributes & kWindowBoundsChangeSizeChanged) != 0,
           (changed_attributes & kWindowBoundsChangeOriginChanged) != 0);
    force_width = 200;
    SizeWindow(w, 500, 300, true);
    force_width = 0;
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect("size changed by the changing handler", &r);

    reset();
    CollapseWindow(w, true);
    CollapseWindow(w, false);
    printf("collapse and expand: %s\n", seen);
    reset();
    HideWindow(v);
    printf("hide V: hiding before hidden %d, deactivated %d\n", before('h', 'H'), has('V', 'D'));
    ShowWindow(v);
    reset();
    DisposeWindow(v);
    printf("dispose a visible window: hidden before closed %d\n", before('H', 'X'));

    reset();
    EventRef close = NULL;
    CreateEvent(NULL, kEventClassWindow, kEventWindowClose, 0, 0, &close);
    SetEventParameter(close, kEventParamDirectObject, typeWindowRef, sizeof(w), &w);
    OSStatus err = SendEventToEventTarget(close, GetWindowEventTarget(w));
    printf("close without the standard handler %d, still valid %d\n", (int)err, IsValidWindowPtr(w));
    ReleaseEvent(close);

    WindowRef s = ui_window(kDocumentWindowClass, kWindowStandardHandlerAttribute, 150, 150, 350, 450, 'T');
    watch(s, 'T');
    ShowWindow(s);
    pump_events(0.1);
    reset();
    draw_vis.top = draw_vis.left = draw_vis.bottom = draw_vis.right = -1;
    SetRect(&r, 10, 10, 40, 30);
    InvalWindowRect(s, &r);
    pump_events(0.2);
    printf("standard update: %s\n", seen);
    ui_rect("visible region during the update", &draw_vis);
    RgnHandle vis = NewRgn();
    GetPortVisibleRegion(GetWindowPort(s), vis);
    GetRegionBounds(vis, &r);
    ui_rect("visible region after the update", &r);
    printf("update pending afterwards %d\n", IsWindowUpdatePending(s));
    CreateEvent(NULL, kEventClassWindow, kEventWindowClose, 0, 0, &close);
    SetEventParameter(close, kEventParamDirectObject, typeWindowRef, sizeof(s), &s);
    reset();
    err = SendEventToEventTarget(close, GetWindowEventTarget(s));
    printf("close with the standard handler %d, still valid %d, closed sent %d\n", (int)err, IsValidWindowPtr(s),
           has('T', 'X'));

    EventTypeSpec quit_spec = {'S32q', 1};
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(backup_handler), 1, &quit_spec, NULL, NULL);
    EventLoopTimerRef t1 = NULL, t2 = NULL;
    InstallEventLoopTimer(GetMainEventLoop(), 0.05, 0, NewEventLoopTimerUPP(quit_now), NULL, &t1);
    InstallEventLoopTimer(GetMainEventLoop(), 1.0, 0, NewEventLoopTimerUPP(backup), NULL, &t2);
    RunApplicationEventLoop();
    printf("run application event loop returned\n");
    RemoveEventLoopTimer(t1);
    RemoveEventLoopTimer(t2);
    return 0;
}
