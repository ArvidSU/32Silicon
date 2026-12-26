// sdk: 10.6
// HIView in a compositing window: the root and content views, embedding and order, coordinates,
// hit testing, rendering, layout, focus, tracking areas, clicks and HIView subclasses
// (docs/specs/carbon-controls.md, Model and Phase 2; docs/specs/carbon-ui.md, "Compositing
// windows"). Expected results come from documentation:
// - HIView.h: HIViewGetRoot; HIViewAddSubview ("added to the front of the list of subviews");
//   HIViewGetFirstSubview "is the topmost", GetLastSubview "the bottommost"; HIViewSetZOrder with
//   NULL "will move a view to the front"; frames relative to the superview, bounds starting at 0, 0,
//   HIViewSetBoundsOrigin moving subviews; HIViewConvertPoint/Rect with NULL for window coordinates;
//   HIViewGetSubviewHit with inDeep; HIViewGetPartHit; HIViewIsVisible and IsLatentlyVisible;
//   HIViewSetNeedsDisplayInRect affects only that view; HIViewRender; HIViewSetDrawingEnabled
//   ("HIViewSetNeedsDisplay is also rendered useless when drawing is off"); the layout structures
//   (bindings "move as my relative's side has moved", positioning, scaling, suspension;
//   HIViewApplyLayout applies positioning and scaling); HIViewGetLayoutInfo needs a valid version;
//   HIViewAdvanceFocus ("left to right, top to bottom"), HIViewSetNextFocus,
//   kHIViewFocusWithoutWrapping returns errCouldntSetFocus -30585; HIViewShowsFocus; tracking areas
//   (kEventControlTrackingAreaEntered 23, Exited 24); HIViewSimulateClick sends
//   kEventControlSimulateHit, kEventControlHit and the command; HIViewSetText falls back to the
//   title; HIViewChangeFeatures; HIViewCopyShape's meta-parts (the structure is the bounds by
//   default, the content meta-part errInvalidPartCode -30588); HIViewCreateOffscreenImage; the
//   initialization event's kEventParamBounds; "Like all new HIFoo views, this view is initially
//   invisible".
// - Controls.h: GetRootControl returns the content view in a compositing window, CreateRootControl
//   is errRootAlreadyExists -30587 there.
// - CarbonEvents.h: kEventControlDraw's kEventParamCGContextRef ("only provided … when the owning
//   window uses compositing mode"), kEventParamRgnHandle, kEventParamGrafPort; the context "is
//   already transformed and clipped appropriately for view-local drawing"; kEventWindowClickContentRgn
//   "is not sent for composited windows"; kEventControlInterceptSubviewClick ("Return noErr to
//   indicate that this view intercepted the click"); kEventControlBoundsChanged attributes.
// - HIGeometry.h: HIPointConvert and HIRectConvert with kHICoordSpaceView.
// - HIView Programming Guide: views are drawn back to front, an embedding view before its embedded
//   views; layouts are applied when the relative changes or on HIViewApplyLayout.
// - docs/specs/quickdraw.md: window ports' pixels in guest memory, k32BGRAPixelFormat.
// - Decisions in docs/specs/carbon-controls.md: indexed subviews from the back; new subclass
//   instances are invisible; the focus order ties; resuming layout applies nothing;
//   a view that does not answer has no optimal size and no size constraints.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include "carbon_controls_check.h"
#include "event_pump.h"
#include "real_mouse.h"

typedef struct {
    HIViewRef view;
    char name;
    int focusable;
    int fill;
} ViewData;

static char drawn[32];
static int ndrawn;
static int draw_has_context, draw_has_region, has_port_param, port_origin, clip_inside;
static Rect port_clip;
static char events[64];
static int nevents;
static UInt32 bounds_attributes;
static HIViewTrackingAreaID area_id;
static WindowRef win;

static void event_note(char c)
{
    if (nevents < 60) events[nevents++] = c;
    events[nevents] = 0;
}

