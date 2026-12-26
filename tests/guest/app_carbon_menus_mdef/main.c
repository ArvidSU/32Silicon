// sdk: 10.6
// Custom menu definitions and menu views (docs/specs/carbon-menus.md, Phase 5): an MDEF's messages
// at creation, sizing, a pop-up session driven by posted mouse events and disposal; a failing
// initialization; GetMenuDefinition; RegisterMenuDefinition with GetMenu ('MENU' 130 has MDEF ID
// 1000); the content views of standard, MDEF and HIView-based menus. Expected results come from
// documentation only:
// - Menus.h (10.6 SDK), "A Short Course on Menu Definition Functions": kMenuInitMsg ("If the menu
//   definition encounters an error while initializing, it should set *whichItem to a non-zero error
//   code; this will cause the Menu Manager to destroy the menu and return an error back from the API
//   that was used to create the menu"), kMenuSizeMsg (the definition stores the size with
//   SetMenuWidth and SetMenuHeight), kMenuPopUpMsg ("The coordinates of this parameter are swapped";
//   "the whichItem parameter points at a menu item index which is requested to be the initial
//   selection"; the definition writes the bounds into menuRect and the virtual top into
//   *whichItem), kMenuDrawMsg (MDEFDrawData with a CoreGraphics context), kMenuFindItemMsg (the
//   definition fills itemUnderMouse, itemSelected and itemRect), kMenuHiliteItemMsg (previousItem,
//   newItem), kMenuDisposeMsg; CreateCustomMenu, GetMenuDefinition, SetMenuDefinition,
//   RegisterMenuDefinition ("Passing NULL allows you to unregister"), HIMenuGetContentView ("If the
//   menu uses an MDEF instead of an HIView to draw its content, noErr is returned but the output
//   HIViewRef is set to NULL"), HIMenuSetItemViewClass and HIMenuGetItemView ("paramErr will be
//   returned if an MDEF-based menu is provided"), the UPP functions.
// - Menu Manager Reference: GetMenuDefinition ("If you call GetMenuDefinition on a menu that uses the
//   standard system MDEF or menu content HIView, the function returns menuUsesSystemDefErr"), GetMenu
//   with registered definitions, PopUpMenuSelect's result.
// - HIMenuView.h: kHIMenuViewClassID, kHIStandardMenuViewClassID, the kEventParamMenuRef
//   initialization parameter, kHIViewMenuContentID, HIMenuViewGetMenu ("In Mac OS X 10.5 and later,
//   this API correctly returns the owning menu of an instance of the standard menu view").
// - Decisions in docs/specs/carbon-menus.md: the pop-up session sends kMenuPopUpMsg, then
//   kMenuDrawMsg, then kMenuFindItemMsg for the starting pointer and each mouse event, with
//   kMenuHiliteItemMsg when the selection changes; no kMenuThemeSavvyMsg.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../carbon_menus_check.h"
#include "../carbon_ui_input.h"

static char messages[256];
static int fail_init, draw_context = -1, draw_menu = -1;
static Point popup_hit;
static short popup_item = -1, size_limit_positive = -1;

static void note(const char *t)
{
    if (strlen(messages) + strlen(t) + 2 < sizeof(messages)) {
        if (messages[0]) strcat(messages, " ");
        strcat(messages, t);
    }
}

