// sdk: 10.6
// Hit testing and tracking of the classic kinds, driven by posted mouse events
// (docs/specs/carbon-controls.md, "Hit testing and tracking", Phase 1; docs/specs/carbon-ui.md,
// "Tracking loops"). Expected results come from documentation:
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 5: FindControl's part codes (inButton 10,
//   inCheckBox 11, inUpButton 20, inDownButton 21, inPageUp 22, inPageDown 23, inThumb 129) and NIL
//   for inactive or invisible controls; TrackControl returns the part when released inside, 0 when
//   released outside, and still the part after leaving and coming back; TrackControl highlights the
//   part while the cursor is in it; the action procedure gets the part, or 0 when the cursor is
//   outside the original part; a thumb released in the middle stores the proportional value; the
//   control definition function makes a scroll bar's value follow the thumb; DragControl calls
//   MoveControl with the offset; FindWindow inContent 3.
// - Control Manager Reference: TestControl returns 0 for invisible or inactive controls;
//   FindControlUnderMouse returns inactive controls; HandleControlClick takes modifiers.
// - CarbonEvents.h: kEventControlHit "Sent by TrackControl and HandleControlClick after handling a
//   click"; kEventCommandProcess is sent by controls with a command ID; HICommandExtended with
//   kHICommandFromControl and the control; HIViewSimulateClick sends kEventCommandProcess only "if
//   the Hit event is not handled"; kEventControlGetAutoToggleValue's default (1 -> 0, anything else
//   -> 1); kEventWindowClickContentRgn: the standard window handler "calls HIViewClick, which will
//   generate a kEventControlClick event"; kEventControlTrack; MacErrors.h errCouldntSetFocus -30585.
// - HIButtonViews.h: check box and radio button auto-toggle; HIScrollView.h: live tracking calls
//   the action proc as the thumb moves.
// - Decisions in docs/specs/carbon-controls.md: the action proc is called at the start and after
//   each mouse event; commands follow an unhandled hit on every path; an indicator returns 129;
//   push buttons cannot be focused in the traditional (headless) mode; GetControlClickActivation's
//   default kActivateAndIgnoreClick 2; HandleControlSetCursor of a push button sets nothing; part
//   regions come from GetControlRegion.
// Consecutive posted mouse events are not coalesced here: mouse coalescing (docs/specs/carbon-ui.md,
// "Events") is turned off first, so each posted move reaches tracking.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"
#include "event_pump.h"

static WindowRef win;
static char hilites[64];
static int nhilites;
static int hits[8], nhit, hit_result = eventNotHandledErr;
static UInt32 command_id, command_attributes;
static ControlRef command_control;
static int commands;
static char order[32];
static int norder;

static void step(char c)
{
    if (norder < 30) order[norder++] = c;
    order[norder] = 0;
}

static OSStatus control_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    ControlPartCode part = 0;
    switch (GetEventKind(event)) {
    case kEventControlHiliteChanged:
        GetEventParameter(event, kEventParamControlCurrentPart, typeControlPartCode, NULL, sizeof(part), NULL, &part);
        nhilites += snprintf(hilites + nhilites, sizeof(hilites) - (size_t)nhilites, "%s%d", nhilites ? " " : "", part);
        return eventNotHandledErr;
    case kEventControlHit:
        GetEventParameter(event, kEventParamControlPart, typeControlPartCode, NULL, sizeof(part), NULL, &part);
        if (nhit < 8) hits[nhit++] = part;
        step('H');
        return hit_result;
    case kEventControlClick: step('C'); return eventNotHandledErr;
    case kEventControlTrack: step('K'); return eventNotHandledErr;
    }
    return eventNotHandledErr;
}