static OSStatus view_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    ViewData *data = user;
    if (GetEventClass(event) == kEventClassHIObject) {
        switch (GetEventKind(event)) {
        case kEventHIObjectConstruct: {
            ViewData *d = calloc(1, sizeof(ViewData));
            GetEventParameter(event, kEventParamHIObjectInstance, typeHIObjectRef, NULL, sizeof(HIObjectRef), NULL,
                              (HIObjectRef *)&d->view);
            SetEventParameter(event, kEventParamHIObjectInstance, typeVoidPtr, sizeof(d), &d);
            return noErr;
        }
        case kEventHIObjectInitialize: {
            OSStatus err = CallNextEventHandler(call, event);
            char name = '?';
            GetEventParameter(event, 'S32n', typeChar, NULL, 1, NULL, &name);
            data->name = name;
            return err;
        }
        case kEventHIObjectDestruct: free(data); return noErr;
        }
        return eventNotHandledErr;
    }
    switch (GetEventKind(event)) {
    case kEventControlDraw: {
        CGContextRef context = NULL;
        RgnHandle rgn = NULL;
        CGrafPtr port = NULL;
        if (ndrawn < 30) drawn[ndrawn++] = data->name;
        drawn[ndrawn] = 0;
        draw_has_context =
            GetEventParameter(event, kEventParamCGContextRef, typeCGContextRef, NULL, sizeof(context), NULL, &context) ==
            noErr;
        draw_has_region =
            GetEventParameter(event, kEventParamRgnHandle, typeQDRgnHandle, NULL, sizeof(rgn), NULL, &rgn) == noErr;
        has_port_param =
            GetEventParameter(event, kEventParamGrafPort, typeGrafPtr, NULL, sizeof(port), NULL, &port) == noErr;
        if (data->name == 'C') {
            Rect pb;
            RgnHandle clip_rgn = NewRgn();
            GetPort(&port);
            GetPortBounds(port, &pb);
            port_origin = port != GetWindowPort(win) && pb.left == -25;
            GetClip(clip_rgn);
            GetRegionBounds(clip_rgn, &port_clip);
            DisposeRgn(clip_rgn);
        }
        if (context && data->name == 'A') {
            HIRect bounds, clip = CGContextGetClipBoundingBox(context);
            HIViewGetBounds(data->view, &bounds);
            clip_inside = CGRectContainsRect(bounds, clip);
        }
        if (context && data->fill) {
            CGContextSetRGBFillColor(context, 1, 0, 0, 1);
            CGContextFillRect(context, CGRectMake(0, 0, 10, 10));
        }
        return noErr;
    }
    case kEventControlHitTest: {
        HIPoint p;
        HIRect bounds;
        GetEventParameter(event, kEventParamMouseLocation, typeHIPoint, NULL, sizeof(p), NULL, &p);
        HIViewGetBounds(data->view, &bounds);
        ControlPartCode part = CGRectContainsPoint(bounds, p) ? 1 : 0;
        SetEventParameter(event, kEventParamControlPart, typeControlPartCode, sizeof(part), &part);
        return noErr;
    }
    case kEventControlSetFocusPart: {
        ControlPartCode part = 0;
        GetEventParameter(event, kEventParamControlPart, typeControlPartCode, NULL, sizeof(part), NULL, &part);
        if (!data->focusable) return eventNotHandledErr;
        HIViewRef has = NULL;
        HIViewGetFocus(win, &has, NULL);
        part = part == kControlFocusNoPart || (part < 0 && has == data->view) ? kControlFocusNoPart : 1;
        SetEventParameter(event, kEventParamControlPart, typeControlPartCode, sizeof(part), &part);
        return noErr;
    }
    case kEventControlBoundsChanged:
        GetEventParameter(event, kEventParamAttributes, typeUInt32, NULL, sizeof(bounds_attributes), NULL,
                          &bounds_attributes);
        return eventNotHandledErr;
    case kEventControlClick: event_note('C'); return eventNotHandledErr;
    case kEventControlTrack: event_note('K'); return eventNotHandledErr;
    case kEventControlHit: event_note('H'); return eventNotHandledErr;
    case kEventControlSimulateHit: event_note('S'); return eventNotHandledErr;
    case kEventControlTrackingAreaEntered:
    case kEventControlTrackingAreaExited: {
        HIViewTrackingAreaRef area = NULL;
        GetEventParameter(event, kEventParamHIViewTrackingArea, typeHIViewTrackingAreaRef, NULL, sizeof(area), NULL,
                          &area);
        HIViewGetTrackingAreaID(area, &area_id);
        event_note(GetEventKind(event) == kEventControlTrackingAreaEntered ? 'E' : 'X');
        return eventNotHandledErr;
    }
    case kEventControlInterceptSubviewClick: return data->name == 'I' ? noErr : eventNotHandledErr;
    }
    return eventNotHandledErr;
}

