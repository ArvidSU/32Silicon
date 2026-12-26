// sdk: 10.6
// Command keys, the event dispatcher's use of them, hiliting and the menu bar's visibility
// (docs/specs/carbon-menus.md, Phase 3). Expected results are 10.7.5's; the documentation is Menu
// Manager Reference (MenuKey, MenuEvent, IsMenuKeyEvent, InvalidateMenuEnabling, HideMenuBar), Inside
// Macintosh: Macintosh Toolbox Essentials ch. 3 (HiliteMenu, TheMenu) and CarbonEvents.h
// (kEventMenuEnableItems, kEventMenuMatchKey).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_session.h"

static int match_calls;
static MenuRef matcher;

static OSStatus match_handler(EventHandlerCallRef call, EventRef e, void *user)
{
    (void)call;
    (void)user;
    EventRef key = NULL;
    char c = 0;
    match_calls++;
    GetEventParameter(e, kEventParamEventRef, typeEventRef, NULL, sizeof(key), NULL, &key);
    if (key) GetEventParameter(key, kEventParamKeyMacCharCodes, typeChar, NULL, 1, NULL, &c);
    if (c == 'k' || c == 'K') {
        MenuItemIndex two = 2;
        SetEventParameter(e, kEventParamMenuItemIndex, typeMenuItemIndex, sizeof(two), &two);
        return noErr;
    }
    return menuItemNotFoundErr;
}

static EventRef key_event(UInt32 kind, char c, UInt32 code, UInt32 modifiers)
{
    EventRef e = NULL;
    CreateEvent(NULL, kEventClassKeyboard, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
    SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &c);
    SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    return e;
}

