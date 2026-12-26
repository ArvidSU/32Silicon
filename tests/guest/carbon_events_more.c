// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static int idle[4], painted, fired;

static void idling(EventLoopTimerRef timer, EventLoopIdleTimerMessage message, void *data) { ++idle[message & 3]; }
static void once(EventLoopTimerRef timer, void *data) { ++fired; }
static OSStatus paint(GDHandle device, GrafPtr port, WindowRef window, RgnHandle inside, RgnHandle outside, void *data)
{
    ++painted;
    return noErr;
}

static void spin(double seconds)
{
    EventRef event;
    for (double end = GetCurrentEventTime() + seconds; GetCurrentEventTime() < end;)
        if (ReceiveNextEvent(0, NULL, 0.05, true, &event) == noErr) {
            SendEventToEventTarget(event, GetEventDispatcherTarget());
            ReleaseEvent(event);
        }
}

static void quartz(void)
{
    EventRef event = NULL;
    CGEventRef key = CGEventCreateKeyboardEvent(NULL, 0, true);
    printf("key %d", (int)CreateEventWithCGEvent(NULL, key, kEventAttributeNone, &event));
    printf(" class %08x kind %d", (unsigned)GetEventClass(event), (int)GetEventKind(event));
    UInt32 code = 99;
    printf(" code %d", (int)GetEventParameter(event, kEventParamKeyCode, typeUInt32, NULL, sizeof(code), NULL, &code));
    printf(" %d\n", (int)code);
    CGEventRef back = CopyEventCGEvent(event);
    printf("back %d", back != NULL);
    if (back)
        printf(" type %d code %d", (int)CGEventGetType(back), (int)CGEventGetIntegerValueField(back, kCGKeyboardEventKeycode));
    ReleaseEvent(event);
    event = NULL;
    CGEventRef mouse = CGEventCreateMouseEvent(NULL, kCGEventLeftMouseDown, CGPointMake(120, 130), kCGMouseButtonLeft);
    printf("\nmouse %d", (int)CreateEventWithCGEvent(NULL, mouse, kEventAttributeNone, &event));
    printf(" class %08x kind %d", (unsigned)GetEventClass(event), (int)GetEventKind(event));
    Point at = {0, 0};
    EventMouseButton button = 0;
    GetEventParameter(event, kEventParamMouseLocation, typeQDPoint, NULL, sizeof(at), NULL, &at);
    GetEventParameter(event, kEventParamMouseButton, typeMouseButton, NULL, sizeof(button), NULL, &button);
    printf(" at %d,%d button %d\n", at.h, at.v, button);
    ReleaseEvent(event);
    CreateEvent(NULL, 'mine', 1, 0, 0, &event);
    printf("of a made event %d null %d\n", CopyEventCGEvent(event) != NULL, (int)CreateEventWithCGEvent(NULL, NULL, 0, &event));
}

static void queues(void)
{
    static const EventTypeSpec mine[] = {{'mine', 1}, {'mine', 2}};
    for (int kind = 1; kind < 4; ++kind) {
        EventRef event;
        CreateEvent(NULL, 'mine', kind, 0, 0, &event);
        PostEventToQueue(GetMainEventQueue(), event, kEventPriorityStandard);
        PostEventToQueue(GetMainEventQueue(), event, kEventPriorityStandard);
        ReleaseEvent(event);
    }
    printf("flush %d", (int)FlushEventsMatchingListFromQueue(GetMainEventQueue(), 2, mine));
    static const EventTypeSpec one[] = {{'mine', 1}}, three[] = {{'mine', 3}};
    printf("\n");
    EventRef event;
    printf("first kind %d third kind %d\n", (int)ReceiveNextEvent(1, one, 0, true, &event), (int)ReceiveNextEvent(1, three, 0, true, &event));
    FlushEventQueue(GetMainEventQueue());
    printf("run loop %d\n", GetCFRunLoopFromEventLoop(GetMainEventLoop()) == (CFTypeRef)CFRunLoopGetMain());
    EventLoopTimerRef timer, simple;
    printf("idle timer %d", (int)InstallEventLoopIdleTimer(GetMainEventLoop(), 0.1, 0.1, NewEventLoopIdleTimerUPP(idling), NULL, &timer));
    InstallEventLoopTimer(GetMainEventLoop(), 0.05, 0, NewEventLoopTimerUPP(once), NULL, &simple);
    spin(0.6);
    printf(" started %d idling %d timer %d", idle[kEventLoopIdleTimerStarted] > 0, idle[kEventLoopIdleTimerIdling] > 0, fired);
    printf(" remove %d\n", (int)RemoveEventLoopTimer(timer));
}

