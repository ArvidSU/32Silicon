// sdk: 10.6
// Window states, features, groups, positions on the screen, finding windows, proxies and collections.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wformat"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void rect(const char *name, const Rect *r) { printf("%s(%d,%d %dx%d)", name, r->left, r->top, r->right - r->left, r->bottom - r->top); }
static void hirect(const char *name, HIRect r) { printf("%s(%g,%g %gx%g)", name, r.origin.x, r.origin.y, r.size.width, r.size.height); }

static WindowRef make(WindowClass kind, WindowAttributes attributes, short left, short top, short width, short height)
{
    WindowRef w = NULL;
    Rect r = {top, left, top + height, left + width};
    int err = CreateNewWindow(kind, attributes, &r, &w);
    if (err)
        printf("create %d\n", err);
    return w;
}

static void features(void)
{
    static const struct { const char *name; WindowClass kind; WindowAttributes attributes; } kinds[] = {
        {"document", kDocumentWindowClass, kWindowStandardDocumentAttributes},
        {"plain document", kDocumentWindowClass, 0},
        {"dialog", kMovableModalWindowClass, 0},
        {"modal", kModalWindowClass, 0},
        {"alert", kAlertWindowClass, 0},
        {"floating", kFloatingWindowClass, kWindowCloseBoxAttribute},
        {"utility", kUtilityWindowClass, kWindowCloseBoxAttribute},
        {"plain", kPlainWindowClass, 0},
        {"overlay", kOverlayWindowClass, 0},
        {"sheet", kSheetWindowClass, 0},
        {"help", kHelpWindowClass, 0},
        {"toolbar", kToolbarWindowClass, 0},
        {"simple", kSimpleWindowClass, 0},
        {"drawer", kDrawerWindowClass, 0}};
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k) {
        WindowRef w = make(kinds[k].kind, kinds[k].attributes, 200, 200, 200, 150);
        if (!w)
            continue;
        UInt32 f = 0;
        ThemeBrush brush = 99;
        HIWindowAvailability availability = 99;
        HIWindowScaleMode mode = 99;
        CGFloat scale = 9;
        int err = GetWindowFeatures(w, &f);
        printf("%s: features %d %08x", kinds[k].name, err, (int)f);
        err = HIWindowGetThemeBackground(w, &brush);
        printf(" background %d %d", err, brush);
        err = HIWindowGetAvailability(w, &availability);
        printf(" availability %d %x", err, (int)availability);
        err = HIWindowGetScaleMode(w, &mode, &scale);
        printf(" scale %d %d %g", err, (int)mode, scale);
        printf(" depth %d focus %d collapsable %d\n", (int)HIWindowGetDepth(w), HIWindowShowsFocus(w), IsWindowCollapsable(w));
        DisposeWindow(w);
    }
}

