// sdk: 10.6
// Event handlers, the event queue, commands and hot keys: a handler's event types can be added to
// and removed one at a time, events are found in and taken from the queue, hot keys replace their
// key events, and secure input is counted. Expected results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static OSStatus record(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    const char *name = user;
    UInt32 cls = GetEventClass(event), kind = GetEventKind(event);
    printf(" %s(%c%c%c%c/%u", name, (char)(cls >> 24), (char)(cls >> 16), (char)(cls >> 8), (char)cls, (unsigned)kind);
    if (cls == kEventClassKeyboard && kind >= kEventHotKeyPressed) {
        EventHotKeyID id = {0, 0};
        GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof(id), NULL, &id);
        printf(" hot key %d", id.signature == 'S32h' ? (int)id.id : -1);
    } else if (cls == kEventClassKeyboard) {
        UInt32 code = 0;
        GetEventParameter(event, kEventParamKeyCode, typeUInt32, NULL, sizeof(code), NULL, &code);
        printf(" code %u current %d", (unsigned)code, GetCurrentEvent() == event);
    } else if (cls == kEventClassCommand) {
        HICommand command = {0, 0};
        GetEventParameter(event, kEventParamDirectObject, typeHICommand, NULL, sizeof(command), NULL, &command);
        printf(" ours %d attributes %u", command.commandID == 'S32c', (unsigned)command.attributes);
    }
    printf(")");
    return name[0] == '!' ? noErr : eventNotHandledErr;
}

static EventRef events[4];

static void send_all(const char *label, OSStatus status)
{
    printf("%s %d:", label, (int)status);
    for (int k = 0; k < 4; ++k) {
        OSStatus err = SendEventToEventTarget(events[k], GetApplicationEventTarget());
        if (err) printf(" %d", (int)err);
    }
    printf("\n");
}

static void post(UInt32 kind)
{
    EventRef event = NULL;
    CreateEvent(NULL, 'test', kind, 0, kEventAttributeNone, &event);
    PostEventToQueue(GetMainEventQueue(), event, kEventPriorityStandard);
    ReleaseEvent(event);
}

static void key(CGKeyCode code, bool down)
{
    CGEventRef event = CGEventCreateKeyboardEvent(NULL, code, down);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    usleep(30000);
}

static void chord(const char *label, CGKeyCode code)
{
    printf("%s:", label);
    key(55, true);
    key(56, true);
    key(code, true);
    key(code, false);
    key(56, false);
    key(55, false);
    pump_events(0.3);
    printf("\n");
}

static void handler_types(void)
{
    EventTargetRef app = GetApplicationEventTarget();
    EventTypeSpec types[] = {{'test', 1}, {'test', 2}, {'test', 3}};
    EventHandlerRef handler = NULL;
    for (int k = 0; k < 4; ++k) CreateEvent(NULL, 'test', k + 1, 2.5 * (k + 1), kEventAttributeNone, &events[k]);
    send_all("installed", InstallEventHandler(app, NewEventHandlerUPP(record), 1, types, "!", &handler));
    send_all("two more", AddEventTypesToHandler(handler, 2, types + 1));
    send_all("the same two again", AddEventTypesToHandler(handler, 2, types + 1));
    send_all("without the first", RemoveEventTypesFromHandler(handler, 1, types));
    send_all("removed again", RemoveEventTypesFromHandler(handler, 1, types));
    send_all("second removed once", RemoveEventTypesFromHandler(handler, 1, types + 1));
    send_all("all removed", RemoveEventTypesFromHandler(handler, 3, types));
    printf("no types %d %d, no handler %d %d\n", (int)AddEventTypesToHandler(handler, 0, types),
           (int)RemoveEventTypesFromHandler(handler, 0, types), (int)AddEventTypesToHandler(NULL, 1, types),
           (int)RemoveEventTypesFromHandler(NULL, 1, types));
    RemoveEventHandler(handler);
}

static void times_and_counts(void)
{
    printf("times %g %g", GetEventTime(events[0]), GetEventTime(events[1]));
    SetEventTime(events[0], 9);
    EventRef copy = CopyEvent(events[0]);
    printf(", set %g, copied %g\n", GetEventTime(events[0]), GetEventTime(copy));
    ReleaseEvent(copy);
    EventRef now = NULL;
    CreateEvent(NULL, 'test', 9, 0, kEventAttributeNone, &now);
    printf("time zero is now %d\n", fabs(GetEventTime(now) - GetCurrentEventTime()) < 5);
    EventRef same = RetainEvent(now);
    printf("retained %d count %u", same == now, (unsigned)GetEventRetainCount(now));
    ReleaseEvent(now);
    printf(", released %u\n", (unsigned)GetEventRetainCount(now));
    ReleaseEvent(now);
    printf("main loop %d, main queue %d, current event %d\n", GetCurrentEventLoop() == GetMainEventLoop(),
           GetCurrentEventQueue() == GetMainEventQueue(), GetCurrentEvent() != NULL);
    printf("double click %u ticks, caret %u ticks\n", (unsigned)GetDblTime(), (unsigned)GetCaretTime());
}

