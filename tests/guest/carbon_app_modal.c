// sdk: 10.6
// Modal windows as a program sees them: the application-modal loop and state, clicks in a window
// behind a modal one, sheets, and the activation events that go with all of this. Expected results
// are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static WindowRef under, modal;
static int fired;

static void state(const char *label)
{
    WindowModality kind = 99;
    WindowRef parent = NULL;
    GetWindowModality(modal, &kind, &parent);
    printf("\n%s: active A%d B%d, front %c, modality %d\n", label, IsWindowActive(under), IsWindowActive(modal),
           ui_name(FrontWindow()), (int)kind);
}

static void quit_modal(EventLoopTimerRef timer, void *user)
{
    (void)timer;
    ++fired;
    printf(" [quit %d]", (int)QuitAppModalLoopForWindow(user));
}

static void quit_app(EventLoopTimerRef timer, void *user)
{
    (void)timer;
    (void)user;
    ++fired;
    QuitApplicationEventLoop();
}

static void tick(EventLoopTimerRef timer, void *user)
{
    (void)timer;
    ++*(int *)user;
}

static OSStatus record(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    UInt32 kind = GetEventKind(event);
    if (GetEventClass(event) == kEventClassMouse) printf(" %s %s", (const char *)user, kind == kEventMouseDown ? "down" : "up");
    else printf(" %s %s", (const char *)user, kind == kEventWindowActivated ? "on" : "off");
    return eventNotHandledErr;
}

static OSStatus take(EventHandlerCallRef call, EventRef event, void *user)
{
    record(call, event, user);
    return noErr;
}

static void watch(WindowRef window, EventHandlerProcPtr handler, const char *name)
{
    static const EventTypeSpec types[] = {{kEventClassWindow, kEventWindowActivated},
                                          {kEventClassWindow, kEventWindowDeactivated},
                                          {kEventClassMouse, kEventMouseDown},
                                          {kEventClassMouse, kEventMouseUp}};
    InstallEventHandler(GetWindowEventTarget(window), NewEventHandlerUPP(handler), 4, types, (void *)name, NULL);
}

static EventLoopTimerRef after(double delay, double interval, EventLoopTimerProcPtr proc, void *user)
{
    EventLoopTimerRef timer = NULL;
    InstallEventLoopTimer(GetCurrentEventLoop(), delay, interval, NewEventLoopTimerUPP(proc), user, &timer);
    return timer;
}

static void click(short h, short v)
{
    RealMouse steps[] = {{5, h, v}, {1, h, v}, {2, h, v}};
    real_mouse(3, steps);
}

static void loops(void)
{
    printf("run for no window %d", (int)RunAppModalLoopForWindow(NULL));
    printf(", for a hidden window %d", (int)RunAppModalLoopForWindow(modal));
    printf(", quit without a loop %d %d\n", (int)QuitAppModalLoopForWindow(under), (int)QuitAppModalLoopForWindow(NULL));
    ShowWindow(under);
    printf(" shown");
    pump_events(0.3);
    state("one window");
    ShowWindow(modal);
    printf(" shown");
    pump_events(0.2);
    state("modal window");

    after(0.3, 0, quit_modal, modal);
    EventTime start = GetCurrentEventTime();
    OSStatus err = RunAppModalLoopForWindow(modal);
    double took = GetCurrentEventTime() - start;
    printf(" run %d, waited %d, timers %d", (int)err, took > 0.25 && took < 1, fired);
    state("after the loop");

    int ticks = 0;
    EventLoopTimerUPP upp = NewEventLoopTimerUPP(tick);
    EventLoopTimerRef ticker = NULL;
    InstallEventLoopTimer(GetMainEventLoop(), 0, 0.02, upp, &ticks, &ticker);
    click(200, 150);
    after(0.6, 0, quit_modal, modal);
    err = RunAppModalLoopForWindow(modal);
    RemoveEventLoopTimer(ticker);
    DisposeEventLoopTimerUPP(upp);
    printf(" run %d, other timers ran %d", (int)err, ticks > 5);
    state("clicked behind it");
    click(500, 350);
    after(0.6, 0, quit_modal, modal);
    printf(" run %d", (int)RunAppModalLoopForWindow(modal));
    state("clicked in it");
}