static void states(void)
{
    WindowRef w = make(kDocumentWindowClass, kWindowStandardDocumentAttributes, 210, 220, 300, 200);
    Rect r, *back;
    WindowLatentVisibility latent = 99;
    printf("latent visible %d", IsWindowLatentVisible(w, &latent));
    printf(" %d", (int)latent);
    ShowWindow(w);
    latent = 99;
    printf(" shown %d", IsWindowLatentVisible(w, &latent));
    printf(" %d\n", (int)latent);
    back = GetWindowUserState(w, &r);
    printf("user state same pointer %d", back == &r);
    SetRect(&r, 230, 240, 430, 400);
    SetWindowUserState(w, &r);
    memset(&r, 0, sizeof(r));
    GetWindowUserState(w, &r);
    rect(" set ", &r);
    memset(&r, 0, sizeof(r));
    int err = GetWindowIdealUserState(w, &r);
    rect(" ideal ", &r);
    printf(" %d", err);
    SetRect(&r, 250, 260, 450, 420);
    printf(" set ideal %d", SetWindowIdealUserState(w, &r));
    memset(&r, 0, sizeof(r));
    GetWindowUserState(w, &r);
    rect(" user state ", &r);
    HIRect ideal = {{0, 0}, {0, 0}};
    err = HIWindowGetIdealUserState(w, kHICoordSpaceScreenPixel, &ideal);
    hirect(" as pixels ", ideal);
    printf(" %d", err);
    ideal = CGRectMake(270, 280, 200, 100);
    printf(" set %d", HIWindowSetIdealUserState(w, kHICoordSpaceScreenPixel, &ideal));
    GetWindowIdealUserState(w, &r);
    rect(" ", &r);
    printf("\n");
    back = GetWindowStandardState(w, &r);
    printf("standard state same pointer %d wide %d tall %d", back == &r, r.right - r.left > 600, r.bottom - r.top > 400);
    SetRect(&r, 100, 100, 700, 500);
    SetWindowStandardState(w, &r);
    memset(&r, 0, sizeof(r));
    GetWindowStandardState(w, &r);
    rect(" set ", &r);
    printf("\n");
    HISize size = {400, 300};
    HIRect standard = {{0, 0}, {0, 0}};
    printf("in standard state %d", HIWindowIsInStandardState(w, &size, kHICoordSpaceScreenPixel, &standard));
    printf(" size %gx%g", standard.size.width, standard.size.height);
    Point p = {300, 400};
    printf(" classic %d %dx%d\n", IsWindowInStandardState(w, &p, &r), r.right - r.left, r.bottom - r.top);

    printf("features added %d", HIWindowChangeFeatures(w, kWindowCanCollapse, 0));
    UInt32 f = 0;
    GetWindowFeatures(w, &f);
    printf(" %08x removed %d", (int)f, HIWindowChangeFeatures(w, 0, kWindowCanCollapse | kWindowCanZoom));
    GetWindowFeatures(w, &f);
    printf(" %08x collapsable %d\n", (int)f, IsWindowCollapsable(w));

    printf("depth set 64 %d", HIWindowSetDepth(w, kHIWindowDepth64Bit));
    printf(" %d", (int)HIWindowGetDepth(w));
    printf(" 32 %d", HIWindowSetDepth(w, kHIWindowDepth32Bit));
    printf(" %d bad %d", (int)HIWindowGetDepth(w), HIWindowSetDepth(w, 12345));
    printf(" null %d\n", (int)HIWindowGetDepth(NULL));
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB(), generic = CGColorSpaceCreateWithName(kCGColorSpaceGenericRGB);
    printf("colour space %d of a device %d null %d", HIWindowSetColorSpace(w, generic), HIWindowSetColorSpace(w, space), HIWindowSetColorSpace(w, NULL));
    CGColorSpaceRelease(space);
    CGColorSpaceRelease(generic);
    printf(" shadow %d backing %d\n", HIWindowInvalidateShadow(w), HIWindowSetBackingLocation(w, kHIWindowBackingLocationDefault));
    WindowDefPartCode hilite = 99;
    err = GetWindowWidgetHilite(w, &hilite);
    printf("widget hilite %d %d", err, hilite);
    printf(" drag %d %d\n", HiliteWindowFrameForDrag(w, true), HiliteWindowFrameForDrag(w, false));
    WindowModality modality = 99;
    WindowRef other = (WindowRef)-1;
    printf("modality set %d", SetWindowModality(w, kWindowModalityAppModal, NULL));
    err = GetWindowModality(w, &modality, &other);
    printf(" %d %d %p", err, (int)modality, (void *)other);
    printf(" back %d", SetWindowModality(w, kWindowModalityNone, NULL));
    GetWindowModality(w, &modality, NULL);
    printf(" %d bad %d\n", (int)modality, SetWindowModality(w, 17, NULL));
    printf("modal target %d", HIWindowIsDocumentModalTarget(w, &other));
    printf(" %p\n", (void *)other);
    PixPatHandle pattern = NewPixPat(), read = NewPixPat();
    RGBColor red = {0xffff, 0, 0};
    MakeRGBPat(pattern, &red);
    printf("content pattern %d", SetWindowContentPattern(w, pattern));
    printf(" get %d", GetWindowContentPattern(w, read));
    printf(" type %d %d", (**read).patType, (**pattern).patType);
    DisposePixPat(read);
    printf(" none %d\n", SetWindowContentPattern(w, NULL));
    DisposeWindow(w);
}