static OSStatus window_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    if (GetEventClass(event) == kEventClassCommand) {
        HICommandExtended cmd;
        memset(&cmd, 0, sizeof(cmd));
        GetEventParameter(event, kEventParamDirectObject, typeHICommand, NULL, sizeof(cmd), NULL, &cmd);
        command_id = cmd.commandID;
        command_attributes = cmd.attributes;
        command_control = cmd.source.control;
        ++commands;
        if (cmd.commandID != kHICommandSelectWindow) step('X');
    } else if (GetEventKind(event) == kEventWindowClickContentRgn) {
        step('w');
    }
    return eventNotHandledErr;
}

static void watch(ControlRef c)
{
    static const EventTypeSpec kinds[] = {{kEventClassControl, kEventControlHiliteChanged},
                                          {kEventClassControl, kEventControlHit},
                                          {kEventClassControl, kEventControlClick},
                                          {kEventClassControl, kEventControlTrack}};
    if (c) InstallEventHandler(GetControlEventTarget(c), NewEventHandlerUPP(control_handler), 4, kinds, NULL, NULL);
}

static void clear(void)
{
    nhilites = 0;
    hilites[0] = 0;
    nhit = 0;
    commands = 0;
    command_id = 0;
    norder = 0;
    order[0] = 0;
    cc_flush();
}

static void press(Point local)
{
    Point g = cc_global(win, local);
    ui_press(g.h, g.v);
}

static void move(UInt32 kind, Point local)
{
    Point g = cc_global(win, local);
    ui_step(kind, g.h, g.v);
}

static ControlPartCode track(ControlRef c, Point at, ControlActionUPP proc)
{
    ui_run();
    ControlPartCode part = TrackControl(c, at, proc);
    ui_end();
    return part;
}

static int action_parts[16], nactions, action_values[16];
static ControlRef scrolled;

static pascal void action(ControlRef c, ControlPartCode part)
{
    if (nactions < 16) {
        action_values[nactions] = GetControl32BitValue(c);
        action_parts[nactions++] = part;
    }
    if (c == scrolled && part == kControlUpButtonPart) SetControl32BitValue(c, GetControl32BitValue(c) - 1);
}

/* The action procedure runs again and again while the button is held: only the changes are fixed. */
static void print_actions(const char *label)
{
    printf("%s", label);
    for (int k = 0; k < nactions; ++k)
        if (!k || action_parts[k] != action_parts[k - 1]) printf(" %d", action_parts[k]);
    printf("\n");
}

/* The middle of the stretch along a vertical bar where TestControl answers a part. */
static int part_point(ControlRef c, ControlPartCode part, Point *out)
{
    Rect r;
    GetControlBounds(c, &r);
    int first = 0, last = 0;
    Point p = {0, (short)((r.left + r.right) / 2)};
    for (p.v = r.top; p.v < r.bottom; ++p.v) {
        if (TestControl(c, p) != part) continue;
        if (!first) first = p.v;
        last = p.v;
    }
    *out = p;
    out->v = (short)((first + last) / 2);
    return first != 0;
}

static ControlPartCode click(ControlRef c, Point at, Point release)
{
    press(at);
    move(kEventMouseUp, release);
    ui_run();
    ControlPartCode part = HandleControlClick(c, at, 0, NULL);
    ui_end();
    return part;
}