static void menus(void)
{
    MenuRef window = NULL;
    printf("window menu %d", (int)CreateStandardWindowMenu(0, &window));
    printf(" made %d", window != NULL);
    MenuRef menu;
    CreateNewMenu(200, 0, &menu);
    SetMenuTitleWithCFString(menu, CFSTR("File"));
    AppendMenuItemTextWithCFString(menu, CFSTR("Open"), 0, 0, NULL);
    InsertMenu(menu, 0);
    SetMenuFlashCount(0);
    FlashMenuBar(200);
    FlashMenuBar(0);
    printf(" flashed\n");
    MCEntry entry;
    memset(&entry, 0, sizeof(entry));
    entry.mctID = 200;
    entry.mctItem = 1;
    entry.mctRGB2.red = 0x1234;
    MCTableHandle all = GetMCInfo();
    printf("colours %d missing %d", all != NULL, GetMCEntry(200, 1) == NULL);
    SetMCEntries(1, &entry);
    MCEntryPtr found = GetMCEntry(200, 1);
    printf(" set %d %04x", found != NULL, found ? found->mctRGB2.red : 0);
    DeleteMCEntries(200, 1);
    printf(" deleted %d", GetMCEntry(200, 1) == NULL);
    SetMCEntries(1, &entry);
    SetMCInfo(all);
    printf(" put back %d\n", GetMCEntry(200, 1) == NULL);
    if (all)
        DisposeMCInfo(all);
    CFAttributedStringRef text = CFAttributedStringCreate(NULL, CFSTR("Close"), NULL);
    printf("attributed %d", (int)HIMenuSetAttributedItemText(menu, 1, text));
    CFStringRef s = NULL;
    CopyMenuItemTextAsCFString(menu, 1, &s);
    printf(" %d missing item %d\n", s && CFEqual(s, CFSTR("Close")), (int)HIMenuSetAttributedItemText(menu, 9, text));
    CFArrayRef keys = NULL;
    printf("symbolic keys %d", (int)CopySymbolicHotKeys(&keys));
    printf(" %d", keys && CFArrayGetCount(keys) > 0);
    keys = NULL;
    printf(" services %d\n", (int)CopyServicesMenuCommandKeys(&keys));
    s = CreateTypeStringWithOSType('TEXT');
    char type[8] = "";
    if (s)
        CFStringGetCString(s, type, sizeof(type), kCFStringEncodingMacRoman);
    printf("type string %s\n", type);
}

static void drawing(void)
{
    WindowRef w;
    Rect r = {100, 100, 200, 300}, small = {0, 0, 8, 8};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    printf("paint proc %d", (int)InstallWindowContentPaintProc(w, NewWindowPaintUPP(paint), 0, NULL));
    ShowWindow(w);
    spin(0.3);
    printf(" called %d\n", painted > 0);
    GWorldPtr colour, mask;
    NewGWorld(&colour, 32, &small, NULL, NULL, 0);
    NewGWorld(&mask, 32, &small, NULL, NULL, 0);
    CGImageRef image = NULL;
    printf("image %d", (int)CreateCGImageFromPixMaps(GetGWorldPixMap(colour), GetGWorldPixMap(mask), &image));
    printf(" %dx%d", image ? (int)CGImageGetWidth(image) : 0, image ? (int)CGImageGetHeight(image) : 0);
    image = NULL;
    printf(" without a mask %d", (int)CreateCGImageFromPixMaps(GetGWorldPixMap(colour), NULL, &image));
    printf(" %d\n", image != NULL);
    DisposeWindow(w);
}

static void tracking(void)
{
    WindowRef w;
    Rect r = {100, 100, 200, 300}, area = {10, 10, 50, 50};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    RgnHandle rgn = NewRgn(), clip = NewRgn();
    RectRgn(rgn, &area);
    MouseTrackingRegionID id = {'test', 5}, same = {0, 0};
    MouseTrackingRef ref = NULL;
    printf("tracking %d", (int)CreateMouseTrackingRegion(w, rgn, NULL, kMouseTrackingOptionsLocalClip, id, NULL, NULL, &ref));
    printf(" id %d", (int)GetMouseTrackingRegionID(ref, &same));
    printf(" %d move %d", (int)same.id, (int)MoveMouseTrackingRegion(ref, 5, 6, NULL));
    printf(" change %d", (int)ChangeMouseTrackingRegion(ref, rgn, NULL));
    printf(" clip %d", (int)ClipMouseTrackingRegion(ref, clip));
    printf(" retain %d release %d\n", (int)RetainMouseTrackingRegion(ref), (int)ReleaseMouseTrackingRegion(ref));
    printf("all: clip %d move %d disable %d enable %d release %d\n", (int)ClipWindowMouseTrackingRegions(w, 'test', rgn),
           (int)MoveWindowMouseTrackingRegions(w, 'test', 1, 1, NULL), (int)SetWindowMouseTrackingRegionsEnabled(w, 'test', false),
           (int)SetWindowMouseTrackingRegionsEnabled(w, 'test', true), (int)ReleaseWindowMouseTrackingRegions(w, 'test'));
    DisposeWindow(w);
}

int main(void)
{
    quartz();
    queues();
    menus();
    drawing();
    tracking();
    return 0;
}
