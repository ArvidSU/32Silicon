// sdk: 10.6
// Window Manager calls that classic programs kept: visible regions, painting from behind, cloning, highlighting, Dock tiles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static int draws;

static OSStatus handler(EventHandlerCallRef next, EventRef event, void *data)
{
    (void)next;
    (void)event;
    (void)data;
    ++draws;
    return eventNotHandledErr;
}

static void bounds(const char *what, RgnHandle region)
{
    Rect r;
    GetRegionBounds(region, &r);
    printf("%s: %d,%d %dx%d rect %d\n", what, r.top, r.left, r.right - r.left, r.bottom - r.top, IsRegionRectangular(region));
}

static void visible(const char *what, WindowRef window)
{
    RgnHandle region = NewRgn();
    GetPortVisibleRegion(GetWindowPort(window), region);
    bounds(what, region);
    DisposeRgn(region);
}

static void update(const char *what, WindowRef window)
{
    RgnHandle region = NewRgn();
    GetWindowRegion(window, kWindowUpdateRgn, region);
    printf("%s: %s\n", what, EmptyRgn(region) ? "nothing to update" : "needs an update");
    DisposeRgn(region);
}

static WindowRef make(Rect *r, WindowClass class, WindowAttributes attributes)
{
    WindowRef window = NULL;
    CreateNewWindow(class, attributes, r, &window);
    return window;
}

static CGImageRef picture(void)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(NULL, 128, 128, 8, 512, space, kCGImageAlphaPremultipliedFirst);
    CGContextSetRGBFillColor(context, 1, 0, 0, 1);
    CGContextFillRect(context, CGRectMake(0, 0, 128, 128));
    return CGBitmapContextCreateImage(context);
}

