// sdk: 10.6
// The control model in a non-compositing window (docs/specs/carbon-controls.md, Model and Phase 1).
// Expected results come from documentation:
// - Controls.h and MacErrors.h: errNoRootControl -30586 "returned by GetRootControl before a root
//   control was created"; "a root control is created automatically if it doesn't already exist the
//   first time any non-root control is created in a window"; errRootAlreadyExists -30587;
//   errCantEmbedIntoSelf -30594, errCantEmbedRoot -30595, errControlIsNotEmbedder -30590;
//   errDataNotSupported -30581 ("returned from GetControlData and SetControlData if the control
//   doesn't support the tag"); controlPropertyNotFoundErr -5604; kControlKindTag "Only valid for
//   GetControlData"; IsControlVisible returns "effective visibility"; GetControlByID; property
//   attributes (kControlPropertyPersistent 1).
// - HIView.h: errNeedsCompositedWindow -30598 "when you try to embed into the content view in a
//   non-compositing window"; HIViewIsActive and HIViewIsEnabled with their latent results;
//   HIViewIsLatentlyVisible.
// - Control Manager Reference: the root control "is implemented as a user pane control";
//   SetControl32BitValue pins to the minimum and maximum; ActivateControl, DeactivateControl,
//   HideControl and ShowControl with latent embedded controls ("if you deactivate a latent embedded
//   control, it will not be activated when its embedder is activated"); HiliteControl's 254 and 255;
//   DisposeControl decrements the reference count; KillControls; GetIndexedSubControl.
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 5: SetControlValue pins; MoveControl and
//   SizeControl keep the other corner; HideControl "adds the control's rectangle to the window's
//   update region"; the procID table (pushButProc 0, checkBoxProc 1, useWFont 8, scrollBarProc 16)
//   and variation codes (procID = 16 x resource ID + variation); NewControl returns NIL when the
//   definition cannot be found.
// - HIButtonViews.h, HIScrollView.h, HIContainerViews.h: the kind codes and class IDs; check box
//   minimum 0 and maximum 2; radio buttons report kControlHasRadioBehavior.
// - CarbonEvents.h: kEventControlValueFieldChanged, TitleChanged, HiliteChanged, Activate,
//   Deactivate, BoundsChanged (kControlBoundsChangeSizeChanged 4, PositionChanged 8),
//   AddedSubControl, RemovingSubControl, Dispose.
// - docs/specs/carbon-ui.md: a view's target's parent is its superview, then the window.
// - Decisions in docs/specs/carbon-controls.md: 16-bit getters keep the low 15 bits and the sign; a lowered maximum re-pins the
//   value; no value event for an unchanged value; HiliteControl 255 deactivates; GetControlHilite
//   order; indexed subcontrols counted from the back, out of range paramErr; MoveControl moves
//   embedded controls; GetControlProperty with a short buffer copies what fits;
//   push buttons 0/0/0; Rect edges; removal before kEventControlDispose.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"

struct watched {
    ControlRef control;
    char text[64];
    int count;
};

static struct watched logs[4];

static void note(struct watched *w, char c)
{
    if (w->count < 60) w->text[w->count++] = c;
    w->text[w->count] = 0;
}

static void reset(struct watched *w)
{
    w->count = 0;
    w->text[0] = 0;
}

static UInt32 bounds_attributes;

static OSStatus recorder(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    struct watched *w = user;
    ControlRef subject = NULL;
    GetEventParameter(event, kEventParamDirectObject, typeControlRef, NULL, sizeof(subject), NULL, &subject);
    if (subject != w->control) return eventNotHandledErr;
    switch (GetEventKind(event)) {
    case kEventControlValueFieldChanged: note(w, 'v'); break;
    case kEventControlTitleChanged: note(w, 't'); break;
    case kEventControlHiliteChanged: note(w, 'h'); break;
    case kEventControlActivate: note(w, 'A'); break;
    case kEventControlDeactivate: note(w, 'a'); break;
    case kEventControlVisibilityChanged: note(w, 's'); break;
    case kEventControlEnabledStateChanged: note(w, 'e'); break;
    case kEventControlBoundsChanged:
        note(w, 'b');
        GetEventParameter(event, kEventParamAttributes, typeUInt32, NULL, sizeof(bounds_attributes), NULL,
                          &bounds_attributes);
        break;
    case kEventControlAddedSubControl: note(w, '+'); break;
    case kEventControlRemovingSubControl: note(w, '-'); break;
    case kEventControlDispose: note(w, 'D'); break;
    }
    return eventNotHandledErr;
}