static HIViewRef make_view(char name, float x, float y, float w, float h)
{
    EventRef init = NULL;
    HIObjectRef obj = NULL;
    CreateEvent(NULL, kEventClassHIObject, kEventHIObjectInitialize, 0, 0, &init);
    HIRect bounds = CGRectMake(x, y, w, h);
    SetEventParameter(init, kEventParamBounds, typeHIRect, sizeof(bounds), &bounds);
    SetEventParameter(init, 'S32n', typeChar, 1, &name);
    HIObjectCreate(CFSTR("com.example.s32.view"), init, &obj);
    ReleaseEvent(init);
    return (HIViewRef)obj;
}

static ViewData *data_of(HIViewRef v)
{
    return v ? (ViewData *)HIObjectDynamicCast((HIObjectRef)v, CFSTR("com.example.s32.view")) : NULL;
}

static void frame(const char *label, HIViewRef v)
{
    HIRect r = CGRectZero;
    HIViewGetFrame(v, &r);
    printf("%s %d %d %d %d\n", label, (int)r.origin.x, (int)r.origin.y, (int)r.size.width, (int)r.size.height);
}

static int focus_index(HIViewRef *views, int n)
{
    HIViewRef v = NULL;
    HIViewGetFocus(win, &v, NULL);
    for (int k = 0; k < n; ++k)
        if (views[k] == v) return k + 1;
    return 0;
}

static UInt32 command;

static OSStatus window_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    if (GetEventClass(event) == kEventClassCommand) {
        HICommand cmd;
        GetEventParameter(event, kEventParamDirectObject, typeHICommand, NULL, sizeof(cmd), NULL, &cmd);
        command = cmd.commandID;
    } else {
        event_note('w');
    }
    return eventNotHandledErr;
}

