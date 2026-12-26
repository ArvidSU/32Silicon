// sdk: 10.6
// The Drag Manager, HIToolbar, proxy icons, the modified state and the Dock tile
// (docs/specs/carbon-windows.md, Phase 5). Expected results come from documentation only:
// - Drag Manager Reference and Drag.h (10.6 SDK): AddDragItemFlavor ("Item reference numbers do not
//   need to be specified in order, nor must they be sequential"; NULL data defers to the send data
//   function); duplicatePasteboardFlavorErr -25134, badDragRefErr -1850, badDragItemErr -1851 (also for index 0
//   or too large in GetDragItemReferenceNumber), badDragFlavorErr -1852; GetFlavorData's dataSize
//   and dataOffset; the tracking messages EnterHandler 1, EnterWindow 2, InWindow 3, LeaveWindow 4,
//   LeaveHandler 5; the receive handler runs before the last two; its error makes TrackDrag return
//   dragNotAcceptedErr, as does a drop where nothing receives it; GetDragMouse (-1, -1) before the
//   drag is used, "After a drag completes, the drop location is returned"; WaitMouseMoved ("True if the mouse moves away from
//   the initialMouse location before the mouse button is released"); kDragInsideSenderApplication.
// - HIToolbar Reference, "Using HIToolbar" and HIToolbar.h: "When you first create the toolbar, the
//   toolbar is its own delegate"; standard items are created without a delegate; display modes and
//   sizes are never Default (0) but icon and label, and normal; "The toolbar is initially hidden"; HIToolbarItemGetToolbar returns
//   NULL for an item not in a toolbar; kHIToolbarItemClassID "com.apple.hitoolbaritem";
//   kEventToolbarCreateItemWithIdentifier with kEventParamToolbarItemIdentifier and
//   kEventParamToolbarItem.
// - MacWindows.h: IsWindowModified ("By default, all newly created windows are considered to be
//   modified"); HIWindowGetProxyFSRef (errWindowDoesNotHaveProxy -5602 without a proxy;
//   SetWindowProxyCreatorAndType keeps the file); HIWindowCreateCollapsedDockTileContext
//   ("windowWrongStateErr is returned if the window is not collapsed", -5615).
// - MacApplication.h: GetApplicationDockTileMenu ("If SetApplicationDockTileMenu has not been
//   called ... NULL"); HIApplicationCreateDockTileContext ("returns the size of the context").
// Runs headless: the Dock is never changed.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"
#include "real_mouse.h"

static void press(void)
{
    RealMouse down[] = {{kCGEventMouseMoved, 150, 150}, {kCGEventLeftMouseDown, 150, 150}};
    real_mouse(2, down);
    pump_events(0.3);
}

static OSErr send_data(FlavorType type, void *refcon, DragItemRef item, DragRef drag)
{
    printf("send data for %.4s, refcon %d, item %u\n", (const char *)&(UInt32){CFSwapInt32HostToBig(type)},
           refcon == (void *)0x55, (unsigned)item);
    return SetDragItemFlavorData(drag, item, type, "kept", 4, 0);
}

static char messages[64];
static int nmessages, inside_app = -1;
static OSErr accept = noErr;

static OSErr tracker(DragTrackingMessage message, WindowRef w, void *refcon, DragRef drag)
{
    (void)refcon;
    char c = (char)('0' + message);
    if (nmessages < 60 && !(c == '3' && nmessages && messages[nmessages - 1] == '3')) messages[nmessages++] = c;
    messages[nmessages] = 0;
    if (message == kDragTrackingInWindow) {
        DragAttributes a = 0;
        GetDragAttributes(drag, &a);
        inside_app = (a & kDragInsideSenderApplication) != 0;
    }
    if (c == '1' || c == '4' || c == '5') {
        Point mouse, pinned;
        SInt16 now = 0, down = 0, up = 0;
        GetDragMouse(drag, &mouse, &pinned);
        GetDragModifiers(drag, &now, &down, &up);
        printf("message %c in %c: mouse %d %d, pinned %d %d, modifiers up %d\n", c, ui_name(w), mouse.v, mouse.h, pinned.v,
               pinned.h, up);
    }
    return noErr;
}