static void queue(void)
{
    EventQueueRef main_queue = GetMainEventQueue();
    EventTypeSpec all[] = {{'test', 7}, {'test', 8}, {'test', 9}};
    post(7);
    post(8);
    post(9);
    EventRef found = NULL;
    OSStatus err = ReceiveNextEvent(1, &all[1], 0, false, &found);
    printf("found %d in the queue %d", (int)err, IsEventInQueue(main_queue, found));
    printf(", removed %d", (int)RemoveEventFromQueue(main_queue, found));
    printf(", in the queue %d, again %d, no event %d\n", IsEventInQueue(main_queue, found),
           (int)RemoveEventFromQueue(main_queue, found), (int)RemoveEventFromQueue(main_queue, NULL));
    ReleaseEvent(found);
    for (int k = 0; k < 3; ++k) {
        err = ReceiveNextEvent(1, &all[k], 0, true, &found);
        printf("%s%d", k ? " " : "taken ", (int)err);
        if (err == noErr) ReleaseEvent(found);
    }
    printf("\n");
}

static void hot_keys(WindowRef window)
{
    EventTargetRef app = GetApplicationEventTarget();
    EventHotKeyID seven = {'S32h', 7}, eight = {'S32h', 8};
    EventHotKeyRef first = NULL, second = NULL, other = NULL;
    chord("a key", 40);
    printf("registered %d", (int)RegisterEventHotKey(40, cmdKey | shiftKey, seven, app, 0, &first));
    printf(", the same keys %d", (int)RegisterEventHotKey(40, cmdKey | shiftKey, eight, app, 0, &second));
    printf(", for the window %d\n",
           (int)RegisterEventHotKey(38, cmdKey | shiftKey, eight, GetWindowEventTarget(window), 0, &second));
    chord("the hot key", 40);
    chord("the window's hot key", 38);
    printf("without modifiers:");
    key(40, true);
    key(40, false);
    pump_events(0.3);
    printf("\n");
    printf("unregistered %d %d, nothing %d\n", (int)UnregisterEventHotKey(first), (int)UnregisterEventHotKey(second),
           (int)UnregisterEventHotKey(NULL));
    printf("no target %d, no result %d\n", (int)RegisterEventHotKey(40, cmdKey, seven, NULL, 0, &other),
           (int)RegisterEventHotKey(41, cmdKey | shiftKey, seven, app, 0, NULL));
    printf("a plain key %d:", (int)RegisterEventHotKey(1, 0, seven, app, 0, &other));
    key(1, true);
    key(1, false);
    pump_events(0.3);
    printf(" unregistered %d\n", (int)UnregisterEventHotKey(other));
    chord("a key again", 40);
}

static void commands(WindowRef window)
{
    HICommand command = {0, 'S32c'};
    printf("command:");
    printf(" %d\n", (int)ProcessHICommand(&command));
    HideWindow(window);
    pump_events(0.2);
    printf("without a window:");
    printf(" %d\n", (int)ProcessHICommand(&command));
    ShowWindow(window);
    SelectWindow(window);
    pump_events(0.2);
    MenuRef menu = NULL;
    CreateNewMenu(200, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("Item"), 0, 'S32c', NULL);
    InsertMenu(menu, 0);
    command.attributes = kHICommandFromMenu;
    command.menu.menuRef = menu;
    command.menu.menuItemIndex = 1;
    DisableMenuItem(menu, 1);
    printf("from a disabled item:");
    printf(" %d\n", (int)ProcessHICommand(&command));
    command.attributes = 0;
    EventTypeSpec type = {kEventClassCommand, kEventCommandProcess};
    EventHandlerRef handler = NULL;
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(record), 1, &type, "!app", &handler);
    printf("handled:");
    printf(" %d\n", (int)ProcessHICommand(&command));
    printf("no command: %d\n", (int)ProcessHICommand(NULL));
    RemoveEventHandler(handler);
}

int main(void)
{
    WindowRef window = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    handler_types();
    times_and_counts();
    queue();
    ShowWindow(window);
    SelectWindow(window);
    pump_events(0.3);
    EventTypeSpec types[] = {{kEventClassKeyboard, kEventRawKeyDown}, {kEventClassKeyboard, kEventRawKeyUp},
                             {kEventClassKeyboard, kEventHotKeyPressed}, {kEventClassKeyboard, kEventHotKeyReleased},
                             {kEventClassCommand, kEventCommandProcess}};
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(record), 5, types, "app", NULL);
    InstallEventHandler(GetWindowEventTarget(window), NewEventHandlerUPP(record), 5, types, "window", NULL);
    printf("focus target is its own %d\n",
           GetUserFocusEventTarget() && GetUserFocusEventTarget() != GetWindowEventTarget(window));
    hot_keys(window);
    commands(window);
    printf("standard handler %d", (int)InstallStandardEventHandler(GetWindowEventTarget(window)));
    WindowAttributes attributes = 0;
    GetWindowAttributes(window, &attributes);
    printf(" attribute %d", (attributes & kWindowStandardHandlerAttribute) != 0);
    printf(", again %d, application %d, nothing %d", (int)InstallStandardEventHandler(GetWindowEventTarget(window)),
           (int)InstallStandardEventHandler(GetApplicationEventTarget()), (int)InstallStandardEventHandler(NULL));
    printf(", removed %d\n", (int)RemoveStandardEventHandler(GetWindowEventTarget(window)));
    printf("secure input %d, enabled %d", IsSecureEventInputEnabled(), (int)EnableSecureEventInput());
    printf(" %d", IsSecureEventInputEnabled());
    EnableSecureEventInput();
    DisableSecureEventInput();
    printf(", twice on and once off %d", IsSecureEventInputEnabled());
    printf(", disabled %d", (int)DisableSecureEventInput());
    printf(" %d, once too often %d\n", IsSecureEventInputEnabled(), (int)DisableSecureEventInput());
    return 0;
}
