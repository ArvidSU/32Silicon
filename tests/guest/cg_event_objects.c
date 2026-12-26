// sdk: 10.6
// CGEvents and event sources as plain objects: every field, type, flag and string set and read back, copies, the flattened
// form and the settings of a source. Nothing is posted and no tap is made.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, CGEventRef e)
{
    printf("%s:", label);
    if (!e) {
        printf(" none\n");
        return;
    }
    CGPoint p = CGEventGetLocation(e);
    printf(" type %d flags %x at %.2f %.2f time %llu", (int)CGEventGetType(e), (unsigned)CGEventGetFlags(e), p.x, p.y, (unsigned long long)CGEventGetTimestamp(e));
    static const struct { CGEventField f; const char *name; } fields[] = {
        {kCGMouseEventNumber, "number"}, {kCGMouseEventClickState, "clicks"}, {kCGMouseEventButtonNumber, "button"}, {kCGMouseEventDeltaX, "dx"}, {kCGMouseEventDeltaY, "dy"}, {kCGMouseEventSubtype, "subtype"},
        {kCGKeyboardEventAutorepeat, "repeat"}, {kCGKeyboardEventKeycode, "key"}, {kCGScrollWheelEventDeltaAxis1, "scroll1"}, {kCGScrollWheelEventDeltaAxis2, "scroll2"}, {kCGScrollWheelEventPointDeltaAxis1, "points1"},
        {kCGScrollWheelEventFixedPtDeltaAxis1, "fixed1"}, {kCGScrollWheelEventIsContinuous, "continuous"}, {kCGEventSourceUserData, "user"}, {kCGTabletEventPointX, "tablet x"}, {kCGTabletEventDeviceID, "tablet"},
    };
    for (unsigned k = 0; k < sizeof(fields) / sizeof(fields[0]); ++k) {
        long long v = CGEventGetIntegerValueField(e, fields[k].f);
        double d = CGEventGetDoubleValueField(e, fields[k].f);
        if (v || d) printf(" %s %lld %.3f", fields[k].name, v, d);
    }
    double pressure = CGEventGetDoubleValueField(e, kCGMouseEventPressure);
    if (pressure) printf(" pressure %.3f", pressure);
    printf("\n");
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    CGEventSourceRef s = CGEventSourceCreate(kCGEventSourceStatePrivate);
    printf("source %d type %d state %d", s != NULL, s && CFGetTypeID(s) == CGEventSourceGetTypeID(), CGEventSourceGetSourceStateID(s) != 0);
    printf(" user data %lld", (long long)CGEventSourceGetUserData(s));
    CGEventSourceSetUserData(s, 0x123456789aLL);
    printf(" %llx", (long long)CGEventSourceGetUserData(s));
    printf(" pixels per line %.2f", CGEventSourceGetPixelsPerLine(s));
    CGEventSourceSetPixelsPerLine(s, 4.5);
    printf(" %.2f", CGEventSourceGetPixelsPerLine(s));
    CGEventSourceKeyboardType keyboard = CGEventSourceGetKeyboardType(s);
    CGEventSourceSetKeyboardType(s, 40);
    printf(" keyboard %d %d", keyboard != 0, CGEventSourceGetKeyboardType(s) == keyboard);
    printf(" suppression %.3f", CGEventSourceGetLocalEventsSuppressionInterval(s));
    CGEventSourceSetLocalEventsSuppressionInterval(s, 0.75);
    printf(" %.3f", CGEventSourceGetLocalEventsSuppressionInterval(s));
    printf(" filters");
    for (int k = 0; k < 2; ++k) printf(" %x", (unsigned)CGEventSourceGetLocalEventsFilterDuringSuppressionState(s, k));
    CGEventSourceSetLocalEventsFilterDuringSuppressionState(s, kCGEventFilterMaskPermitLocalKeyboardEvents, kCGEventSuppressionStateSuppressionInterval);
    for (int k = 0; k < 2; ++k) printf(" %x", (unsigned)CGEventSourceGetLocalEventsFilterDuringSuppressionState(s, k));
    printf("\n");
    CGEventSourceRef combined = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState), hid = CGEventSourceCreate(kCGEventSourceStateHIDSystemState), wrong = CGEventSourceCreate(12345);
    printf("combined %d hid %d wrong %d\n", combined ? (int)CGEventSourceGetSourceStateID(combined) : -9, hid ? (int)CGEventSourceGetSourceStateID(hid) : -9, wrong != NULL);

    CGEventRef e = CGEventCreate(NULL);
    printf("event type %d is %d\n", e && CFGetTypeID(e) == CGEventGetTypeID(), (int)CGEventGetType(e));
    CGEventRef mouse = CGEventCreateMouseEvent(s, kCGEventOtherMouseDown, CGPointMake(12.25, 34.75), 4);
    CGEventSetTimestamp(mouse, 5000000000ULL);
    show("mouse", mouse);
    CGEventSetIntegerValueField(mouse, kCGMouseEventClickState, 3);
    CGEventSetIntegerValueField(mouse, kCGMouseEventDeltaX, -7);
    CGEventSetDoubleValueField(mouse, kCGMouseEventDeltaY, 9.75);
    CGEventSetDoubleValueField(mouse, kCGMouseEventPressure, 0.5);
    CGEventSetIntegerValueField(mouse, kCGMouseEventNumber, 77);
    CGEventSetIntegerValueField(mouse, kCGEventSourceUserData, 0x7fffffffffLL);
    CGEventSetFlags(mouse, kCGEventFlagMaskShift | kCGEventFlagMaskCommand);
    CGEventSetLocation(mouse, CGPointMake(-3.5, 1000.125));
    show("changed", mouse);
    CGEventRef copy = CGEventCreateCopy(mouse);
    CGEventSetType(mouse, kCGEventMouseMoved);
    show("moved", mouse);
    show("copy", copy);
    CFDataRef flat = CGEventCreateData(NULL, copy);
    CGEventRef again = flat ? CGEventCreateFromData(NULL, flat) : NULL;
    printf("flattened %d\n", flat && CFDataGetLength(flat) > 100);
    show("unflattened", again);
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"not an event at all", 19);
    printf("from junk %d\n", CGEventCreateFromData(NULL, junk) != NULL);

    CGEventRef key = CGEventCreateKeyboardEvent(s, 0, true);
    CGEventSetTimestamp(key, 1);
    CGEventSetLocation(key, CGPointMake(7, 8));
    show("key down", key);
    UniChar text[8] = {0};
    UniCharCount n = 99;
    CGEventKeyboardGetUnicodeString(key, 8, &n, text);
    printf("string of a new key %d %x\n", (int)n, text[0]);
    static const UniChar mine[] = {'x', 0x20ac, 'z'};
    CGEventKeyboardSetUnicodeString(key, 3, mine);
    memset(text, 0, sizeof(text));
    CGEventKeyboardGetUnicodeString(key, 8, &n, text);
    printf("set %d %x %x %x", (int)n, text[0], text[1], text[2]);
    memset(text, 0, sizeof(text));
    CGEventKeyboardGetUnicodeString(key, 2, &n, text);
    printf(" short of room %d %x %x %x\n", (int)n, text[0], text[1], text[2]);
    CGEventSetIntegerValueField(key, kCGKeyboardEventKeycode, 0x31);
    CGEventSetIntegerValueField(key, kCGKeyboardEventAutorepeat, 1);
    show("another key", key);
    CGEventRef up = CGEventCreateKeyboardEvent(s, 0x38, false), shift = CGEventCreateKeyboardEvent(s, 0x38, true);
    CGEventSetTimestamp(up, 2), CGEventSetTimestamp(shift, 3);
    CGEventSetLocation(up, CGPointMake(7, 8)), CGEventSetLocation(shift, CGPointMake(7, 8));
    show("shift down", shift);
    show("shift up", up);

    CGEventRef wheel = CGEventCreateScrollWheelEvent(s, kCGScrollEventUnitLine, 2, 3, -2);
    CGEventSetTimestamp(wheel, 4);
    CGEventSetLocation(wheel, CGPointMake(5, 6));
    show("wheel by lines", wheel);
    wheel = CGEventCreateScrollWheelEvent(s, kCGScrollEventUnitPixel, 1, 30);
    CGEventSetTimestamp(wheel, 4);
    CGEventSetLocation(wheel, CGPointMake(5, 6));
    show("wheel by pixels", wheel);

    CGEventSourceRef from = CGEventCreateSourceFromEvent(mouse);
    printf("source of an event %d\n", from != NULL);
    CGEventSetSource(mouse, combined);
    printf("new source state %d\n", (int)CGEventGetIntegerValueField(mouse, kCGEventSourceStateID) == kCGEventSourceStateCombinedSessionState);
    CGEventRef fresh = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, CGPointZero, 0);
    printf("a new event has a time %d pid %d\n", CGEventGetTimestamp(fresh) != 0, CGEventGetIntegerValueField(fresh, kCGEventSourceUnixProcessID) != 0);
    printf("since the last event %d counted %d\n", CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateCombinedSessionState, kCGAnyInputEventType) >= 0, CGEventSourceCounterForEventType(s ? CGEventSourceGetSourceStateID(s) : 0, kCGEventKeyDown) == 0);
    return 0;
}
