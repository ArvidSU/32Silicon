// sdk: 10.6
// Contextual menus and font menus (docs/specs/carbon-menus.md, Phase 4): which clicks and events
// show a contextual menu, ContextualMenuSelect's results driven by posted mouse events over the
// model layout, its help item, the plug-in entry points, CreateStandardFontMenu against the font
// family iterator, and GetFontFamilyFromMenuSelection. Expected results come from documentation
// only:
// - Menus.h (10.6 SDK): IsShowContextualMenuClick, IsShowContextualMenuEvent ("it only requires
//   that the event contain kEventParamMouseButton and kEventParamKeyModifiers parameters"),
//   ContextualMenuSelect ("The system will add other items before displaying the contextual menu,
//   and it will remove those items before returning"; "ContextualMenuSelect returns the result code
//   userCanceledErr and sets outUserSelectionType to kCMNothingSelected"), kCMHelpItemOtherHelp,
//   kCMMenuItemSelected, kCMShowHelpSelected, InitContextualMenus, ProcessIsContextualMenuClient,
//   kHierarchicalFontMenuOption, the menu context flags (kMenuContextContextualMenu "When this flag is
//   set, the kMenuContextPopUpTracking flag will also be set").
// - Menu Manager Reference: IsShowContextualMenuClick ("a right-click does not return true with
//   IsShowContextualMenuClick unless ... Control-left-click"), IsShowContextualMenuEvent ("properly
//   supports right-click activation"), ContextualMenuSelect ("Returns userCanceledErr ... if the user
//   selects an item that requires no additional actions on your part"), CreateStandardFontMenu,
//   GetFontFamilyFromMenuSelection, the plug-in callbacks.
// - docs/specs/text-drawing.md: the font family iterator and FMGetFontFamilyName.
// - Decisions in docs/specs/carbon-menus.md: the plug-in entry points return unimpErr; contextual
//   menus get no plug-in items and a help item only for kCMHelpItemOtherHelp; font menus are sorted
//   case-insensitively; a text that names no family is kFMInvalidFontFamilyErr.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_check.h"
#include "carbon_ui_input.h"

static UInt32 context_flags;
static int handle_paste;

static OSStatus command_handler(EventHandlerCallRef call, EventRef e, void *user)
{
    (void)call;
    (void)user;
    HICommand command;
    memset(&command, 0, sizeof(command));
    GetEventParameter(e, kEventParamDirectObject, typeHICommand, NULL, sizeof(command), NULL, &command);
    GetEventParameter(e, kEventParamMenuContext, typeUInt32, NULL, 4, NULL, &context_flags);
    return handle_paste && command.commandID == 'past' ? noErr : eventNotHandledErr;
}

static int shows(UInt32 cls, UInt32 kind, int withButton, EventMouseButton button, UInt32 modifiers)
{
    EventRef e = NULL;
    CreateEvent(NULL, cls, kind, GetCurrentEventTime(), 0, &e);
    if (!e) return -1;
    if (withButton) SetEventParameter(e, kEventParamMouseButton, typeMouseButton, sizeof(button), &button);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    int r = IsShowContextualMenuEvent(e);
    ReleaseEvent(e);
    return r;
}

static OSStatus choose(MenuRef m, UInt32 help, ConstStr255Param text, short h, short v, UInt32 *type, MenuID *id,
                       MenuItemIndex *item)
{
    Point where = {300, 400};
    *type = 99;
    *id = 0;
    *item = 0;
    context_flags = 0;
    ui_press(600, 10);
    ui_step(0, 0, 0);
    ui_step(0, 0, 0);
    ui_step(kEventMouseDragged, h, v);
    ui_step(0, 0, 0);
    ui_step(kEventMouseUp, h, v);
    ui_run();
    OSStatus err = ContextualMenuSelect(m, where, false, help, text, NULL, type, id, item);
    ui_end();
    return err;
}