static void mdef(short message, MenuRef menu, Rect *rect, Point hit, short *which)
{
    char t[32];
    switch (message) {
    case kMenuInitMsg:
        note("init");
        *(OSErr *)which = fail_init ? paramErr : noErr;
        break;
    case kMenuDisposeMsg: note("dispose"); break;
    case kMenuSizeMsg:
        note("size");
        size_limit_positive = hit.h > 0 && hit.v > 0;
        SetMenuWidth(menu, 120);
        SetMenuHeight(menu, 60);
        break;
    case kMenuPopUpMsg:
        note("popup");
        popup_hit = hit;
        popup_item = *which;
        SetRect(rect, 300, 200, 420, 260);
        *which = 200;
        break;
    case kMenuDrawMsg: {
        MDEFDrawData *d = (MDEFDrawData *)which;
        note("draw");
        draw_menu = d->trackingData.menu == menu;
        draw_context = d->context != NULL;
        d->trackingData.virtualMenuTop = 200;
        d->trackingData.virtualMenuBottom = 260;
        break;
    }
    case kMenuFindItemMsg: {
        MDEFFindItemData *d = (MDEFFindItemData *)which;
        MenuItemIndex item = 0;
        note("find");
        if (hit.h >= 300 && hit.h < 420 && hit.v >= 200 && hit.v < 260) item = (MenuItemIndex)((hit.v - 200) / 20 + 1);
        d->trackingData.itemUnderMouse = item;
        d->trackingData.itemSelected = item;
        SetRect(&d->trackingData.itemRect, 300, 200 + 20 * (item - 1), 420, 220 + 20 * (item - 1));
        break;
    }
    case kMenuHiliteItemMsg: {
        MDEFHiliteItemData *d = (MDEFHiliteItemData *)which;
        snprintf(t, sizeof(t), "hilite%d-%d", d->previousItem, d->newItem);
        note(t);
        break;
    }
    default:
        snprintf(t, sizeof(t), "message%d", message);
        note(t);
        break;
    }
}

static MenuRef init_menu;

static OSStatus content_class(EventHandlerCallRef call, EventRef e, void *data)
{
    (void)data;
    switch (GetEventKind(e)) {
    case kEventHIObjectConstruct: {
        void *instance = (void *)1;
        SetEventParameter(e, kEventParamHIObjectInstance, typeVoidPtr, sizeof(instance), &instance);
        return noErr;
    }
    case kEventHIObjectInitialize: {
        OSStatus err = CallNextEventHandler(call, e);
        GetEventParameter(e, kEventParamMenuRef, typeMenuRef, NULL, sizeof(init_menu), NULL, &init_menu);
        return err;
    }
    case kEventHIObjectDestruct: return noErr;
    }
    return eventNotHandledErr;
}

static SInt32 pop_up(MenuRef m, short item, short v)
{
    messages[0] = 0;
    ui_press(600, 10);
    ui_step(0, 0, 0);
    ui_step(kEventMouseDragged, 310, 205);
    ui_step(0, 0, 0);
    ui_step(kEventMouseDragged, 310, v);
    ui_step(kEventMouseUp, 310, v);
    ui_run();
    SInt32 r = PopUpMenuSelect(m, 200, 300, item);
    ui_end();
    return r;
}

