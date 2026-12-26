// sdk: 10.6
// HIObject classes and instances, delegates, archiving, the application object, custom window
// definitions, and windows as CF types (docs/specs/carbon-ui.md, "Objects"; docs/specs/
// carbon-windows.md, Phase 4). Expected results come from documentation only:
// - HIObject Reference (overview): the creation sequence (the construct handler "is called directly
//   ... the EventHandlerCallRef passed in will be NULL"; kEventParamHIObjectInstance in as
//   typeHIObjectRef and out as typeVoidPtr; the instance data becomes the refcon of the class's
//   handlers; the initialize event goes to the most derived class, which passes it to its
//   superclass with CallNextEventHandler); destruction when CFRelease drops the count to zero,
//   kEventHIObjectDestruct "in most-derived to least-derived order"; HIObjectCreate returning
//   hiObjectClassIsAbstractErr for a class registered without a construct proc;
//   HIObjectIsOfClass, HIObjectDynamicCast ("NULL if the object is not an instance of the class");
//   "HIObjects are actually Core Foundation CF types ... you can retain/release them".
// - HIObject.h (10.6 SDK): hiObjectClassExistsErr -22080, hiObjectClassHasInstancesErr -22081,
//   hiObjectClassHasSubclassesErr -22082, hiObjectClassIsAbstractErr -22083,
//   hiObjectDelegateAlreadyExistsErr -22090, hiObjectDelegateNotFoundErr -22091; delegates "installed
//   with kHIDelegateBefore will be called before the object receives the event";
//   HIObjectCopyDelegates (kHIDelegateBeforeKey -> CFArray); HIObjectGetEventHandlerObject;
//   HIObjectFromEventTarget; HIObjectSetArchivingIgnored ("By default, HIObjects are marked as
//   ignored for archiving").
// - HIArchive.h and the HIArchive Reference: encode/decode of booleans, numbers, CFTypes and
//   HIObjects (kEventHIObjectEncode, then kEventHIObjectInitialize with kEventParamHIArchive);
//   "HIArchive encodes archives in the binary property list format"; HIArchiveGetTypeID.
// - MacApplication.h: HIApplicationGetCurrent ("This HIObject's EventTargetRef is what will be
//   returned from GetApplicationEventTarget"), kHIApplicationClassID "com.apple.HIApplication".
// - MacWindows.h: CreateCustomWindow with a WindowDefSpec (kWindowDefProcPtr), the kWindowMsg*
//   messages (kWindowMsgInitialize, kWindowMsgCleanUp, kWindowMsgGetRegion with a
//   GetWindowRegionRec, kWindowMsgHitTest returning wInContent/wInDrag), kWindowGlobalPortRgn;
//   RetainWindow's deprecation note ("use CFRetain instead").
// The last lines use CFGetRetainCount on a WindowRef; today that stops the program.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

#define THING CFSTR("com.example.s32.thing")
#define SUBTHING CFSTR("com.example.s32.subthing")

typedef struct {
    HIObjectRef self;
    SInt32 value;
    char tag;
} Instance;

static void *last_instance;

