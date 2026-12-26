// sdk: 10.6
// The events a view gets when its value, title, state, visibility, place or window changes: which of
// them all handlers see, that none goes on to the view it is embedded in, their order for embedded
// views, and what is drawn again in a compositing window (CarbonEvents.h, HIView.h; the order and the
// drawing as on Mac OS X 10.7.5).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static char notes[2048];
static int stop, compositing;
static WindowRef window;

static const struct {
    UInt32 kind;
    const char *name;
} kinds[] = {
    {kEventControlDraw, "draw"},
    {kEventControlInvalidateForSizeChange, "size"},
    {kEventControlSetData, "set data"},
    {kEventControlGetData, "get data"},
    {kEventControlActivate, "activate"},
    {kEventControlDeactivate, "deactivate"},
    {kEventControlValueFieldChanged, "value"},
    {kEventControlAddedSubControl, "added"},
    {kEventControlRemovingSubControl, "removing"},
    {kEventControlBoundsChanged, "bounds"},
    {kEventControlVisibilityChanged, "visibility"},
    {kEventControlTitleChanged, "title"},
    {kEventControlOwningWindowChanged, "window"},
    {kEventControlHiliteChanged, "hilite"},
    {kEventControlEnabledStateChanged, "enabled"},
};
enum { NOTICES = 4, KINDS = sizeof(kinds) / sizeof(*kinds) };

static void note(const char *who, UInt32 kind, const char *mark)
{
    for (int k = 0; k < KINDS; ++k) {
        if (kinds[k].kind != kind) continue;
        char piece[60];
        snprintf(piece, sizeof(piece), " %s:%s%s", who, kinds[k].name, mark);
        strncat(notes, piece, sizeof(notes) - strlen(notes) - 1);
    }
}

static OSStatus second(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    UInt32 kind = GetEventKind(event);
    if (GetEventClass(event) == kEventClassHIObject) return noErr;
    if (kind == kEventControlDraw && !compositing) return noErr;
    if (kind == kEventControlGetData && !compositing) return eventNotHandledErr;
    note(user, kind, "");
    return kind == kEventControlDraw ? noErr : eventNotHandledErr;
}

static OSStatus first(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    if (!stop) return eventNotHandledErr;
    note(user, GetEventKind(event), "(handled)");
    return noErr;
}

static void watch(ControlRef v, const char *name)
{
    EventTypeSpec types[KINDS];
    for (int k = 0; k < KINDS; ++k) types[k] = (EventTypeSpec){kEventClassControl, kinds[k].kind};
    InstallControlEventHandler(v, NewEventHandlerUPP(second), KINDS, types, (void *)name, NULL);
    InstallControlEventHandler(v, NewEventHandlerUPP(first), KINDS - NOTICES, types + NOTICES, (void *)name, NULL);
}

static HIViewRef make(const char *name, float x, float y, float w, float h)
{
    static HIObjectClassRef class;
    if (!class) {
        static const EventTypeSpec types[] = {{kEventClassHIObject, kEventHIObjectConstruct},
                                              {kEventClassHIObject, kEventHIObjectDestruct}};
        HIObjectRegisterSubclass(CFSTR("test.events.view"), kHIViewClassID, 0, NewEventHandlerUPP(second), 2, types, NULL,
                                 &class);
    }
    HIObjectRef o = NULL;
    HIObjectCreate(CFSTR("test.events.view"), NULL, &o);
    HIRect frame = {{x, y}, {w, h}};
    HIViewSetFrame((HIViewRef)o, &frame);
    HIViewSetVisible((HIViewRef)o, true);
    watch((HIViewRef)o, name);
    return (HIViewRef)o;
}

static void show(const char *label)
{
    printf("  %s:%s", label, notes[0] ? notes : " nothing");
    notes[0] = 0;
    if (compositing) {
        HIWindowFlush(window);
        printf(" |%s", notes[0] ? notes : " nothing");
        notes[0] = 0;
    }
    printf("\n");
}

