// sdk: 10.6
// Window objects, classes, attributes, geometry, the window list and window groups
// (docs/specs/carbon-windows.md, Phase 1). Expected results come from documentation only:
// - MacWindows.h (10.6 SDK): the window class comments (initial window group, "A plain window has a
//   single-pixel window frame", "A simple window ... has no window frame"); the kHIWindowBit*
//   comments (which classes each attribute is available for, "This attribute is automatically given
//   to windows of kDocumentWindowClass" for kHIWindowBitInWindowMenu, automatic HideOnSuspend for
//   floating windows, NoShadow for overlay windows, HideOnFullScreen for utility windows, and
//   "This attribute must be specified at window creation, and cannot be changed later" for
//   kHIWindowBitCompositing); GetAvailableWindowAttributes ("the Window Manager will return an error
//   if you attempt to create a window with attributes that aren't supported"); the region codes
//   ("kWindowContentRgn ... empty when the window is collapsed", "kWindowGlobalPortRgn ... not
//   affected by CollapseWindow"); GetWindowStructureWidths; HIWindowSetBounds with
//   kHICoordSpaceWindow ("offset a window from its current position by setting the origin to the
//   offset amount"); HIWindowChangeClass ("The attributes of the window are adjusted to contain only
//   those that are allowed for the new class"); RetainWindow/ReleaseWindow/GetWindowRetainCount;
//   GetWindowGroupContents ("in z-order, from highest to lowest"); GetGrayRgn.
// - MacErrors.h: errInvalidWindowRef -5600, errUnsupportedWindowAttributesForClass -5601,
//   errWindowPropertyNotFound -5604, errUnrecognizedWindowClass -5605, windowAttributeImmutableErr
//   -5612.
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 4: ShowWindow "does not change the
//   front-to-back ordering" and activates the window when it is the frontmost visible window;
//   SelectWindow; SendBehind(w, NULL) ("behind all other windows ... highlights the newly exposed
//   frontmost window"); BringToFront "does not change the window's highlighting or make it active";
//   HideWindow of the frontmost window activates the window behind it; ShowHide "never changes the
//   highlighting or front-to-back ordering ... and generates no activate events"; FrontWindow returns
//   the first visible window; userKind 8 (kApplicationWindowKind in the Carbon Window Manager
//   Reference).
// - Decisions in docs/specs/carbon-windows.md: CreateNewWindow places the new, invisible window in
//   front of the other windows of its group; titles convert to and from Mac Roman.
// Runs headless: nothing reaches the screen.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static void widths(const char *label, WindowRef w, int show)
{
    Rect s, c, wd;
    GetWindowBounds(w, kWindowStructureRgn, &s);
    GetWindowBounds(w, kWindowContentRgn, &c);
    OSStatus err = GetWindowStructureWidths(w, &wd);
    int match = wd.top == c.top - s.top && wd.left == c.left - s.left && wd.bottom == s.bottom - c.bottom &&
                wd.right == s.right - c.right;
    if (show) printf("%s widths %d: %d %d %d %d, match %d\n", label, (int)err, wd.top, wd.left, wd.bottom, wd.right, match);
    else printf("%s widths %d: title bar %d, match %d\n", label, (int)err, wd.top > 0, match);
}