static void positions(void)
{
    WindowRef w = make(kDocumentWindowClass, kWindowStandardDocumentAttributes, 200, 200, 300, 200);
    WindowRef front = make(kDocumentWindowClass, kWindowStandardDocumentAttributes, 250, 250, 300, 200);
    WindowRef floating = make(kFloatingWindowClass, 0, 600, 200, 100, 100);
    Rect r = {0, 0, 0, 0}, device = {0, 0, 0, 0};
    GDHandle greatest = NULL;
    ShowWindow(w);
    ShowWindow(front);
    ShowWindow(floating);
    int err = GetWindowGreatestAreaDevice(w, kWindowStructureRgn, &greatest, &device);
    printf("greatest device %d main %d", err, greatest == GetMainDevice());
    GetAvailableWindowPositioningBounds(greatest, &r);
    printf(" available inside %d", r.top >= device.top && r.bottom <= device.bottom && r.left >= device.left && r.right <= device.right);
    RgnHandle region = NewRgn();
    Rect box;
    err = GetAvailableWindowPositioningRegion(greatest, region);
    GetRegionBounds(region, &box);
    printf(" region %d around the bounds %d", err, box.top == r.top && box.left <= r.left && box.right >= r.right && box.bottom >= r.bottom);
    HIRect bounds = {{0, 0}, {0, 0}};
    err = HIWindowGetAvailablePositioningBounds(CGMainDisplayID(), kHICoordSpaceScreenPixel, &bounds);
    printf(" as pixels %d same %d", err, bounds.origin.y == r.top && bounds.size.height == r.bottom - r.top);
    HIShapeRef shape = NULL;
    err = HIWindowCopyAvailablePositioningShape(CGMainDisplayID(), kHICoordSpaceScreenPixel, &shape);
    HIShapeGetBounds(shape, &bounds);
    printf(" shape %d same top %d\n", err, bounds.origin.y == r.top);

    static const WindowRegionCode codes[] = {kWindowContentRgn, kWindowStructureRgn, kWindowTitleBarRgn, kWindowCloseBoxRgn, kWindowGrowRgn, kWindowOpaqueRgn, kWindowUpdateRgn, 99};
    for (int k = 0; k < 8; ++k) {
        shape = NULL;
        err = HIWindowCopyShape(w, codes[k], kHICoordSpaceWindow, &shape);
        printf("shape %d: %d", codes[k], err);
        if (shape && codes[k] != kWindowUpdateRgn) {
            HIShapeGetBounds(shape, &bounds);
            hirect(" ", bounds);
            CFRelease(shape);
        }
        shape = NULL;
        if (HIWindowCopyShape(w, codes[k], kHICoordSpaceScreenPixel, &shape) == noErr && codes[k] != kWindowUpdateRgn) {
            HIShapeGetBounds(shape, &bounds);
            hirect(" on screen ", bounds);
        }
        printf("\n");
    }

    MoveWindow(w, -50, 5, false);
    printf("constrain %d", ConstrainWindowToScreen(w, kWindowStructureRgn, kWindowConstrainMayResize, NULL, &r));
    GetWindowBounds(w, kWindowStructureRgn, &box);
    printf(" left %d below the menu bar %d same %d", box.left, box.top == GetMBarHeight(), EqualRect(&r, &box));
    MoveWindow(w, 5000, 300, false);
    printf(" calculate only %d", ConstrainWindowToScreen(w, kWindowStructureRgn, kWindowConstrainCalcOnly, NULL, &r));
    GetWindowBounds(w, kWindowContentRgn, &box);
    printf(" still at %d", box.left);
    HIRect limit = CGRectMake(100, 100, 400, 300), result = CGRectMake(0, 0, 0, 0);
    printf(" in bounds %d", HIWindowConstrain(w, kWindowContentRgn, kWindowConstrainStandardOptions, kHICoordSpaceScreenPixel, &limit, NULL, &result));
    hirect(" ", result);
    GetWindowBounds(w, kWindowContentRgn, &box);
    rect(" now ", &box);
    HISize minimum = {20, 20};
    MoveWindow(w, 480, 380, false);
    printf(" partial %d", HIWindowConstrain(w, kWindowContentRgn, kWindowConstrainAllowPartial, kHICoordSpaceScreenPixel, &limit, &minimum, &result));
    hirect(" ", result);
    printf("\nleft visible, partly:");
    Rect area = {100, 100, 400, 500};
    for (int seen = 1; seen < 12; seen += 2) {
        MoveWindow(w, 500 - seen, 150, false);
        ConstrainWindowToScreen(w, kWindowContentRgn, kWindowConstrainAllowPartial, &area, NULL);
        GetWindowBounds(w, kWindowContentRgn, &box);
        printf(" %d", box.left);
    }
    for (int options = 0; options < 16; ++options) {
        SizeWindow(w, 200, 400, false);
        MoveWindow(w, 450, 390, false);
        err = ConstrainWindowToScreen(w, kWindowStructureRgn, options, &area, &r);
        GetWindowBounds(w, kWindowContentRgn, &box);
        printf("\ntoo tall, options %d: %d", options, err);
        rect(" ", &box);
        if (options & kWindowConstrainCalcOnly)
            rect(" would be ", &r);
        SizeWindow(w, 600, 400, false);
        MoveWindow(w, 90, 90, false);
        err = ConstrainWindowToScreen(w, kWindowStructureRgn, options, &area, &r);
        GetWindowBounds(w, kWindowContentRgn, &box);
        printf(", too large %d", err);
        rect(" ", &box);
    }
    printf("\n");

    SizeWindow(w, 300, 200, false);
    MoveWindow(w, 200, 200, false);
    Point where = {260, 260};
    WindowRef found = NULL;
    WindowPartCode part = 99;
    err = FindWindowOfClass(&where, kDocumentWindowClass, &found, &part);
    printf("find document %d front %d part %d", err, found == front, part);
    err = FindWindowOfClass(&where, kFloatingWindowClass, &found, &part);
    printf(" floating %d %p part %d", err, (void *)found, part);
    where.h = 210, where.v = 210;
    err = FindWindowOfClass(&where, kAllWindowClasses, &found, &part);
    printf(" any %d back %d part %d\n", err, found == w, part);
    HIPoint location = {260, 260}, inside = {0, 0};
    err = HIWindowFindAtLocation(&location, kHICoordSpaceScreenPixel, NULL, 0, &found, &part, &inside);
    printf("find at location %d front %d part %d at %g,%g", err, found == front, part, inside.x, inside.y);
    err = HIWindowFindAtLocation(&location, kHICoordSpaceScreenPixel, front, 0, &found, &part, &inside);
    printf(" from the front window %d front %d", err, found == front);
    location.x = 3, location.y = 600;
    err = HIWindowFindAtLocation(&location, kHICoordSpaceScreenPixel, NULL, 0, &found, &part, &inside);
    printf(" none %d %p %d\n", err, (void *)found, part);
    printf("previous of back %d of front %d\n", GetPreviousWindow(w) == front, GetPreviousWindow(front) == floating);
    printf("floating visible %d", AreFloatingWindowsVisible());
    printf(" hide %d", HideFloatingWindows());
    printf(" %d %d", AreFloatingWindowsVisible(), IsWindowVisible(floating));
    printf(" show %d", ShowFloatingWindows());
    printf(" %d %d\n", AreFloatingWindowsVisible(), IsWindowVisible(floating));
    DisposeRgn(region);
    DisposeWindow(floating);
    DisposeWindow(front);
    DisposeWindow(w);
}

