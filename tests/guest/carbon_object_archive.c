// sdk: 10.6
// The custom data of an object kept in an archive, what the accessibility calls say, and mouse tracking that ends at once

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static void show(const char *what, OSStatus e, CFTypeRef value)
{
    char text[200] = "-";
    if (value && CFGetTypeID(value) == CFStringGetTypeID()) CFStringGetCString(value, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s %d %s\n", what, (int)e, text);
}

static void described(const char *what, CFStringRef s)
{
    char text[200] = "nothing";
    if (s) CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s: %s\n", what, text);
}

int main(void)
{
    HIViewRef view = NULL;
    HIRect frame = {{10, 10}, {50, 20}};
    HIObjectCreate(kHIUserPaneClassID, NULL, (HIObjectRef *)&view);
    HIViewSetFrame(view, &frame);
    CFDictionaryRef got = (CFDictionaryRef)1;
    OSStatus e = HIObjectCopyCustomArchiveData((HIObjectRef)view, &got);
    printf("no data yet %d nothing %d\n", (int)e, got == NULL);
    const void *k[] = {CFSTR("name")}, *v[] = {CFSTR("value")}, *v2[] = {CFSTR("changed")};
    CFDictionaryRef data = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef data2 = CFDictionaryCreate(NULL, k, v2, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("set %d", (int)HIObjectSetCustomArchiveData((HIObjectRef)view, data));
    got = NULL;
    e = HIObjectCopyCustomArchiveData((HIObjectRef)view, &got);
    show(" get", e, got ? CFDictionaryGetValue(got, CFSTR("name")) : NULL);
    printf("the same object %d\n", got == data);
    printf("set again %d", (int)HIObjectSetCustomArchiveData((HIObjectRef)view, data2));
    e = HIObjectCopyCustomArchiveData((HIObjectRef)view, &got);
    show(" get", e, got ? CFDictionaryGetValue(got, CFSTR("name")) : NULL);
    printf("archive ignored %d", HIObjectIsArchivingIgnored((HIObjectRef)view));

    CFDataRef archive = NULL;
    HIArchiveRef writer = NULL, reader = NULL;
    printf(" make %d", (int)HIArchiveCreateForEncoding(&writer));
    printf(" encode %d", (int)HIArchiveEncodeCFType(writer, CFSTR("view"), view));
    printf(" finish %d %d\n", (int)HIArchiveCopyEncodedData(writer, &archive), archive != NULL);
    if (archive) {
        HIViewRef back = NULL;
        printf("open %d", (int)HIArchiveCreateForDecoding(archive, 0, &reader));
        printf(" decode %d", (int)HIArchiveCopyDecodedCFType(reader, CFSTR("view"), (CFTypeRef *)&back));
        printf(" made %d\n", back != NULL);
        got = NULL;
        e = back ? HIObjectCopyCustomArchiveData((HIObjectRef)back, &got) : -1;
        show("data from the archive", e, got ? CFDictionaryGetValue(got, CFSTR("name")) : NULL);
    }
    got = (CFDictionaryRef)1;
    printf("remove %d", (int)HIObjectSetCustomArchiveData((HIObjectRef)view, NULL));
    e = HIObjectCopyCustomArchiveData((HIObjectRef)view, &got);
    printf(" get %d nothing %d\n", (int)e, got == NULL);
    printf("no object %d %d\n", (int)HIObjectSetCustomArchiveData(NULL, data), (int)HIObjectCopyCustomArchiveData(NULL, &got));

    described("button", HICopyAccessibilityRoleDescription(kAXButtonRole, NULL));
    described("close button", HICopyAccessibilityRoleDescription(kAXButtonRole, kAXCloseButtonSubrole));
    described("window", HICopyAccessibilityRoleDescription(kAXWindowRole, kAXStandardWindowSubrole));
    described("dialog", HICopyAccessibilityRoleDescription(kAXWindowRole, kAXDialogSubrole));
    described("check box", HICopyAccessibilityRoleDescription(kAXCheckBoxRole, NULL));
    described("unknown role", HICopyAccessibilityRoleDescription(CFSTR("What"), NULL));
    described("press", HICopyAccessibilityActionDescription(kAXPressAction));
    described("show menu", HICopyAccessibilityActionDescription(kAXShowMenuAction));
    described("increment", HICopyAccessibilityActionDescription(kAXIncrementAction));
    described("unknown action", HICopyAccessibilityActionDescription(CFSTR("What")));

    AXUIElementRef parent = AXUIElementCreateWithHIObjectAndIdentifier((HIObjectRef)view, 0);
    printf("containment %d", (int)HIObjectOverrideAccessibilityContainment((HIObjectRef)view, parent, parent, parent));
    printf(" removed %d", (int)HIObjectOverrideAccessibilityContainment((HIObjectRef)view, NULL, NULL, NULL));
    printf(" no object %d\n", (int)HIObjectOverrideAccessibilityContainment(NULL, NULL, NULL, NULL));
    printf("attribute %d", (int)HIObjectSetAuxiliaryAccessibilityAttribute((HIObjectRef)view, 0, kAXDescriptionAttribute, CFSTR("text")));
    printf(" removed %d", (int)HIObjectSetAuxiliaryAccessibilityAttribute((HIObjectRef)view, 0, kAXDescriptionAttribute, NULL));
    printf(" no object %d\n", (int)HIObjectSetAuxiliaryAccessibilityAttribute(NULL, 0, kAXDescriptionAttribute, CFSTR("text")));
    AXNotificationHIObjectNotify(kAXValueChangedNotification, (HIObjectRef)view, 0);

    HIObjectRef made = (HIObjectRef)1;
    e = HIObjectCreateFromBundle(CFBundleGetMainBundle(), &made);
    printf("from a bundle %d nothing %d\n", (int)e, made == NULL);
    static const OSType selectors[] = {kMouseParamsSticky, kMouseParamsDragInitiation, 'what'};
    for (int i = 0; i < 3; ++i) {
        EventTime time = 9;
        HISize distance = {9, 9};
        e = HIMouseTrackingGetParameters(selectors[i], &time, &distance);
        printf("mouse parameters %d: %d %.3f %.1f %.1f\n", i, (int)e, time, distance.width, distance.height);
    }

    WindowRef window = NULL;
    Rect r = {100, 100, 300, 400};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute, &r, &window);
    HIViewRef content = NULL;
    HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &content);
    HIViewAddSubview(content, view);
    HIPoint where = {-1, -1};
    UInt32 modifiers = 99;
    EventRef event = (EventRef)1;
    MouseTrackingResult result = 99;
    e = HIViewTrackMouseLocation(view, 0, 0.01, 0, NULL, &where, &modifiers, &event, &result);
    printf("track location %d result %d event %d\n", (int)e, result, event != NULL);
    result = 99;
    e = HIViewTrackMouseLocation(NULL, 0, 0.01, 0, NULL, &where, &modifiers, &event, &result);
    printf("no view %d\n", (int)e);
    CGRect area = CGRectMake(0, 0, 10, 10);
    HIShapeRef shape = HIShapeCreateWithRect(&area);
    Boolean was = true;
    result = 99;
    e = HIViewTrackMouseShape(view, shape, &was, 0, 0.01, 0, NULL, &modifiers, &event, &result);
    printf("track shape %d result %d in %d\n", (int)e, result, was);
    HIPoint mouse;
    HIGetMousePosition(kHICoordSpaceView, view, &mouse);
    area = CGRectMake(mouse.x - 5, mouse.y - 5, 10, 10);
    was = false;
    result = 99;
    e = HIViewTrackMouseShape(view, HIShapeCreateWithRect(&area), &was, 0, 0.01, 0, NULL, &modifiers, &event, &result);
    printf("track shape at the mouse %d result %d in %d\n", (int)e, result, was);
    RgnHandle region = NewRgn();
    Point at;
    GetGlobalMouse(&at);
    SetRectRgn(region, at.h - 5, at.v - 5, at.h + 5, at.v + 5);
    was = false;
    result = 99;
    e = TrackMouseRegion((GrafPtr)-1, region, &was, &result);
    printf("track region at the mouse %d result %d in %d\n", (int)e, result, was);
    OffsetRgn(region, 40, 40);
    e = TrackMouseRegion((GrafPtr)-1, region, &was, &result);
    printf("track region elsewhere %d result %d in %d\n", (int)e, result, was);
    was = true;
    result = 99;
    e = HIViewTrackMouseShape(view, NULL, &was, 0, 0.01, 0, NULL, &modifiers, &event, &result);
    printf("no shape %d no view %d\n", (int)e, (int)HIViewTrackMouseShape(NULL, shape, &was, 0, 0.01, 0, NULL, &modifiers, &event, &result));
    return 0;
}
