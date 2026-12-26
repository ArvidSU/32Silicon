// sdk: 10.6
// Drag Manager objects without a mouse: pasteboards, images, positions, drop locations, highlights and handlers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include "qd_check.h"

static OSErr receive(WindowRef window, void *refcon, DragRef drag) { return noErr; }
static OSErr track(DragTrackingMessage message, WindowRef window, void *refcon, DragRef drag) { return noErr; }
static OSErr draw(DragRegionMessage message, RgnHandle a, Point b, RgnHandle c, Point d, void *refcon, DragRef drag) { return noErr; }
static OSErr input(Point *mouse, SInt16 *modifiers, void *refcon, DragRef drag) { return noErr; }

static void desc(const char *what, OSErr err, AEDesc *d)
{
    char type[5] = "";
    for (int i = 0; i < 4; ++i) type[i] = (char)(d->descriptorType >> (24 - 8 * i));
    printf("%s: %d %s", what, err, type);
    if (d->descriptorType == typeUTF8Text) printf(" size %d", (int)AEGetDescDataSize(d));
    printf(" empty %d\n", AEGetDescDataSize(d) == 0);
}

int main(void)
{
    PasteboardRef board = NULL, back = NULL;
    DragRef drag = NULL, plain = NULL;
    PasteboardCreate(kPasteboardUniqueName, &board);
    PasteboardClear(board);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"abc", 3);
    PasteboardPutItemFlavor(board, (PasteboardItemID)5, CFSTR("com.apple.traditional-mac-plain-text"), data, 0);
    printf("new %d", (int)NewDragWithPasteboard(board, &drag));
    printf(" pasteboard %d same %d\n", (int)GetDragPasteboard(drag, &back), back == board);
    UInt16 count = 9;
    DragItemRef item = 0;
    printf("items %d", CountDragItems(drag, &count));
    printf(" %d ref %d", count, GetDragItemReferenceNumber(drag, 1, &item));
    printf(" %d\n", (int)item);
    FlavorType type = 0;
    printf("flavors %d", CountDragItemFlavors(drag, item, &count));
    printf(" %d type %d", count, GetFlavorType(drag, item, 1, &type));
    printf(" text %d\n", type == 'TEXT');
    char text[8] = "";
    Size size = sizeof(text);
    printf("data %d", GetFlavorData(drag, item, 'TEXT', text, &size, 0));
    printf(" %d %s\n", (int)size, text);
    printf("no pasteboard %d", (int)NewDragWithPasteboard(NULL, &plain));
    printf(" no output %d\n", (int)NewDragWithPasteboard(board, NULL));

    Point where = {7, 9}, pin = {7, 9}, start = {5, 5};
    printf("mouse %d", GetDragMouse(drag, &where, &pin));
    printf(" %d,%d %d,%d\n", where.v, where.h, pin.v, pin.h);
    Point set = {33, 44};
    printf("set mouse %d", SetDragMouse(drag, set));
    GetDragMouse(drag, &where, &pin);
    printf(" pinned %d,%d\n", pin.v, pin.h);
    printf("origin %d", GetDragOrigin(drag, &start));
    printf(" %d,%d\n", start.v, start.h);
    SInt16 now = 9, down = 9, up = 9;
    printf("modifiers %d", GetDragModifiers(drag, &now, &down, &up));
    printf(" %d %d %d\n", now, down, up);
    DragBehaviors behaviours = 99;
    printf("behaviours %d", (int)GetDragAllowableActions(drag, &behaviours));
    printf(" %x change %d", (unsigned)behaviours, ChangeDragBehaviors(drag, kDragBehaviorZoomBackAnimation, kDragBehaviorNone));
    printf(" clear %d\n", ChangeDragBehaviors(drag, kDragBehaviorNone, kDragBehaviorZoomBackAnimation));
    DragAttributes attributes = 99;
    printf("attributes %d", GetDragAttributes(drag, &attributes));
    printf(" %x\n", (unsigned)attributes);

    GWorldPtr world = qd_world(24, 24, 32);
    RgnHandle region = NewRgn(), frame = NewRgn();
    SetRectRgn(region, 0, 0, 24, 24);
    Point offset = {-4, -4};
    printf("image %d", SetDragImage(drag, GetGWorldPixMap(world), region, offset, kDragStandardTranslucency));
    printf(" no region %d", SetDragImage(drag, GetGWorldPixMap(world), NULL, offset, kDragDarkerTranslucency));
    printf(" no map %d\n", SetDragImage(drag, NULL, NULL, offset, 0));
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(NULL, 8, 8, 8, 32, space, kCGImageAlphaPremultipliedFirst);
    CGImageRef image = CGBitmapContextCreateImage(context);
    HIPoint point = {-3, -3};
    printf("cg image %d", (int)SetDragImageWithCGImage(drag, image, &point, kDragStandardTranslucency));
    printf(" no image %d\n", (int)SetDragImageWithCGImage(drag, NULL, &point, 0));

    AEDesc location = {'zzzz', NULL}, alias = {typeNull, NULL};
    desc("no drop location", GetDropLocation(drag, &location), &location);
    StandardDropLocation standard = 'zzzz';
    OSStatus err = GetStandardDropLocation(drag, &standard);
    printf("standard %d %d\n", (int)err, standard == kDragStandardDropLocationUnknown);
    AECreateDesc(typeUTF8Text, "here", 4, &alias);
    printf("set %d\n", SetDropLocation(drag, &alias));
    desc("drop location", GetDropLocation(drag, &location), &location);
    printf("set standard %d", (int)SetStandardDropLocation(drag, kDragStandardDropLocationTrash));
    err = GetStandardDropLocation(drag, &standard);
    printf(" %d trash %d\n", (int)err, standard == kDragStandardDropLocationTrash);
    AEDisposeDesc(&location);
    location.descriptorType = 'zzzz';
    desc("drop location now", GetDropLocation(drag, &location), &location);
    printf("other place %d\n", (int)SetStandardDropLocation(drag, 'what'));

    printf("procs %d %d %d", SetDragDrawingProc(drag, NewDragDrawingUPP(draw), "x"), SetDragInputProc(drag, NewDragInputUPP(input), "x"),
           SetDragDrawingProc(drag, NULL, NULL));
    printf(" %d\n", SetDragInputProc(drag, NULL, NULL));

    Rect r = {60, 60, 160, 260};
    WindowRef window;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    DragReceiveHandlerUPP receiver = NewDragReceiveHandlerUPP(receive);
    DragTrackingHandlerUPP tracker = NewDragTrackingHandlerUPP(track);
    printf("remove none %d %d", RemoveReceiveHandler(receiver, window), RemoveTrackingHandler(tracker, window));
    printf(" install %d %d", InstallReceiveHandler(receiver, window, NULL), InstallTrackingHandler(tracker, window, NULL));
    printf(" again %d %d", InstallReceiveHandler(receiver, window, NULL), InstallTrackingHandler(tracker, window, NULL));
    printf(" remove %d %d", RemoveReceiveHandler(receiver, window), RemoveTrackingHandler(tracker, window));
    printf(" again %d %d\n", RemoveReceiveHandler(receiver, window), RemoveTrackingHandler(tracker, window));
    printf("everywhere %d %d", InstallReceiveHandler(receiver, NULL, NULL), InstallTrackingHandler(tracker, NULL, NULL));
    printf(" remove %d %d\n", RemoveReceiveHandler(receiver, NULL), RemoveTrackingHandler(tracker, NULL));

    RGBColor colour = {1, 2, 3};
    printf("highlight colour %d", GetDragHiliteColor(window, &colour));
    printf(" changed %d\n", colour.red != 1);
    SetGWorld(world, NULL);
    Rect all = {0, 0, 24, 24};
    EraseRect(&all);
    SetRectRgn(frame, 4, 4, 20, 20);
    printf("show inside %d\n", ShowDragHilite(drag, frame, true));
    printf("hide %d\n", HideDragHilite(drag));
    printf("hide again %d\n", HideDragHilite(drag));
    printf("show outside %d\n", ShowDragHilite(drag, frame, false));
    EraseRect(&all);
    printf("update %d\n", UpdateDragHilite(drag, region));
    printf("scroll %d", DragPreScroll(drag, 0, 5));
    printf(" %d", DragPostScroll(drag));
    printf(" hide %d\n", HideDragHilite(drag));

    ControlRef control = NULL;
    Rect inside = {10, 10, 30, 100};
    SetPortWindowPort(window);
    CreateRootControl(window, &control);
    CreateEditUnicodeTextControl(window, &inside, CFSTR("text"), false, NULL, &control);
    Boolean likes = 9, enabled = 9, enabled2 = 9;
    IsControlDragTrackingEnabled(control, &enabled);
    printf("control tracks %d", (int)HandleControlDragTracking(control, kDragTrackingEnterControl, drag, &likes));
    printf(" likes %d", likes);
    printf(" receives %d\n", (int)HandleControlDragReceive(control, drag));
    ControlRef button = NULL;
    CreatePushButtonControl(window, &inside, CFSTR("Push"), &button);
    IsControlDragTrackingEnabled(button, &enabled2);
    printf("tracking enabled: text %d button %d\n", enabled, enabled2);
    likes = 9;
    printf("button tracks %d", (int)HandleControlDragTracking(button, kDragTrackingEnterControl, drag, &likes));
    printf(" likes %d", likes);
    printf(" receives %d\n", (int)HandleControlDragReceive(button, drag));
    printf("dispose %d", DisposeDrag(drag));
    printf(" none %d\n", DisposeDrag(NULL));
    return 0;
}