static void modal_state(void)
{
    printf("begin for no window %d, end %d\n", (int)BeginAppModalStateForWindow(NULL), (int)EndAppModalStateForWindow(NULL));
    printf(" begin %d", (int)BeginAppModalStateForWindow(modal));
    click(200, 150);
    pump_events(0.5);
    state("clicked behind it");
    click(500, 350);
    pump_events(0.5);
    printf(" end %d again %d", (int)EndAppModalStateForWindow(modal), (int)EndAppModalStateForWindow(modal));
    click(200, 150);
    pump_events(0.5);
    state("clicked behind a movable modal window");
    HideWindow(modal);
    printf(" hidden");
    pump_events(0.1);
    after(0.1, 0, quit_app, NULL);
    printf(" run %d", (int)RunAppModalLoopForWindow(modal));
    pump_events(0.3);
    state("hidden");
}

static void sheets(void)
{
    WindowRef sheet = ui_window(kSheetWindowClass, kWindowStandardHandlerAttribute, 0, 0, 50, 100, 'S'), parent = NULL;
    printf("hide a window that is no sheet %d, no window %d, a sheet not shown %d\n", (int)HideSheetWindow(modal),
           (int)HideSheetWindow(NULL), (int)HideSheetWindow(sheet));
    printf(" show %d", (int)ShowSheetWindow(sheet, under));
    pump_events(0.5);
    printf(", visible %d", IsWindowVisible(sheet));
    printf(", parent %d %c", (int)GetSheetWindowParent(sheet, &parent), ui_name(parent));
    printf(", second sheet %d\n", (int)ShowSheetWindow(sheet, under));
    printf(" hide %d", (int)HideSheetWindow(sheet));
    pump_events(0.5);
    printf(", visible %d", IsWindowVisible(sheet));
    parent = under;
    printf(", parent %d %c", (int)GetSheetWindowParent(sheet, &parent), ui_name(parent));
    printf(", again %d", (int)HideSheetWindow(sheet));
    state("after the sheet");
    DisposeWindow(sheet);
}

static void activation(const char *label, WindowAttributes attributes, EventHandlerProcPtr handler, int late)
{
    WindowRef window = ui_window(kDocumentWindowClass, attributes, 100, 100, 300, 400, 'W');
    printf("%s:", label);
    if (!late) watch(window, handler, "W");
    ShowWindow(window);
    printf(" | shown");
    ActivateWindow(window, true);
    printf(" | activated");
    if (late) watch(window, handler, "W");
    pump_events(0.2);
    printf(" | later");
    ActivateWindow(window, false);
    printf(" | deactivated");
    pump_events(0.2);
    printf(" | later");
    ActivateWindow(window, false);
    printf(" | again");
    pump_events(0.2);
    printf(" | later\n");
    DisposeWindow(window);
    pump_events(0.1);
}

int main(void)
{
    ui_settle();
    under = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, 100, 100, 200,
                      300, 'A');
    modal = ui_window(kMovableModalWindowClass, kWindowStandardHandlerAttribute, 300, 400, 400, 600, 'B');
    watch(under, record, "A");
    watch(modal, record, "B");
    loops();
    modal_state();
    sheets();
    HideWindow(under);
    pump_events(0.2);
    printf("\n");
    WindowAttributes standard = kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute;
    activation("standard handler", standard, record, 0);
    activation("no standard handler", kWindowStandardDocumentAttributes, record, 0);
    activation("no standard handler, late", kWindowStandardDocumentAttributes, record, 1);
    activation("handler that takes the event", kWindowStandardDocumentAttributes, take, 0);
    return 0;
}