int main(void)
{
    ui_settle();
    WindowRef doc = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 100, 120, 340, 440, 'D');
    printf("create document %d\n", doc != NULL);
    WindowClass cls = 0;
    WindowAttributes attrs = 0;
    GetWindowClass(doc, &cls);
    GetWindowAttributes(doc, &attrs);
    printf("class %u\n", (unsigned)cls);
    printf("standard document attributes kept %d\n",
           (attrs & kWindowStandardDocumentAttributes) == kWindowStandardDocumentAttributes);
    printf("in window menu automatically %d\n", (attrs & kWindowInWindowMenuAttribute) != 0);
    printf("test close box bit %d, toolbar button bit %d\n", HIWindowTestAttribute(doc, kHIWindowBitCloseBox),
           HIWindowTestAttribute(doc, kHIWindowBitToolbarButton));
    printf("visible at creation %d\n", IsWindowVisible(doc));
    printf("kind %d\n", GetWindowKind(doc));
    SetWindowKind(doc, 42);
    printf("kind after set %d\n", GetWindowKind(doc));

    WindowRef w = NULL;
    Rect r;
    OSStatus err;
    SetRect(&r, 10, 50, 210, 250);
    printf("modal with close box %d\n", (int)CreateNewWindow(kModalWindowClass, kWindowCloseBoxAttribute, &r, &w));
    printf("unknown class %d\n", (int)CreateNewWindow(99, 0, &r, &w));
    printf("valid classes %d %d %d\n", IsValidWindowClass(kDocumentWindowClass), IsValidWindowClass(kSheetWindowClass),
           IsValidWindowClass(99));
    printf("available close box: document %d modal %d\n",
           (GetAvailableWindowAttributes(kDocumentWindowClass) & kWindowCloseBoxAttribute) != 0,
           (GetAvailableWindowAttributes(kModalWindowClass) & kWindowCloseBoxAttribute) != 0);
    printf("resizable sheet available %d, side title bar on documents %d\n",
           HIWindowIsAttributeAvailable(kSheetWindowClass, kHIWindowBitResizable),
           HIWindowIsAttributeAvailable(kDocumentWindowClass, kHIWindowBitSideTitlebar));
    printf("class of NULL %d\n", (int)GetWindowClass(NULL, &cls));
    printf("make compositing later %d\n", (int)ChangeWindowAttributes(doc, kWindowCompositingAttribute, 0));

    static const WindowClass classes[] = {kAlertWindowClass, kMovableAlertWindowClass, kModalWindowClass, kMovableModalWindowClass,
                                          kFloatingWindowClass, kDocumentWindowClass, kUtilityWindowClass, kHelpWindowClass,
                                          kSheetWindowClass, kToolbarWindowClass, kPlainWindowClass, kOverlayWindowClass,
                                          kSheetAlertWindowClass, kAltPlainWindowClass, kSimpleWindowClass};
    static const WindowAttributes sets[] = {0, kWindowStandardDocumentAttributes, kWindowStandardFloatingAttributes,
                                            kWindowResizableAttribute, kWindowNoTitleBarAttribute};
    for (unsigned k = 0; k < sizeof(classes) / sizeof(classes[0]); k++) {
        printf("class %d:", (int)classes[k]);
        for (unsigned i = 0; i < sizeof(sets) / sizeof(sets[0]); i++) {
            Rect wd;
            w = NULL;
            err = CreateNewWindow(classes[k], sets[i], &r, &w);
            if (!w) {
                printf(" %d", (int)err);
                continue;
            }
            GetWindowStructureWidths(w, &wd);
            GetWindowAttributes(w, &attrs);
            printf(" (%d %d %d %d %x)", wd.top, wd.left, wd.bottom, wd.right, (unsigned)attrs & 0xBFFF);
            DisposeWindow(w);
        }
        printf("\n");
    }
    WindowRef floater = ui_window(kFloatingWindowClass, kWindowCloseBoxAttribute, 60, 600, 260, 760, 'F');
    WindowRef overlay = ui_window(kOverlayWindowClass, 0, 0, 0, 100, 100, 'O');
    WindowRef utility = ui_window(kUtilityWindowClass, 0, 60, 800, 160, 900, 'U');
    GetWindowAttributes(floater, &attrs);
    printf("floating hides on suspend %d\n", (attrs & kWindowHideOnSuspendAttribute) != 0);
    GetWindowAttributes(overlay, &attrs);
    printf("overlay has no shadow %d\n", (attrs & kWindowNoShadowAttribute) != 0);
    GetWindowAttributes(utility, &attrs);
    printf("utility hides on full screen %d\n", (attrs & kWindowHideOnFullScreenAttribute) != 0);
    DisposeWindow(overlay);
    DisposeWindow(utility);

    Rect content, port, global, structure, title, close;
    GetWindowBounds(doc, kWindowContentRgn, &content);
    ui_rect("content", &content);
    GetWindowPortBounds(doc, &port);
    ui_rect("port", &port);
    GetWindowBounds(doc, kWindowGlobalPortRgn, &global);
    ui_rect("global port", &global);
    GetWindowBounds(doc, kWindowStructureRgn, &structure);
    GetWindowBounds(doc, kWindowTitleBarRgn, &title);
    GetWindowBounds(doc, kWindowCloseBoxRgn, &close);
    printf("structure contains content %d\n", ui_rect_inside(&content, &structure));
    printf("title bar above content %d, close box in title bar %d\n",
           ui_rect_inside(&title, &structure) && title.bottom <= content.top, ui_rect_inside(&close, &title));
    widths("document", doc, 0);
    WindowRef plain = ui_window(kPlainWindowClass, 0, 300, 300, 400, 500, 'P');
    WindowRef simple = ui_window(kSimpleWindowClass, 0, 300, 600, 400, 700, 'S');
    widths("plain", plain, 1);
    widths("simple", simple, 1);
    DisposeWindow(simple);

    RgnHandle rgn = NewRgn();
    err = GetWindowRegion(doc, kWindowContentRgn, rgn);
    GetRegionBounds(rgn, &r);
    printf("content region %d:", (int)err);
    ui_rect("", &r);
    printf("bad region code %d\n", (int)GetWindowBounds(doc, 99, &r));

    HIRect hr;
    err = HIWindowGetBounds(doc, kWindowContentRgn, kHICoordSpace72DPIGlobal, &hr);
    printf("hi bounds %d: %.0f %.0f %.0f %.0f\n", (int)err, hr.origin.x, hr.origin.y, hr.size.width, hr.size.height);
    hr = CGRectMake(10, 5, 320, 240);
    err = HIWindowSetBounds(doc, kWindowContentRgn, kHICoordSpaceWindow, &hr);
    GetWindowBounds(doc, kWindowContentRgn, &r);
    printf("offset by window space %d:", (int)err);
    ui_rect("", &r);
    MoveWindow(doc, 200, 150, false);
    SizeWindow(doc, 300, 200, true);
    GetWindowBounds(doc, kWindowContentRgn, &r);
    ui_rect("moved and sized", &r);
    Rect wd;
    GetWindowStructureWidths(doc, &wd);
    err = MoveWindowStructure(doc, 50, 60);
    GetWindowBounds(doc, kWindowStructureRgn, &structure);
    GetWindowBounds(doc, kWindowContentRgn, &r);
    printf("structure moved %d: %d %d, content %d\n", (int)err, structure.top, structure.left,
           r.top == 60 + wd.top && r.left == 50 + wd.left);

    CollapseWindow(doc, true);
    printf("hidden window collapsed %d\n", IsWindowCollapsed(doc));
    ShowWindow(doc);
    CollapseWindow(doc, true);
    GetWindowBounds(doc, kWindowContentRgn, &r);
    GetWindowBounds(doc, kWindowGlobalPortRgn, &global);
    printf("collapsed %d, visible %d, active %d, content kept %d, port bounds kept %d\n", IsWindowCollapsed(doc), IsWindowVisible(doc),
           IsWindowActive(doc), EqualRect(&r, &global), global.bottom - global.top == 200 && global.right - global.left == 300);
    HideWindow(doc);
    printf("collapsed after hiding %d\n", IsWindowCollapsed(doc));

    Str255 text;
    SetWTitle(doc, (const unsigned char *)"\006Report");
    GetWTitle(doc, text);
    printf("title %.*s\n", text[0], (const char *)text + 1);
    SetWindowTitleWithCFString(doc, CFSTR("Résumé"));
    text[0] = 0;
    GetWTitle(doc, text);
    printf("mac roman title length %d byte 2 %02x\n", text[0], text[0] > 1 ? text[2] : 0);
    CFStringRef copy = NULL;
    CopyWindowTitleAsCFString(doc, &copy);
    printf("copied title length %ld\n", copy ? (long)CFStringGetLength(copy) : -1L);
    SetWindowAlternateTitle(doc, CFSTR("Other"));
    CFStringRef alternate = NULL;
    CopyWindowAlternateTitle(doc, &alternate);
    ui_cfstring("alternate title", alternate);

    SetWindowProperty(doc, 'S32t', 'note', 4, "xyz");
    OptionBits pattrs = 99;
    err = GetWindowPropertyAttributes(doc, 'S32t', 'note', &pattrs);
    printf("property attributes %d %u\n", (int)err, (unsigned)pattrs);
    ChangeWindowPropertyAttributes(doc, 'S32t', 'note', kWindowPropertyPersistent, 0);
    GetWindowPropertyAttributes(doc, 'S32t', 'note', &pattrs);
    printf("persistent %u\n", (unsigned)pattrs);
    printf("missing property attributes %d\n", (int)GetWindowPropertyAttributes(doc, 'S32t', 'none', &pattrs));

    printf("retain count %u\n", (unsigned)GetWindowRetainCount(doc));
    err = RetainWindow(doc);
    printf("retain %d count %u\n", (int)err, (unsigned)GetWindowRetainCount(doc));
    ItemCount owners = 0;
    GetWindowOwnerCount(doc, &owners);
    printf("owner count %u\n", (unsigned)owners);
    err = ReleaseWindow(doc);
    printf("release %d count %u\n", (int)err, (unsigned)GetWindowRetainCount(doc));

    DisposeWindow(plain);
    WindowRef a = ui_window(kDocumentWindowClass, 0, 50, 50, 150, 150, 'A');
    WindowRef b = ui_window(kDocumentWindowClass, 0, 60, 60, 160, 160, 'B');
    ui_list("created");
    ShowWindow(doc);
    ShowWindow(a);
    ui_list("shown D and A");
    printf("front %c, active D %d A %d, hilited A %d\n", ui_name(FrontWindow()), IsWindowActive(doc), IsWindowActive(a),
           IsWindowHilited(a));
    ShowWindow(b);
    printf("shown B: active %c, A active %d hilited %d\n", ui_name(ActiveNonFloatingWindow()), IsWindowActive(a),
           IsWindowHilited(a));
    SelectWindow(a);
    ui_list("selected A");
    printf("active %c\n", ui_name(ActiveNonFloatingWindow()));
    SendBehind(a, NULL);
    ui_list("A sent behind");
    printf("active %c\n", ui_name(ActiveNonFloatingWindow()));
    BringToFront(a);
    ui_list("A brought to front");
    printf("active %c, A active %d\n", ui_name(ActiveNonFloatingWindow()), IsWindowActive(a));
    SelectWindow(b);
    HideWindow(b);
    printf("B hidden: active %c, front %c\n", ui_name(ActiveNonFloatingWindow()), ui_name(FrontWindow()));
    ShowHide(b, true);
    printf("B shown by ShowHide: visible %d, active %c, B active %d\n", IsWindowVisible(b),
           ui_name(ActiveNonFloatingWindow()), IsWindowActive(b));
    SelectWindow(a);
    ui_list("A selected again");

    ShowWindow(floater);
    ui_list("floater shown");
    printf("front %c, front non-floating %c, front floating %c\n", ui_name(FrontWindow()),
           ui_name(FrontNonFloatingWindow()), ui_name(GetFrontWindowOfClass(kFloatingWindowClass, true)));
    printf("next document after B %c\n", ui_name(GetNextWindowOfClass(b, kDocumentWindowClass, true)));
    WindowGroupRef documents = GetWindowGroupOfClass(kDocumentWindowClass);
    printf("groups: document %d floating %d\n", GetWindowGroup(a) == documents,
           GetWindowGroup(floater) == GetWindowGroupOfClass(kFloatingWindowClass));
    printf("document group holds %u, A in it %d, F in it %d\n",
           (unsigned)CountWindowGroupContents(documents, kWindowGroupContentsReturnWindows),
           IsWindowContainedInGroup(a, documents), IsWindowContainedInGroup(floater, documents));
    WindowRef items[8] = {0};
    ItemCount n = 0;
    GetWindowGroupContents(documents, kWindowGroupContentsReturnWindows, 8, &n, (void **)items);
    printf("document group contents %u: %c %c %c\n", (unsigned)n, ui_name(items[0]), ui_name(items[1]),
           ui_name(items[2]));
    WindowRef first = NULL;
    GetIndexedWindow(documents, 1, 0, &first);
    ItemCount index = 0;
    GetWindowIndex(doc, documents, 0, &index);
    printf("first in group %c, index of D %u\n", ui_name(first), (unsigned)index);

    WindowGroupRef group = NULL;
    CreateWindowGroup(0, &group);
    printf("group retain count %u\n", (unsigned)GetWindowGroupRetainCount(group));
    RetainWindowGroup(group);
    printf("group retained %u\n", (unsigned)GetWindowGroupRetainCount(group));
    ReleaseWindowGroup(group);
    SetWindowGroupName(group, CFSTR("palette"));
    CFStringRef name = NULL;
    CopyWindowGroupName(group, &name);
    ui_cfstring("group name", name);

    err = HIWindowChangeClass(a, kFloatingWindowClass);
    GetWindowClass(a, &cls);
    printf("changed class %d %u, group floating %d\n", (int)err, (unsigned)cls,
           GetWindowGroup(a) == GetWindowGroupOfClass(kFloatingWindowClass));

    RgnHandle gray = GetGrayRgn();
    Rect screen = (**GetMainDevice()).gdRect, grayBounds;
    GetRegionBounds(gray, &grayBounds);
    screen.top = GetMBarHeight();
    printf("gray region is the main screen below the menu bar %d\n", gray && EqualRect(&grayBounds, &screen));
    Rect avail;
    err = GetAvailableWindowPositioningBounds(NULL, &avail);
    printf("available bounds %d inside the screen %d\n", (int)err, ui_rect_inside(&avail, &screen));

    CGWindowID id = HIWindowGetCGWindowID(doc);
    printf("cg window id round trip %d\n", id != 0 && HIWindowFromCGWindowID(id) == doc);

    DisposeWindow(a);
    printf("valid after dispose %d\n", IsValidWindowPtr(a));
    ui_list("after dispose");
    return 0;
}