static const EventTypeSpec control_kinds[] = {
    {kEventClassControl, kEventControlValueFieldChanged}, {kEventClassControl, kEventControlTitleChanged},
    {kEventClassControl, kEventControlHiliteChanged},     {kEventClassControl, kEventControlActivate},
    {kEventClassControl, kEventControlDeactivate},        {kEventClassControl, kEventControlVisibilityChanged},
    {kEventClassControl, kEventControlEnabledStateChanged}, {kEventClassControl, kEventControlBoundsChanged},
    {kEventClassControl, kEventControlAddedSubControl},   {kEventClassControl, kEventControlRemovingSubControl},
    {kEventClassControl, kEventControlDispose},
};

static struct watched *watch(int slot, ControlRef c)
{
    struct watched *w = &logs[slot];
    w->control = c;
    reset(w);
    if (c) InstallEventHandler(GetControlEventTarget(c), NewEventHandlerUPP(recorder), 11, control_kinds, w, NULL);
    return w;
}

static char path[16];
static int npath;

static OSStatus path_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)event;
    if (npath < 12) path[npath++] = (char)(long)user;
    path[npath] = 0;
    return eventNotHandledErr;
}

static ControlRef make(WindowRef w, short top, short left, short bottom, short right, SInt16 procID, SInt16 value,
                       SInt16 min, SInt16 max)
{
    Rect r;
    SetRect(&r, left, top, right, bottom);
    return NewControl(w, &r, cc_pstr("X"), true, value, min, max, procID, 0);
}