static OSErr receiver(WindowRef w, void *refcon, DragRef drag)
{
    (void)refcon;
    char text[16] = {0};
    Size size = sizeof(text) - 1;
    DragItemRef item = 0;
    GetDragItemReferenceNumber(drag, 1, &item);
    GetFlavorData(drag, item, 'TEXT', text, &size, 0);
    DragActions action = 0;
    GetDragDropAction(drag, &action);
    printf("received %s in %c, action %u\n", text, ui_name(w), (unsigned)action);
    return accept;
}

static OSStatus delegate_handler(EventHandlerCallRef call, EventRef event, void *data)
{
    (void)call;
    (void)data;
    if (GetEventClass(event) == kEventClassHIObject && GetEventKind(event) == kEventHIObjectConstruct) {
        static int instance;
        void *p = &instance;
        SetEventParameter(event, kEventParamHIObjectInstance, typeVoidPtr, sizeof(p), &p);
        return noErr;
    }
    if (GetEventClass(event) == kEventClassToolbar && GetEventKind(event) == kEventToolbarCreateItemWithIdentifier) {
        CFStringRef identifier = NULL;
        GetEventParameter(event, kEventParamToolbarItemIdentifier, typeCFStringRef, NULL, sizeof(identifier), NULL,
                          &identifier);
        HIToolbarItemRef item = NULL;
        HIToolbarItemCreate(identifier, kHIToolbarItemNoAttributes, &item);
        SetEventParameter(event, kEventParamToolbarItem, typeHIToolbarItemRef, sizeof(item), &item);
        return noErr;
    }
    return eventNotHandledErr;
}

static int track_drag(int count, RealMouse *steps, Point *dropped)
{
    DragRef drag = NULL;
    Point pinned;
    NewDrag(&drag);
    AddDragItemFlavor(drag, 1, 'TEXT', "hello", 6, 0);
    EventRecord start = {mouseDown, 0, TickCount(), {150, 150}, 0};
    RgnHandle outline = NewRgn();
    SetRectRgn(outline, 140, 140, 160, 160);
    nmessages = 0;
    press();
    real_mouse(count, steps);
    int err = TrackDrag(drag, &start, outline);
    GetDragMouse(drag, dropped, &pinned);
    DisposeDrag(drag);
    DisposeRgn(outline);
    pump_events(0.2);
    return err;
}

