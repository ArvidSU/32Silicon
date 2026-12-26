// sdk: 10.6
// Keys in edit text controls: words with option, the ends with command, the anchor of a selection
// extended with shift, forward delete, Return and Enter, and the editing commands without a menu
// (HITextViews.h, kEventTextShouldChangeInRange, kEventTextAccepted, kControlEditTextSingleLineTag,
// kControlEditTextLockedTag; IM:Text ch. 2, TEKey). The keys are pressed on the real keyboard where
// there is one.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"

static WindowRef win;

static OSStatus handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    CFRange range = {-1, -1};
    CFStringRef text = NULL;
    switch (GetEventKind(event)) {
    case kEventTextShouldChangeInRange:
        GetEventParameter(event, kEventParamTextSelection, typeCFRange, NULL, sizeof(range), NULL, &range);
        GetEventParameter(event, kEventParamCandidateText, typeCFStringRef, NULL, sizeof(text), NULL, &text);
        printf("(change %d %d to %d) ", (int)range.location, (int)range.length, text ? (int)CFStringGetLength(text) : 0);
        break;
    case kEventTextAccepted: printf("(accepted) "); break;
    }
    return eventNotHandledErr;
}

static void dispatch(EventTimeout wait)
{
    EventRef e;
    while (ReceiveNextEvent(0, NULL, wait, true, &e) == noErr) {
        SendEventToEventTarget(e, GetEventDispatcherTarget());
        ReleaseEvent(e);
    }
}

static void key(const char *label, ControlRef c, UniChar ch, UInt32 code, UInt32 modifiers)
{
    printf("  %s: ", label);
    if (ui_real()) {
        for (int down = 1; down >= 0; --down) {
            CGEventRef e = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)code, down);
            CGEventSetFlags(e, (modifiers & cmdKey ? kCGEventFlagMaskCommand : 0) |
                                   (modifiers & shiftKey ? kCGEventFlagMaskShift : 0) |
                                   (modifiers & optionKey ? kCGEventFlagMaskAlternate : 0));
            CGEventPost(kCGHIDEventTap, e);
            CFRelease(e);
        }
        dispatch(0.3);
    } else {
        EventRef e = NULL;
        char mac = (char)ch;
        CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
        SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &mac);
        SetEventParameter(e, kEventParamKeyUnicodes, typeUnicodeText, sizeof(ch), &ch);
        SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
        SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
        PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
        ReleaseEvent(e);
        dispatch(0);
    }
    CFStringRef s = NULL;
    char text[64] = "";
    ControlEditTextSelectionRec sel = {-1, -1};
    ControlRef focus = NULL;
    GetControlData(c, 0, kControlEditTextCFStringTag, sizeof(s), &s, NULL);
    GetControlData(c, 0, kControlEditTextSelectionTag, sizeof(sel), &sel, NULL);
    if (s) CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    if (s) CFRelease(s);
    for (char *p = text; *p; ++p)
        if (*p == '\r') *p = '|';
    GetKeyboardFocus(win, &focus);
    printf("%s, %d %d%s\n", text, sel.selStart, sel.selEnd, focus == c ? "" : ", no focus");
}

static void select_range(ControlRef c, int from, int to)
{
    ControlEditTextSelectionRec sel = {(SInt16)from, (SInt16)to};
    SetControlData(c, 0, kControlEditTextSelectionTag, sizeof(sel), &sel);
}

static void set_text(ControlRef c, CFStringRef s) { SetControlData(c, 0, kControlEditTextCFStringTag, sizeof(s), &s); }

static void run(ControlRef c, int single)
{
    if (!single) {
        set_text(c, CFSTR("one two, three"));
        select_range(c, 9, 9);
        key("option left", c, 0x1C, 0x7B, optionKey);
        select_range(c, 4, 4);
        key("option right", c, 0x1D, 0x7C, optionKey);
        key("option delete", c, 0x08, 0x33, optionKey);
        select_range(c, 3, 3);
        key("forward delete", c, 0x7F, 0x75, 0);
        select_range(c, 5, 7);
        key("left", c, 0x1C, 0x7B, 0);
        key("command right", c, 0x1D, 0x7C, cmdKey);
        select_range(c, 5, 5);
        key("right", c, 0x1D, 0x7C, 0);
        key("shift left", c, 0x1C, 0x7B, shiftKey);
        key("shift left", c, 0x1C, 0x7B, shiftKey);
        key("shift right", c, 0x1D, 0x7C, shiftKey);
        ClearCurrentScrap();
        select_range(c, 0, 3);
        key("command C", c, 'c', 8, cmdKey);
        key("command X", c, 'x', 7, cmdKey);
        key("command V", c, 'v', 9, cmdKey);
        key("command G", c, 'g', 5, cmdKey);
        key("command A", c, 'a', 0, cmdKey);
    }
    set_text(c, CFSTR("abc"));
    select_range(c, 1, 1);
    key("return", c, 0x0D, 0x24, 0);
    if (!single) {
        select_range(c, 2, 2);
        Boolean lock = true;
        SetControlData(c, 0, kControlEditTextLockedTag, sizeof(lock), &lock);
        key("Q when locked", c, 'Q', 12, shiftKey);
    }
}

int main(void)
{
    win = ui_window(kDocumentWindowClass, kWindowStandardHandlerAttribute, 100, 100, 300, 500, 'W');
    ShowWindow(win);
    SelectWindow(win);
    SetPortWindowPort(win);
    ui_ready();
    EventTypeSpec kinds[] = {{kEventClassTextField, kEventTextShouldChangeInRange}, {kEventClassTextField, kEventTextAccepted}};
    for (int k = 0; k < 3; ++k) {
        static const char *names[] = {"Unicode edit text", "single line", "classic edit text"};
        Rect r = {60, 20, 80, 200};
        ControlRef c = NULL;
        if (k < 2) CreateEditUnicodeTextControl(win, &r, CFSTR(""), false, NULL, &c);
        else CreateEditTextControl(win, &r, CFSTR(""), false, false, NULL, &c);
        Boolean single = k == 1;
        OSStatus err = SetControlData(c, 0, kControlEditTextSingleLineTag, sizeof(single), &single);
        printf("%s: single line tag %d\n", names[k], (int)err);
        InstallEventHandler(GetControlEventTarget(c), NewEventHandlerUPP(handler), 2, kinds, NULL, NULL);
        SetKeyboardFocus(win, c, kControlFocusNextPart);
        run(c, single);
        DisposeControl(c);
    }
    DisposeWindow(win);
    return 0;
}