static void levels(const char *name, WindowGroupRef g)
{
    printf("%s:", name);
    for (int type = 0; type <= 4; ++type) {
        CGWindowLevel level = 777;
        int err = GetWindowGroupLevelOfType(g, type, &level);
        printf(" %d,%d", err, (int)level);
    }
    SInt32 level = 777;
    GetWindowGroupLevel(g, &level);
    printf(" now %d\n", (int)level);
}

static void groups(void)
{
    WindowGroupRef a = NULL, b = NULL, alone = NULL, documents = GetWindowGroupOfClass(kDocumentWindowClass);
    ProcessSerialNumber me = {0, kCurrentProcess};
    SetFrontProcess(&me);
    EventRef event;
    while (ReceiveNextEvent(0, NULL, 0.3, true, &event) == noErr) {
        SendEventToEventTarget(event, GetEventDispatcherTarget());
        ReleaseEvent(event);
    }
    CreateWindowGroup(kWindowGroupAttrMoveTogether, &a);
    CreateWindowGroup(0, &b);
    CreateWindowGroup(0, &alone);
    WindowRef w = make(kDocumentWindowClass, 0, 100, 100, 100, 100);
    printf("owner %p with no parent %d", (void *)GetWindowGroupOwner(a), SetWindowGroupOwner(a, w));
    printf(" parents %d %d", SetWindowGroupParent(a, documents), SetWindowGroupParent(b, documents));
    printf(" owner %d same %d", SetWindowGroupOwner(a, w), GetWindowGroupOwner(a) == w);
    printf(" clear %d of a class group %d\n", SetWindowGroupOwner(a, NULL), SetWindowGroupOwner(documents, w));
    printf("next of b %d previous of a %d", GetWindowGroupSibling(b, true) == a, GetWindowGroupSibling(a, false) == b);
    printf(" send b behind a %d", SendWindowGroupBehind(b, a));
    printf(" next of a %d previous of b %d\n", GetWindowGroupSibling(a, true) == b, GetWindowGroupSibling(b, false) == a);
    levels("alerts", GetWindowGroupOfClass(kAlertWindowClass));
    levels("floating", GetWindowGroupOfClass(kFloatingWindowClass));
    levels("documents", documents);
    levels("help", GetWindowGroupOfClass(kHelpWindowClass));
    printf("set inside another group %d %d\n", SetWindowGroupLevelOfType(a, kWindowGroupLevelActive, 5), SetWindowGroupLevel(a, 5));
    printf("set %d %d\n", SetWindowGroupLevelOfType(alone, kWindowGroupLevelActive, 11), SetWindowGroupLevelOfType(alone, kWindowGroupLevelInactive, 12));
    printf("bad types %d %d promoted %d\n", SetWindowGroupLevelOfType(alone, 0, 1), SetWindowGroupLevelOfType(alone, 4, 1),
           SetWindowGroupLevelOfType(alone, kWindowGroupLevelPromoted, 13));
    levels("alone", alone);
    DisposeWindow(w);
    ReleaseWindowGroup(a);
    ReleaseWindowGroup(b);
    ReleaseWindowGroup(alone);
}

