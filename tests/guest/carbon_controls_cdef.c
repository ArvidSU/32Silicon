// sdk: 10.6
// Control definitions: CDEFs, registered CDEF resource IDs, event-based definition classes and user
// panes, and drawing through them (docs/specs/carbon-controls.md, "Control definitions", "Drawing",
// Phase 1). Expected results come from documentation:
// - Controls.h: the messages (drawCntl 0, testCntl 1, initCntl 3, dispCntl 4, posCntl 5, thumbCntl
//   6, autoTrack 8, kControlMsgCalcBestRect 14, kControlMsgHandleTracking 15, kControlMsgFocus 16,
//   kControlMsgKeyDown 17, kControlMsgGetFeatures 19, kControlMsgSetData 20, kControlMsgGetData 21,
//   kControlMsgActivate 22, kControlMsgTestNewMsgSupport 27, kControlMsgGetRegion 31) and their
//   records; RegisterControlDefinition ("If you want to unregister a ControlDefSpec … pass NULL")
//   and the conversion proc; CreateCustomControl with kControlDefProcPtr and
//   kControlDefObjectClass; SendControlMessage; GetBestControlRect; HandleControlKey ("Sends
//   WorldScript-encoded keyboard input to a control using kControlMsgKeyDown").
// - Control Manager Reference, "ControlDefProcPtr": drawCntl's part in the low word (0 for the whole
//   control); testCntl's point "vertical coordinate … in the high-order word"; the definition returns
//   kControlSupportsNewMessages to kControlMsgTestNewMsgSupport and its features to
//   kControlMsgGetFeatures; thumbCntl's limitRect.topLeft holds the start point; posCntl's offset;
//   autoTrack when the action is (ControlActionUPP)-1 and the control's action is -1;
//   kControlMsgCalcBestRect returns the baseline; kControlMsgActivate's param 1 or 0;
//   kControlMsgFocus returns the focused part; Draw1Control and DrawControls draw.
// - CarbonEvents.h: kEventControlInitialize (kEventParamInitCollection), kEventControlDraw
//   (kEventParamGrafPort; kEventParamCGContextRef "only when the owning window uses compositing
//   mode"), kEventControlHitTest, kEventControlHit, kEventControlArbitraryMessage.
// - HIContainerViews.h: user panes refuse embedding without kControlSupportsEmbedding
//   (errControlIsNotEmbedder -30590); the user pane proc tags.
// - Inside Macintosh ch. 5: procID = 16 x resource ID + variation code; NewControl returns NIL when
//   the definition is missing.
// - Decisions in docs/specs/carbon-controls.md: the creation messages' order (initCntl, then the
//   new-message test, then the features); app handlers on a CDEF control run before the CDEF;
//   GetBestControlRect keeps the top-left.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"

static int messages[64], nmessages;
static SInt32 params[64];
static SInt16 init_variant = -1;
static int init_param_nonzero;
static SInt32 stored = 0;
static UInt32 features = kControlSupportsDataAccess | kControlWantsActivate | kControlSupportsFocus |
                         kControlSupportsGetRegion | kControlSupportsCalcBestRect;
static ControlTrackingRec tracking;
static Point thumb_start;
static SInt32 position_offset;
static int focus_part;
static SInt16 key_char;

static int sent(int message)
{
    for (int k = 0; k < nmessages; ++k)
        if (messages[k] == message) return 1;
    return 0;
}

static SInt32 last_param(int message)
{
    for (int k = nmessages - 1; k >= 0; --k)
        if (messages[k] == message) return params[k];
    return -999;
}

/* The parameter holds the Point as it is in memory, so its halves depend on the processor. */
static Point message_point(SInt32 param)
{
    Point p;
    memcpy(&p, &param, sizeof(p));
    return p;
}