static OSStatus thing_handler(EventHandlerCallRef call, EventRef event, void *data)
{
    UInt32 cls = GetEventClass(event), kind = GetEventKind(event);
    if (cls == kEventClassHIObject && kind == kEventHIObjectConstruct) {
        Instance *inst = calloc(1, sizeof(*inst));
        GetEventParameter(event, kEventParamHIObjectInstance, typeHIObjectRef, NULL, sizeof(inst->self), NULL,
                          &inst->self);
        inst->tag = 'T';
        printf("construct thing: call ref NULL %d, refcon is the construct data %d\n", call == NULL, data == (void *)0x77);
        SetEventParameter(event, kEventParamHIObjectInstance, typeVoidPtr, sizeof(inst), &inst);
        last_instance = inst;
        return noErr;
    }
    Instance *inst = data;
    if (cls == kEventClassHIObject && kind == kEventHIObjectInitialize) {
        OSStatus next = CallNextEventHandler(call, event);
        CFTypeRef archive = NULL;
        if (GetEventParameter(event, kEventParamHIArchive, typeCFTypeRef, NULL, sizeof(archive), NULL, &archive) ==
            noErr) {
            HIArchiveDecodeNumber((HIArchiveRef)archive, CFSTR("value"), kCFNumberSInt32Type, &inst->value);
            printf("initialize thing from an archive: next %d, value %d\n", (int)next, (int)inst->value);
        } else {
            GetEventParameter(event, 'S32v', typeSInt32, NULL, sizeof(inst->value), NULL, &inst->value);
            printf("initialize thing: next %d, value %d\n", (int)next, (int)inst->value);
        }
        return next;
    }
    if (cls == kEventClassHIObject && kind == kEventHIObjectDestruct) {
        printf("destruct thing %d\n", (int)inst->value);
        free(inst);
        return noErr;
    }
    if (cls == kEventClassHIObject && kind == kEventHIObjectEncode) {
        OSStatus next = CallNextEventHandler(call, event);
        HIArchiveRef archive = NULL;
        GetEventParameter(event, kEventParamHIArchive, typeCFTypeRef, NULL, sizeof(archive), NULL, &archive);
        HIArchiveEncodeNumber(archive, CFSTR("value"), kCFNumberSInt32Type, &inst->value);
        printf("encode thing: next %d\n", (int)next);
        return next;
    }
    if (cls == 'S32h') {
        printf("custom on thing %d, handler object is it %d\n", (int)inst->value,
               HIObjectGetEventHandlerObject(call) == inst->self);
        return noErr;
    }
    return eventNotHandledErr;
}

static OSStatus sub_handler(EventHandlerCallRef call, EventRef event, void *data)
{
    UInt32 cls = GetEventClass(event), kind = GetEventKind(event);
    if (cls == kEventClassHIObject && kind == kEventHIObjectConstruct) {
        static char sub_data = 'S';
        printf("construct subthing\n");
        void *p = &sub_data;
        SetEventParameter(event, kEventParamHIObjectInstance, typeVoidPtr, sizeof(p), &p);
        return noErr;
    }
    if (cls == kEventClassHIObject && kind == kEventHIObjectInitialize) {
        printf("initialize subthing\n");
        return CallNextEventHandler(call, event);
    }
    if (cls == kEventClassHIObject && kind == kEventHIObjectDestruct) {
        printf("destruct subthing, refcon is its data %d\n", *(char *)data == 'S');
        return noErr;
    }
    if (cls == 'S32h') {
        printf("custom on subthing\n");
        return CallNextEventHandler(call, event);
    }
    return eventNotHandledErr;
}

static HIObjectRef make(CFStringRef cls, SInt32 value)
{
    EventRef init = NULL;
    CreateEvent(NULL, kEventClassHIObject, kEventHIObjectInitialize, 0, 0, &init);
    SetEventParameter(init, 'S32v', typeSInt32, sizeof(value), &value);
    HIObjectRef obj = NULL;
    OSStatus err = HIObjectCreate(cls, init, &obj);
    ReleaseEvent(init);
    if (err) printf("create failed %d\n", (int)err);
    return obj;
}

static OSStatus send_custom(HIObjectRef obj)
{
    EventRef e = NULL;
    CreateEvent(NULL, 'S32h', 1, 0, 0, &e);
    OSStatus err = SendEventToEventTarget(e, HIObjectGetEventTarget(obj));
    ReleaseEvent(e);
    return err;
}

static int wdef_init, wdef_cleanup;

static long wdef(short variant, WindowRef w, short message, long param)
{
    (void)variant;
    if (message == kWindowMsgInitialize) ++wdef_init;
    if (message == kWindowMsgCleanUp) ++wdef_cleanup;
    if (message == kWindowMsgGetRegion) {
        GetWindowRegionRec *rec = (GetWindowRegionRec *)param;
        Rect r;
        GetWindowBounds(w, kWindowGlobalPortRgn, &r);
        if (rec->regionCode == kWindowStructureRgn) InsetRect(&r, -4, -4);
        if (rec->regionCode != kWindowStructureRgn && rec->regionCode != kWindowContentRgn) return errWindowRegionCodeInvalid;
        RectRgn(rec->winRgn, &r);
        return noErr;
    }
    if (message == kWindowMsgHitTest) {
        Point p = {(short)(param >> 16), (short)(param & 0xFFFF)};
        Rect r;
        GetWindowBounds(w, kWindowGlobalPortRgn, &r);
        if (PtInRect(p, &r)) return wInContent;
        InsetRect(&r, -4, -4);
        return PtInRect(p, &r) ? wInDrag : wNoHit;
    }
    return 0;
}