static void change(ControlRef v, const char *name)
{
    printf(" %s\n", name);
    SetControl32BitMaximum(v, 10);
    show("maximum");
    SetControl32BitValue(v, 3);
    show("value");
    SetControl32BitValue(v, 3);
    show("the same value");
    HiliteControl(v, 5);
    show("hilite");
    HiliteControl(v, 0);
    show("no hilite");
    SetControlTitleWithCFString(v, CFSTR("abcd"));
    show("title");
    DisableControl(v);
    show("disable");
    EnableControl(v);
    show("enable");
    DeactivateControl(v);
    show("deactivate");
    ActivateControl(v);
    show("activate");
    HideControl(v);
    show("hide");
    ShowControl(v);
    show("show");
    MoveControl(v, 60, 60);
    show("move");
    SizeControl(v, 70, 70);
    show("size");
    SetControl32BitValue(v, 0);
    notes[0] = 0;
}

int main(void)
{
    Rect wr = {100, 100, 400, 500}, r = {20, 20, 120, 120};
    for (compositing = 1; compositing >= 0; --compositing) {
        printf("%s window\n", compositing ? "compositing" : "other");
        CreateNewWindow(kDocumentWindowClass,
                        kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute |
                            (compositing ? kWindowCompositingAttribute : 0),
                        &wr, &window);
        ControlRef root = NULL, pane = NULL, box = NULL;
        if (compositing) HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &root);
        else CreateRootControl(window, &root);
        HIViewRef outer = make("outer", 20, 20, 200, 200), inner = make("inner", 50, 50, 100, 100);
        HIViewChangeFeatures(outer, kHIViewAllowsSubviews, 0);
        printf(" embed %d", (int)HIViewAddSubview(root, outer));
        printf(" %d\n", (int)HIViewAddSubview(outer, inner));
        show("embedded");
        printf("  visible %d %d\n", HIViewIsVisible(inner), HIViewIsLatentlyVisible(inner));
        if (compositing) {
            ShowWindow(window);
            show("show window");
            printf("  visible %d %d\n", HIViewIsVisible(inner), HIViewIsLatentlyVisible(inner));
            HideWindow(window);
            show("hide window");
        }
        ShowWindow(window);
        show("show window");
        stop = 1;
        change(inner, "a view whose first handler handles them");
        stop = 0;
        change(inner, "a view");
        if (compositing) {
            HIViewSetText(inner, CFSTR("text"));
            show("text");
            CFStringRef s = HIViewCopyText(inner);
            show("copy text");
            printf("  %s\n", s && CFEqual(s, CFSTR("text")) ? "the title" : "another text");
            HIViewRef a = make("a", 0, 0, 10, 10), b = make("b", 20, 0, 10, 10), c = make("c", 0, 0, 5, 5);
            HIViewChangeFeatures(a, kHIViewAllowsSubviews, 0);
            HIViewAddSubview(outer, a);
            HIViewAddSubview(outer, b);
            HIViewAddSubview(a, c);
            show("a and b, c in a");
            HIViewSetVisible(outer, false);
            show("hide outer");
            HIViewSetVisible(outer, true);
            show("show outer");
            HIViewSetEnabled(outer, false);
            show("disable outer");
            HIViewSetActivated(outer, false);
            show("deactivate outer");
            HIViewRemoveFromSuperview(outer);
            show("remove outer");
            HIViewAddSubview(root, outer);
            show("put back");
            HIViewSetVisible(a, false);
            show("hide a");
            HIViewSetVisible(outer, false);
            show("hide outer");
            HIViewSetVisible(a, true);
            show("show a in it");
            HIViewSetVisible(outer, true);
            show("show outer");
        }
        DisposeControl(outer);
        show("dispose outer");
        CreateUserPaneControl(window, &r, 0, &pane);
        watch(pane, "pane");
        if (compositing) show("pane");
        change(pane, "a user pane");
        DisposeControl(pane);
        notes[0] = 0;
        CreateCheckBoxControl(window, &r, CFSTR("Check"), 0, false, &box);
        watch(box, "box");
        if (compositing) show("box");
        change(box, "a check box");
        DisposeWindow(window);
        notes[0] = 0;
    }
    return 0;
}