static pascal SInt32 cdef(SInt16 varCode, ControlRef c, ControlDefProcMessage message, SInt32 param)
{
    if (nmessages < 64) {
        messages[nmessages] = message;
        params[nmessages++] = param;
    }
    Rect bounds = {0, 0, 0, 0};
    GetControlBounds(c, &bounds);
    switch (message) {
    case initCntl:
        init_variant = varCode;
        init_param_nonzero = param != 0;
        return 0;
    case kControlMsgTestNewMsgSupport: return kControlSupportsNewMessages;
    case kControlMsgGetFeatures: return (SInt32)features;
    case testCntl: {
        Point p = message_point(param);
        return PtInRect(p, &bounds) ? (p.h < (bounds.left + bounds.right) / 2 ? 7 : kControlIndicatorPart) : 0;
    }
    case kControlMsgGetRegion: {
        ControlGetRegionRec *rec = (ControlGetRegionRec *)param;
        if (rec->part != kControlStructureMetaPart) return errInvalidPartCode;
        RectRgn(rec->region, &bounds);
        return noErr;
    }
    case kControlMsgSetData: {
        ControlDataAccessRec *rec = (ControlDataAccessRec *)param;
        if (rec->tag != 'S32d' || rec->size != 4) return errDataNotSupported;
        stored = *(SInt32 *)rec->dataPtr;
        return noErr;
    }
    case kControlMsgGetData: {
        ControlDataAccessRec *rec = (ControlDataAccessRec *)param;
        if (rec->tag != 'S32d') return errDataNotSupported;
        if (rec->dataPtr) *(SInt32 *)rec->dataPtr = stored;
        rec->size = 4;
        return noErr;
    }
    case kControlMsgFocus:
        focus_part = (SInt16)param;
        return param == kControlFocusNoPart ? kControlFocusNoPart : 1;
    case kControlMsgKeyDown: key_char = ((ControlKeyDownRec *)param)->charCode; return 0;
    case kControlMsgCalcBestRect: {
        ControlCalcSizeRec *rec = (ControlCalcSizeRec *)param;
        rec->height = 30;
        rec->width = 120;
        rec->baseLine = -5;
        return -5;
    }
    case kControlMsgHandleTracking: tracking = *(ControlTrackingRec *)param; return 7;
    case thumbCntl: {
        IndicatorDragConstraint *rec = (IndicatorDragConstraint *)param;
        thumb_start.v = rec->limitRect.top;
        thumb_start.h = rec->limitRect.left;
        rec->limitRect = bounds;
        rec->slopRect = bounds;
        InsetRect(&rec->slopRect, -100, -100);
        rec->axis = hAxisOnly;
        return 0;
    }
    case posCntl: position_offset = param; return 0;
    case 100: return param;
    }
    return 0;
}

static int conversion_calls;
static SInt16 conv_value, conv_min, conv_max, conv_proc;
static SRefCon conv_refcon;
static char conv_title[32];

static pascal OSStatus conversion(const Rect *bounds, SInt16 value, Boolean visible, SInt16 max, SInt16 min,
                                  SInt16 procID, SRefCon refCon, ConstStr255Param title, Collection collection)
{
    (void)bounds;
    (void)visible;
    (void)collection;
    ++conversion_calls;
    conv_value = value;
    conv_min = min;
    conv_max = max;
    conv_proc = procID;
    conv_refcon = refCon;
    memcpy(conv_title, title + 1, title[0] < 31 ? title[0] : 31);
    conv_title[title[0] < 31 ? title[0] : 31] = 0;
    return noErr;
}

static int handler_draws, handler_takes_draw;

static OSStatus front_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)event;
    (void)user;
    ++handler_draws;
    return handler_takes_draw ? noErr : eventNotHandledErr;
}

static int class_initialized, class_draw_port_ok, class_draw_no_context, class_draws;
static WindowRef win;

static OSStatus class_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    switch (GetEventKind(event)) {
    case kEventControlInitialize: {
        Collection init = NULL;
        class_initialized =
            GetEventParameter(event, kEventParamInitCollection, typeCollection, NULL, sizeof(init), NULL, &init) == noErr;
        return noErr;
    }
    case kEventControlDraw: {
        CGrafPtr port = NULL;
        CGContextRef context = NULL;
        GetEventParameter(event, kEventParamGrafPort, typeGrafPtr, NULL, sizeof(port), NULL, &port);
        class_draw_port_ok = port == GetWindowPort(win);
        class_draw_no_context = GetEventParameter(event, kEventParamCGContextRef, typeCGContextRef, NULL,
                                                  sizeof(context), NULL, &context) != noErr;
        ++class_draws;
        return noErr;
    }
    case kEventControlHitTest: {
        ControlPartCode part = 9;
        SetEventParameter(event, kEventParamControlPart, typeControlPartCode, sizeof(part), &part);
        return noErr;
    }
    }
    return eventNotHandledErr;
}

static int pane_draws, pane_hit_tests;
static pascal void pane_draw(ControlRef c, ControlPartCode part)
{
    (void)c;
    (void)part;
    ++pane_draws;
}
static pascal ControlPartCode pane_hit(ControlRef c, Point where)
{
    (void)c;
    (void)where;
    ++pane_hit_tests;
    return 3;
}

static int hit_part;
static OSStatus hit_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    ControlPartCode part = 0;
    GetEventParameter(event, kEventParamControlPart, typeControlPartCode, NULL, sizeof(part), NULL, &part);
    hit_part = part;
    return eventNotHandledErr;
}

static ControlPartCode drag(ControlRef c, Point from, Point to, ControlActionUPP proc)
{
    Point a = cc_global(win, from), b = cc_global(win, to);
    ui_press(a.h, a.v);
    ui_step(kEventMouseDragged, b.h, b.v);
    ui_step(kEventMouseUp, b.h, b.v);
    nmessages = 0;
    ui_run();
    ControlPartCode part = TrackControl(c, from, proc);
    ui_end();
    return part;
}