int main(void)
{
    MenuDefSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.defType = kMenuDefProcPtr;
    spec.u.defProc = (MenuDefUPP)(NewMenuDefUPP)(mdef);
    printf("new UPP same %d\n", spec.u.defProc == mdef);
    spec.u.defProc = mdef;
    MenuRef m = NULL;
    OSStatus err = CreateCustomMenu(&spec, 300, 0, &m);
    mc_add(m, "One", 'one ');
    mc_add(m, "Two", 'two ');
    mc_add(m, "Three", 'thre');
    printf("create %d, valid %d, messages %s\n", (int)err, IsValidMenu(m), messages[0] ? messages : "(none)");

    MenuDefSpec back;
    memset(&back, 0, sizeof(back));
    OSStatus ge = GetMenuDefinition(m, &back);
    MenuRef standard = mc_menu(301, "Standard");
    MenuDefSpec std;
    OSStatus se = GetMenuDefinition(standard, &std);
    printf("definition %d type %u same %d, standard %d\n", (int)ge, (unsigned)back.defType, back.u.defProc == mdef,
           (int)se);

    fail_init = 1;
    messages[0] = 0;
    MenuRef failed = (MenuRef)1;
    err = CreateCustomMenu(&spec, 302, 0, &failed);
    fail_init = 0;
    printf("failing init %d, menu NULL %d, messages %s\n", (int)err, failed == NULL, messages[0] ? messages : "(none)");

    messages[0] = 0;
    CalcMenuSize(m);
    printf("size: messages %s, width %d, height %d, limits positive %d\n", messages[0] ? messages : "(none)",
           GetMenuWidth(m), GetMenuHeight(m), size_limit_positive);

    ui_ready();
    SInt32 r = pop_up(m, 1, 245);
    printf("pop-up: result %08x, messages %s\n", (unsigned)r, messages[0] ? messages : "(none)");
    printf("pop-up message: hit %d %d, item %d; draw menu %d context %d\n", popup_hit.h, popup_hit.v, popup_item,
           draw_menu, draw_context);
    r = pop_up(m, 0, 225);
    printf("pop-up again: result %08x, item %d, messages %s\n", (unsigned)r, popup_item, messages[0] ? messages : "(none)");

    HIViewRef view = (HIViewRef)1;
    OSStatus ve = HIMenuGetContentView(m, kThemeMenuTypePopUp, &view);
    OSStatus ie = HIMenuSetItemViewClass(m, 1, CFSTR("com.example.s32.Item"), NULL);
    HIViewRef itemView = NULL;
    OSStatus ge2 = HIMenuGetItemView(m, 1, kThemeMenuTypePopUp, &itemView);
    printf("mdef content view %d NULL %d, item view class %d, item view %d\n", (int)ve, view == NULL, (int)ie, (int)ge2);
    messages[0] = 0;
    DisposeMenu(m);
    printf("dispose: messages %s\n", messages[0] ? messages : "(none)");

    messages[0] = 0;
    OSStatus re = RegisterMenuDefinition(1000, &spec);
    MenuRef res = GetMenu(130);
    memset(&back, 0, sizeof(back));
    GetMenuDefinition(res, &back);
    printf("registered %d: menu %d items %d, definition same %d, messages %s\n", (int)re, res != NULL, CountMenuItems(res),
           back.u.defProc == mdef, messages[0] ? messages : "(none)");
    RegisterMenuDefinition(1000, NULL);
    printf("unregistered: GetMenu NULL %d\n", GetMenu(130) == NULL);

    view = NULL;
    OSStatus sv = HIMenuGetContentView(standard, kThemeMenuTypePullDown, &view);
    CFStringRef classID = NULL;
    if (view) classID = HIObjectCopyClassID((HIObjectRef)view);
    HIViewID vid = {0, 0};
    if (view) HIViewGetID(view, &vid);
    printf("standard content view %d: standard class %d, menu %d, id %d\n", (int)sv,
           classID && CFStringCompare(classID, kHIStandardMenuViewClassID, 0) == kCFCompareEqualTo,
           view && HIMenuViewGetMenu(view) == standard, vid.signature == kHIViewMenuContentID.signature &&
                                                            vid.id == kHIViewMenuContentID.id && view);
    if (classID) CFRelease(classID);

    static const EventTypeSpec events[] = {{kEventClassHIObject, kEventHIObjectConstruct},
                                           {kEventClassHIObject, kEventHIObjectInitialize},
                                           {kEventClassHIObject, kEventHIObjectDestruct}};
    HIObjectClassRef cls = NULL;
    OSStatus he = HIObjectRegisterSubclass(CFSTR("com.example.s32.MenuContent"), kHIMenuViewClassID, 0,
                                           NewEventHandlerUPP(content_class), 3, events, NULL, &cls);
    MenuDefSpec vspec;
    memset(&vspec, 0, sizeof(vspec));
    vspec.defType = kMenuDefClassID;
    vspec.u.view.classID = CFSTR("com.example.s32.MenuContent");
    MenuRef hv = NULL;
    OSStatus ce = CreateCustomMenu(&vspec, 303, 0, &hv);
    memset(&back, 0, sizeof(back));
    GetMenuDefinition(hv, &back);
    view = NULL;
    HIMenuGetContentView(hv, kThemeMenuTypePullDown, &view);
    printf("view menu %d %d: definition type %u class %d, content view of class %d, menu %d, initialized for menu %d\n",
           (int)he, (int)ce, (unsigned)back.defType,
           back.u.view.classID &&
               CFStringCompare(back.u.view.classID, CFSTR("com.example.s32.MenuContent"), 0) == kCFCompareEqualTo,
           view && HIObjectIsOfClass((HIObjectRef)view, CFSTR("com.example.s32.MenuContent")),
           view && HIMenuViewGetMenu(view) == hv, init_menu == hv && hv);
    MenuRef enclosing = (MenuRef)1;
    MenuItemIndex index = 9;
    printf("not a menu view: menu NULL %d, enclosing item %d\n", HIMenuViewGetMenu(NULL) == NULL,
           HIMenuItemViewGetEnclosingMenuItem(NULL, &enclosing, &index));
    return 0;
}
