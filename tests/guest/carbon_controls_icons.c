// sdk: 10.6
// Icon controls and push buttons with an icon (HIImageViews.h, HIButtonViews.h), the action procedure,
// the maximum and the 32-bit minimum, drag tracking, UpdateControls and help tag contents of a control
// (Controls.h, Drag.h, CarbonEvents.h, MacHelp.h).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static char notes[512];

static pascal void action(ControlRef c, ControlPartCode part)
{
    (void)c;
    (void)part;
}

static OSStatus draws(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)event;
    strncat(notes, user, sizeof(notes) - strlen(notes) - 1);
    return eventNotHandledErr;
}

static void watch(ControlRef c, const char *name)
{
    static const EventTypeSpec type = {kEventClassControl, kEventControlDraw};
    static EventHandlerUPP upp;
    if (!upp) upp = NewEventHandlerUPP(draws);
    InstallControlEventHandler(c, upp, 1, &type, (void *)name, NULL);
}

static void show(const char *label, ControlRef c)
{
    ControlKind kind = {0, 0};
    GetControlKind(c, &kind);
    Rect r;
    GetControlBounds(c, &r);
    printf("%s: kind %c%c%c%c, %d,%d to %d,%d, value %d min %d max %d, visible %d\n", label, (char)(kind.kind >> 24),
           (char)(kind.kind >> 16), (char)(kind.kind >> 8), (char)kind.kind, r.left, r.top, r.right, r.bottom,
           (int)GetControl32BitValue(c), (int)GetControl32BitMinimum(c), (int)GetControl32BitMaximum(c), IsControlVisible(c));
}

static void content(const char *label, ControlRef c, ResType tag)
{
    ControlButtonContentInfo info = {.contentType = 99};
    Size size = -1;
    OSErr e = GetControlData(c, 0, tag, sizeof(info), &info, &size);
    printf("%s: %d size %d type %d\n", label, e, (int)size, info.contentType);
}

static void icons(WindowRef w)
{
    Rect r = {10, 10, 42, 42};
    IconRef icon = NULL;
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericFolderIcon, &icon);
    ControlButtonContentInfo info = {.contentType = kControlContentIconRef, .u.iconRef = icon};
    for (int still = 0; still < 2; ++still) {
        ControlRef c = NULL;
        printf("icon control %d\n", (int)CreateIconControl(w, &r, &info, still, &c));
        show("  icon", c);
        content("  content", c, kControlIconContentTag);
        ControlButtonContentInfo back = {.contentType = 0};
        GetControlData(c, 0, kControlIconContentTag, sizeof(back), &back, NULL);
        printf("  the same icon %d\n", back.u.iconRef == icon);
        OSErr e;
        Point p = {20, 20};
        printf("  hit %d\n", TestControl(c, p));
        SInt16 transform = 9;
        IconAlignmentType alignment = 9;
        e = GetControlData(c, 0, kControlIconTransformTag, sizeof(transform), &transform, NULL);
        printf("  transform %d %d", e, transform);
        e = GetControlData(c, 0, kControlIconAlignmentTag, sizeof(alignment), &alignment, NULL);
        printf(" alignment %d %d\n", e, alignment);
        info.contentType = kControlContentTextOnly;
        printf("  no content %d", SetControlData(c, 0, kControlIconContentTag, sizeof(info), &info));
        info.contentType = kControlContentIconRef;
        printf(" and back %d\n", SetControlData(c, 0, kControlIconContentTag, sizeof(info), &info));
        DisposeControl(c);
    }
    ControlRef c = NULL;
    printf("no icon %d", (int)CreateIconControl(w, &r, NULL, false, &c));
    printf(" no rectangle %d\n", (int)CreateIconControl(w, NULL, &info, false, &c));

    Rect b = {60, 10, 80, 150};
    for (int side = kControlPushButtonIconOnLeft; side <= kControlPushButtonIconOnRight; side += 1) {
        c = NULL;
        printf("push button with an icon %d\n", (int)CreatePushButtonWithIconControl(w, &b, CFSTR("Folder"), &info, side, &c));
        show("  button", c);
        content("  content", c, kControlPushButtonContentTag);
        ControlPushButtonIconAlignment now = 99;
        printf("  icon on side %d", GetControlData(c, 0, kControlPushButtonIconAlignmentTag, sizeof(now), &now, NULL));
        printf(" %d\n", now);
        CFStringRef title = NULL;
        CopyControlTitleAsCFString(c, &title);
        printf("  title %d\n", title && CFEqual(title, CFSTR("Folder")));
        DisposeControl(c);
    }
    for (int right = 0; right < 2; ++right) {
        c = NewControl(w, &b, right ? (ConstStr255Param)"\pRight" : (ConstStr255Param)"\pLeft", true, 0, 0, 128,
                       right ? kControlPushButRightIconProc : kControlPushButLeftIconProc, 0);
        show("by number", c);
        content("  content", c, kControlPushButtonContentTag);
        ControlPushButtonIconAlignment now = 99;
        printf("  icon on side %d", GetControlData(c, 0, kControlPushButtonIconAlignmentTag, sizeof(now), &now, NULL));
        printf(" %d\n", now);
    }
    c = NULL;
    printf("no title %d", (int)CreatePushButtonWithIconControl(w, &b, NULL, &info, kControlPushButtonIconOnLeft, &c));
    c = NULL;
    printf(" no icon %d\n", (int)CreatePushButtonWithIconControl(w, &b, CFSTR("Folder"), NULL, kControlPushButtonIconOnLeft, &c));
}

