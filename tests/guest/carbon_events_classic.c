// sdk: 10.6
// The classic Event Manager on the Carbon event queue (docs/specs/carbon-windows.md, Phase 2, and
// docs/specs/carbon-ui.md, "Event model"). Expected results come from documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 2: the EventRecord fields; the message of
//   key events (character code in bits 0-7, key code in bits 8-15) and of update and activate
//   events (the window); btnState "set if mouse button up"; activeFlag; the priority order
//   ("1. activate events 2. mouse-down, mouse-up, key-down, key-up ... in FIFO order ... 4. update
//   events (in front-to-back order of windows) ... 7. null events"); a deactivate event before the
//   activate event; GetNextEvent returning false for a null event; EventAvail ("does not remove the
//   returned event");
//   FlushEvents(whichMask, stopMask) ("up to but not including the first event of any type
//   specified by the stopMask parameter"); WaitNextEvent's mouseRgn (mouse-moved events "only when
//   the cursor is outside the specified region", osEvt with mouseMovedMessage in bits 24-31) and
//   sleep; the suspend/resume message (suspendResumeMessage in bits 24-31, resumeFlag in bit 0).
// - Carbon Event Manager Programming Guide, "Carbon Events and the Classic Event Manager": an event
//   WaitNextEvent does not handle and that is not in the mask is pulled off the queue and discarded;
//   its WaitMouseUp loop example (true while the button is still down).
// - Carbon Window Manager Reference: "In Mac OS X, you only receive one update event. If you don't
//   call BeginUpdate, you won't receive any further update events until the window is invalidated
//   again."
// - CarbonEvents.h / CarbonEventsCore.h: ConvertEventRefToEventRecord's list of convertible events;
//   IsEventInMask; GetCurrentEventButtonState "returns the locally cached button state";
//   PostEventToQueue ("If the event is already contained in any event queue,
//   eventAlreadyPostedErr will be returned"); AcquireFirstMatchingEventInQueue (retained, not
//   removed); FindSpecificEventInQueue; FlushSpecificEventsFromQueue; CopyEventAs;
//   RemoveEventParameter ; IsUserCancelEventRef ("either the escape key
//   being pressed, or command-period"); CheckEventQueueForUserCancel (the cancel event is removed).
// - Mac OS X 10.7.5: a program's first events are the open-application Apple event and the resume
//   event; the system event mask holds nothing back, not even key-up events; events carry no
//   btnState, null events do; a click with the secondary button has controlKey set; IsCmdChar looks
//   at the key code alone.
// - Decisions in docs/specs/carbon-ui.md: activate events are posted ahead of other queued events;
//   a dequeued mouse event updates the state that GetCurrentEventButtonState reads, while Button,
//   StillDown and GetGlobalMouse look at the mouse itself; headless runs start with the button up.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static void show(const char *label, Boolean got, const EventRecord *e)
{
    printf("%s %d what %d", label, got, e->what);
    if (e->what == keyDown || e->what == keyUp || e->what == autoKey)
        printf(" char %c code %d", (char)(e->message & charCodeMask), (int)((e->message & keyCodeMask) >> 8));
    if (e->what == updateEvt || e->what == activateEvt) printf(" window %c", ui_name((WindowRef)e->message));
    if (e->what == activateEvt) printf(" active %d", (e->modifiers & activeFlag) != 0);
    printf("\n");
}

static void drain(void)
{
    EventRecord e;
    for (int k = 0; k < 50 && GetNextEvent(everyEvent, &e); ++k) {
        if (e.what == updateEvt) {
            BeginUpdate((WindowRef)e.message);
            EndUpdate((WindowRef)e.message);
        }
    }
    FlushEvents(everyEvent, 0);
}

