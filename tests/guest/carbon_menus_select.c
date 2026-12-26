// sdk: 10.6
// Menu tracking: the event sequence, the context flags, the result, TheMenu and MenuChoice of
// MenuSelect and PopUpMenuSelect, and the tracking data (docs/specs/carbon-menus.md, Phase 3). The
// mouse is the real one on a real Mac (carbon_ui_input.h). Expected results are 10.7.5's; the
// coordinates that depend on the machine's fonts are measured, not printed.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_session.h"
#include "carbon_ui_input.h"

static short file_h = 10, edit_h = 110;

// The bar's titles lie where the program's name leaves them on a real Mac: a drag along the bar tells.
static void find_titles(void)
{
    if (!ui_real()) return;
    Point p = {10, 120};
    ui_press(p.h, p.v);
    for (short h = 140; h < 460; h += 20) ui_step(kEventMouseDragged, h, 10);
    ui_step(kEventMouseUp, 700, 500);
    ui_pause = 80;
    file_h = edit_h = 0;
    ui_run();
    MenuSelect(p);
    ui_end();
    ui_pause = 150;
}

static OSStatus title_watcher(EventHandlerCallRef call, EventRef e, void *user)
{
    (void)call;
    (void)e;
    short *h = user;
    if (!*h) {
        Point p;
        GetGlobalMouse(&p);
        *h = p.h;
    }
    return eventNotHandledErr;
}

static SInt32 track(short h)
{
    Point p = {10, h};
    command_context = 0;
    ui_run();
    SInt32 r = MenuSelect(p);
    ui_end();
    return r;
}

int main(void)
{
    make_menus();
    static const EventTypeSpec opening[] = {{kEventClassMenu, kEventMenuOpening}};
    InstallEventHandler(GetMenuEventTarget(file), NewEventHandlerUPP(title_watcher), 1, opening, &file_h, NULL);
    InstallEventHandler(GetMenuEventTarget(edit), NewEventHandlerUPP(title_watcher), 1, opening, &edit_h, NULL);
    short w = GetMenuWidth(edit);
    printf("menus %d, file height %d, edit width positive %d\n", mc_top_count(), GetMenuHeight(file), w > 0);
    ui_ready();
    find_titles();

    // A choice from the menu bar.
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, file_h, 35);
    ui_step(kEventMouseUp, file_h, 35);
    capture_tracking = 1;
    start();
    SInt32 r = track(file_h);
    capture_tracking = 0;
    printf("open: %s\n", done());
    printf("menu select open: result %08x, the menu %d, context %08x, dismissed %u, choice %08x\n", (unsigned)r,
           LMGetTheMenu(), (unsigned)command_context, (unsigned)dismissed, (unsigned)MenuChoice());
    printf("tracking data %d: file %d, under %d, selected %d, rect %d %d, virtual %d %d, type %d %d\n",
           (int)tracking_err, tracking.menu == file && file, tracking.itemUnderMouse, tracking.itemSelected,
           tracking.itemRect.top, tracking.itemRect.bottom, (int)tracking.virtualMenuTop,
           (int)tracking.virtualMenuBottom, (int)type_err, tracking_type);
    HiliteMenu(0);
    printf("unhilited %d\n", LMGetTheMenu());

    // Releases over a disabled item, a separator and nothing.
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, file_h, 54);
    ui_step(kEventMouseUp, file_h, 54);
    start();
    r = track(file_h);
    printf("disabled: %s\n", done());
    printf("disabled: result %08x, choice %08x, the menu %d, dismissed %u\n", (unsigned)r, (unsigned)MenuChoice(),
           LMGetTheMenu(), (unsigned)dismissed);
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, file_h, 70);
    ui_step(kEventMouseUp, file_h, 70);
    r = track(file_h);
    printf("separator: result %08x, choice %08x\n", (unsigned)r, (unsigned)MenuChoice());
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, file_h, 35);
    ui_step(kEventMouseDragged, 700, 500);
    ui_step(kEventMouseUp, 700, 500);
    start();
    r = track(file_h);
    printf("outside: %s\n", done());
    printf("outside: result %08x, choice low word %d, the menu %d", (unsigned)r, (int)(MenuChoice() & 0xFFFF),
           LMGetTheMenu());
    HiliteMenu(0);
    printf(" then %d\n", LMGetTheMenu());

    // From one title to the next, and a submenu: to Edit's Find item, then Find's second item.
    app_ends = menu_ends = 0;
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, edit_h, 10);
    ui_step(kEventMouseDragged, edit_h, 54);
    ui_step(0, 0, 0);
    ui_step(0, 0, 0);
    ui_step(0, 0, 0);
    for (short h = 25; h < w + 30; h += 25) ui_step(kEventMouseDragged, edit_h + h, 54);
    ui_step(kEventMouseDragged, edit_h + w + 30, 73);
    ui_step(kEventMouseUp, edit_h + w + 30, 73);
    start();
    r = track(file_h);
    printf("submenu: %s, end events: menus %d, application %d\n", done(), menu_ends, app_ends);
    printf("submenu choice: result %08x, the menu %d, context %08x\n", (unsigned)r, LMGetTheMenu(), (unsigned)command_context);
    HiliteMenu(0);

    // A handled command, and a session cancelled from a handler.
    handle_close = 1;
    commands_seen = 0;
    ui_press(file_h, 10);
    ui_step(kEventMouseDragged, file_h, 85);
    ui_step(kEventMouseUp, file_h, 85);
    r = track(file_h);
    printf("handled close: result %08x, the menu %d, command seen %d\n", (unsigned)r, LMGetTheMenu(), commands_seen);
    HiliteMenu(0);
    cancel_opening = 1;
    ui_press(edit_h, 10);
    ui_step(kEventMouseUp, 700, 500);
    start();
    r = track(edit_h);
    cancel_opening = 0;
    printf("cancel: %s\n", done());
    printf("cancel: result %08x, dismissed %u, the menu %d\n", (unsigned)r, (unsigned)dismissed, LMGetTheMenu());
    MenuTrackingData outside;
    UInt16 outsideType = 0;
    printf("outside a session: tracking data %d, type %d\n", (int)GetMenuTrackingData(NULL, &outside),
           (int)GetMenuType(file, &outsideType));

    // A pop-up menu, from its second item and from its top. The mouse goes down on the menu bar.
    pop = mc_menu(140, "Pop");
    mc_add(pop, "One", 'one ');
    mc_add(pop, "Two", 'two ');
    mc_add(pop, "Three", 'thre');
    watch(pop, 'P');
    CalcMenuSize(pop);
    ui_press(600, 10);
    ui_step(0, 0, 0);
    ui_step(kEventMouseDragged, 312, 228);
    ui_step(0, 0, 0);
    ui_step(kEventMouseUp, 312, 228);
    command_context = 0;
    start();
    ui_run();
    r = PopUpMenuSelect(pop, 200, 300, 2);
    ui_end();
    printf("pop-up: %s\n", done());
    printf("pop-up: result %08x, context %08x, the menu %d\n", (unsigned)r, (unsigned)command_context, LMGetTheMenu());
    ui_press(600, 10);
    ui_step(0, 0, 0);
    ui_step(kEventMouseDragged, 312, 230);
    ui_step(kEventMouseDragged, 312, 210);
    ui_step(0, 0, 0);
    ui_step(kEventMouseUp, 312, 210);
    ui_run();
    r = PopUpMenuSelect(pop, 200, 300, 0);
    ui_end();
    printf("pop-up item 0: result %08x\n", (unsigned)r);
    return 0;
}