static void values(WindowRef w)
{
    Rect r = {90, 10, 106, 200};
    ControlRef bar = NULL;
    ControlActionUPP upp = NewControlActionUPP(action);
    CreateScrollBarControl(w, &r, 5, 0, 10, 2, true, upp, &bar);
    printf("action of a new scroll bar %d", GetControlAction(bar) == upp);
    SetControlAction(bar, NULL);
    printf(" none %d", GetControlAction(bar) == NULL);
    SetControlAction(bar, upp);
    printf(" set %d", GetControlAction(bar) == upp);
    SetControlAction(bar, (ControlActionUPP)-1);
    printf(" own %d\n", GetControlAction(bar) == (ControlActionUPP)-1);
    SetControlAction(bar, NULL);

    SetControlMaximum(bar, 3);
    show("maximum below the value", bar);
    SetControlMaximum(bar, 100);
    show("maximum 100", bar);
    SetControl32BitMinimum(bar, 50);
    show("minimum above the value", bar);
    SetControl32BitMinimum(bar, -100000);
    show("a large negative minimum", bar);
    printf("16 bits %d", GetControlMinimum(bar));
    static const SInt32 large[] = {-32769, 32768, 40000, 65535, 65536, -65536, 0x7fffffff};
    for (int k = 0; k < 7; ++k) {
        SetControl32BitMaximum(bar, large[k]);
        printf(", %d for %d", GetControlMaximum(bar), (int)large[k]);
    }
    printf("\n");
    SetControlMaximum(bar, -200);
    show("maximum below zero", bar);
    SetControl32BitMinimum(bar, 500);
    show("minimum above the maximum", bar);
}

static void drags(WindowRef w)
{
    Rect r = {120, 10, 140, 100};
    ControlRef c = NULL;
    CreatePushButtonControl(w, &r, CFSTR("Button"), &c);
    Boolean on = 9;
    printf("drag tracking %d", (int)IsControlDragTrackingEnabled(c, &on));
    printf(" %d", on);
    printf(" set %d", (int)SetControlDragTrackingEnabled(c, true));
    IsControlDragTrackingEnabled(c, &on);
    printf(" now %d", on);
    SetControlDragTrackingEnabled(c, false);
    IsControlDragTrackingEnabled(c, &on);
    printf(" off %d\n", on);
    on = 9;
    printf("for the window %d", (int)IsAutomaticControlDragTrackingEnabledForWindow(w, &on));
    printf(" %d", on);
    printf(" set %d", (int)SetAutomaticControlDragTrackingEnabledForWindow(w, true));
    IsAutomaticControlDragTrackingEnabledForWindow(w, &on);
    printf(" now %d", on);
    SetAutomaticControlDragTrackingEnabledForWindow(w, false);
    IsAutomaticControlDragTrackingEnabledForWindow(w, &on);
    printf(" off %d\n", on);
    printf("no control %d no window %d\n", (int)SetControlDragTrackingEnabled(NULL, true),
           (int)SetAutomaticControlDragTrackingEnabledForWindow(NULL, true));
    printf("asking: no control %d no window %d\n", (int)IsControlDragTrackingEnabled(NULL, &on),
           (int)IsAutomaticControlDragTrackingEnabledForWindow(NULL, &on));
}

