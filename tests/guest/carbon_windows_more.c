// sdk: 10.6
// Window calls that no other test covers: size limits, empty sizes, alpha, properties,
// content colour, groups, activation scope, default buttons and the display a window is on.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static void bounds(const char *label, WindowRef w)
{
    Rect r;
    GetWindowBounds(w, kWindowContentRgn, &r);
    ui_rect(label, &r);
}

static void limits(const char *label, WindowRef w)
{
    HISize low = {-1, -1}, high = {-1, -1};
    OSStatus err = GetWindowResizeLimits(w, &low, &high);
    printf("%s %d: %.0f x %.0f to %.0f x %.0f\n", label, (int)err, low.width, low.height, high.width, high.height);
}

static void place(const char *label, WindowRef w, WindowRef parent, WindowPositionMethod method)
{
    OSStatus err = RepositionWindow(w, parent, method);
    Rect r, s, p, a;
    GetWindowBounds(w, kWindowContentRgn, &r);
    GetWindowBounds(w, kWindowStructureRgn, &s);
    GetAvailableWindowPositioningBounds(GetMainDevice(), &a);
    if (parent && IsWindowVisible(parent)) GetWindowBounds(parent, kWindowContentRgn, &p);
    else p = a;
    int left = s.left - p.left, right = p.right - s.right, above = s.top - p.top, below = p.bottom - s.bottom;
    printf("%s %d: size %d x %d, centred across %d, centred down %d, higher than centre %d\n", label, (int)err, r.right - r.left,
           r.bottom - r.top, left - right <= 1 && right - left <= 1, above - below <= 1 && below - above <= 1, above < below - 1);
}