int main(void)
{
    DragRef drag = NULL;
    printf("new drag %d\n", (int)NewDrag(&drag));
    Point mouse = {1, 1}, pinned = {1, 1};
    GetDragMouse(drag, &mouse, &pinned);
    printf("mouse before tracking %d %d\n", mouse.v, mouse.h);
    OSErr a1 = AddDragItemFlavor(drag, 1, 'TEXT', "hello", 5, 0);
    OSErr a2 = AddDragItemFlavor(drag, 1, 'TEXT', "again", 5, 0);
    printf("add %d, again %d\n", a1, a2);
    a1 = AddDragItemFlavor(drag, 1, 'S32p', NULL, 0, flavorSenderOnly);
    a2 = AddDragItemFlavor(drag, 7, 'utxt', "h\0i\0", 4, 0);
    printf("add promise %d, item 7 %d\n", a1, a2);
    UInt16 count = 0;
    CountDragItems(drag, &count);
    DragItemRef ref1 = 0, ref2 = 0, ref3 = 0;
    OSErr e3 = GetDragItemReferenceNumber(drag, 3, &ref3);
    GetDragItemReferenceNumber(drag, 1, &ref1);
    GetDragItemReferenceNumber(drag, 2, &ref2);
    OSErr e0 = GetDragItemReferenceNumber(drag, 0, &ref3);
    printf("items %u: %u %u, index 3 %d, index 0 %d\n", count, (unsigned)ref1, (unsigned)ref2, e3, e0);
    CountDragItemFlavors(drag, 1, &count);
    FlavorType t1 = 0, t2 = 0;
    GetFlavorType(drag, 1, 1, &t1);
    GetFlavorType(drag, 1, 2, &t2);
    FlavorFlags flags = 0;
    GetFlavorFlags(drag, 1, 'S32p', &flags);
    printf("flavors %u: %d %d, promise flags %u\n", count, t1 == 'TEXT', t2 == 'S32p', (unsigned)flags);
    Size size = 0;
    GetFlavorDataSize(drag, 1, 'TEXT', &size);
    char buffer[16] = {0};
    Size part = 3;
    OSErr err = GetFlavorData(drag, 1, 'TEXT', buffer, &part, 1);
    printf("size %ld, partial read %d %ld %s\n", (long)size, err, (long)part, buffer);
    printf("missing flavor %d\n", GetFlavorData(drag, 1, 'none', buffer, &part, 0));
    SetDragItemFlavorData(drag, 1, 'TEXT', "HELLO", 5, 0);
    part = 5;
    memset(buffer, 0, sizeof(buffer));
    GetFlavorData(drag, 1, 'TEXT', buffer, &part, 0);
    printf("changed %s\n", buffer);
    SetDragSendProc(drag, NewDragSendDataUPP(send_data), (void *)0x55);
    part = 8;
    memset(buffer, 0, sizeof(buffer));
    err = GetFlavorData(drag, 1, 'S32p', buffer, &part, 0);
    printf("promise kept %d %ld %s\n", err, (long)part, buffer);
    Rect r, back;
    SetRect(&r, 10, 20, 30, 40);
    SetDragItemBounds(drag, 1, &r);
    GetDragItemBounds(drag, 1, &back);
    printf("item bounds kept %d\n", EqualRect(&r, &back));
    DragActions actions = 0;
    SetDragAllowableActions(drag, kDragActionCopy | kDragActionMove, true);
    GetDragAllowableActions(drag, &actions);
    printf("allowable actions %u\n", (unsigned)actions);
    SetDragDropAction(drag, kDragActionMove);
    GetDragDropAction(drag, &actions);
    printf("drop action %u\n", (unsigned)actions);
    PasteboardRef pasteboard = NULL;
    printf("pasteboard %d %d\n", (int)GetDragPasteboard(drag, &pasteboard), pasteboard != NULL);
    a1 = DisposeDrag(drag);
    a2 = DisposeDrag(drag);
    printf("dispose %d, again %d, count %d\n", a1, a2, CountDragItems(drag, &count));

    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    ShowWindow(w);
    WindowRef other = ui_window(kDocumentWindowClass, 0, 100, 500, 300, 700, 'X');
    ShowWindow(other);
    SelectWindow(w);
    pump_events(0.3);
    InstallTrackingHandler(NewDragTrackingHandlerUPP(tracker), w, NULL);
    InstallReceiveHandler(NewDragReceiveHandlerUPP(receiver), w, NULL);
    InstallTrackingHandler(NewDragTrackingHandlerUPP(tracker), other, NULL);
    RealMouse inside[] = {{kCGEventLeftMouseDragged, 170, 160}, {kCGEventLeftMouseDragged, 200, 180},
                          {kCGEventLeftMouseDragged, 200, 180}, {kCGEventLeftMouseUp, 200, 180}};
    err = track_drag(4, inside, &mouse);
    printf("track drag %d, messages %s, inside the application %d, drop at %d %d\n", err, messages, inside_app, mouse.v,
           mouse.h);
    accept = dragNotAcceptedErr;
    printf("refused drop %d\n", track_drag(4, inside, &mouse));
    RealMouse across[] = {{kCGEventLeftMouseDragged, 170, 160}, {kCGEventLeftMouseDragged, 170, 160},
                          {kCGEventLeftMouseDragged, 600, 200}, {kCGEventLeftMouseDragged, 600, 200},
                          {kCGEventLeftMouseUp, 600, 200}};
    printf("dropped where nothing receives %d", track_drag(5, across, &mouse));
    printf(", messages %s\n", messages);
    RealMouse away[] = {{kCGEventLeftMouseDragged, 800, 500}, {kCGEventLeftMouseDragged, 800, 500},
                        {kCGEventLeftMouseUp, 800, 500}};
    printf("dropped on the desk %d\n", track_drag(3, away, &mouse));
    Point initial = {150, 150};
    press();
    RealMouse moves[] = {{kCGEventLeftMouseDragged, 160, 150}};
    real_mouse(1, moves);
    printf("wait mouse moved %d\n", WaitMouseMoved(initial));
    pump_events(0.2);
    printf("moved before asking %d\n", WaitMouseMoved(initial));
    RealMouse up[] = {{kCGEventLeftMouseUp, 160, 150}};
    real_mouse(1, up);
    pump_events(0.2);
    press();
    RealMouse released[] = {{kCGEventLeftMouseUp, 150, 150}};
    real_mouse(1, released);
    printf("released without moving %d\n", WaitMouseMoved(initial));

    HIToolbarRef tb = NULL;
    printf("toolbar %d\n", (int)HIToolbarCreate(CFSTR("com.example.s32.toolbar"), kHIToolbarIsConfigurable, &tb));
    CFStringRef id = NULL;
    HIToolbarCopyIdentifier(tb, &id);
    ui_cfstring("identifier", id);
    OptionBits attrs = 0;
    HIToolbarGetAttributes(tb, &attrs);
    HIToolbarDisplayMode mode = 9;
    HIToolbarDisplaySize dsize = 9;
    HIToolbarGetDisplayMode(tb, &mode);
    HIToolbarGetDisplaySize(tb, &dsize);
    printf("attributes configurable %d, mode %u, size %u, its own delegate %d\n", (attrs & kHIToolbarIsConfigurable) != 0,
           (unsigned)mode, (unsigned)dsize, HIToolbarGetDelegate(tb) == (HIObjectRef)tb);
    HIToolbarSetDisplayMode(tb, kHIToolbarDisplayModeIconOnly);
    HIToolbarSetDisplaySize(tb, kHIToolbarDisplaySizeSmall);
    HIToolbarGetDisplayMode(tb, &mode);
    HIToolbarGetDisplaySize(tb, &dsize);
    printf("set mode %u, size %u\n", (unsigned)mode, (unsigned)dsize);
    HIToolbarItemRef sep = NULL, item = NULL, custom = NULL;
    printf("standard separator %d\n", (int)HIToolbarCreateItemWithIdentifier(tb, kHIToolbarSeparatorIdentifier, NULL, &sep));
    printf("custom without a delegate %d",
           (int)HIToolbarCreateItemWithIdentifier(tb, CFSTR("com.example.s32.custom"), NULL, &custom));
    printf(", item %d\n", custom != NULL);
    HIToolbarItemCreate(CFSTR("com.example.s32.item"), kHIToolbarItemNoAttributes, &item);
    ui_cfstring("item class", item ? HIObjectCopyClassID((HIObjectRef)item) : NULL);
    HIToolbarItemSetLabel(item, CFSTR("Print"));
    HIToolbarItemSetHelpText(item, CFSTR("short"), CFSTR("long"));
    HIToolbarItemSetCommandID(item, 'S32c');
    CFStringRef label = NULL, shorter = NULL, longer = NULL;
    HIToolbarItemCopyLabel(item, &label);
    HIToolbarItemCopyHelpText(item, &shorter, &longer);
    MenuCommand command = 0;
    HIToolbarItemGetCommandID(item, &command);
    ui_cfstring("label", label);
    ui_cfstring("help", shorter);
    ui_cfstring("long help", longer);
    printf("command %d, enabled %d, toolbar before insertion NULL %d\n", command == 'S32c', HIToolbarItemIsEnabled(item),
           HIToolbarItemGetToolbar(item) == NULL);
    HIToolbarItemSetEnabled(item, false);
    HIToolbarAppendItem(tb, sep);
    HIToolbarAppendItem(tb, item);
    CFArrayRef items = NULL;
    HIToolbarCopyItems(tb, &items);
    printf("enabled %d, items %ld, second is the item %d, in the toolbar %d\n", HIToolbarItemIsEnabled(item),
           items ? (long)CFArrayGetCount(items) : 0L, items && CFArrayGetCount(items) > 1 &&
           CFArrayGetValueAtIndex(items, 1) == item, HIToolbarItemGetToolbar(item) == tb);
    HIToolbarRemoveItemAtIndex(tb, 0);
    if (items) CFRelease(items);
    items = NULL;
    HIToolbarCopyItems(tb, &items);
    printf("after removing the first %ld\n", items ? (long)CFArrayGetCount(items) : 0L);
    EventTypeSpec delegate_kinds[] = {{kEventClassHIObject, kEventHIObjectConstruct},
                                      {kEventClassHIObject, kEventHIObjectDestruct},
                                      {kEventClassToolbar, kEventToolbarCreateItemWithIdentifier}};
    HIObjectRegisterSubclass(CFSTR("com.example.s32.delegate"), NULL, 0, NewEventHandlerUPP(delegate_handler), 3,
                             delegate_kinds, NULL, NULL);
    HIObjectRef delegate = NULL;
    HIObjectCreate(CFSTR("com.example.s32.delegate"), NULL, &delegate);
    HIToolbarSetDelegate(tb, delegate);
    err = HIToolbarCreateItemWithIdentifier(tb, CFSTR("com.example.s32.custom"), NULL, &custom);
    CFStringRef custom_id = NULL;
    if (custom) HIToolbarItemCopyIdentifier(custom, &custom_id);
    printf("custom from the delegate %d\n", (int)err);
    ui_cfstring("custom identifier", custom_id);

    printf("no toolbar yet %d\n", IsWindowToolbarVisible(w));
    SetWindowToolbar(w, tb);
    HIToolbarRef got = NULL;
    GetWindowToolbar(w, &got);
    Rect before_content, after_content;
    GetWindowBounds(w, kWindowContentRgn, &before_content);
    printf("window toolbar %d, visible %d\n", got == tb, IsWindowToolbarVisible(w));
    ShowHideWindowToolbar(w, true, false);
    GetWindowBounds(w, kWindowContentRgn, &after_content);
    printf("shown %d, content kept %d\n", IsWindowToolbarVisible(w),
           after_content.right - after_content.left == before_content.right - before_content.left &&
               after_content.bottom - after_content.top == before_content.bottom - before_content.top);

    printf("new window modified %d", IsWindowModified(w));
    SetWindowModified(w, false);
    printf(", after clearing %d\n", IsWindowModified(w));
    FSRef fsref;
    printf("no proxy %d\n", (int)HIWindowGetProxyFSRef(w, &fsref));
    FSRef root;
    FSPathMakeRef((const UInt8 *)"/", &root, NULL);
    OSStatus set_proxy = HIWindowSetProxyFSRef(w, &root);
    printf("proxy set %d, get %d\n", (int)set_proxy, (int)HIWindowGetProxyFSRef(w, &fsref));
    SetWindowProxyCreatorAndType(w, 'ttxt', 'TEXT', kOnSystemDisk);
    printf("file after a creator and type %d\n", (int)HIWindowGetProxyFSRef(w, &fsref));
    RemoveWindowProxy(w);

    printf("dock tile menu %d\n", GetApplicationDockTileMenu() == NULL);
    HISize tile = {0, 0};
    CGContextRef ctx = HIApplicationCreateDockTileContext(&tile);
    printf("dock tile context %d, size set %d\n", ctx != NULL, tile.width > 0 && tile.height > 0);
    if (ctx) EndCGContextForApplicationDockTile(ctx);
    CGContextRef collapsed = NULL;
    printf("collapsed tile of an open window %d\n", (int)HIWindowCreateCollapsedDockTileContext(w, &collapsed, &tile));
    printf("restore tile %d\n", (int)RestoreApplicationDockTileImage());
    return 0;
}