int main(void)
{
    EventRecord r;
    memset(&r, 0, sizeof(r));
    r.what = mouseDown;
    r.when = TickCount();
    r.where.h = r.where.v = 300;
    r.modifiers = controlKey;
    int c1 = IsShowContextualMenuClick(&r);
    r.modifiers = controlKey | cmdKey;
    int c5 = IsShowContextualMenuClick(&r);
    r.modifiers = 0;
    int c2 = IsShowContextualMenuClick(&r);
    r.what = mouseUp;
    r.modifiers = controlKey;
    int c3 = IsShowContextualMenuClick(&r);
    r.what = keyDown;
    int c4 = IsShowContextualMenuClick(&r);
    printf("contextual click: control-click %d, click %d, control mouse-up %d, control key %d, command-control %d\n", c1, c2, c3,
           c4, c5);
    printf("contextual event: secondary %d, control primary %d, primary %d, no button %d, window click secondary %d\n",
           shows(kEventClassMouse, kEventMouseDown, 1, kEventMouseButtonSecondary, 0),
           shows(kEventClassMouse, kEventMouseDown, 1, kEventMouseButtonPrimary, controlKey),
           shows(kEventClassMouse, kEventMouseDown, 1, kEventMouseButtonPrimary, 0),
           shows(kEventClassMouse, kEventMouseDown, 0, 0, controlKey),
           shows(kEventClassWindow, kEventWindowClickContentRgn, 1, kEventMouseButtonSecondary, 0));

    EventRef right = NULL;
    CreateEvent(NULL, kEventClassMouse, kEventMouseDown, GetCurrentEventTime(), kEventAttributeUserEvent, &right);
    HIPoint at = {300, 300};
    EventMouseButton second = kEventMouseButtonSecondary;
    UInt32 none = 0, once = 1;
    SetEventParameter(right, kEventParamMouseLocation, typeHIPoint, sizeof(at), &at);
    SetEventParameter(right, kEventParamMouseButton, typeMouseButton, sizeof(second), &second);
    SetEventParameter(right, kEventParamKeyModifiers, typeUInt32, sizeof(none), &none);
    SetEventParameter(right, kEventParamClickCount, typeUInt32, sizeof(once), &once);
    memset(&r, 0, sizeof(r));
    int converted = ConvertEventRefToEventRecord(right, &r);
    printf("secondary button as a record %d: what %d, control %d, contextual click %d\n", converted, r.what,
           (r.modifiers & controlKey) != 0, IsShowContextualMenuClick(&r));
    ReleaseEvent(right);
    CreateEvent(NULL, kEventClassMouse, kEventMouseUp, GetCurrentEventTime(), kEventAttributeUserEvent, &right);
    SetEventParameter(right, kEventParamMouseLocation, typeHIPoint, sizeof(at), &at);
    SetEventParameter(right, kEventParamMouseButton, typeMouseButton, sizeof(second), &second);
    SetEventParameter(right, kEventParamKeyModifiers, typeUInt32, sizeof(none), &none);
    memset(&r, 0, sizeof(r));
    converted = ConvertEventRefToEventRecord(right, &r);
    printf("its release %d: what %d, control %d\n", converted, r.what, (r.modifiers & controlKey) != 0);
    ReleaseEvent(right);

    ui_ready();
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(command_handler), 1,
                        (EventTypeSpec[]){{kEventClassCommand, kEventCommandProcess}}, NULL, NULL);
    MenuRef m = mc_menu(160, "Context");
    mc_add(m, "Cut", 'cut ');
    mc_add(m, "Copy", 'copy');
    mc_add(m, "Paste", 'past');
    CalcMenuSize(m);
    UInt32 type;
    MenuID id;
    MenuItemIndex item;
    OSStatus err = choose(m, kCMHelpItemNoHelp, NULL, 410, 325, &type, &id, &item);
    printf("choose copy: %d, type %u, menu %d, item %d, context %08x\n", (int)err, (unsigned)type, id, item,
           (unsigned)context_flags);
    err = choose(m, kCMHelpItemNoHelp, NULL, 900, 900, &type, &id, &item);
    printf("release outside: %d, type %u\n", (int)err, (unsigned)type);
    handle_paste = 1;
    err = choose(m, kCMHelpItemNoHelp, NULL, 410, 345, &type, &id, &item);
    handle_paste = 0;
    printf("handled paste: %d, type %u\n", (int)err, (unsigned)type);
    err = choose(m, kCMHelpItemOtherHelp, mc_p("More Help"), 410, 380, &type, &id, &item);
    printf("item below the help item: %d, type %u, menu %d, item %d\n", (int)err, (unsigned)type, id, item);
    err = choose(m, kCMHelpItemOtherHelp, mc_p("More Help"), 410, 310, &type, &id, &item);
    printf("help item: %d, type %u, menu %d, item %d, items afterwards %d\n", (int)err, (unsigned)type, id, item,
           CountMenuItems(m));
    err = choose(NULL, kCMHelpItemNoHelp, NULL, 410, 305, &type, &id, &item);
    printf("no menu: %d, type %u\n", (int)err, (unsigned)type);
    AEDesc empty = {typeNull, NULL};
    printf("plug-ins: examine %d, handle %d\n", (int)CMPluginExamineContext(NULL, &empty, NULL),
           (int)CMPluginHandleSelection(NULL, &empty, 1));
    printf("init %d, client %d\n", (int)InitContextualMenus(), ProcessIsContextualMenuClient(NULL));

    // Font menus against the font family iterator.
    FMFontFamilyIterator it;
    FMFontFamily family;
    int families = 0;
    if (FMCreateFontFamilyIterator(NULL, NULL, kFMDefaultOptions, &it) == noErr) {
        while (FMGetNextFontFamily(&it, &family) == noErr) {
            Str255 family_name;
            if (FMGetFontFamilyName(family, family_name) == noErr && family_name[0] && family_name[1] == '.') continue;
            families++;
        }
        FMDisposeFontFamilyIterator(&it);
    }
    MenuRef fonts = mc_menu(170, "Font");
    ItemCount count = 99;
    err = CreateStandardFontMenu(fonts, 0, 200, 0, &count);
    UInt16 n = CountMenuItems(fonts);
    int sorted = n > 0;
    for (UInt16 k = 1; k < n && k < 10; ++k) {
        CFStringRef s1 = NULL, s2 = NULL;
        CopyMenuItemTextAsCFString(fonts, k, &s1);
        CopyMenuItemTextAsCFString(fonts, (MenuItemIndex)(k + 1), &s2);
        if (!s1 || !s2 || CFStringCompare(s1, s2, kCFCompareCaseInsensitive) == kCFCompareGreaterThan) sorted = 0;
        if (s1) CFRelease(s1);
        if (s2) CFRelease(s2);
    }
    printf("font menu %d: items match families %d, first ten sorted %d, submenus %u\n", (int)err, families > 0 && n == families,
           sorted, (unsigned)count);
    FMFontFamily chosen = kInvalidFontFamily;
    FMFontStyle style = 99;
    OSStatus fe = GetFontFamilyFromMenuSelection(fonts, 1, &chosen, &style);
    CFStringRef first = NULL;
    Str255 name;
    CFIndex used = 0;
    name[0] = 0;
    CopyMenuItemTextAsCFString(fonts, 1, &first);
    if (first) {
        CFStringGetBytes(first, CFRangeMake(0, CFStringGetLength(first)), kCFStringEncodingMacRoman, '?', false,
                         name + 1, 255, &used);
        name[0] = (unsigned char)used;
        CFRelease(first);
    }
    printf("selection %d: family of item 1 %d, style %d\n", (int)fe,
           name[0] && FMGetFontFamilyFromName(name) == chosen && chosen != kInvalidFontFamily, style);
    mc_add(fonts, "NoSuchFontFamily", 0);
    chosen = 77;
    fe = GetFontFamilyFromMenuSelection(fonts, CountMenuItems(fonts), &chosen, &style);
    printf("not a family %d: %d %d", (int)fe, chosen, style);
    fe = GetFontFamilyFromMenuSelection(fonts, 0, &chosen, &style);
    printf(", item 0 %d: %d, past the end %d\n", (int)fe, chosen,
           (int)GetFontFamilyFromMenuSelection(fonts, (MenuItemIndex)(CountMenuItems(fonts) + 1), &chosen, &style));
    MenuRef hier = mc_menu(171, "Fonts");
    count = 99;
    err = CreateStandardFontMenu(hier, 0, 200, kHierarchicalFontMenuOption, &count);
    int submenus = 0, in_range = 0;
    for (UInt16 k = 1; k <= CountMenuItems(hier); ++k) {
        MenuRef sub = NULL;
        MenuID sub_id = 0;
        GetMenuItemHierarchicalMenu(hier, k, &sub);
        GetMenuItemHierarchicalID(hier, k, &sub_id);
        if (!sub) continue;
        submenus++;
        if (GetMenuID(sub) == sub_id && sub_id >= 200 && sub_id < 200 + (int)count && CountMenuItems(sub) > 1) in_range++;
    }
    printf("hierarchical font menu %d: some submenus %d, as many as counted %d, their IDs in range %d\n", (int)err,
           submenus > 0, submenus == (int)count, in_range == submenus);
    return 0;
}