int main(void)
{
    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 400, 500, 'W');
    printf("window %d\n", w != NULL);
    ControlRef root = (ControlRef)1;
    printf("no root control yet %d\n", (int)GetRootControl(w, &root));

    Rect r;
    SetRect(&r, 20, 20, 100, 40);
    ControlRef push = NULL;
    OSStatus err = CreatePushButtonControl(w, &r, CFSTR("OK"), &push);
    printf("push button %d, valid %d, visible %d\n", (int)err, IsValidControlHandle(push), IsControlVisible(push));
    root = NULL;
    err = GetRootControl(w, &root);
    printf("root control made %d\n", (int)err);
    cc_kind("root kind", root);
    cc_kind("push kind", push);
    CFStringRef cls = push ? HIObjectCopyClassID((HIObjectRef)push) : NULL;
    ui_cfstring("push class", cls);
    if (cls) CFRelease(cls);
    ControlRef super = NULL;
    GetSuperControl(push, &super);
    UInt16 count = 0;
    CountSubControls(root, &count);
    printf("superview is root %d, owner is window %d, root has %d\n", root && super == root, GetControlOwner(push) == w,
           count);
    printf("create root again %d\n", (int)CreateRootControl(w, NULL));
    printf("push value %d min %d max %d\n", (int)GetControl32BitValue(push), (int)GetControl32BitMinimum(push),
           (int)GetControl32BitMaximum(push));

    ControlRef bar = NULL;
    SetRect(&r, 350, 20, 366, 200);
    CreateScrollBarControl(w, &r, 5, 0, 10, 3, false, NULL, &bar);
    cc_kind("scroll bar kind", bar);
    printf("scroll bar value %d min %d max %d view %d\n", (int)GetControl32BitValue(bar), (int)GetControl32BitMinimum(bar),
           (int)GetControl32BitMaximum(bar), (int)GetControlViewSize(bar));
    SetControl32BitValue(bar, 20);
    printf("pinned high %d\n", (int)GetControl32BitValue(bar));
    SetControlValue(bar, -5);
    printf("pinned low %d\n", (int)GetControl32BitValue(bar));
    SetControl32BitMaximum(bar, 100000);
    SetControl32BitValue(bar, 70000);
    printf("32-bit value %d, 16-bit %d\n", (int)GetControl32BitValue(bar), GetControlValue(bar));
    SetControl32BitMaximum(bar, 50);
    printf("maximum lowered: value %d\n", (int)GetControl32BitValue(bar));
    struct watched *bar_log = watch(0, bar);
    SetControl32BitValue(bar, 7);
    SetControl32BitValue(bar, 7);
    SetControlViewSize(bar, 4);
    SetControlMinimum(bar, 1);
    printf("value events %s\n", bar_log->text);

    struct watched *push_log = watch(1, push);
    SetControlTitle(push, cc_pstr("Cancel"));
    CFStringRef title = NULL;
    CopyControlTitleAsCFString(push, &title);
    ui_cfstring("title", title);
    if (title) CFRelease(title);
    CFStringRef accented = CFStringCreateWithCString(NULL, "R\xc3\xa9sum\xc3\xa9", kCFStringEncodingUTF8);
    SetControlTitleWithCFString(push, accented);
    if (accented) CFRelease(accented);
    Str255 ptitle;
    ptitle[0] = 0;
    GetControlTitle(push, ptitle);
    printf("Mac Roman title length %d, second byte %02x, title events %s\n", ptitle[0], ptitle[0] >= 2 ? ptitle[2] : 0,
           push_log->text);
    SetControlReference(push, 0x12345678);
    printf("refcon %08lx\n", (unsigned long)GetControlReference(push));

    ControlID id = {'S32c', 5}, got = {0, 0};
    SetControlID(push, &id);
    GetControlID(push, &got);
    ControlRef found1 = NULL, found2 = NULL;
    GetControlByID(w, &id, &found1);
    HIViewFindByID(HIViewGetRoot(w), id, &found2);
    printf("control ID %d %d\n", got.signature == 'S32c', (int)got.id);
    printf("find by ID: GetControlByID %d, HIViewFindByID %d\n", push && found1 == push, push && found2 == push);
    ControlID none = {'S32c', 99};
    found1 = (ControlRef)1;
    printf("find a missing ID %d, NULL %d\n", (int)GetControlByID(w, &none, &found1), found1 == NULL);
    UInt32 command = 0;
    SetControlCommandID(push, 'okay');
    GetControlCommandID(push, &command);
    printf("command %d\n", command == 'okay');

    ControlRef check = make(w, 50, 20, 70, 150, checkBoxProc + kControlUsesOwningWindowsFontVariant, 1, 0, 1);
    cc_kind("checkBoxProc + useWFont kind", check);
    printf("variant %d, value %d\n", GetControlVariant(check), (int)GetControl32BitValue(check));
    ControlRef classic = make(w, 80, 20, 100, 100, pushButProc, 0, 0, 1);
    cc_kind("pushButProc kind", classic);
    ControlRef classic_bar = make(w, 20, 300, 200, 316, scrollBarProc, 0, 0, 10);
    cc_kind("scrollBarProc kind", classic_bar);
    printf("unknown procID gives NULL %d\n", make(w, 0, 0, 10, 10, 16 * 200, 0, 0, 1) == NULL);
    ControlRef radio = NULL;
    SetRect(&r, 20, 110, 150, 130);
    CreateRadioButtonControl(w, &r, CFSTR("Radio"), 0, false, &radio);
    UInt32 features = 0, push_features = 0;
    GetControlFeatures(radio, &features);
    GetControlFeatures(push, &push_features);
    printf("radio behaviour: radio %d, push %d\n", (features & kControlHasRadioBehavior) != 0,
           (push_features & kControlHasRadioBehavior) != 0);
    ControlRef box = NULL;
    SetRect(&r, 20, 140, 150, 160);
    CreateCheckBoxControl(w, &r, CFSTR("Box"), 0, true, &box);
    printf("check box min %d max %d\n", (int)GetControl32BitMinimum(box), (int)GetControl32BitMaximum(box));

    reset(push_log);
    HiliteControl(push, kControlButtonPart);
    printf("hilited: hilite %d, is hilited %d\n", GetControlHilite(push), IsControlHilited(push));
    HiliteControl(push, kControlNoPart);
    printf("unhilited: hilite %d, is hilited %d, events %s\n", GetControlHilite(push), IsControlHilited(push), push_log->text);
    HiliteControl(push, kControlInactivePart);
    printf("hilite 255: active %d, hilite %d\n", IsControlActive(push), GetControlHilite(push));
    HiliteControl(push, kControlNoPart);
    printf("hilite 0 again: active %d\n", IsControlActive(push));
    HiliteControl(push, kControlDisabledPart);
    printf("hilite 254: enabled %d, hilite %d\n", IsControlEnabled(push), GetControlHilite(push));
    EnableControl(push);
    printf("enabled again %d, hilite %d\n", IsControlEnabled(push), GetControlHilite(push));

    ControlRef pane = NULL;
    SetRect(&r, 200, 20, 330, 120);
    CreateUserPaneControl(w, &r, kControlSupportsEmbedding, &pane);
    ControlRef inner = NULL;
    SetRect(&r, 210, 30, 300, 50);
    CreateCheckBoxControl(w, &r, CFSTR("Inner"), 0, false, &inner);
    struct watched *pane_log = watch(2, pane);
    printf("embed %d, added event %d\n", (int)EmbedControl(inner, pane), strchr(pane_log->text, '+') != NULL);
    struct watched *inner_log = watch(3, inner);
    Boolean latent = false;
    DeactivateControl(pane);
    printf("embedder inactive: inner active %d, latent %d\n", HIViewIsActive(inner, &latent), latent);
    ActivateControl(pane);
    printf("embedder active: inner active %d\n", IsControlActive(inner));
    DeactivateControl(inner);
    DeactivateControl(pane);
    ActivateControl(pane);
    printf("deactivated latent control stays inactive %d\n", IsValidControlHandle(inner) && !IsControlActive(inner));
    printf("inner activation events %s\n", inner_log->text);
    ActivateControl(inner);
    HideControl(pane);
    printf("embedder hidden: inner visible %d, latently %d\n", IsControlVisible(inner), HIViewIsLatentlyVisible(inner));
    ShowControl(pane);
    printf("embedder shown: inner visible %d\n", IsControlVisible(inner));
    HideControl(inner);
    HideControl(pane);
    ShowControl(pane);
    printf("hidden latent control stays hidden %d\n", IsValidControlHandle(inner) && !IsControlVisible(inner));
    ShowControl(inner);
    DisableControl(pane);
    latent = false;
    printf("embedder disabled: inner enabled %d, latent %d\n", HIViewIsEnabled(inner, &latent), latent);
    EnableControl(pane);

    ShowWindow(w);
    SetPortWindowPort(w);
    Rect port;
    GetWindowPortBounds(w, &port);
    ValidWindowRect(w, &port);
    HideControl(classic);
    RgnHandle update = NewRgn();
    GetWindowRegion(w, kWindowUpdateRgn, update);
    Rect cb, ub;
    GetControlBounds(classic, &cb);
    GetRegionBounds(update, &ub);
    OffsetRect(&cb, 100, 100);
    printf("hiding invalidates the control %d\n", ui_rect_inside(&cb, &ub) && !EmptyRgn(update));
    ValidWindowRect(w, &port);
    SetControlVisibility(classic, true, false);
    GetWindowRegion(w, kWindowUpdateRgn, update);
    printf("shown without drawing: visible %d, update region empty %d\n", IsControlVisible(classic), EmptyRgn(update));

    reset(push_log);
    MoveControl(push, 50, 60);
    GetControlBounds(push, &cb);
    printf("moved: %d %d %d %d, attributes %u\n", cb.top, cb.left, cb.bottom, cb.right, (unsigned)bounds_attributes);
    SizeControl(push, 100, 30);
    GetControlBounds(push, &cb);
    printf("sized: %d %d %d %d, attributes %u\n", cb.top, cb.left, cb.bottom, cb.right, (unsigned)bounds_attributes);
    SetRect(&r, 10, 10, 60, 30);
    SetControlBounds(push, &r);
    GetControlBounds(push, &cb);
    printf("bounds set: %d %d %d %d, attributes %u, events %s\n", cb.top, cb.left, cb.bottom, cb.right,
           (unsigned)bounds_attributes, push_log->text);
    Rect before, after;
    GetControlBounds(inner, &before);
    MoveControl(pane, 205, 25);
    GetControlBounds(inner, &after);
    printf("embedded control moved with its embedder %d\n", after.left - before.left == 5 && after.top - before.top == 5);

    printf("embed into itself %d\n", (int)EmbedControl(pane, pane));
    printf("embed the root %d\n", (int)EmbedControl(root, pane));
    printf("embed into a push button %d\n", (int)EmbedControl(check, push));
    HIViewRef content = NULL;
    HIViewFindByID(HIViewGetRoot(w), kHIViewWindowContentID, &content);
    printf("embed into the content view %d\n", (int)EmbedControl(check, content));
    ControlRef first = NULL, sub = (ControlRef)1;
    GetIndexedSubControl(root, 1, &first);
    printf("first subcontrol is the push button %d\n", push && first == push);
    CountSubControls(root, &count);
    printf("indexed subcontrol out of range %d\n", (int)GetIndexedSubControl(root, (UInt16)(count + 1), &sub));

    UInt32 value = 77, read = 0;
    ByteCount size = 0;
    OptionBits attributes = 99;
    printf("set property %d\n", (int)SetControlProperty(push, 'S32t', 'prop', 4, &value));
    GetControlPropertySize(push, 'S32t', 'prop', &size);
    GetControlProperty(push, 'S32t', 'prop', 4, NULL, &read);
    printf("property size %u, value %u\n", (unsigned)size, (unsigned)read);
    UInt16 half = 0;
    size = 0;
    err = GetControlProperty(push, 'S32t', 'prop', 2, &size, &half);
    printf("short buffer %d, actual %u\n", (int)err, (unsigned)size);
    GetControlPropertyAttributes(push, 'S32t', 'prop', &attributes);
    printf("attributes %u", (unsigned)attributes);
    ChangeControlPropertyAttributes(push, 'S32t', 'prop', kControlPropertyPersistent, 0);
    GetControlPropertyAttributes(push, 'S32t', 'prop', &attributes);
    printf(" then %u\n", (unsigned)attributes);
    printf("remove %d, get after removal %d, remove again %d\n", (int)RemoveControlProperty(push, 'S32t', 'prop'),
           (int)GetControlProperty(push, 'S32t', 'prop', 4, NULL, &read),
           (int)RemoveControlProperty(push, 'S32t', 'prop'));

    ControlKind kind = {0, 0};
    Size actual = 0;
    char a[5], b[5];
    err = GetControlData(push, kControlEntireControl, kControlKindTag, sizeof(kind), &kind, &actual);
    printf("kind tag %d size %d %s %s\n", (int)err, (int)actual, cc_text(kind.signature, a), cc_text(kind.kind, b));
    UInt32 junk = 0;
    printf("unknown tag get %d\n", (int)GetControlData(push, 0, 'zzzz', 4, &junk, NULL));
    printf("unknown tag set %d\n", (int)SetControlData(push, 0, 'zzzz', 4, &junk));
    Boolean flag = true, flag2 = false;
    SetControlData(push, 0, kControlPushButtonDefaultTag, sizeof(flag), &flag);
    GetControlData(push, 0, kControlPushButtonDefaultTag, sizeof(flag2), &flag2, NULL);
    size = 0;
    Size data_size = 0;
    GetControlDataSize(push, 0, kControlPushButtonDefaultTag, &data_size);
    printf("default tag %d, size %d\n", flag2, (int)data_size);
    ControlFontStyleRec style;
    memset(&style, 0, sizeof(style));
    style.flags = kControlUseSizeMask;
    style.size = 18;
    SetControlFontStyle(push, &style);
    ControlFontStyleRec style2;
    memset(&style2, 0, sizeof(style2));
    GetControlData(push, 0, kControlFontStyleTag, sizeof(style2), &style2, NULL);
    printf("font style flags %d size %d\n", style2.flags, style2.size);

    EventTypeSpec custom = {'S32x', 1};
    InstallEventHandler(GetControlEventTarget(pane), NewEventHandlerUPP(path_handler), 1, &custom, (void *)'P', NULL);
    InstallEventHandler(GetWindowEventTarget(w), NewEventHandlerUPP(path_handler), 1, &custom, (void *)'W', NULL);
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(path_handler), 1, &custom, (void *)'A', NULL);
    EventRef event = NULL;
    CreateEvent(NULL, 'S32x', 1, 0, 0, &event);
    SendEventToEventTarget(event, GetControlEventTarget(inner));
    ReleaseEvent(event);
    printf("unhandled event from the inner control reaches %s\n", path);

    reset(pane_log);
    reset(inner_log);
    CFRetain(inner);
    DisposeControl(inner);
    UInt16 pane_count = 0;
    CountSubControls(pane, &pane_count);
    printf("retained then disposed: valid %d, still embedded %d\n", IsValidControlHandle(inner), pane_count == 1);
    DisposeControl(inner);
    CountSubControls(pane, &pane_count);
    printf("disposed: removing event %d, dispose event %d, valid %d, embedder has %d\n", strchr(pane_log->text, '-') != NULL,
           strchr(inner_log->text, 'D') != NULL, IsValidControlHandle(inner), pane_count);
    KillControls(w);
    ControlRef after_kill = (ControlRef)1;
    printf("killed: push valid %d, root %d\n", IsValidControlHandle(push), (int)GetRootControl(w, &after_kill));
    DisposeWindow(w);
    w = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    SetRect(&r, 20, 20, 100, 40);
    CreatePushButtonControl(w, &r, CFSTR("Again"), &push);
    DisposeWindow(w);
    printf("window disposed: control valid %d\n", IsValidControlHandle(push));
    return 0;
}