int main(void)
{
    EventTypeSpec kinds[] = {{kEventClassHIObject, kEventHIObjectConstruct}, {kEventClassHIObject, kEventHIObjectInitialize},
                             {kEventClassHIObject, kEventHIObjectDestruct},  {kEventClassHIObject, kEventHIObjectEncode},
                             {'S32h', 1}};
    HIObjectClassRef thing = NULL, sub = NULL, abstract = NULL;
    printf("register %d\n", (int)HIObjectRegisterSubclass(THING, NULL, 0, NewEventHandlerUPP(thing_handler), 5, kinds,
                                                          (void *)0x77, &thing));
    HIObjectClassRef again = NULL;
    printf("register again %d\n", (int)HIObjectRegisterSubclass(THING, NULL, 0, NewEventHandlerUPP(thing_handler), 5,
                                                                kinds, (void *)0x77, &again));
    HIObjectRef obj = make(THING, 42);
    printf("created %d, is of its class %d, of the view class %d\n", obj != NULL, HIObjectIsOfClass(obj, THING),
           HIObjectIsOfClass(obj, kHIViewClassID));
    ui_cfstring("class id", obj ? HIObjectCopyClassID(obj) : NULL);
    printf("dynamic cast: own class %d, view class NULL %d\n", HIObjectDynamicCast(obj, THING) == last_instance,
           HIObjectDynamicCast(obj, kHIViewClassID) == NULL);
    printf("retain count %ld\n", obj ? (long)CFGetRetainCount(obj) : 0L);
    if (obj) CFRetain(obj);
    printf("retained %ld\n", obj ? (long)CFGetRetainCount(obj) : 0L);
    if (obj) CFRelease(obj);
    EventTargetRef target = obj ? HIObjectGetEventTarget(obj) : NULL;
    printf("target %d, object from target %d\n", target != NULL, target && HIObjectFromEventTarget(target) == obj);
    printf("send custom %d\n", obj ? (int)send_custom(obj) : -1);

    printf("register subclass %d\n", (int)HIObjectRegisterSubclass(SUBTHING, THING, 0, NewEventHandlerUPP(sub_handler), 5,
                                                                   kinds, NULL, &sub));
    HIObjectRef subobj = make(SUBTHING, 7);
    printf("subclass is of both classes %d %d\n", HIObjectIsOfClass(subobj, SUBTHING), HIObjectIsOfClass(subobj, THING));
    if (subobj) send_custom(subobj);
    printf("unregister the base class %d\n", (int)HIObjectUnregisterClass(thing));
    if (subobj) CFRelease(subobj);
    printf("unregister the subclass %d\n", (int)HIObjectUnregisterClass(sub));
    printf("unregister the base class with an instance %d\n", (int)HIObjectUnregisterClass(thing));
    printf("register abstract %d\n", (int)HIObjectRegisterSubclass(CFSTR("com.example.s32.abstract"), NULL, 0, NULL, 0,
                                                                   NULL, NULL, &abstract));
    HIObjectRef none = (HIObjectRef)1;
    OSStatus made = HIObjectCreate(CFSTR("com.example.s32.abstract"), NULL, &none);
    printf("create abstract %d, object NULL %d\n", (int)made, none == NULL);

    HIObjectRef delegate = make(THING, 5);
    int added = obj ? (int)HIObjectAddDelegate(obj, delegate, kHIDelegateBefore) : -1;
    printf("add delegate %d, again %d\n", added, obj ? (int)HIObjectAddDelegate(obj, delegate, kHIDelegateBefore) : -1);
    CFDictionaryRef delegates = NULL;
    if (obj) HIObjectCopyDelegates(obj, &delegates);
    CFArrayRef before = delegates ? CFDictionaryGetValue(delegates, kHIDelegateBeforeKey) : NULL;
    printf("delegates before %ld\n", before ? (long)CFArrayGetCount(before) : 0L);
    if (obj) send_custom(obj);
    int removed = obj ? (int)HIObjectRemoveDelegate(obj, delegate, kHIDelegateBefore) : -1;
    printf("remove delegate %d, again %d\n", removed, obj ? (int)HIObjectRemoveDelegate(obj, delegate, kHIDelegateBefore) : -1);
    if (obj) send_custom(obj);

    printf("archiving ignored by default %d\n", obj ? HIObjectIsArchivingIgnored(obj) : -1);
    if (obj) HIObjectSetArchivingIgnored(obj, false);
    HIArchiveRef enc = NULL;
    printf("create encoder %d\n", (int)HIArchiveCreateForEncoding(&enc));
    SInt32 number = 1234;
    HIArchiveEncodeBoolean(enc, CFSTR("flag"), true);
    HIArchiveEncodeNumber(enc, CFSTR("number"), kCFNumberSInt32Type, &number);
    HIArchiveEncodeCFType(enc, CFSTR("text"), CFSTR("hello"));
    if (obj) HIArchiveEncodeCFType(enc, CFSTR("object"), obj);
    CFDataRef data = NULL;
    HIArchiveCopyEncodedData(enc, &data);
    const UInt8 *bytes = data ? CFDataGetBytePtr(data) : NULL;
    printf("binary property list %d, encoder type %d\n", bytes && CFDataGetLength(data) > 8 && !memcmp(bytes, "bplist", 6),
           enc && CFGetTypeID(enc) == HIArchiveGetTypeID());
    HIArchiveRef dec = NULL;
    printf("create decoder %d\n", data ? (int)HIArchiveCreateForDecoding(data, 0, &dec) : -1);
    Boolean flag = false;
    SInt32 back = 0;
    CFTypeRef text = NULL, copy = NULL;
    HIArchiveDecodeBoolean(dec, CFSTR("flag"), &flag);
    HIArchiveDecodeNumber(dec, CFSTR("number"), kCFNumberSInt32Type, &back);
    HIArchiveCopyDecodedCFType(dec, CFSTR("text"), &text);
    printf("decoded %d %d\n", flag, (int)back);
    ui_cfstring("decoded text", text);
    HIArchiveCopyDecodedCFType(dec, CFSTR("object"), &copy);
    printf("decoded object is a new thing %d\n", copy && copy != obj && HIObjectIsOfClass((HIObjectRef)copy, THING));

    if (obj) CFRelease(obj);
    printf("the encoder keeps what it encoded\n");
    if (enc) CFRelease(enc);

    HIObjectRef app = HIApplicationGetCurrent();
    printf("application object target %d\n", app && HIObjectGetEventTarget(app) == GetApplicationEventTarget());
    ui_cfstring("application class", app ? HIObjectCopyClassID(app) : NULL);

    WindowDefSpec spec;
    spec.defType = kWindowDefProcPtr;
    spec.u.defProc = NewWindowDefUPP(wdef);
    Rect bounds;
    SetRect(&bounds, 100, 100, 300, 200);
    WindowRef custom = NULL;
    OSStatus err = CreateCustomWindow(&spec, kDocumentWindowClass, 0, &bounds, &custom);
    printf("custom window %d, initialized %d\n", (int)err, wdef_init);
    Rect structure;
    GetWindowBounds(custom, kWindowStructureRgn, &structure);
    ui_rect("custom structure", &structure);
    ShowWindow(custom);
    Point in_content = {150, 150}, in_frame = {98, 150};
    WindowRef found = NULL;
    printf("custom hit test: content %d", FindWindow(in_content, &found));
    found = NULL;
    WindowPartCode frame_part = FindWindow(in_frame, &found);
    printf(", frame %d, window %d\n", frame_part, found == custom && custom != NULL);
    DisposeWindow(custom);
    printf("custom window cleaned up %d\n", wdef_cleanup);

    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 200, 200, 'W');
    fflush(stdout);
    printf("window target is its object target %d\n", HIObjectGetEventTarget((HIObjectRef)w) == GetWindowEventTarget(w));
    printf("window retain counts %ld %u\n", (long)CFGetRetainCount(w), (unsigned)GetWindowRetainCount(w));
    CFRetain(w);
    printf("window retained %ld\n", (long)CFGetRetainCount(w));
    CFRelease(w);
    CFRelease(w);
    printf("window released %d\n", IsValidWindowPtr(w));
    return 0;
}