int main(void)
{
    ui_settle();
    WindowRef a = ui_window(kDocumentWindowClass, kWindowStandardDocumentAttributes, 100, 100, 300, 400, 'A');
    ShowWindow(a);
    SizeWindow(a, 0, 0, true);
    bounds("size 0 x 0", a);
    SizeWindow(a, 320, 240, true);
    bounds("size 320 x 240", a);
    Rect r = {100, 100, 100, 400};
    printf("empty bounds %d", (int)SetWindowBounds(a, kWindowContentRgn, &r));
    bounds("", a);
    HIRect hr = CGRectMake(50, 60, 0, 0);
    printf("empty hi bounds %d", (int)HIWindowSetBounds(a, kWindowContentRgn, kHICoordSpaceScreenPixel, &hr));
    bounds("", a);

    limits("default limits", a);
    HISize low = {200, 150}, high = {600, 500};
    printf("set limits %d\n", (int)SetWindowResizeLimits(a, &low, &high));
    limits("limits", a);
    low.width = 210;
    printf("only the minimum %d\n", (int)SetWindowResizeLimits(a, &low, NULL));
    limits("limits", a);
    SizeWindow(a, 100, 100, true);
    bounds("SizeWindow ignores them", a);
    printf("limits of no window %d %d\n", (int)SetWindowResizeLimits(NULL, &low, &high), (int)GetWindowResizeLimits(NULL, &low, &high));
    WindowRef fixed = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'X');
    limits("a window that cannot be resized", fixed);
    DisposeWindow(fixed);

    float alpha = -1;
    OSStatus err = GetWindowAlpha(a, &alpha);
    printf("alpha %d %.2f\n", (int)err, alpha);
    err = SetWindowAlpha(a, 0.5f);
    GetWindowAlpha(a, &alpha);
    printf("alpha set %d %.2f\n", (int)err, alpha);
    err = SetWindowAlpha(a, 3);
    GetWindowAlpha(a, &alpha);
    printf("alpha above 1 %d %.2f\n", (int)err, alpha);
    err = SetWindowAlpha(a, -1);
    GetWindowAlpha(a, &alpha);
    printf("alpha below 0 %d %.2f\n", (int)err, alpha);
    SetWindowAlpha(a, 1);
    printf("alpha of no window %d\n", (int)SetWindowAlpha(NULL, 1));

    UInt32 value = 7, size = 0;
    SetWindowProperty(a, 'S32t', 'numb', sizeof(value), &value);
    printf("remove property %d", (int)RemoveWindowProperty(a, 'S32t', 'numb'));
    printf(", again %d", (int)RemoveWindowProperty(a, 'S32t', 'numb'));
    printf(", get %d", (int)GetWindowProperty(a, 'S32t', 'numb', sizeof(value), &size, &value));
    printf(", size %d\n", (int)GetWindowPropertySize(a, 'S32t', 'numb', &size));

    RGBColor blue = {0x1111, 0x2222, 0xFFFF}, colour = {1, 2, 3};
    err = GetWindowContentColor(a, &colour);
    printf("content colour %d: %04x %04x %04x\n", (int)err, colour.red, colour.green, colour.blue);
    err = SetWindowContentColor(a, &blue);
    GetWindowContentColor(a, &colour);
    printf("content colour set %d: %04x %04x %04x\n", (int)err, colour.red, colour.green, colour.blue);
    HIWindowFlush(a);
    printf("flushed %d, no window %d\n", (int)HIWindowFlush(a), (int)HIWindowFlush(NULL));
    printf("screen updates off %d, on %d\n", (int)DisableScreenUpdates(), (int)EnableScreenUpdates());

    CGDirectDisplayID display = 0;
    CGRect screen = CGRectZero;
    err = HIWindowGetGreatestAreaDisplay(a, kWindowContentRgn, kHICoordSpaceScreenPixel, &display, &screen);
    printf("on the main display %d %d, whole screen %d\n", (int)err, display == CGMainDisplayID(),
           CGRectEqualToRect(screen, CGDisplayBounds(CGMainDisplayID())));
    printf("availability %d\n", (int)HIWindowChangeAvailability(a, kHIWindowExposeHidden, 0));

    WindowRef parent = ui_window(kDocumentWindowClass, 0, 100, 100, 500, 700, 'P');
    WindowRef child = ui_window(kDocumentWindowClass, 0, 10, 10, 110, 210, 'C');
    place("centre on the main screen", child, NULL, kWindowCenterOnMainScreen);
    ShowWindow(parent);
    place("centre on the parent", child, parent, kWindowCenterOnParentWindow);
    place("centre on the parent's screen", child, parent, kWindowCenterOnParentWindowScreen);
    place("alert position", child, NULL, kWindowAlertPositionOnMainScreen);
    place("alert position on the parent", child, parent, kWindowAlertPositionOnParentWindow);
    SetRect(&r, 100, 100, 700, 500);
    SetWindowBounds(parent, kWindowStructureRgn, &r);
    WindowRef next = ui_window(kDocumentWindowClass, 0, 10, 10, 110, 210, 'N');
    RepositionWindow(child, parent, kWindowCascadeOnParentWindow);
    RepositionWindow(next, parent, kWindowCascadeOnParentWindow);
    GetWindowBounds(child, kWindowStructureRgn, &r);
    printf("cascade on the parent %d %d", r.top - 100, r.left - 100);
    GetWindowBounds(next, kWindowStructureRgn, &r);
    printf(", the next %d %d\n", r.top - 100, r.left - 100);
    DisposeWindow(next);
    printf("bad method %d", (int)RepositionWindow(child, parent, 99));
    printf(", needs a parent %d", (int)RepositionWindow(child, NULL, kWindowCenterOnParentWindow));
    printf(", no window %d\n", (int)RepositionWindow(NULL, parent, kWindowCenterOnMainScreen));

    WindowGroupRef group = NULL, outer = NULL;
    CreateWindowGroup(kWindowGroupAttrLayerTogether, &group);
    CreateWindowGroup(0, &outer);
    SInt32 level = -1;
    WindowGroupAttributes attributes = 0;
    GetWindowGroupLevel(group, &level);
    GetWindowGroupAttributes(group, &attributes);
    printf("new group level %d attributes %u, parent is the root %d\n", (int)level, (unsigned)attributes,
           GetWindowGroupParent(group) == GetWindowGroupOfClass(kAllWindowClasses));
    err = SetWindowGroupLevel(group, kCGFloatingWindowLevel);
    GetWindowGroupLevel(group, &level);
    printf("group level %d %d\n", (int)err, (int)level);
    err = ChangeWindowGroupAttributes(group, kWindowGroupAttrMoveTogether, kWindowGroupAttrLayerTogether);
    GetWindowGroupAttributes(group, &attributes);
    printf("group attributes %d %u\n", (int)err, (unsigned)attributes);
    printf("group parent %d", (int)SetWindowGroupParent(group, outer));
    printf(" %d\n", GetWindowGroupParent(group) == outer);
    ShowWindow(child);
    HideWindow(parent);
    ShowWindow(parent);
    printf("set group %d", (int)SetWindowGroup(child, group));
    printf(" %d, no group %d\n", GetWindowGroup(child) == group, (int)SetWindowGroup(child, NULL));
    SetWindowGroup(child, group);
    SetWindowGroup(parent, group);
    ui_list("both in the group");
    MoveWindow(parent, 200, 200, false);
    Rect before;
    GetWindowBounds(child, kWindowContentRgn, &before);
    MoveWindow(parent, 230, 240, false);
    GetWindowBounds(child, kWindowContentRgn, &r);
    printf("a group that moves together: %d %d\n", r.top - before.top, r.left - before.left);

    WindowActivationScope scope = 9;
    GetWindowActivationScope(a, &scope);
    printf("scope %d", (int)scope);
    err = SetWindowActivationScope(a, kWindowActivationScopeNone);
    GetWindowActivationScope(a, &scope);
    printf(", set %d %d", (int)err, (int)scope);
    printf(", bad %d\n", (int)SetWindowActivationScope(a, 9));
    SelectWindow(a);
    printf("a window that takes no activation: active %d, active window %c, front %c\n", IsWindowActive(a),
           ui_name(ActiveNonFloatingWindow()), ui_name(FrontWindow()));
    SetWindowActivationScope(a, kWindowActivationScopeAll);
    SelectWindow(a);
    printf("active again %d, focus %c\n", IsWindowActive(a), ui_name(GetUserFocusWindow()));

    ControlRef button = NULL, found = (ControlRef)1;
    SetRect(&r, 20, 20, 90, 40);
    CreatePushButtonControl(a, &r, CFSTR("OK"), &button);
    printf("default button %d", (int)GetWindowDefaultButton(a, &found));
    printf(" %d", found == NULL);
    printf(", set %d", (int)SetWindowDefaultButton(a, button));
    GetWindowDefaultButton(a, &found);
    printf(" %d", found == button);
    printf(", cancel %d", (int)SetWindowCancelButton(a, button));
    GetWindowCancelButton(a, &found);
    printf(" %d", found == button);
    printf(", none %d", (int)SetWindowDefaultButton(a, NULL));
    GetWindowDefaultButton(a, &found);
    printf(" %d\n", found == NULL);

    static const short procs[] = {documentProc, dBoxProc, plainDBox, altDBoxProc, noGrowDocProc, movableDBoxProc, zoomDocProc,
                                  zoomNoGrow, kWindowFullZoomGrowDocumentProc, kWindowMovableModalGrowProc, kWindowFloatGrowProc};
    SetRect(&r, 100, 100, 300, 200);
    printf("variants with a close box:");
    for (int k = 0; k < (int)(sizeof(procs) / sizeof(procs[0])); ++k) {
        WindowRef w = NewCWindow(NULL, &r, (const unsigned char *)"\001v", false, procs[k], (WindowRef)-1, true, 0);
        WindowAttributes has = 0;
        GetWindowAttributes(w, &has);
        printf(" %d:%d%s", procs[k], GetWVariant(w), has & kWindowCloseBoxAttribute ? "c" : "");
        DisposeWindow(w);
    }
    printf("\n");
    return 0;
}