int main(void)
{
    win = ui_window(kDocumentWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, 100, 100, 400,
                    500, 'W');
    printf("window %d\n", win != NULL);
    ShowWindow(win);
    SelectWindow(win);
    EventTypeSpec window_kinds[] = {{kEventClassCommand, kEventCommandProcess},
                                    {kEventClassWindow, kEventWindowClickContentRgn}};
    InstallEventHandler(GetWindowEventTarget(win), NewEventHandlerUPP(window_handler), 2, window_kinds, NULL, NULL);
    pump_events(0.05);
    HIViewRef root = HIViewGetRoot(win);
    printf("root is an HIView %d\n", root != NULL && HIObjectIsOfClass((HIObjectRef)root, kHIViewClassID));
    HIViewRef content = NULL;
    ControlRef root_control = NULL;
    OSStatus err = HIViewFindByID(root, kHIViewWindowContentID, &content);
    GetRootControl(win, &root_control);
    printf("content view found %d, is the root control %d\n", (int)err, content != NULL && root_control == content);
    printf("create root control %d\n", (int)CreateRootControl(win, NULL));
    Rect widths, contentRect;
    GetWindowStructureWidths(win, &widths);
    GetWindowBounds(win, kWindowContentRgn, &contentRect);
    HIRect cf = CGRectZero;
    HIViewGetFrame(content, &cf);
    printf("content view frame matches the content region %d\n",
           (int)cf.origin.x == widths.left && (int)cf.origin.y == widths.top &&
               (int)cf.size.width == contentRect.right - contentRect.left &&
               (int)cf.size.height == contentRect.bottom - contentRect.top);

    EventTypeSpec kinds[] = {
        {kEventClassHIObject, kEventHIObjectConstruct},     {kEventClassHIObject, kEventHIObjectInitialize},
        {kEventClassHIObject, kEventHIObjectDestruct},      {kEventClassControl, kEventControlDraw},
        {kEventClassControl, kEventControlHitTest},         {kEventClassControl, kEventControlSetFocusPart},
        {kEventClassControl, kEventControlBoundsChanged},   {kEventClassControl, kEventControlClick},
        {kEventClassControl, kEventControlTrack},           {kEventClassControl, kEventControlHit},
        {kEventClassControl, kEventControlSimulateHit},     {kEventClassControl, kEventControlTrackingAreaEntered},
        {kEventClassControl, kEventControlTrackingAreaExited}, {kEventClassControl, kEventControlInterceptSubviewClick},
    };
    HIObjectClassRef cls = NULL;
    printf("register %d\n", (int)HIObjectRegisterSubclass(CFSTR("com.example.s32.view"), kHIViewClassID, 0,
                                                         NewEventHandlerUPP(view_handler), 14, kinds, NULL, &cls));
    HIViewRef A = make_view('A', 20, 10, 100, 50), B = make_view('B', 150, 10, 100, 50), C = make_view('C', 5, 5, 20, 20);
    frame("A frame", A);
    printf("new view visible %d, window NULL %d\n", A ? HIViewIsVisible(A) : -1, A ? HIViewGetWindow(A) == NULL : -1);
    HIViewAddSubview(content, A);
    HIViewAddSubview(content, B);
    HIViewFeatures none_yet = 1;
    HIViewGetFeatures(A, &none_yet);
    printf("features of a new view %d, adding a subview %d\n", (int)none_yet, (int)HIViewAddSubview(A, C));
    HIViewSetVisible(C, true);
    HIPoint loose = {1, 1};
    err = HIViewConvertPoint(&loose, C, NULL);
    printf("a view without a window: visible %d, latently %d, point %d %d %d\n", C ? HIViewIsVisible(C) : -1,
           C ? HIViewIsLatentlyVisible(C) : -1, (int)err, (int)loose.x, (int)loose.y);
    HIViewChangeFeatures(A, kHIViewFeatureAllowsSubviews, 0);
    printf("adding a subview %d\n", (int)HIViewAddSubview(A, C));
    printf("A in the content view %d\n", A != NULL && HIViewGetSuperview(A) == content);
    printf("first B %d, last A %d, next of B is A %d, previous of A is B %d\n", HIViewGetFirstSubview(content) == B,
           HIViewGetLastSubview(content) == A, B && HIViewGetNextView(B) == A, A && HIViewGetPreviousView(A) == B);
    HIViewRef indexed = NULL;
    HIViewGetIndexedSubview(content, 1, &indexed);
    printf("count %d, indexed 1 is A %d\n", (int)HIViewCountSubviews(content), indexed == A);
    HIViewSetZOrder(A, kHIViewZOrderAbove, NULL);
    printf("after raising A: first A %d\n", A && HIViewGetFirstSubview(content) == A);
    HIViewSetVisible(A, true);
    HIViewSetVisible(B, true);
    HIViewSetVisible(C, true);
    printf("C visible %d, window right %d\n", C ? HIViewIsVisible(C) : -1, C && HIViewGetWindow(C) == win);

    HIPoint p = {1, 1};
    HIViewConvertPoint(&p, C, content);
    printf("C 1 1 in the content view %d %d\n", (int)p.x, (int)p.y);
    HIViewSetBoundsOrigin(A, 3, 4);
    p = CGPointMake(1, 1);
    HIViewConvertPoint(&p, C, content);
    HIRect ab = CGRectZero;
    HIViewGetBounds(A, &ab);
    printf("after A's bounds origin 3 4: %d %d, A bounds %d %d %d %d\n", (int)p.x, (int)p.y, (int)ab.origin.x,
           (int)ab.origin.y, (int)ab.size.width, (int)ab.size.height);
    HIPoint in_window = {1, 1}, via_content = {1, 1};
    HIViewConvertPoint(&in_window, C, NULL);
    HIViewConvertPoint(&via_content, C, content);
    printf("C to window matches %d\n",
           C && (int)via_content.x == 23 && (int)via_content.y == 12 && (int)in_window.x == (int)(via_content.x + cf.origin.x) && (int)in_window.y == (int)(via_content.y + cf.origin.y));
    HIPoint hp = {1, 1};
    HIPointConvert(&hp, kHICoordSpaceView, C, kHICoordSpaceWindow, win);
    printf("HIPointConvert from C to window matches %d\n", C && (int)in_window.x == 23 + (int)cf.origin.x && (int)hp.x == (int)in_window.x && (int)hp.y == (int)in_window.y);
    HIRect hr = CGRectMake(1, 1, 4, 4);
    HIRectConvert(&hr, kHICoordSpaceView, C, kHICoordSpaceWindow, win);
    printf("HIRectConvert from C to window matches %d\n",
           C && (int)in_window.x == 23 + (int)cf.origin.x && (int)hr.origin.x == (int)in_window.x && (int)hr.origin.y == (int)in_window.y && (int)hr.size.width == 4);
    HIRect cr = CGRectMake(0, 0, 10, 10);
    HIViewConvertRect(&cr, C, content);
    printf("C rect in the content view %d %d %d %d\n", (int)cr.origin.x, (int)cr.origin.y, (int)cr.size.width,
           (int)cr.size.height);
    HIViewSetBoundsOrigin(A, 0, 0);

    HIPoint in_c = {30, 20}, away = {390, 290};
    HIViewRef hit = NULL, shallow = NULL, none = (HIViewRef)1;
    HIViewGetSubviewHit(content, &in_c, true, &hit);
    HIViewGetSubviewHit(content, &in_c, false, &shallow);
    HIViewGetSubviewHit(content, &away, true, &none);
    printf("subview hit: deep C %d, shallow A %d, outside NULL %d\n", hit == C, shallow == A, none == NULL);
    HIPoint local = {1, 1};
    HIViewPartCode part = 0;
    HIViewGetPartHit(A, &local, &part);
    printf("part hit %d\n", part);
    HIViewSetVisible(A, false);
    printf("A hidden: C visible %d, latently %d\n", C ? HIViewIsVisible(C) : -1, C ? HIViewIsLatentlyVisible(C) : -1);
    HIViewSetVisible(A, true);

    ndrawn = 0;
    drawn[0] = 0;
    if (data_of(C)) data_of(C)->fill = 1;
    HIViewSetNeedsDisplay(content, true);
    HIViewRender(root);
    printf("draw order %s\n", drawn);
    printf("draw has a context %d, a region %d, a port parameter %d, clip inside the view %d\n", draw_has_context,
           draw_has_region, has_port_param, clip_inside);
    printf("the current port starts at the view %d, clipped to %d %d %d %d\n", port_origin, port_clip.top, port_clip.left,
           port_clip.bottom, port_clip.right);
    LockPortBits(GetWindowPort(win));
    PixMapHandle pm = GetPortPixMap(GetWindowPort(win));
    Rect pixels;
    GetPixBounds(pm, &pixels);
    unsigned char *base = pm ? (unsigned char *)GetPixBaseAddr(pm) : NULL;
    long row = pm ? (GetPixRowBytes(pm) & 0x3FFF) : 0;
    unsigned char *red = base ? base + (20 - pixels.top) * row + 30 * 4 : NULL,
                  *beside = base ? base + (20 - pixels.top) * row + 36 * 4 : NULL;
    printf("red fill lands at C %d, the pixel beside it is not red %d\n",
           red && red[0] == 0 && red[1] == 0 && red[2] == 0xFF,
           beside && !(beside[0] == 0 && beside[1] == 0 && beside[2] == 0xFF));
    UnlockPortBits(GetWindowPort(win));
    if (data_of(C)) data_of(C)->fill = 0;
    printf("needs display after rendering %d\n", HIViewGetNeedsDisplay(content));
    HIRect small = CGRectMake(0, 0, 10, 10);
    HIViewSetNeedsDisplayInRect(B, &small, true);
    printf("B needs display %d\n", HIViewGetNeedsDisplay(B));
    ndrawn = 0;
    drawn[0] = 0;
    HIViewRender(root);
    printf("partial render draws %s\n", drawn);
    HIViewSetDrawingEnabled(A, false);
    HIViewSetNeedsDisplay(A, true);
    ndrawn = 0;
    drawn[0] = 0;
    HIViewRender(root);
    printf("drawing disabled: enabled %d, drawn '%s'\n", HIViewIsDrawingEnabled(A), drawn);
    HIViewSetDrawingEnabled(A, true);

    HIRect fr = CGRectMake(20, 10, 120, 60);
    HIViewSetFrame(A, &fr);
    UInt32 set_attributes = bounds_attributes;
    HIViewMoveBy(A, 5, 0);
    UInt32 move_attributes = bounds_attributes;
    HIViewPlaceInSuperviewAt(A, 0, 0);
    HIRect placed = CGRectZero;
    HIViewGetFrame(A, &placed);
    printf("set frame attributes %u, move by attributes %u, placed at %d %d\n", (unsigned)set_attributes,
           (unsigned)move_attributes, (int)placed.origin.x, (int)placed.origin.y);

    HIViewRef L = make_view('L', 300, 250, 50, 20), P = make_view('P', 0, 200, 100, 20), S = make_view('S', 0, 230, 10, 20);
    HIViewAddSubview(content, L);
    HIViewAddSubview(content, P);
    HIViewAddSubview(content, S);
    HILayoutInfo info;
    memset(&info, 0, sizeof(info));
    info.version = kHILayoutInfoVersionZero;
    HIViewGetLayoutInfo(L, &info);
    info.binding.left.kind = kHILayoutBindRight;
    info.binding.right.kind = kHILayoutBindRight;
    info.binding.top.kind = kHILayoutBindBottom;
    info.binding.bottom.kind = kHILayoutBindBottom;
    HIViewSetLayoutInfo(L, &info);
    SizeWindow(win, 500, 400, true);
    frame("bound view after the window grew by 100 100:", L);
    memset(&info, 0, sizeof(info));
    info.version = kHILayoutInfoVersionZero;
    HIViewGetLayoutInfo(P, &info);
    info.position.x.kind = kHILayoutPositionCenter;
    HIViewSetLayoutInfo(P, &info);
    HIViewApplyLayout(P);
    frame("centred in NULL, the parent:", P);
    info.position.x.toView = content;
    printf("centred in the content view %d", (int)HIViewSetLayoutInfo(P, &info));
    HIViewApplyLayout(P);
    frame(":", P);
    memset(&info, 0, sizeof(info));
    info.version = kHILayoutInfoVersionZero;
    HIViewGetLayoutInfo(S, &info);
    info.scale.x.kind = kHILayoutScaleAbsolute;
    info.scale.x.ratio = 0.5;
    HIViewSetLayoutInfo(S, &info);
    HIViewApplyLayout(S);
    frame("scaled to half the width of NULL, the parent:", S);
    info.scale.x.toView = content;
    HIViewSetLayoutInfo(S, &info);
    HIViewApplyLayout(S);
    frame("scaled to half the width of the content view:", S);
    HIViewSuspendLayout(content);
    printf("suspended: active %d, latently %d\n", HIViewIsLayoutActive(L), HIViewIsLayoutLatentlyActive(L));
    SizeWindow(win, 400, 300, true);
    frame("bound view while suspended:", L);
    HIViewResumeLayout(content);
    printf("resumed: active %d\n", HIViewIsLayoutActive(L));
    frame("bound view after resuming:", L);
    memset(&info, 0, sizeof(info));
    info.version = 99;
    printf("layout info version 99 %d\n", (int)HIViewGetLayoutInfo(L, &info));

    HIViewRef F[3] = {make_view('1', 10, 100, 30, 20), make_view('2', 150, 100, 30, 20), make_view('3', 10, 150, 30, 20)};
    for (int k = 0; k < 3; ++k) {
        if (data_of(F[k])) data_of(F[k])->focusable = 1;
        HIViewAddSubview(content, F[k]);
        HIViewSetVisible(F[k], true);
    }
    HIViewSetVisible(L, true);
    HIViewSetVisible(P, true);
    HIViewSetVisible(S, true);
    int order[5];
    for (int k = 0; k < 4; ++k) {
        HIViewAdvanceFocus(root, 0);
        order[k] = focus_index(F, 3);
    }
    HIViewAdvanceFocus(root, shiftKey);
    printf("focus order %d %d %d %d, back %d\n", order[0], order[1], order[2], order[3], focus_index(F, 3));
    HIViewSetFocus(F[0], 1, 0);
    HIViewSetNextFocus(F[0], F[2]);
    HIViewAdvanceFocus(root, 0);
    printf("next focus wired to %d\n", focus_index(F, 3));
    HIViewSetFocus(F[2], 1, 0);
    HIViewPartCode focus_part = 0;
    HIViewRef focused = NULL;
    HIViewGetFocus(win, &focused, &focus_part);
    printf("focus at %d, part %d, subtree contains focus %d, shows focus %d\n", focus_index(F, 3), focus_part,
           HIViewSubtreeContainsFocus(content), focused ? HIViewShowsFocus(focused, kHIViewNoPart) : -1);
    err = HIViewAdvanceFocusWithOptions(root, 0, kHIViewFocusWithoutWrapping);
    printf("without wrapping %d, stays at %d\n", (int)err, focus_index(F, 3));
    HIViewSetFocus(F[2], kHIViewFocusNoPart, 0);
    focused = (HIViewRef)1;
    HIViewGetFocus(win, &focused, NULL);
    printf("focus removed NULL %d\n", focused == NULL);

    HIViewTrackingAreaRef area = NULL;
    HIViewNewTrackingArea(B, NULL, 42, &area);
    HIViewTrackingAreaID got_id = 0;
    HIViewGetTrackingAreaID(area, &got_id);
    nevents = 0;
    events[0] = 0;
    HIRect bf = CGRectZero;
    HIViewGetFrame(B, &bf);
    short bx = (short)(contentRect.left + bf.origin.x + 10), by = (short)(contentRect.top + bf.origin.y + 10);
    RealMouse across[] = {{kCGEventMouseMoved, bx + 200, by + 150}, {kCGEventMouseMoved, bx, by}, {kCGEventMouseMoved, bx + 200, by + 150}};
    real_mouse(3, across);
    pump_events(0.6);
    printf("tracking area: id %d, events %s, event id %d\n", (int)got_id, events, (int)area_id);
    HIViewDisposeTrackingArea(area);

    SetControlCommandID(A, 'hitA');
    nevents = 0;
    events[0] = 0;
    command = 0;
    HIRect af = CGRectZero;
    HIViewGetFrame(A, &af);
    short ax = (short)(contentRect.left + af.origin.x + 50), ay = (short)(contentRect.top + af.origin.y + 20);
    RealMouse press[] = {{kCGEventMouseMoved, ax, ay}, {kCGEventLeftMouseDown, ax, ay}, {kCGEventLeftMouseUp, ax, ay}};
    real_mouse(3, press);
    pump_events(0.6);
    printf("click: %s, command hitA %d\n", events, command == 'hitA');
    nevents = 0;
    events[0] = 0;
    command = 0;
    part = 0;
    HIViewSimulateClick(A, 1, 0, &part);
    printf("simulated click: %s, command %d, part %d\n", events, command == 'hitA', part);

    HIViewRef I = make_view('I', 200, 200, 100, 60), J = make_view('J', 10, 10, 20, 20);
    HIViewAddSubview(content, I);
    HIViewChangeFeatures(I, kHIViewFeatureAllowsSubviews, 0);
    HIViewAddSubview(I, J);
    HIViewSetVisible(I, true);
    HIViewSetVisible(J, true);
    EventRef down = NULL;
    CreateEvent(NULL, kEventClassMouse, kEventMouseDown, 0, kEventAttributeUserEvent, &down);
    HIPoint at = {(float)(contentRect.left + 215), (float)(contentRect.top + 215)};
    SetEventParameter(down, kEventParamMouseLocation, typeHIPoint, sizeof(at), &at);
    SetEventParameter(down, kEventParamWindowRef, typeWindowRef, sizeof(win), &win);
    HIPoint at_window = {(float)(215 + widths.left), (float)(215 + widths.top)};
    SetEventParameter(down, kEventParamWindowMouseLocation, typeHIPoint, sizeof(at_window), &at_window);
    HIViewRef target = NULL;
    HIViewGetViewForMouseEvent(root, down, &target);
    printf("intercepted by the container %d\n", I && target == I);
    ReleaseEvent(down);

    ControlRef push = NULL;
    Rect r;
    SetRect(&r, 300, 20, 380, 40);
    CreatePushButtonControl(win, &r, CFSTR("Push"), &push);
    HIViewSetText(push, CFSTR("Hello"));
    CFStringRef title = NULL, text = HIViewCopyText(push);
    CopyControlTitleAsCFString(push, &title);
    printf("push button text is its title %d\n",
           title && text && CFEqual(title, CFSTR("Hello")) && CFEqual(text, CFSTR("Hello")));
    if (title) CFRelease(title);
    if (text) CFRelease(text);

    HIViewChangeFeatures(B, kHIViewFeatureIsOpaque, 0);
    HIViewFeatures features = 0;
    HIViewGetFeatures(B, &features);
    HIViewChangeAttributes(B, kHIViewAttributeSendCommandToUserFocus, 0);
    OptionBits attributes = 0;
    HIViewGetAttributes(B, &attributes);
    printf("opaque feature %d, attributes %u\n", (features & kHIViewFeatureIsOpaque) != 0, (unsigned)attributes);
    HIShapeRef shape = NULL;
    HIRect sb = CGRectZero, bb = CGRectZero;
    HIViewGetBounds(B, &bb);
    HIViewCopyShape(B, kHIViewStructureMetaPart, &shape);
    if (shape) HIShapeGetBounds(shape, &sb);
    printf("structure shape is the bounds %d\n", shape && CGRectEqualToRect(sb, bb));
    if (shape) CFRelease(shape);
    shape = NULL;
    printf("content meta-part %d\n", (int)HIViewCopyShape(B, kHIViewContentMetaPart, &shape));
    shape = NULL;
    HIViewCopyShape(B, kHIViewOpaqueMetaPart, &shape);
    if (shape) HIShapeGetBounds(shape, &sb);
    printf("opaque shape of an opaque view, which the system never asks: empty %d\n", shape && HIShapeIsEmpty(shape));
    CGImageRef image = NULL;
    HIRect image_frame = CGRectZero;
    HIViewCreateOffscreenImage(B, 0, &image_frame, &image);
    printf("offscreen image %d %d\n", image ? (int)CGImageGetWidth(image) : 0, image ? (int)CGImageGetHeight(image) : 0);
    CGImageRef transformed = NULL;
    if (image) HICreateTransformedCGImage(image, kHITransformDisabled, &transformed);
    printf("transformed image same size %d\n", transformed && CGImageGetWidth(transformed) == CGImageGetWidth(image));
    printf("compositing %d, event target %d, valid %d\n", HIViewIsCompositingEnabled(B),
           HIViewGetEventTarget(B) == GetControlEventTarget(B), HIViewIsValid(B));
    HIRect optimal = CGRectZero;
    HIViewGetOptimalBounds(B, &optimal, NULL);
    printf("optimal size of a view that does not say %d %d\n", (int)optimal.size.width, (int)optimal.size.height);
    printf("NULL view %d %d %d %d\n", (int)HIViewSetVisible(NULL, true), (int)HIViewGetFrame(NULL, &optimal),
           (int)HIViewAddSubview(content, NULL), (int)HIViewSetFocus(make_view('U', 0, 0, 9, 9), 1, 0));
    HISize min = {0, 0}, max = {0, 0};
    HIViewGetSizeConstraints(B, &min, &max);
    printf("size constraints %d %d %d %d\n", (int)min.width, (int)min.height, (int)max.width, (int)max.height);

    WindowRef plain = ui_window(kDocumentWindowClass, 0, 450, 100, 550, 300, 'P');
    ControlRef classic = NULL;
    SetRect(&r, 10, 10, 90, 30);
    CreatePushButtonControl(plain, &r, CFSTR("Classic"), &classic);
    printf("non-compositing control: compositing %d\n", classic ? HIViewIsCompositingEnabled(classic) : -1);
    HIPoint at_port = {1, 1};
    HIViewGetBounds(classic, &bb);
    HIViewConvertPoint(&at_port, classic, NULL);
    printf("its coordinates are the port's: bounds %d %d, 1 1 in the window %d %d\n", (int)bb.origin.x, (int)bb.origin.y,
           (int)at_port.x, (int)at_port.y - widths.top);
    cc_flush();
    DisposeWindow(plain);
    DisposeWindow(win);
    printf("window disposed: view valid %d\n", HIViewIsValid(B));
    return 0;
}
