// sdk: 10.6
// The rest of the window family: Apple event interaction levels, accessibility flags, symbolic
// hotkey modes, window colour spaces and content borders, type selection and the Translation
// Manager's documented failures (docs/specs/carbon-windows.md, Phase 6). Expected results come from
// documentation only:
// - HIAccessibility.h (10.6 SDK): "By default, an HIObject is *not* accessibility ignored";
//   AXUIElementCreateWithHIObjectAndIdentifier, AXUIElementGetHIObject, AXUIElementGetIdentifier.
// - CarbonEvents.h: GetSymbolicHotKeyMode ("If there are no requests on the stack, it returns
//   zero"); PushSymbolicHotKeyMode / PopSymbolicHotKeyMode (the most recently pushed mode is in use);
//   GetEventMonitorTarget.
// - MacWindows.h: HIWindowSetSharingType ("A window's default sharing state on creation is
//   kHIWindowSharingReadOnly"); HIWindowSetContentBorderThickness ("If any value other than 0 is used
//   for the left or right fields, this function will return paramErr"); HIWindowCopyColorSpace ("If
//   this API is called before a color space has been explicitly assigned to a window, the window's
//   default colorspace is returned"); HIWindowGetBackingLocation ("will always be either
//   kHIWindowBackingLocationVideoMemory or kHIWindowBackingLocationMainMemory");
//   HIWindowIsOnActiveSpace.
// - Decisions in docs/specs/carbon-windows.md: type selection matches the typed prefix ignoring case
//   and diacritical marks; the Translation Manager has no translators (ExtendFileTypeList returns the
//   original list, GetFileTranslationPaths finds 0 paths, TranslateFile has no path to follow).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static Boolean item_string(short item, ScriptCode *script, StringPtr *string, void *data)
{
    static unsigned char names[3][8] = {"\005apple", "\005Berry", "\006cherry"};
    (void)data;
    if (item < 0 || item > 2) return false;
    *script = smRoman;
    *string = (StringPtr)names[item];
    return true;
}

int main(void)
{
    AEInteractAllowed level = 99;
    AEGetInteractionAllowed(&level);
    printf("interaction level %d\n", level);
    AESetInteractionAllowed(kAEInteractWithAll);
    AEGetInteractionAllowed(&level);
    printf("after set %d\n", level);

    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 200, 300, 'W');
    printf("accessibility ignored %d", HIObjectIsAccessibilityIgnored((HIObjectRef)w));
    HIObjectSetAccessibilityIgnored((HIObjectRef)w, true);
    printf(", after set %d\n", HIObjectIsAccessibilityIgnored((HIObjectRef)w));
    AXUIElementRef element = AXUIElementCreateWithHIObjectAndIdentifier((HIObjectRef)w, 5);
    UInt64 identifier = 0;
    if (element) AXUIElementGetIdentifier(element, &identifier);
    printf("element %d, object %d, identifier %d\n", element != NULL, element && AXUIElementGetHIObject(element) == (HIObjectRef)w,
           (int)identifier);

    printf("hotkey mode %u", (unsigned)GetSymbolicHotKeyMode());
    void *token = PushSymbolicHotKeyMode(kHIHotKeyModeAllDisabled);
    printf(", pushed %d", GetSymbolicHotKeyMode() == kHIHotKeyModeAllDisabled);
    PopSymbolicHotKeyMode(token);
    printf(", popped %u\n", (unsigned)GetSymbolicHotKeyMode());
    printf("monitor target %d\n", GetEventMonitorTarget() != NULL);

    printf("sharing read only %d\n", HIWindowGetSharingType(w) == kHIWindowSharingReadOnly);
    HIContentBorderMetrics border = {10, 1, 20, 0};
    printf("border with a left side %d\n", (int)HIWindowSetContentBorderThickness(w, &border));
    border.left = 0;
    OSStatus err = HIWindowSetContentBorderThickness(w, &border);
    HIContentBorderMetrics got = HIWindowGetContentBorderThickness(w);
    printf("border %d: %.0f %.0f\n", (int)err, got.top, got.bottom);
    CGColorSpaceRef space = HIWindowCopyColorSpace(w);
    printf("default colour space %d\n", space != NULL);
    HIWindowBackingLocation where = HIWindowGetBackingLocation(w, NULL);
    printf("backing location valid %d, on the active space %d\n",
           where == kHIWindowBackingLocationVideoMemory || where == kHIWindowBackingLocationMainMemory,
           HIWindowIsOnActiveSpace(w));

    TypeSelectRecord tsr;
    TypeSelectClear(&tsr);
    EventRecord key = {keyDown, 'b', TickCount(), {0, 0}, 0};
    Boolean first = TypeSelectNewKey(&key, &tsr);
    key.message = 'E';
    Boolean second = TypeSelectNewKey(&key, &tsr);
    short found = TypeSelectFindItem(&tsr, 3, tsNormalSelectMode, NewIndexToStringUPP(item_string), NULL);
    printf("type select %d %d, found %d\n", first, second, found);

    FileType original[1] = {'TEXT'}, extended[8];
    short n = 8;
    err = ExtendFileTypeList(original, 1, extended, &n);
    printf("extended list %d: %d %d\n", (int)err, n, n > 0 && extended[0] == 'TEXT');
    FSSpec spec;
    memset(&spec, 0, sizeof(spec));
    FileTranslationSpec paths[4];
    printf("translation paths %d\n", GetFileTranslationPaths(&spec, 'PICT', 4, paths));
    printf("translate file %d\n", (int)TranslateFile(&spec, &spec, &paths[0]));
    return 0;
}
