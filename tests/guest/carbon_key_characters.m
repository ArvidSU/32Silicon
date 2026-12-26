// sdk: 10.6
// The characters a Carbon program reads for keys that have none of their own, from keys pressed on
// the keyboard (Events.h, kLeftArrowCharCode and the other character codes; IM:Macintosh Toolbox
// Essentials ch. 2, the message field of a key-down event). Real macOS gets real key presses; in
// 32Silicon's headless mode the same presses arrive as AppKit events, whose characters are the
// function key codes of NSEvent.h.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"

static const struct {
    const char *name;
    CGKeyCode code;
    unichar appkit;
} keys[] = {{"left", 0x7B, NSLeftArrowFunctionKey}, {"right", 0x7C, NSRightArrowFunctionKey},
            {"up", 0x7E, NSUpArrowFunctionKey},     {"down", 0x7D, NSDownArrowFunctionKey},
            {"home", 0x73, NSHomeFunctionKey},      {"end", 0x77, NSEndFunctionKey},
            {"page up", 0x74, NSPageUpFunctionKey}, {"page down", 0x79, NSPageDownFunctionKey},
            {"delete", 0x33, NSDeleteCharacter},    {"forward delete", 0x75, NSDeleteFunctionKey},
            {"help", 0x72, NSHelpFunctionKey},      {"clear", 0x47, NSClearLineFunctionKey},
            {"F5", 0x60, NSF5FunctionKey},          {"return", 0x24, NSCarriageReturnCharacter},
            {"enter", 0x4C, NSEnterCharacter},      {"tab", 0x30, NSTabCharacter},
            {"escape", 0x35, 0x1B}};
enum { KEYS = sizeof(keys) / sizeof(keys[0]) };

static WindowRef win;
static void press(int k)
{
    for (int down = 1; down >= 0; --down) {
        if (ui_real()) {
            CGEventRef e = CGEventCreateKeyboardEvent(NULL, keys[k].code, down);
            CGEventSetFlags(e, 0);
            CGEventPost(kCGHIDEventTap, e);
            CFRelease(e);
        } else {
            NSString *s = [NSString stringWithCharacters:&keys[k].appkit length:1];
            [NSApp postEvent:[NSEvent keyEventWithType:down ? NSKeyDown : NSKeyUp location:NSZeroPoint modifierFlags:0
                                             timestamp:0 windowNumber:0 context:nil characters:s
                           charactersIgnoringModifiers:s isARepeat:NO keyCode:keys[k].code]
                     atStart:NO];
        }
    }
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    win = ui_window(kDocumentWindowClass, kWindowStandardHandlerAttribute, 100, 100, 300, 400, 'W');
    ShowWindow(win);
    SelectWindow(win);
    ui_ready();
    for (int k = 0; k < KEYS; ++k) {
        press(k);
        EventRecord e;
        int got = 0;
        for (int n = 0; n < 30 && !got; ++n) got = WaitNextEvent(keyDownMask, &e, 2, NULL) && e.what == keyDown;
        printf("%s: character %02x key code %02x\n", keys[k].name, got ? (int)(e.message & charCodeMask) : -1,
               got ? (int)((e.message & keyCodeMask) >> 8) : -1);
    }
    [pool release];
    return 0;
}