static void updates(void)
{
    WindowRef w = NULL;
    Rect wr = {100, 100, 300, 400}, a = {10, 10, 30, 60}, b = {10, 100, 30, 150}, hidden = {10, 200, 30, 250};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &wr, &w);
    ControlRef one = NULL, two = NULL, three = NULL;
    CreatePushButtonControl(w, &a, CFSTR("1"), &one);
    CreatePushButtonControl(w, &b, CFSTR("2"), &two);
    CreatePushButtonControl(w, &hidden, CFSTR("3"), &three);
    HideControl(three);
    ShowWindow(w);
    SetPortWindowPort(w);
    watch(one, " 1");
    watch(two, " 2");
    watch(three, " 3");
    RgnHandle rgn = NewRgn();
    static const Rect areas[] = {{0, 0, 200, 300}, {0, 0, 50, 80}, {15, 110, 16, 111}, {100, 0, 150, 300}};
    for (int k = 0; k < 4; ++k) {
        RectRgn(rgn, &areas[k]);
        notes[0] = 0;
        UpdateControls(w, rgn);
        printf("update %d,%d to %d,%d draws%s\n", areas[k].left, areas[k].top, areas[k].right, areas[k].bottom,
               notes[0] ? notes : " nothing");
    }
    notes[0] = 0;
    UpdateControls(w, NULL);
    printf("update all draws%s\n", notes[0] ? notes : " nothing");
    DisposeWindow(w);
}

static void help(WindowRef w)
{
    Rect r = {150, 10, 170, 100};
    ControlRef c = NULL;
    CreatePushButtonControl(w, &r, CFSTR("Help"), &c);
    HMHelpContentRec set, get;
    memset(&get, 0x55, sizeof(get));
    get.version = kMacHelpVersion;
    printf("no help %d\n", (int)HMGetControlHelpContent(c, &get));
    memset(&set, 0, sizeof(set));
    set.version = kMacHelpVersion;
    SetRect(&set.absHotRect, 1, 2, 3, 4);
    set.tagSide = kHMInsideBottomCenterAligned;
    set.content[kHMMinimumContentIndex].contentType = kHMCFStringContent;
    set.content[kHMMinimumContentIndex].u.tagCFString = CFSTR("short");
    set.content[kHMMaximumContentIndex].contentType = kHMCFStringContent;
    set.content[kHMMaximumContentIndex].u.tagCFString = CFSTR("longer");
    printf("set %d", (int)HMSetControlHelpContent(c, &set));
    printf(" get %d side %d hot rectangle %d,%d types %d %d", (int)HMGetControlHelpContent(c, &get), get.tagSide,
           get.absHotRect.left, get.absHotRect.top, (int)get.content[0].contentType, (int)get.content[1].contentType);
    printf(" texts %d %d\n", CFEqual(get.content[0].u.tagCFString, CFSTR("short")),
           CFEqual(get.content[1].u.tagCFString, CFSTR("longer")));
    printf("remove %d", (int)HMSetControlHelpContent(c, NULL));
    printf(" get %d\n", (int)HMGetControlHelpContent(c, &get));
}

int main(void)
{
    WindowRef w = NULL;
    Rect wr = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &wr, &w);
    icons(w);
    values(w);
    drags(w);
    updates();
    help(w);
    return 0;
}