int main(void)
{
    win = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 500, 'W');
    ShowWindow(win);
    SetPortWindowPort(win);
    EventTypeSpec window_kinds[] = {{kEventClassCommand, kEventCommandProcess},
                                    {kEventClassWindow, kEventWindowClickContentRgn}};
    InstallEventHandler(GetWindowEventTarget(win), NewEventHandlerUPP(window_handler), 2, window_kinds, NULL, NULL);
    ui_ready();

    Rect r;
    ControlRef push = NULL, hidden = NULL, inactive = NULL, box = NULL, plain = NULL, radio = NULL, bar = NULL,
               live = NULL;
    SetRect(&r, 20, 20, 100, 40);
    CreatePushButtonControl(win, &r, CFSTR("Push"), &push);
    SetControlCommandID(push, 'okay');
    watch(push);
    SetRect(&r, 20, 50, 100, 70);
    CreatePushButtonControl(win, &r, CFSTR("Hidden"), &hidden);
    HideControl(hidden);
    SetRect(&r, 20, 80, 100, 100);
    CreatePushButtonControl(win, &r, CFSTR("Inactive"), &inactive);
    DeactivateControl(inactive);
    SetRect(&r, 120, 20, 230, 40);
    CreateCheckBoxControl(win, &r, CFSTR("Auto"), 0, true, &box);
    SetRect(&r, 120, 50, 230, 70);
    CreateCheckBoxControl(win, &r, CFSTR("Plain"), 0, false, &plain);
    watch(plain);
    SetRect(&r, 120, 80, 230, 100);
    CreateRadioButtonControl(win, &r, CFSTR("Radio"), 0, true, &radio);
    SetRect(&r, 300, 10, 316, 190);
    CreateScrollBarControl(win, &r, 50, 0, 100, 10, false, NULL, &bar);
    scrolled = bar;
    SetRect(&r, 330, 10, 346, 190);
    CreateScrollBarControl(win, &r, 50, 0, 100, 10, true, NewControlActionUPP(action), &live);

    Point inside = cc_centre(push), outside = {150, 450};
    printf("test push %d\n", TestControl(push, inside));
    printf("test outside %d\n", TestControl(push, outside));
    printf("test hidden %d, inactive %d\n", TestControl(hidden, cc_centre(hidden)), TestControl(inactive, cc_centre(inactive)));
    ControlRef found = (ControlRef)1;
    ControlPartCode part = FindControl(inside, win, &found);
    printf("find push: part %d, control right %d\n", part, found == push);
    found = (ControlRef)1;
    part = FindControl(cc_centre(inactive), win, &found);
    printf("find inactive: part %d, control right %d\n", part, found == inactive);
    part = 99;
    found = FindControlUnderMouse(cc_centre(inactive), win, &part);
    printf("find under mouse inactive: control right %d, part %d\n", found == inactive, part);
    part = 99;
    found = FindControlUnderMouse(outside, win, &part);
    printf("find under mouse over nothing: NULL %d, part %d\n", found == NULL, part);

    clear();
    Point far = {inside.v + 60, inside.h + 300};
    press(inside);
    move(kEventMouseDragged, inside);
    move(kEventMouseUp, inside);
    part = track(push, inside, NULL);
    printf("track push released inside: part %d, hilites %s\n", part, hilites);
    printf("hit %d part %d, command okay %d, from control %d, source right %d\n", nhit, nhit ? hits[0] : 0,
           command_id == 'okay', (command_attributes & kHICommandFromControl) != 0, command_control == push);
    clear();
    press(inside);
    move(kEventMouseDragged, far);
    move(kEventMouseUp, far);
    part = track(push, inside, NULL);
    printf("track push released outside: part %d, hilites %s, hits %d, commands %d\n", part, hilites, nhit, commands);
    clear();
    press(inside);
    move(kEventMouseDragged, far);
    move(kEventMouseDragged, inside);
    move(kEventMouseUp, inside);
    part = track(push, inside, NULL);
    printf("out and back in: part %d, hilites %s\n", part, hilites);
    clear();
    nactions = 0;
    press(inside);
    move(kEventMouseDragged, inside);
    move(kEventMouseDragged, far);
    move(kEventMouseUp, far);
    track(push, inside, NewControlActionUPP(action));
    print_actions("action parts");
    clear();
    hit_result = noErr;
    press(inside);
    move(kEventMouseUp, inside);
    part = track(push, inside, NULL);
    printf("hit handled: part %d, commands %d\n", part, commands);
    hit_result = eventNotHandledErr;

    clear();
    part = click(box, cc_centre(box), cc_centre(box));
    printf("auto check box: part %d, value %d", part, (int)GetControl32BitValue(box));
    click(box, cc_centre(box), cc_centre(box));
    printf(" then %d", (int)GetControl32BitValue(box));
    SetControl32BitValue(box, kControlCheckBoxMixedValue);
    click(box, cc_centre(box), cc_centre(box));
    printf(", mixed becomes %d\n", (int)GetControl32BitValue(box));
    clear();
    part = click(plain, cc_centre(plain), cc_centre(plain));
    printf("plain check box: part %d, value %d, hit %d\n", part, (int)GetControl32BitValue(plain), nhit ? hits[0] : 0);
    click(radio, cc_centre(radio), cc_centre(radio));
    printf("auto radio button: value %d\n", (int)GetControl32BitValue(radio));

    static const ControlPartCode parts[] = {kControlUpButtonPart, kControlDownButtonPart, kControlPageUpPart,
                                            kControlPageDownPart, kControlIndicatorPart};
    Point centres[5], thumb;
    Rect bounds;
    GetControlBounds(bar, &bounds);
    printf("scroll bar parts");
    for (int k = 2; k < 5; ++k) printf(" %d", part_point(bar, parts[k], &centres[k]) ? parts[k] : 0);
    int in_thumb = cc_region_centre(bar, kControlIndicatorPart, &thumb) && TestControl(bar, thumb) == kControlIndicatorPart;
    printf(", the indicator's region has it %d\n", in_thumb);
    printf("scroll bar arrows");
    for (int k = 0; k < 2; ++k) printf(" %d", part_point(bar, parts[k], &centres[k]) ? parts[k] : 0);
    printf("\n");

    clear();
    nactions = 0;
    part = 0;
    if (centres[0].v) {
        press(centres[0]);
        move(kEventMouseDragged, centres[0]);
        move(kEventMouseUp, centres[0]);
        part = track(bar, centres[0], NewControlActionUPP(action));
    }
    printf("up arrow: part %d, acted %d, value lower %d\n", part, nactions > 1, GetControl32BitValue(bar) < 50);
    clear();
    nactions = 0;
    SetControl32BitValue(bar, 50);
    if (part_point(bar, kControlPageDownPart, &centres[3])) {
        press(centres[3]);
        move(kEventMouseUp, centres[3]);
        part = track(bar, centres[3], NewControlActionUPP(action));
    }
    printf("page down: part %d, action part %d, value unchanged %d\n", part, nactions ? action_parts[0] : 0,
           GetControl32BitValue(bar) == 50);
    clear();
    part_point(bar, kControlIndicatorPart, &centres[4]);
    Point below = {(short)(bounds.bottom + 60), centres[4].h}, above = {(short)(bounds.top - 60), centres[4].h};
    press(centres[4]);
    move(kEventMouseDragged, below);
    move(kEventMouseUp, below);
    part = track(bar, centres[4], NULL);
    printf("thumb dragged past the end: part %d, value %d\n", part, (int)GetControl32BitValue(bar));
    part_point(bar, kControlIndicatorPart, &centres[4]);
    press(centres[4]);
    move(kEventMouseDragged, above);
    move(kEventMouseUp, above);
    track(bar, centres[4], NULL);
    printf("thumb dragged past the start: at the start %d\n", GetControl32BitValue(bar) <= 1);
    part_point(bar, kControlIndicatorPart, &centres[4]);
    press(centres[4]);
    move(kEventMouseUp, centres[4]);
    printf("thumb not moved: part %d\n", track(bar, centres[4], NULL));
    clear();
    nactions = 0;
    part_point(live, kControlIndicatorPart, &thumb);
    GetControlBounds(live, &bounds);
    Point live_below = {(short)(bounds.bottom + 60), thumb.h};
    press(thumb);
    move(kEventMouseDragged, live_below);
    move(kEventMouseUp, live_below);
    ui_run();
    part = HandleControlClick(live, thumb, 0, (ControlActionUPP)-1);
    ui_end();
    int saw_max = 0;
    for (int k = 0; k < nactions; ++k) saw_max |= action_parts[k] == kControlIndicatorPart && action_values[k] == 100;
    printf("live thumb: part %d, action saw the maximum during tracking %d\n", part, saw_max);

    clear();
    press(cc_centre(hidden));
    move(kEventMouseUp, cc_centre(hidden));
    printf("track hidden %d\n", track(hidden, cc_centre(hidden), NULL));
    clear();
    Point g = cc_global(win, inside);
    ui_count = 0;
    ui_step(kEventMouseDown, g.h, g.v);
    ui_step(kEventMouseUp, g.h, g.v);
    ui_run();
    EventRecord e;
    memset(&e, 0, sizeof(e));
    Boolean got = false;
    for (int k = 0; k < 20 && !got; ++k) got = WaitNextEvent(mDownMask, &e, 1, NULL) && e.what == mouseDown;
    WindowRef hit_window = NULL;
    WindowPartCode window_part = FindWindow(e.where, &hit_window);
    Point local = e.where;
    GlobalToLocal(&local);
    found = NULL;
    ControlPartCode control_part = FindControl(local, win, &found);
    part = found ? TrackControl(found, local, NULL) : 0;
    ui_end();
    printf("WaitNextEvent mouse down %d, window part %d, control part %d, tracked %d\n", got, window_part, control_part,
           part);

    WindowRef standard = ui_window(kDocumentWindowClass, kWindowStandardHandlerAttribute, 120, 520, 320, 820, 'S');
    ShowWindow(standard);
    SelectWindow(standard);
    InstallEventHandler(GetWindowEventTarget(standard), NewEventHandlerUPP(window_handler), 2, window_kinds, NULL, NULL);
    ControlRef go = NULL;
    SetRect(&r, 20, 20, 100, 40);
    CreatePushButtonControl(standard, &r, CFSTR("Go"), &go);
    SetControlCommandID(go, 'go  ');
    watch(go);
    RunCurrentEventLoop(0.05);
    clear();
    Rect content;
    GetWindowBounds(standard, kWindowContentRgn, &content);
    Point gc = cc_centre(go);
    ui_count = 0;
    ui_step(kEventMouseDown, gc.h + content.left, gc.v + content.top);
    ui_step(kEventMouseUp, gc.h + content.left, gc.v + content.top);
    ui_run();
    pump_events(0.6);
    ui_end();
    printf("standard handler click: %s, command go %d\n", order, command_id == 'go  ');

    clear();
    Rect start;
    GetControlBounds(push, &start);
    Point moved = {(short)(inside.v + 10), (short)(inside.h + 30)};
    SelectWindow(win);
    press(inside);
    move(kEventMouseDragged, moved);
    move(kEventMouseUp, moved);
    Rect limit, slop;
    SetRect(&limit, 0, 0, 400, 200);
    slop = limit;
    ui_run();
    DragControl(push, inside, &limit, &slop, noConstraint);
    ui_end();
    Rect end;
    GetControlBounds(push, &end);
    printf("drag control moved %d %d\n", end.left - start.left, end.top - start.top);
    ClickActivationResult activation = 99;
    GetControlClickActivation(push, cc_centre(push), 0, &activation);
    printf("click activation %u\n", (unsigned)activation);
    Boolean was_set = true;
    OSStatus err = HandleControlSetCursor(push, cc_centre(push), 0, &was_set);
    printf("set cursor %d, set %d\n", (int)err, was_set);
    ControlRef focus = (ControlRef)1;
    err = SetKeyboardFocus(win, push, kControlFocusNextPart);
    GetKeyboardFocus(win, &focus);
    printf("focus a push button traditionally %d, focus NULL %d\n", (int)err, focus == NULL);
    cc_flush();
    DisposeWindow(standard);
    DisposeWindow(win);
    return 0;
}