int main(void)
{
    SInt32 r;
    make_menus();
    printf("the menu before any %d\n", LMGetTheMenu());

    // Command keys.
    start();
    r = MenuKey('o');
    printf("menu key o: %s\n", done());
    printf("menu key o: result %08x, the menu %d\n", (unsigned)r, LMGetTheMenu());
    HiliteMenu(0);
    SInt32 kO = MenuKey('O'), kW = MenuKey('W'), kEsc = MenuKey(0x1B), kD = MenuKey('d'), kC = MenuKey('C'),
           kZ = MenuKey('Z');
    printf("menu keys: O %08x, W %08x, escape %08x, disabled d high %d, shifted C high %d, Z %08x\n", (unsigned)kO,
           (unsigned)kW, (unsigned)kEsc, (int)(kD >> 16), (int)(kC >> 16), (unsigned)kZ);
    SInt32 kA = MenuKey('A');
    int autoOff = IsMenuItemEnabled(edit, 4);
    auto_enable = 1;
    SInt32 kA2 = MenuKey('A');
    auto_enable = 0;
    printf("auto disable: A high %d enabled %d, with handler %08x enabled %d\n", (int)(kA >> 16), autoOff, (unsigned)kA2,
           IsMenuItemEnabled(edit, 4));
    HiliteMenu(0);

    EventRecord ev;
    memset(&ev, 0, sizeof(ev));
    ev.what = keyDown;
    ev.message = 'C' | (8 << 8);
    ev.modifiers = cmdKey | shiftKey;
    UInt32 eC = MenuEvent(&ev);
    ev.message = 'c' | (8 << 8);
    ev.modifiers = cmdKey;
    UInt32 ec = MenuEvent(&ev);
    ev.message = 'f' | (3 << 8);
    ev.modifiers = 0;
    UInt32 ef = MenuEvent(&ev);
    MenuID afterF = LMGetTheMenu();
    HiliteMenu(0);
    ev.what = autoKey;
    ev.message = 'o' | (31 << 8);
    ev.modifiers = cmdKey;
    UInt32 eo = MenuEvent(&ev);
    printf("menu event: shift C %08x, plain c high %d, f without command %08x the menu %d, auto key %08x\n",
           (unsigned)eC, (int)(ec >> 16), (unsigned)ef, afterF, (unsigned)eo);
    HiliteMenu(0);

    EventRef eO = key_event(kEventRawKeyDown, 'o', 31, cmdKey), eD = key_event(kEventRawKeyDown, 'd', 2, cmdKey);
    EventRef eF = key_event(kEventRawKeyDown, 'f', 3, 0), eR = key_event(kEventRawKeyRepeat, 'o', 31, cmdKey);
    MenuRef km = NULL, km2 = NULL, km3 = NULL;
    MenuItemIndex ki = 0, ki2 = 0, ki3 = 0, ignored = 0;
    Boolean b1 = IsMenuKeyEvent(NULL, eO, kMenuEventQueryOnly, &km, &ki);
    MenuID afterQuery = LMGetTheMenu();
    Boolean b2 = IsMenuKeyEvent(NULL, eD, 0, NULL, NULL);
    Boolean b3 = IsMenuKeyEvent(NULL, eD, kMenuEventIncludeDisabledItems | kMenuEventQueryOnly, &km2, &ki2);
    Boolean b4 = IsMenuKeyEvent(edit, eF, kMenuEventDontCheckSubmenus | kMenuEventQueryOnly, NULL, &ignored);
    Boolean b5 = IsMenuKeyEvent(edit, eF, kMenuEventQueryOnly, &km3, &ki3);
    Boolean b6 = IsMenuKeyEvent(NULL, eR, kMenuEventQueryOnly, NULL, NULL);
    ChangeMenuItemAttributes(file, 1, kMenuItemAttrAutoRepeat, 0);
    Boolean b7 = IsMenuKeyEvent(NULL, eR, kMenuEventQueryOnly, NULL, NULL);
    EventRef mouse = NULL;
    CreateEvent(NULL, kEventClassMouse, kEventMouseDown, GetCurrentEventTime(), 0, &mouse);
    Boolean b8 = IsMenuKeyEvent(NULL, mouse, kMenuEventQueryOnly, NULL, NULL);
    printf("is menu key: o %d file %d item %d the menu %d, d %d, d with disabled %d item %d, f in edit only %d, f with "
           "submenus %d find %d item %d, repeat %d then %d, mouse %d\n",
           b1, km == file && file, ki, afterQuery, b2, b3, ki2, b4, b5, km3 == find && find, ki3, b6, b7, b8);

    matcher = mc_menu(150, "Match");
    mc_add(matcher, "One", 0);
    mc_add(matcher, "Two", 0);
    static const EventTypeSpec match_kind[] = {{kEventClassMenu, kEventMenuMatchKey}};
    if (matcher) InstallEventHandler(GetMenuEventTarget(matcher), NewEventHandlerUPP(match_handler), 1, match_kind, NULL, NULL);
    InsertMenu(matcher, 0);
    SInt32 kK = MenuKey('K'), kO2 = MenuKey('O');
    printf("match key: K %08x, O %08x, handler calls %d\n", (unsigned)kK, (unsigned)kO2, match_calls);
    DeleteMenu(150);
    HiliteMenu(0);

    ChangeMenuItemAttributes(file, 4, kMenuItemAttrUpdateSingleItem, 0);
    start();
    r = MenuKey('W');
    printf("update single item: %s, result %08x\n", done(), (unsigned)r);
    HiliteMenu(0);

    // Idle enabling, and invalid items.
    FlushEventQueue(GetMainEventQueue());
    InvalidateMenuEnabling(file);
    enable_context = 0;
    start();
    RunCurrentEventLoop(0.1);
    done();
    char only[256] = "";
    for (char *t = strtok(seq, " "); t; t = strtok(NULL, " "))
        if (t[0] == 'F') {
            strcat(only, only[0] ? " " : "");
            strcat(only, t);
        }
    printf("idle enabling: %s, context %08x\n", only[0] ? only : "(none)", (unsigned)enable_context);
    OSStatus bad = InvalidateMenuItems(file, 0, 1);
    InvalidateMenuItems(file, 2, 2);
    printf("invalid items %d %d %d %d", IsMenuItemInvalid(file, 1), IsMenuItemInvalid(file, 2), IsMenuItemInvalid(file, 3),
           IsMenuItemInvalid(file, 4));
    UpdateInvalidMenuItems(file);
    printf(", after update %d %d, bad range %d\n", IsMenuItemInvalid(file, 2), IsMenuItemInvalid(file, 3), (int)bad);

    // The event dispatcher matches command keys before WaitNextEvent returns them.
    EventRecord er;
    int gotKey = 0;
    last_command = 0;
    command_context = 0;
    handle_close = 1;
    EventRef cmdW = key_event(kEventRawKeyDown, 'w', 13, cmdKey);
    PostEventToQueue(GetMainEventQueue(), cmdW, kEventPriorityStandard);
    for (int k = 0; k < 5; ++k)
        if (WaitNextEvent(everyEvent, &er, 0, NULL) && er.what == keyDown) gotKey = 1;
    char code[5];
    printf("dispatcher handled: key returned %d, command %s context %08x\n", gotKey, mc_fourcc(last_command, code),
           (unsigned)command_context);
    gotKey = 0;
    last_command = 0;
    char ch = 0;
    int withCommand = 0;
    EventRef cmdO = key_event(kEventRawKeyDown, 'o', 31, cmdKey);
    PostEventToQueue(GetMainEventQueue(), cmdO, kEventPriorityStandard);
    for (int k = 0; k < 5 && !gotKey; ++k)
        if (WaitNextEvent(everyEvent, &er, 0, NULL) && er.what == keyDown) {
            gotKey = 1;
            ch = (char)(er.message & charCodeMask);
            withCommand = (er.modifiers & cmdKey) != 0;
        }
    SInt32 viaKey = gotKey ? MenuKey(ch) : 0;
    printf("dispatcher unhandled: key returned %d char %c command %d, command seen %s, menu key %08x\n", gotKey,
           ch ? ch : '-', withCommand, mc_fourcc(last_command, code), (unsigned)viaKey);
    HiliteMenu(0);

    // Hiliting, and the menu bar's visibility.
    HiliteMenu(129);
    MenuID h1 = LMGetTheMenu();
    HiliteMenu(999);
    MenuID h2 = LMGetTheMenu();
    HiliteMenu(130);
    printf("hilite: %d then %d then %d\n", h1, h2, LMGetTheMenu());
    Point top;
    top.h = 10;
    top.v = 10;
    WindowRef none = NULL;
    HideMenuBar();
    printf("hidden: visible %d, find %d\n", IsMenuBarVisible(), FindWindow(top, &none));
    ShowMenuBar();
    printf("shown: visible %d, find %d\n", IsMenuBarVisible(), FindWindow(top, &none));
    printf("bar events: hidden %d shown %d, height %d\n", bar_hidden, bar_shown, GetMBarHeight());
    return 0;
}