static void scrolling(void)
{
    WindowRef w = make(kDocumentWindowClass, 0, 200, 200, 100, 100);
    ShowWindow(w);
    RgnHandle exposed = NewRgn(), region = NewRgn();
    Rect r = {10, 10, 60, 60}, box;
    BeginUpdate(w);
    EndUpdate(w);
    SetPortWindowPort(w);
    Rect half = {10, 10, 35, 60};
    PaintRect(&half);
    int err = ScrollWindowRect(w, &r, 0, 10, kScrollWindowNoOptions, exposed);
    GetRegionBounds(exposed, &box);
    printf("scroll rectangle %d", err);
    rect(" exposed ", &box);
    printf(" pixels %d %d %d", GetPixel(20, 15), GetPixel(20, 30), GetPixel(20, 40));
    SetRectRgn(region, 10, 10, 60, 60);
    err = ScrollWindowRegion(w, region, -5, 0, kScrollWindowInvalidate | kScrollWindowEraseToPortBackground, exposed);
    GetRegionBounds(exposed, &box);
    printf(" region %d", err);
    rect(" exposed ", &box);
    err = ScrollWindowRect(w, &r, 0, 0, kScrollWindowNoOptions, exposed);
    printf(" by nothing %d empty %d\n", err, EmptyRgn(exposed));
    GetWindowRegion(w, kWindowUpdateRgn, region);
    printf("update region empty %d", EmptyRgn(region));
    SetRectRgn(region, 20, 20, 40, 40);
    err = InvalWindowRgn(w, region);
    GetWindowRegion(w, kWindowUpdateRgn, exposed);
    printf(" invalid %d empty %d", err, EmptyRgn(exposed));
    SetRectRgn(region, 0, 0, 100, 100);
    err = ValidWindowRgn(w, region);
    GetWindowRegion(w, kWindowUpdateRgn, exposed);
    printf(" valid %d empty %d\n", err, EmptyRgn(exposed));
    DisposeRgn(exposed);
    DisposeRgn(region);
    DisposeWindow(w);
}