int main(void)
{
    win = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 500, 'W');
    SetPortWindowPort(win);
    ControlDefSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.defType = kControlDefProcPtr;
    spec.u.defProc = NewControlDefUPP(cdef);
    Rect r;
    SetRect(&r, 20, 20, 120, 60);
    ControlRef c = NULL;
    OSStatus err = CreateCustomControl(win, &r, &spec, NULL, &c);
    printf("custom control %d, valid %d\n", (int)err, IsValidControlHandle(c));
    printf("creation: init %d, then new-message test %d, then features %d\n", nmessages > 0 && messages[0] == initCntl,
           nmessages > 1 && messages[1] == kControlMsgTestNewMsgSupport,
           nmessages > 2 && messages[2] == kControlMsgGetFeatures);
    printf("drawn while the window is hidden %d\n", sent(drawCntl));
    UInt32 got_features = 0;
    GetControlFeatures(c, &got_features);
    printf("features from the definition %d\n", (got_features & features) == features);

    ShowWindow(win);
    ui_ready();
    nmessages = 0;
    Draw1Control(c);
    printf("draw message %d param %d\n", sent(drawCntl), (int)(last_param(drawCntl) & 0xFFFF));
    nmessages = 0;
    DrawControls(win);
    printf("draw controls reaches the definition %d\n", sent(drawCntl));
    nmessages = 0;
    Point p = {40, 30};
    ControlPartCode part = TestControl(c, p);
    Point tp = message_point(last_param(testCntl));
    printf("test message point matches %d, result %d\n", tp.v == 40 && tp.h == 30, part);
    RgnHandle rgn = NewRgn();
    nmessages = 0;
    GetControlRegion(c, kControlStructureMetaPart, rgn);
    Rect box;
    GetRegionBounds(rgn, &box);
    printf("region from the definition %d, bounds %d\n", sent(kControlMsgGetRegion), EqualRect(&box, &r));
    SInt32 value = 77, back = 0;
    nmessages = 0;
    err = SetControlData(c, 0, 'S32d', 4, &value);
    GetControlData(c, 0, 'S32d', 4, &back, NULL);
    printf("set data message %d %d, get data %d\n", sent(kControlMsgSetData), (int)err, (int)back);
    printf("unsupported tag through the definition %d\n", (int)SetControlData(c, 0, 'nope', 4, &value));
    nmessages = 0;
    DeactivateControl(c);
    ActivateControl(c);
    int first = -1, second = -1;
    for (int k = 0; k < nmessages; ++k)
        if (messages[k] == kControlMsgActivate) {
            if (first < 0) first = (int)params[k];
            else if (second < 0) second = (int)params[k];
        }
    printf("activate messages %d %d\n", first, second);
    ControlRef focused = NULL;
    HIViewPartCode focused_part = 0;
    err = SetKeyboardFocus(win, c, kControlFocusNextPart);
    GetKeyboardFocus(win, &focused);
    HIViewGetFocusPart(c, &focused_part);
    printf("focus message %d, focused %d, part %d\n", focus_part, focused == c, focused_part);
    ClearKeyboardFocus(win);
    focused = (ControlRef)1;
    GetKeyboardFocus(win, &focused);
    printf("cleared: message %d, focus NULL %d\n", focus_part, focused == NULL);
    HandleControlKey(c, 0, 'a', 0);
    printf("key down message char %c\n", key_char ? key_char : '-');
    Rect best = {0, 0, 0, 0};
    SInt16 baseline = 0;
    GetBestControlRect(c, &best, &baseline);
    printf("best rect height %d width %d at the control %d, baseline %d\n", best.bottom - best.top, best.right - best.left,
           best.top == r.top && best.left == r.left, baseline);
    printf("arbitrary message result %d\n", (int)SendControlMessage(c, 100, (void *)4660));

    EventTypeSpec draw_kind = {kEventClassControl, kEventControlDraw};
    InstallEventHandler(GetControlEventTarget(c), NewEventHandlerUPP(front_handler), 1, &draw_kind, NULL, NULL);
    handler_takes_draw = 1;
    nmessages = 0;
    Draw1Control(c);
    printf("handler in front of the definition: handler %d, definition draws %d\n", handler_draws, sent(drawCntl));
    handler_takes_draw = 0;
    nmessages = 0;
    Draw1Control(c);
    printf("handler passes it on: definition draws %d\n", sent(drawCntl));

    EventTypeSpec hit_kind = {kEventClassControl, kEventControlHit};
    features |= kControlHandlesTracking;
    ControlRef tracker = NULL;
    SetRect(&r, 20, 80, 120, 120);
    CreateCustomControl(win, &r, &spec, NULL, &tracker);
    InstallEventHandler(GetControlEventTarget(tracker), NewEventHandlerUPP(hit_handler), 1, &hit_kind, NULL, NULL);
    Point start = {100, 30};
    part = HandleControlClick(tracker, start, cmdKey, NULL);
    printf("custom tracking: start matches %d, modifiers %d, result %d, hit %d\n",
           tracking.startPt.v == 100 && tracking.startPt.h == 30, tracking.modifiers == cmdKey, part, hit_part);
    features &= ~(UInt32)kControlHandlesTracking;

    ControlRef slider = NULL;
    SetRect(&r, 150, 20, 350, 60);
    CreateCustomControl(win, &r, &spec, NULL, &slider);
    Point thumb = {40, 300};
    Point moved = {40, 310};
    part = drag(slider, thumb, moved, NULL);
    Point offset = message_point(position_offset);
    printf("indicator: thumb message start matches %d, offset %d %d, part %d\n",
           sent(thumbCntl) && thumb_start.v == 40 && thumb_start.h == 300, offset.v,
           offset.h, part);
    SetControlAction(slider, (ControlActionUPP)-1);
    Point left = {40, 160};
    Point left_too = {40, 162};
    drag(slider, left, left_too, (ControlActionUPP)-1);
    int autos = 0;
    for (int k = 0; k < nmessages; ++k)
        if (messages[k] == autoTrack && (params[k] & 0xFFFF) == 7) ++autos;
    printf("auto track messages with part 7: %d\n", autos > 0);
    nmessages = 0;
    DisposeControl(slider);
    printf("dispose message %d\n", sent(dispCntl));

    printf("register CDEF 300 %d\n", (int)RegisterControlDefinition(300, &spec, NewControlCNTLToCollectionUPP(conversion)));
    SetRect(&r, 20, 130, 120, 160);
    init_variant = -1;
    ControlRef registered = NewControl(win, &r, cc_pstr("Custom"), false, 3, 1, 9, 300 * 16 + 2, 0x55);
    printf("registered: control %d, conversion calls %d, value %d min %d max %d procID %d refcon %ld title %s\n",
           registered != NULL, conversion_calls, conv_value, conv_min, conv_max, conv_proc, (long)conv_refcon, conv_title);
    printf("variant %d, init got a collection %d, GetControlVariant %d\n", init_variant, init_param_nonzero,
           registered ? GetControlVariant(registered) : -1);
    RegisterControlDefinition(300, NULL, NULL);
    printf("unregistered gives NULL %d\n", NewControl(win, &r, cc_pstr("Gone"), false, 0, 0, 1, 300 * 16, 0) == NULL);

    EventTypeSpec class_kinds[] = {{kEventClassControl, kEventControlInitialize},
                                   {kEventClassControl, kEventControlDraw},
                                   {kEventClassControl, kEventControlHitTest}};
    ToolboxObjectClassRef object_class = NULL;
    err = RegisterToolboxObjectClass(CFSTR("com.example.s32.controlclass"), NULL, 3, class_kinds,
                                     NewEventHandlerUPP(class_handler), NULL, &object_class);
    ControlDefSpec object_spec;
    memset(&object_spec, 0, sizeof(object_spec));
    object_spec.defType = kControlDefObjectClass;
    object_spec.u.classRef = object_class;
    ControlRef object = NULL;
    SetRect(&r, 150, 80, 250, 120);
    OSStatus created = CreateCustomControl(win, &r, &object_spec, NULL, &object);
    Draw1Control(object);
    Point inside = {100, 200};
    printf("object class: registered %d, created %d, initialize %d, draws %d, port is the window port %d, no context %d, "
           "hit test %d\n",
           (int)err, (int)created, class_initialized, class_draws > 0, class_draw_port_ok, class_draw_no_context,
           TestControl(object, inside));

    ControlRef pane = NULL;
    SetRect(&r, 260, 80, 360, 120);
    CreateUserPaneControl(win, &r, 0, &pane);
    ControlUserPaneDrawUPP draw_proc = NewControlUserPaneDrawUPP(pane_draw);
    ControlUserPaneHitTestUPP hit_proc = NewControlUserPaneHitTestUPP(pane_hit);
    SetControlData(pane, 0, kControlUserPaneDrawProcTag, sizeof(draw_proc), &draw_proc);
    SetControlData(pane, 0, kControlUserPaneHitTestProcTag, sizeof(hit_proc), &hit_proc);
    Draw1Control(pane);
    Point in_pane = {100, 300};
    part = TestControl(pane, in_pane);
    cc_kind("user pane", pane);
    printf("user pane: draw proc %d, hit test proc %d, part %d, embed into it %d\n", pane_draws > 0, pane_hit_tests > 0,
           part, (int)EmbedControl(object, pane));
    cc_flush();
    DisposeWindow(win);
    return 0;
}
