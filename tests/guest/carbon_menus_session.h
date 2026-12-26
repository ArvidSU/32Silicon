/* The menus and the event recorder shared by carbon_menus_select and carbon_menus_keys. A recorded
   event is the menu's letter, one of b (begin tracking), e (end tracking), o (opening), c (closed),
   p (populate), n (enable items), t (target item), s (update status) and x (process command), and the
   item's index. The end events of menus other than the tracked one come in no fixed order and are only
   counted. Bits of the menu context above the documented ones are not shown. */
#ifndef CARBON_MENUS_SESSION_H
#define CARBON_MENUS_SESSION_H

#include "carbon_menus_check.h"

static MenuRef root, file, edit, find, pop;
static char seq[1024];
static int recording, cancel_opening, capture_tracking, handle_close, auto_enable;
static UInt32 dismissed, enable_context, command_context, last_command;
static int commands_seen, bar_hidden, bar_shown, menu_ends, app_ends;
static OSStatus tracking_err = 1, type_err = 1;
static MenuTrackingData tracking;
static UInt16 tracking_type = 99;

static char letter(MenuRef m)
{
    if (!m) return '0';
    if (m == root) return 'R';
    if (m == file) return 'F';
    if (m == edit) return 'E';
    if (m == find) return 'N';
    if (m == pop) return 'P';
    return '?';
}

static void token(char menu, char kind, int index)
{
    if (!recording || strlen(seq) > sizeof(seq) - 16) return;
    char t[16];
    if (index >= 0) snprintf(t, sizeof(t), "%s%c%c%d", seq[0] ? " " : "", menu, kind, index);
    else snprintf(t, sizeof(t), "%s%c%c", seq[0] ? " " : "", menu, kind);
    strcat(seq, t);
}

static void start(void)
{
    seq[0] = 0;
    recording = 1;
}

static const char *done(void)
{
    recording = 0;
    return seq[0] ? seq : "(none)";
}

static OSStatus menu_recorder(EventHandlerCallRef call, EventRef e, void *user)
{
    (void)call;
    char m = (char)(long)user;
    MenuItemIndex index = 0;
    UInt32 context = 0;
    GetEventParameter(e, kEventParamMenuContext, typeUInt32, NULL, 4, NULL, &context);
    if (GetEventKind(e) == kEventMenuPopulate && !(context & 0xFFFFF)) return eventNotHandledErr;
    switch (GetEventKind(e)) {
    case kEventMenuBeginTracking: token(m, 'b', -1); break;
    case kEventMenuEndTracking:
        if (m == 'R' || m == 'P') token(m, 'e', -1);
        else menu_ends++;
        if (m == 'R' || m == 'P') GetEventParameter(e, kEventParamMenuDismissed, typeUInt32, NULL, 4, NULL, &dismissed);
        break;
    case kEventMenuOpening:
        token(m, 'o', -1);
        if (cancel_opening && m == 'E') CancelMenuTracking(root, true, 0);
        break;
    case kEventMenuClosed: token(m, 'c', -1); break;
    case kEventMenuPopulate: token(m, 'p', -1); break;
    case kEventMenuEnableItems:
        token(m, 'n', -1);
        if (m == 'F') GetEventParameter(e, kEventParamMenuContext, typeUInt32, NULL, 4, NULL, &enable_context);
        enable_context &= 0xFFFFFF;
        break;
    case kEventMenuTargetItem:
        GetEventParameter(e, kEventParamMenuItemIndex, typeMenuItemIndex, NULL, sizeof(index), NULL, &index);
        token(m, 't', index);
        if (capture_tracking && m == 'F' && index == 1) {
            tracking_err = GetMenuTrackingData(NULL, &tracking);
            type_err = GetMenuType(file, &tracking_type);
        }
        break;
    }
    return eventNotHandledErr;
}