static void storing(void)
{
    WindowRef w = make(kDocumentWindowClass, kWindowStandardDocumentAttributes, 210, 220, 300, 200), copy = NULL;
    SetWindowTitleWithCFString(w, CFSTR("Stored"));
    SetWRefCon(w, 1234);
    Collection c = NewCollection();
    printf("store %d", StoreWindowIntoCollection(w, c));
    printf(" items %d\n", CountCollectionItems(c) > 0);
    int err = CreateWindowFromCollection(c, &copy);
    printf("create %d", err);
    if (copy) {
        Str255 title;
        Rect r;
        WindowClass kind = 0;
        WindowAttributes attributes = 0;
        GetWTitle(copy, title);
        GetWindowBounds(copy, kWindowContentRgn, &r);
        GetWindowClass(copy, &kind);
        GetWindowAttributes(copy, &attributes);
        printf(" '%.*s' refcon %ld class %d attributes same %d visible %d", title[0], title + 1, GetWRefCon(copy), (int)kind, attributes == (kWindowStandardDocumentAttributes), IsWindowVisible(copy));
        rect(" ", &r);
        DisposeWindow(copy);
    }
    printf("\n");
    AliasHandle alias = NULL, read = NULL;
    FSRef home;
    FSFindFolder(kUserDomain, kPreferencesFolderType, kCreateFolder, &home);
    FSNewAlias(NULL, &home, &alias);
    printf("proxy icon none %d", GetWindowProxyAlias(w, &read));
    printf(" set %d", SetWindowProxyAlias(w, alias));
    printf(" get %d some %d", GetWindowProxyAlias(w, &read), read != NULL);
    FSRef target;
    Boolean changed;
    printf(" resolves %d same %d", FSResolveAlias(NULL, read, &target, &changed), FSCompareFSRefs(&home, &target));
    IconRef icon = NULL, got = NULL;
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericFolderIcon, &icon);
    printf(" icon %d", SetWindowProxyIcon(w, icon));
    printf(" get %d some %d", GetWindowProxyIcon(w, &got), got != NULL);
    printf(" remove %d", RemoveWindowProxy(w));
    printf(" alias %d icon %d\n", GetWindowProxyAlias(w, &read), GetWindowProxyIcon(w, &got));
    FSSpec spec, back;
    FSGetCatalogInfo(&home, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    printf("file proxy %d", SetWindowProxyFSSpec(w, &spec));
    memset(&back, 0, sizeof(back));
    err = GetWindowProxyFSSpec(w, &back);
    printf(" get %d same %d\n", err, back.parID == spec.parID && EqualString(back.name, spec.name, true, true));
    MenuRef menu = NULL;
    printf("dock menu %p", (void *)GetWindowDockTileMenu(w));
    CreateNewMenu(500, 0, &menu);
    printf(" set %d", SetWindowDockTileMenu(w, menu));
    printf(" same %d remove %d %p\n", GetWindowDockTileMenu(w) == menu, SetWindowDockTileMenu(w, NULL), (void *)GetWindowDockTileMenu(w));
    PicHandle picture;
    Rect frame = {0, 0, 10, 10};
    picture = OpenPicture(&frame);
    ClosePicture();
    SetWindowPic(w, picture);
    printf("window picture %d", GetWindowPic(w) == picture);
    SetWindowPic(w, NULL);
    printf(" none %p\n", (void *)GetWindowPic(w));
    EventRecord event = {mouseDown, 0, 0, {230, 300}, cmdKey};
    printf("path select click without a proxy %d", IsWindowPathSelectClick(w, &event));
    event.modifiers = 0;
    printf(" without command %d\n", IsWindowPathSelectClick(w, &event));
    printf("transition hidden %d", TransitionWindow(w, kWindowZoomTransitionEffect, kWindowShowTransitionAction, NULL));
    printf(" visible %d", IsWindowVisible(w));
    printf(" bad effect %d", TransitionWindow(w, 99, kWindowHideTransitionAction, NULL));
    HIRect move = CGRectMake(250, 260, 200, 150);
    printf(" with options %d", TransitionWindowWithOptions(w, kWindowSlideTransitionEffect, kWindowResizeTransitionAction, &move, false, NULL));
    Rect r;
    GetWindowBounds(w, kWindowStructureRgn, &r);
    rect(" ", &r);
    static const WindowTransitionEffect effects[] = {kWindowZoomTransitionEffect, kWindowSlideTransitionEffect, kWindowFadeTransitionEffect, kWindowGenieTransitionEffect};
    for (int k = 0; k < 4; ++k) {
        Rect to = {200, 220, 350, 400};
        MoveWindow(w, 100, 100, false);
        SizeWindow(w, 200, 100, false);
        printf("\neffect %d move %d", (int)effects[k], TransitionWindow(w, effects[k], kWindowMoveTransitionAction, &to));
        GetWindowBounds(w, kWindowStructureRgn, &r);
        rect(" ", &r);
        MoveWindow(w, 100, 100, false);
        SizeWindow(w, 200, 100, false);
        printf(" resize %d", TransitionWindow(w, effects[k], kWindowResizeTransitionAction, &to));
        GetWindowBounds(w, kWindowStructureRgn, &r);
        rect(" ", &r);
    }
    printf("\n");
    printf(" hide %d visible %d\n", TransitionWindow(w, kWindowFadeTransitionEffect, kWindowHideTransitionAction, NULL), IsWindowVisible(w));
    DisposeWindow(w);
}

