// sdk: 10.6
// What SetSystemUIMode and HideMenuBar change: the mode read back, the menu bar's height, and the
// area GetGrayRgn and GetAvailableWindowPositioningBounds leave for windows.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static OSStatus changed(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    UInt32 mode = 99;
    GetEventParameter(event, kEventParamSystemUIMode, typeUInt32, NULL, sizeof(mode), NULL, &mode);
    printf("mode changed event %u\n", (unsigned)mode);
    return eventNotHandledErr;
}

static int bars_told, bars_shown, bars_hidden;

static OSStatus bar(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    int hidden = GetEventKind(event) == kEventMenuBarHidden;
    if (hidden) ++bars_hidden;
    else ++bars_shown;
    if (bars_told) printf("menu bar %s event\n", hidden ? "hidden" : "shown");
    return eventNotHandledErr;
}

static void state(const char *label, OSStatus err)
{
    SystemUIMode mode = 99;
    SystemUIOptions options = 99;
    GetSystemUIMode(&mode, &options);
    Rect gray, available, screen = (**GetMainDevice()).gdRect;
    GetRegionBounds(GetGrayRgn(), &gray);
    GetAvailableWindowPositioningBounds(GetMainDevice(), &available);
    printf("%s %d: mode %u options %u, bar visible %d height %d, gray top %d, available top %d, whole height %d\n", label, (int)err,
           (unsigned)mode, (unsigned)options, IsMenuBarVisible(), GetMBarHeight(), gray.top, available.top,
           gray.bottom == screen.bottom);
}

int main(void)
{
    EventTypeSpec spec = {kEventClassApplication, kEventAppSystemUIModeChanged};
    InstallApplicationEventHandler(NewEventHandlerUPP(changed), 1, &spec, NULL, NULL);
    EventTypeSpec bars[] = {{kEventClassMenu, kEventMenuBarHidden}, {kEventClassMenu, kEventMenuBarShown}};
    InstallApplicationEventHandler(NewEventHandlerUPP(bar), 2, bars, NULL, NULL);
    ui_settle();
    state("start", noErr);
    state("content suppressed", SetSystemUIMode(kUIModeContentSuppressed, 0));
    state("content hidden", SetSystemUIMode(kUIModeContentHidden, 0));
    state("all suppressed", SetSystemUIMode(kUIModeAllSuppressed, 0));
    state("all hidden", SetSystemUIMode(kUIModeAllHidden, kUIOptionDisableProcessSwitch | kUIOptionDisableForceQuit));
    state("all hidden again", SetSystemUIMode(kUIModeAllHidden, 0));
    state("auto show", SetSystemUIMode(kUIModeAllSuppressed, kUIOptionAutoShowMenuBar));
    state("normal with options", SetSystemUIMode(kUIModeNormal, kUIOptionDisableProcessSwitch));
    state("no such mode", SetSystemUIMode(9, 0));
    state("normal", SetSystemUIMode(kUIModeNormal, 0));
    HideMenuBar();
    state("bar hidden", noErr);
    HideMenuBar();
    ShowMenuBar();
    state("hidden twice, shown once", noErr);
    SetSystemUIMode(kUIModeAllHidden, 0);
    ShowMenuBar();
    state("shown over all hidden", noErr);
    SetSystemUIMode(kUIModeNormal, 0);
    state("normal", noErr);
    printf("menu bar events before the event loop runs: hidden %d shown %d\n", bars_hidden, bars_shown);
    ui_settle();
    printf("after it: hidden %d shown %d\n", bars_hidden, bars_shown);
    bars_told = 1;
    HideMenuBar();
    printf("hidden\n");
    ui_settle();
    ShowMenuBar();
    printf("shown\n");
    ui_settle();
    return 0;
}