static OSStatus app_handler(EventHandlerCallRef call, EventRef e, void *user)
{
    (void)call;
    (void)user;
    if (GetEventClass(e) == kEventClassMenu) {
        if (GetEventKind(e) == kEventMenuBarHidden) bar_hidden++;
        if (GetEventKind(e) == kEventMenuBarShown) bar_shown++;
        if (GetEventKind(e) == kEventMenuEndTracking) app_ends++;
        return eventNotHandledErr;
    }
    HICommand command;
    memset(&command, 0, sizeof(command));
    GetEventParameter(e, kEventParamDirectObject, typeHICommand, NULL, sizeof(command), NULL, &command);
    if (GetEventKind(e) == kEventCommandUpdateStatus) {
        token(letter(command.menu.menuRef), 's', command.menu.menuItemIndex);
        if (auto_enable && command.commandID == 'auto') {
            EnableMenuItem(command.menu.menuRef, command.menu.menuItemIndex);
            return noErr;
        }
        return eventNotHandledErr;
    }
    token(letter(command.menu.menuRef), 'x', command.menu.menuItemIndex);
    commands_seen++;
    last_command = command.commandID;
    command_context = 0;
    GetEventParameter(e, kEventParamMenuContext, typeUInt32, NULL, 4, NULL, &command_context);
    command_context &= 0xFFFFFF;
    if (handle_close && command.commandID == 'clos') return noErr;
    return eventNotHandledErr;
}

static void watch(MenuRef m, char name)
{
    static const EventTypeSpec kinds[] = {
        {kEventClassMenu, kEventMenuBeginTracking}, {kEventClassMenu, kEventMenuEndTracking},
        {kEventClassMenu, kEventMenuOpening},       {kEventClassMenu, kEventMenuClosed},
        {kEventClassMenu, kEventMenuPopulate},      {kEventClassMenu, kEventMenuEnableItems},
        {kEventClassMenu, kEventMenuTargetItem},
    };
    if (m) InstallEventHandler(GetMenuEventTarget(m), NewEventHandlerUPP(menu_recorder), 7, kinds, (void *)(long)name, NULL);
}

static void item(MenuRef m, const char *text, MenuCommand command, UInt16 key)
{
    MenuItemIndex i = mc_add(m, text, command);
    if (key) SetMenuItemCommandKey(m, i, false, key);
}

static void make_menus(void)
{
    file = mc_menu(128, "File");
    item(file, "Open", 'open', 'O');
    item(file, "Disabled", 'dis ', 'D');
    DisableMenuItem(file, 2);
    item(file, "-", 0, 0);
    item(file, "Close", 'clos', 'W');
    item(file, "Zoom", 'zoom', 'Z');
    edit = mc_menu(129, "Edit");
    item(edit, "Undo", 'undo', 'Z');
    item(edit, "Find", 0, 0);
    item(edit, "Copy", 'copy', 'C');
    SetMenuItemModifiers(edit, 3, kMenuShiftModifier);
    item(edit, "Auto", 'auto', 'A');
    ChangeMenuItemAttributes(edit, 4, kMenuItemAttrAutoDisable, 0);
    find = mc_menu(130, "Find");
    item(find, "Find...", 'find', 'F');
    SetMenuItemModifiers(find, 1, kMenuNoCommandModifier);
    item(find, "Next", 'next', 'G');
    SetMenuItemHierarchicalMenu(edit, 2, find);
    InsertMenu(file, 0);
    InsertMenu(edit, 0);
    root = AcquireRootMenu();
    watch(root, 'R');
    watch(file, 'F');
    watch(edit, 'E');
    watch(find, 'N');
    static const EventTypeSpec app_kinds[] = {
        {kEventClassCommand, kEventCommandProcess}, {kEventClassCommand, kEventCommandUpdateStatus},
        {kEventClassMenu, kEventMenuBarHidden},     {kEventClassMenu, kEventMenuBarShown},
        {kEventClassMenu, kEventMenuEndTracking},
    };
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(app_handler), 5, app_kinds, NULL, NULL);
    CalcMenuSize(file);
    CalcMenuSize(edit);
    CalcMenuSize(find);
}

#endif