static void drawers(void)
{
    WindowRef parent = make(kDocumentWindowClass, kWindowStandardDocumentAttributes, 300, 200, 300, 200);
    WindowRef drawer = make(kDrawerWindowClass, kWindowStandardHandlerAttribute, 0, 0, 120, 180);
    ShowWindow(parent);
    printf("drawer parent %p state %d preferred %d", (void *)GetDrawerParent(drawer), GetDrawerState(drawer), (int)GetDrawerPreferredEdge(drawer));
    printf(" set parent %d same %d", SetDrawerParent(drawer, parent), GetDrawerParent(drawer) == parent);
    CGFloat leading = 9, trailing = 9;
    int err = GetDrawerOffsets(drawer, &leading, &trailing);
    printf(" offsets %d %g %g", err, leading, trailing);
    err = SetDrawerOffsets(drawer, 10, 20);
    GetDrawerOffsets(drawer, &leading, &trailing);
    printf(" set %d %g %g\n", err, leading, trailing);
    static const OptionBits edges[] = {kWindowEdgeLeft, kWindowEdgeBottom, kWindowEdgeDefault, 99, kWindowEdgeRight};
    printf("edges");
    for (int k = 0; k < 5; ++k) {
        err = SetDrawerPreferredEdge(drawer, edges[k]);
        printf(" %d %d", err, (int)GetDrawerPreferredEdge(drawer));
    }
    CFArrayRef list = NULL;
    err = HIWindowCopyDrawers(parent, &list);
    printf("\ndrawers of the parent %d %d", err, list ? (int)CFArrayGetCount(list) : -1);
    printf(" open %d", OpenDrawer(drawer, kWindowEdgeDefault, false));
    for (int k = 0; k < 4; ++k) {
        Rect whole;
        CloseDrawer(drawer, false);
        SetDrawerPreferredEdge(drawer, 1 << k);
        OpenDrawer(drawer, kWindowEdgeDefault, false);
        GetWindowBounds(drawer, kWindowStructureRgn, &whole);
        printf(" edge %d", 1 << k);
        rect(" ", &whole);
        GetWindowBounds(drawer, kWindowContentRgn, &whole);
        rect(" content ", &whole);
    }
    printf("\n");
    printf(" state %d edge %d visible %d", GetDrawerState(drawer), (int)GetDrawerCurrentEdge(drawer), IsWindowVisible(drawer));
    Rect p, d;
    GetWindowBounds(parent, kWindowContentRgn, &p);
    GetWindowBounds(drawer, kWindowContentRgn, &d);
    printf(" right of the parent %d height %d", d.left >= p.right - 20, d.bottom - d.top);
    list = NULL;
    HIWindowCopyDrawers(parent, &list);
    printf(" listed %d\n", list ? (int)CFArrayGetCount(list) : -1);
    printf("close %d", CloseDrawer(drawer, false));
    printf(" state %d", GetDrawerState(drawer));
    printf(" toggle %d", ToggleDrawer(drawer));
    printf(" state %d", GetDrawerState(drawer));
    printf(" not a drawer %d %d %d\n", OpenDrawer(parent, kWindowEdgeDefault, false), GetDrawerState(parent), ToggleDrawer(parent));
    DisposeWindow(drawer);
    DisposeWindow(parent);
}

int main(void)
{
    features();
    states();
    positions();
    groups();
    scrolling();
    storing();
    drawers();
    return 0;
}