static EventRef mouse_event(UInt32 kind, float x, float y, UInt32 modifiers)
{
    EventRef e = NULL;
    CreateEvent(NULL, kEventClassMouse, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
    HIPoint p = {x, y};
    EventMouseButton button = kEventMouseButtonPrimary;
    UInt32 clicks = 1;
    SetEventParameter(e, kEventParamMouseLocation, typeHIPoint, sizeof(p), &p);
    SetEventParameter(e, kEventParamMouseButton, typeMouseButton, sizeof(button), &button);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    SetEventParameter(e, kEventParamClickCount, typeUInt32, sizeof(clicks), &clicks);
    return e;
}

static EventRef simple_event(UInt32 cls, UInt32 kind, WindowRef w)
{
    EventRef e = NULL;
    CreateEvent(NULL, cls, kind, GetCurrentEventTime(), 0, &e);
    if (w) SetEventParameter(e, kEventParamDirectObject, typeWindowRef, sizeof(w), &w);
    return e;
}

static EventRef key_event(UInt32 kind, char ch, UInt32 code, UInt32 modifiers)
{
    EventRef e = NULL;
    CreateEvent(NULL, kEventClassKeyboard, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
    SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &ch);
    SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    return e;
}

static Boolean kind_is_one(EventRef e, void *data)
{
    (void)data;
    return GetEventKind(e) == 1;
}

int main(void)
{
    EventRecord e;
    int opened = 0, resumed = 0;
    memset(&e, 0x55, sizeof(e));
    for (int k = 0; k < 30 && (!opened || !resumed); ++k) {
        if (!WaitNextEvent(everyEvent, &e, 6, NULL)) continue;
        if (e.what == kHighLevelEvent) {
            AEEventID id;
            memcpy(&id, &e.where, sizeof(id));
            opened = e.message == kCoreEventClass && id == kAEOpenApplication;
            OSErr err = AEProcessAppleEvent(&e);
            printf("open application %d: modifiers %04x, no handler %d, taken twice %d\n", opened, e.modifiers, err,
                   AEProcessAppleEvent(&e));
        }
        if (e.what == osEvt) resumed = e.message == (((UInt32)suspendResumeMessage << 24) | resumeFlag);
    }
    printf("opened %d, resumed %d\n", opened, resumed);
    FlushEvents(everyEvent, 0);
    show("empty", GetNextEvent(everyEvent, &e), &e);
    printf("modifiers of a null event %04x\n", e.modifiers);

    UInt32 before = TickCount();
    Point mouse;
    GetGlobalMouse(&mouse);
    printf("post key down %d\n", (int)PostEvent(keyDown, 'a' | (0x00 << 8)));
    printf("post key up, default mask %d\n", (int)PostEvent(keyUp, 'a'));
    SetEventMask(everyEvent);
    printf("post key up, every event %d\n", (int)PostEvent(keyUp, 'a'));
    SetEventMask(everyEvent & ~keyUpMask);
    Boolean got = EventAvail(everyEvent, &e);
    show("avail", got, &e);
    got = EventAvail(everyEvent, &e);
    show("still there", got, &e);
    got = GetNextEvent(everyEvent, &e);
    show("next", got, &e);
    printf("modifiers %04x, when in range %d, where is the mouse %d\n", e.modifiers,
           e.when >= before && e.when <= TickCount(), e.where.h == mouse.h && e.where.v == mouse.v);
    for (int k = 0; k < 2; ++k) {
        got = GetNextEvent(everyEvent, &e);
        show("then", got, &e);
    }

    PostEvent(keyDown, 'b' | 11 << 8);
    got = GetNextEvent(mDownMask, &e);
    show("masked out", got, &e);
    got = GetNextEvent(everyEvent, &e);
    show("left in the queue", got, &e);

    PostEvent(keyDown, 'x' | 7 << 8);
    PostEvent(mouseDown, 0);
    PostEvent(keyDown, 'y' | 16 << 8);
    FlushEvents(keyDownMask, mDownMask);
    got = GetNextEvent(everyEvent, &e);
    show("after flush", got, &e);
    got = GetNextEvent(everyEvent, &e);
    show("after flush", got, &e);
    PostEvent(mouseUp, 0);
    got = GetNextEvent(everyEvent, &e);
    show("released", got, &e);

    WindowRef b = ui_window(kDocumentWindowClass, 0, 300, 300, 400, 400, 'B');
    WindowRef a = ui_window(kDocumentWindowClass, 0, 100, 100, 200, 200, 'A');
    ShowWindow(b);
    ShowWindow(a);
    drain();
    Rect r;
    SetRect(&r, 0, 0, 10, 10);
    PostEvent(keyDown, 'k' | 40 << 8);
    InvalWindowRect(b, &r);
    InvalWindowRect(a, &r);
    SelectWindow(b);
    for (int k = 0; k < 6; ++k) {
        got = GetNextEvent(everyEvent, &e);
        show("order", got, &e);
        if (!got) break;
    }

    InvalWindowRect(a, &r);
    got = GetNextEvent(everyEvent, &e);
    show("one update", got, &e);
    got = GetNextEvent(everyEvent, &e);
    show("no second update", got, &e);
    InvalWindowRect(a, &r);
    printf("pending %d\n", IsWindowUpdatePending(a));
    got = GetNextEvent(everyEvent, &e);
    show("invalidated again", got, &e);
    BeginUpdate(a);
    printf("pending in BeginUpdate %d\n", IsWindowUpdatePending(a));
    EndUpdate(a);
    InvalWindowRect(b, &r);
    got = CheckUpdate(&e);
    show("check update", got, &e);
    got = GetNextEvent(updateMask, &e);
    show("still queued", got, &e);
    BeginUpdate(b);
    EndUpdate(b);
    drain();

    RgnHandle far = NewRgn(), all = NewRgn();
    SetRectRgn(far, -300, -300, -290, -290);
    SetRectRgn(all, -32000, -32000, 32000, 32000);
    got = WaitNextEvent(everyEvent, &e, 0, far);
    printf("outside mouseRgn %d what %d message %02x\n", got, e.what, (unsigned)((UInt32)e.message >> 24));
    got = WaitNextEvent(everyEvent, &e, 0, all);
    show("inside mouseRgn", got, &e);
    before = TickCount();
    got = WaitNextEvent(everyEvent, &e, 6, NULL);
    printf("slept %d, at least 6 ticks %d\n", got, TickCount() - before >= 6);

    EventRef down = mouse_event(kEventMouseDown, 30, 40, shiftKey);
    got = ConvertEventRefToEventRecord(down, &e);
    printf("convert mouse down %d what %d where %d %d modifiers %04x\n", got, e.what, e.where.v, e.where.h, e.modifiers);
    EventRef up = mouse_event(kEventMouseUp, 30, 40, 0);
    got = ConvertEventRefToEventRecord(up, &e);
    printf("convert mouse up %d what %d modifiers %04x\n", got, e.what, e.modifiers);
    EventRef right = mouse_event(kEventMouseDown, 30, 40, 0);
    EventMouseButton secondary = kEventMouseButtonSecondary;
    SetEventParameter(right, kEventParamMouseButton, typeMouseButton, sizeof(secondary), &secondary);
    got = ConvertEventRefToEventRecord(right, &e);
    printf("convert secondary button %d what %d modifiers %04x\n", got, e.what, e.modifiers);
    EventRef key = key_event(kEventRawKeyDown, 'q', 12, cmdKey);
    got = ConvertEventRefToEventRecord(key, &e);
    printf("convert key %d what %d message %04x modifiers %04x\n", got, e.what, (unsigned)(e.message & 0xFFFF),
           e.modifiers);
    EventRef ev = simple_event(kEventClassWindow, kEventWindowUpdate, a);
    show("convert update", ConvertEventRefToEventRecord(ev, &e), &e);
    ev = simple_event(kEventClassWindow, kEventWindowActivated, a);
    show("convert activated", ConvertEventRefToEventRecord(ev, &e), &e);
    ev = simple_event(kEventClassWindow, kEventWindowDeactivated, a);
    show("convert deactivated", ConvertEventRefToEventRecord(ev, &e), &e);
    ev = simple_event(kEventClassApplication, kEventAppActivated, NULL);
    got = ConvertEventRefToEventRecord(ev, &e);
    printf("convert resume %d what %d message %08x\n", got, e.what, (unsigned)e.message);
    ev = simple_event(kEventClassApplication, kEventAppDeactivated, NULL);
    got = ConvertEventRefToEventRecord(ev, &e);
    printf("convert suspend %d what %d message %08x\n", got, e.what, (unsigned)e.message);
    ev = simple_event('S32x', 1, NULL);
    show("convert custom", ConvertEventRefToEventRecord(ev, &e), &e);
    printf("in mask: mouse down %d, key down %d\n", IsEventInMask(down, mDownMask), IsEventInMask(down, keyDownMask));

    EventRecord made = {keyDown, '.' | 47 << 8, 0, {0, 0}, cmdKey};
    printf("command-period %d", IsCmdChar(&made, '.'));
    made.modifiers = 0;
    printf(", plain period %d", IsCmdChar(&made, '.'));
    made.message = 'w' | 12 << 8;
    printf(", key q: q %d, Q %d, w %d\n", IsCmdChar(&made, 'q'), IsCmdChar(&made, 'Q'), IsCmdChar(&made, 'w'));

    int button = Button(), still = StillDown(), wait = WaitMouseUp();
    printf("button %d still down %d wait mouse up %d\n", button, still, wait);
    CGWarpMouseCursorPosition(CGPointMake(150, 160));
    PostEventToQueue(GetMainEventQueue(), down, kEventPriorityStandard);
    OSStatus again = PostEventToQueue(GetMainEventQueue(), down, kEventPriorityStandard);
    printf("post again %d\n", (int)again);
    EventTypeSpec mouse_down = {kEventClassMouse, kEventMouseDown};
    EventRef pulled = NULL;
    ReceiveNextEvent(1, &mouse_down, 0, true, &pulled);
    printf("pulled %d, button state %u, button %d, still down %d\n", pulled == down,
           (unsigned)GetCurrentEventButtonState(), Button(), StillDown());
    GetGlobalMouse(&mouse);
    printf("the mouse itself is still at %d %d\n", mouse.v, mouse.h);
    PostEventToQueue(GetMainEventQueue(), up, kEventPriorityStandard);
    printf("still down with a mouse up queued %d\n", StillDown());
    wait = WaitMouseUp();
    printf("wait mouse up %d, queued %u, button state %u\n", wait, (unsigned)GetNumEventsInQueue(GetMainEventQueue()),
           (unsigned)GetCurrentEventButtonState());
    printf("last user event time set %d\n", GetLastUserEventTime() > 0 && GetLastUserEventTime() <= GetCurrentEventTime());

    FlushEventQueue(GetMainEventQueue());
    EventRef custom = simple_event('S32x', 1, NULL);
    PostEventToQueue(GetMainEventQueue(), custom, kEventPriorityStandard);
    EventTypeSpec custom_spec = {'S32x', 1};
    UInt32 count = GetEventRetainCount(custom);
    EventRef found = AcquireFirstMatchingEventInQueue(GetMainEventQueue(), 1, &custom_spec, kEventQueueOptionsNone);
    printf("acquired %d, retained %d, still queued %d\n", found == custom, GetEventRetainCount(custom) == count + 1,
           IsEventInQueue(GetMainEventQueue(), custom));
    if (found) ReleaseEvent(found);
    EventComparatorUPP compare = NewEventComparatorUPP(kind_is_one);
    printf("found by comparator %d\n", FindSpecificEventInQueue(GetMainEventQueue(), compare, NULL) == custom);
    FlushSpecificEventsFromQueue(GetMainEventQueue(), compare, NULL);
    printf("flushed by comparator, queued %u\n", (unsigned)GetNumEventsInQueue(GetMainEventQueue()));

    UInt32 value = 7, back = 0;
    SetEventParameter(custom, 'S32v', typeUInt32, sizeof(value), &value);
    EventRef copy = CopyEventAs(NULL, custom, 'S32y', 9);
    GetEventParameter(copy, 'S32v', typeUInt32, NULL, sizeof(back), NULL, &back);
    printf("copy as %d: class %d kind %u param %u\n", copy != NULL, GetEventClass(copy) == 'S32y',
           (unsigned)GetEventKind(copy), (unsigned)back);
    OSStatus removed = RemoveEventParameter(copy, 'S32v');
    printf("remove parameter %d, again %d\n", (int)removed, (int)RemoveEventParameter(copy, 'S32v'));

    EventRef escape = key_event(kEventRawKeyDown, 27, 53, 0);
    EventRef period = key_event(kEventRawKeyDown, '.', 47, cmdKey);
    printf("user cancel: escape %d, command-period %d, q %d\n", IsUserCancelEventRef(escape),
           IsUserCancelEventRef(period), IsUserCancelEventRef(key));
    PostEvent(keyDown, 0x351B);
    Boolean cancel = CheckEventQueueForUserCancel();
    printf("cancel in queue %d, then %d\n", cancel, CheckEventQueueForUserCancel());
    return 0;
}