int main(void)
{
    Rect back = {60, 60, 260, 360}, front = {100, 100, 200, 200};
    WindowRef a = make(&back, kDocumentWindowClass, kWindowStandardDocumentAttributes);
    WindowRef b = make(&front, kDocumentWindowClass, kWindowStandardDocumentAttributes);
    ShowWindow(a);
    ShowWindow(b);
    EventTypeSpec drawing = {kEventClassWindow, kEventWindowUpdate};
    InstallWindowEventHandler(a, NewEventHandlerUPP(handler), 1, &drawing, NULL, NULL);
    visible("visible", a);
    CalcVis(a);
    visible("after calcvis", a);
    RgnHandle region = NewRgn(), clip = NewRgn();
    SetRectRgn(region, 80, 80, 120, 120);
    CalcVisBehind(b, region);
    visible("after calcvis behind", a);
    SetPortWindowPort(a);
    GetClip(clip);
    bounds("clip", clip);
    ClipAbove(a);
    GetClip(clip);
    bounds("after clip above", clip);
    Rect narrow = {5, 5, 20, 20};
    ClipRect(&narrow);
    GetClip(clip);
    bounds("narrow clip", clip);

    BeginUpdate(a);
    EndUpdate(a);
    update("updated", a);
    PaintOne(a, region);
    update("paint one", a);
    BeginUpdate(a);
    EndUpdate(a);
    PaintBehind(a, region);
    update("paint behind", a);
    PaintOne(NULL, region);
    PaintBehind(NULL, region);

    printf("highlighted %d %d\n", IsWindowHilited(a), IsWindowHilited(b));
    HiliteWindow(a, true);
    printf("highlight one %d %d\n", IsWindowHilited(a), IsWindowHilited(b));
    HiliteWindow(a, false);
    HiliteWindow(b, false);
    printf("neither %d %d active %d\n", IsWindowHilited(a), IsWindowHilited(b), IsWindowActive(b));
    HiliteWindow(b, true);

    ItemCount owners = 0;
    owners = GetWindowRetainCount(a);
    printf("owners %d clone %d", (int)owners, (int)CloneWindow(a));
    owners = GetWindowRetainCount(a);
    printf(" now %d", (int)owners);
    DisposeWindow(a);
    printf(" valid %d", IsValidWindowPtr(a));
    owners = GetWindowRetainCount(a);
    printf(" left %d none %d\n", (int)owners, (int)CloneWindow(NULL));

    Point zoom = {10, 10};
    printf("zoom region %d", ZoomRegion(region, zoom, 4, kZoomNoAcceleration));
    printf(" none %d\n", ZoomRegion(NULL, zoom, 4, kZoomDecelerate));
    Point start = {90, 90};
    Rect limit = {0, 0, 600, 800};
    long moved = DragTheRgn(region, start, &limit, &limit, kNoConstraint, NULL);
    printf("dragged without a button %d,%d\n", (short)(moved >> 16), (short)moved);

    printf("no custom window %d", (int)ReshapeCustomWindow(b));
    printf(" none %d\n", (int)ReshapeCustomWindow(NULL));
    printf("structure port %d content %d\n", GetWindowStructurePort(b) != NULL, GetWindowPort(b) != NULL);
    SetPortWindowPort(b);
    Point s1, s2 = {0, 0};
    CGrafPtr structure = GetWindowStructurePort(b);
    Rect pb;
    if (structure) {
        GetPortBounds(structure, &pb);
        printf("structure port size %dx%d\n", pb.right - pb.left, pb.bottom - pb.top);
    }
    (void)s1;
    (void)s2;
    SetPortWindowPort(b);
    DrawGrowIcon(b);
    printf("theme text %d", (int)SetThemeTextColorForWindow(b, true, 32, true));
    printf(" none %d\n", (int)SetThemeTextColorForWindow(NULL, true, 32, true));

    CGContextRef tile = NULL;
    HISize size = {0, 0};
    printf("tile of an open window %d", (int)HIWindowCreateCollapsedDockTileContext(b, &tile, &size));
    printf(" context %d", tile != NULL);
    printf(" update %d", (int)UpdateCollapsedWindowDockTile(b));
    printf(" update none %d\n", (int)UpdateCollapsedWindowDockTile(NULL));

    Rect sheet_bounds = {0, 0, 60, 80};
    WindowRef sheet = make(&sheet_bounds, kSheetWindowClass, kWindowCompositingAttribute);
    printf("detach a loose sheet %d", (int)DetachSheetWindow(sheet));
    printf(" none %d\n", (int)DetachSheetWindow(NULL));
    printf("show sheet %d", (int)ShowSheetWindow(sheet, b));
    WindowRef parent = NULL;
    printf(" parent %d", (int)GetSheetWindowParent(sheet, &parent));
    printf(" is it %d", parent == b);
    printf(" detach %d", (int)DetachSheetWindow(sheet));
    printf(" parent %d visible %d\n", (int)GetSheetWindowParent(sheet, &parent), IsWindowVisible(sheet));
    HideSheetWindow(sheet);

    Rect to = {120, 120, 160, 160};
    WindowRef other = make(&front, kDocumentWindowClass, kWindowStandardDocumentAttributes);
    printf("transition %d", (int)TransitionWindowAndParent(other, b, kWindowZoomTransitionEffect, kWindowShowTransitionAction, &to));
    printf(" visible %d", IsWindowVisible(other));
    printf(" hide %d visible %d", (int)TransitionWindowAndParent(other, b, kWindowZoomTransitionEffect, kWindowHideTransitionAction, &to), IsWindowVisible(other));
    printf(" no parent %d\n", (int)TransitionWindowAndParent(other, NULL, kWindowSheetTransitionEffect, kWindowShowTransitionAction, NULL));
    HideWindow(other);

    DragRef drag = NULL;
    printf("proxy without a file: drag %d", (int)BeginWindowProxyDrag(b, &drag, region));
    printf(" drag made %d", drag != NULL);
    printf(" end %d", (int)EndWindowProxyDrag(b, drag));
    printf(" track %d\n", (int)TrackWindowProxyDrag(b, start));
    EventRef event;
    CreateEvent(NULL, kEventClassMouse, kEventMouseDown, 0, 0, &event);
    printf("path select event %d %d", IsWindowPathSelectEvent(b, event), IsWindowPathSelectEvent(NULL, event));
    SInt32 result = 9;
    printf(" path select %d", (int)WindowPathSelect(b, NULL, &result));
    printf(" result %d\n", (int)result);

    CGImageRef image = picture();
    printf("app tile image %d", (int)SetApplicationDockTileImage(image));
    printf(" overlay %d", (int)OverlayApplicationDockTileImage(image));
    printf(" none %d %d", (int)SetApplicationDockTileImage(NULL), (int)OverlayApplicationDockTileImage(NULL));
    printf(" restore %d\n", (int)RestoreApplicationDockTileImage());
    CGContextRef context = BeginCGContextForApplicationDockTile();
    printf("app tile context %d", context != NULL);
    if (context) {
        CGContextFillRect(context, CGRectMake(0, 0, 10, 10));
        EndCGContextForApplicationDockTile(context);
    }
    CGrafPtr port = BeginQDContextForApplicationDockTile();
    printf(" port %d", port != NULL);
    if (port) {
        GetPortBounds(port, &pb);
        printf(" %dx%d", pb.right - pb.left, pb.bottom - pb.top);
        EndQDContextForApplicationDockTile(port);
    }
    printf(" restore %d\n", (int)RestoreApplicationDockTileImage());
    return 0;
}
