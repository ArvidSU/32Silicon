// sdk: 10.6
// Which part of a view is drawn again: HIViewSetNeedsDisplayInRegion, HIViewSetSubviewsNeedDisplayInShape,
// HIViewScrollRect, HIViewSetEnabled and HIViewRemoveFromSuperview, seen by custom views that log their
// kEventControlDraw regions; HIViewSetID with the IDs of the standard window parts; HIViewDrawCGImage's
// orientation (HIView.h).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static char notes[1024];
static CGImageRef picture;

static void add(const char *text) { strncat(notes, text, sizeof(notes) - strlen(notes) - 1); }

static OSStatus handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    const char *name = user;
    char line[120];
    UInt32 kind = GetEventKind(event);
    if (GetEventClass(event) == kEventClassHIObject) return noErr;
    if (kind == kEventControlDraw) {
        RgnHandle rgn = NULL;
        Rect r = {0, 0, 0, 0};
        CGContextRef cg = NULL;
        GetEventParameter(event, kEventParamRgnHandle, typeQDRgnHandle, NULL, sizeof(rgn), NULL, &rgn);
        GetEventParameter(event, kEventParamCGContextRef, typeCGContextRef, NULL, sizeof(cg), NULL, &cg);
        if (rgn) GetRegionBounds(rgn, &r);
        snprintf(line, sizeof(line), " %s draws %d,%d to %d,%d%s;", name, r.left, r.top, r.right, r.bottom,
                 rgn && !IsRegionRectangular(rgn) ? " (not a rectangle)" : "");
        add(line);
        if (picture && cg && !strcmp(name, "outer")) {
            HIRect box = {{10, 10}, {40, 40}};
            snprintf(line, sizeof(line), " image %d;", (int)HIViewDrawCGImage(cg, &box, picture));
            add(line);
        }
        return noErr;
    }
    const char *what = kind == kEventControlEnabledStateChanged  ? "enabled changed"
                       : kind == kEventControlVisibilityChanged  ? "visibility changed"
                       : kind == kEventControlOwningWindowChanged ? "window changed"
                       : kind == kEventControlRemovingSubControl ? "loses a view"
                       : kind == kEventControlAddedSubControl    ? "gets a view"
                                                                 : "?";
    snprintf(line, sizeof(line), " %s %s;", name, what);
    add(line);
    return eventNotHandledErr;
}

static HIViewRef make(const char *name, float x, float y, float w, float h)
{
    static HIObjectClassRef class;
    if (!class) {
        static const EventTypeSpec types[] = {{kEventClassHIObject, kEventHIObjectConstruct},
                                              {kEventClassHIObject, kEventHIObjectDestruct}};
        HIObjectRegisterSubclass(CFSTR("test.update.view"), kHIViewClassID, 0, NewEventHandlerUPP(handler), 2, types, NULL,
                                 &class);
    }
    HIObjectRef o = NULL;
    HIObjectCreate(CFSTR("test.update.view"), NULL, &o);
    HIViewRef v = (HIViewRef)o;
    static const EventTypeSpec types[] = {
        {kEventClassControl, kEventControlDraw},
        {kEventClassControl, kEventControlEnabledStateChanged},
        {kEventClassControl, kEventControlVisibilityChanged},
        {kEventClassControl, kEventControlOwningWindowChanged},
        {kEventClassControl, kEventControlRemovingSubControl},
        {kEventClassControl, kEventControlAddedSubControl},
    };
    HIViewInstallEventHandler(v, NewEventHandlerUPP(handler), GetEventTypeCount(types), types, (void *)name, NULL);
    HIRect frame = {{x, y}, {w, h}};
    HIViewSetFrame(v, &frame);
    HIViewSetVisible(v, true);
    return v;
}

static void show(const char *label, WindowRef w)
{
    printf("%s:%s", label, notes[0] ? notes : " nothing");
    notes[0] = 0;
    if (w) {
        HIWindowFlush(w);
        printf(" then%s", notes[0] ? notes : " nothing");
        notes[0] = 0;
    }
    printf("\n");
}

static void find(HIViewRef root, const char *name, HIViewID id)
{
    HIViewRef v = NULL;
    HIViewID back = {0, 0};
    OSStatus e = HIViewFindByID(root, id, &v);
    printf("%s '%c%c%c%c' %d: ", name, (char)(id.signature >> 24), (char)(id.signature >> 16), (char)(id.signature >> 8),
           (char)id.signature, (int)id.id);
    if (e) printf("%d\n", (int)e);
    else {
        HIViewGetID(v, &back);
        printf("found, %s\n", back.signature == id.signature && back.id == id.id ? "same id" : "another id");
    }
}

int main(void)
{
    WindowRef w = NULL;
    Rect wr = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute | kWindowStandardHandlerAttribute,
                    &wr, &w);
    HIViewRef root = HIViewGetRoot(w), content = NULL;
    HIViewFindByID(root, kHIViewWindowContentID, &content);
    HIViewRef outer = make("outer", 20, 20, 200, 200), inner = make("inner", 50, 50, 100, 100);
    HIViewChangeFeatures(outer, kHIViewAllowsSubviews, 0);
    HIViewAddSubview(content, outer);
    HIViewAddSubview(outer, inner);
    ShowWindow(w);
    HIWindowFlush(w);
    notes[0] = 0;

    RgnHandle area = NewRgn();
    SetRectRgn(area, 10, 10, 70, 80);
    printf("region %d\n", (int)HIViewSetNeedsDisplayInRegion(outer, area, true));
    printf("needs display %d %d\n", HIViewGetNeedsDisplay(outer), HIViewGetNeedsDisplay(inner));
    show("region", w);
    HIViewSetNeedsDisplayInRegion(outer, area, true);
    HIViewSetNeedsDisplayInRegion(outer, area, false);
    show("region taken back", w);
    RgnHandle hole = NewRgn();
    SetRectRgn(hole, 20, 20, 30, 30);
    DiffRgn(area, hole, area);
    HIViewSetNeedsDisplayInRegion(inner, area, true);
    show("region with a hole", w);
    SetRectRgn(area, 300, 300, 310, 310);
    HIViewSetNeedsDisplayInRegion(outer, area, true);
    show("region outside", w);
    printf("no region %d\n", (int)HIViewSetNeedsDisplayInRegion(outer, NULL, true));
    show("no region", w);

    HIRect r = {{40, 40}, {30, 30}};
    HIShapeRef shape = HIShapeCreateWithRect(&r);
    printf("subviews %d\n", (int)HIViewSetSubviewsNeedDisplayInShape(outer, shape, true));
    show("subviews in a shape", w);
    HIViewSetSubviewsNeedDisplayInShape(outer, NULL, true);
    show("all subviews", w);
    HIViewSetSubviewsNeedDisplayInShape(outer, shape, true);
    HIViewSetSubviewsNeedDisplayInShape(outer, shape, false);
    show("subviews taken back", w);
    CFRelease(shape);

    HIRect part = {{0, 0}, {200, 100}};
    printf("scroll %d\n", (int)HIViewScrollRect(outer, &part, 0, -10));
    show("scrolled up", w);
    HIViewScrollRect(outer, NULL, 15, 0);
    show("scrolled right", w);
    HIViewScrollRect(inner, NULL, 0, 200);
    show("scrolled away", w);
    HIViewScrollRect(inner, NULL, 0, 0);
    show("scrolled by nothing", w);

    printf("enabled %d\n", (int)HIViewSetEnabled(outer, false));
    printf("  outer %d inner %d\n", HIViewIsEnabled(outer, NULL), HIViewIsEnabled(inner, NULL));
    show("disabled", w);
    HIViewSetEnabled(outer, false);
    show("disabled again", w);
    HIViewSetEnabled(inner, false);
    HIViewSetEnabled(outer, true);
    printf("  outer %d inner %d\n", HIViewIsEnabled(outer, NULL), HIViewIsEnabled(inner, NULL));
    show("enabled, the inner one off", w);

    unsigned char bits[16] = {255, 0, 0, 255, 255, 0, 0, 255, 0, 0, 255, 255, 0, 0, 255, 255};
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(bits, 2, 2, 8, 8, rgb, kCGImageAlphaPremultipliedLast);
    picture = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    CGImageRef image = NULL;
    printf("offscreen %d\n", (int)HIViewCreateOffscreenImage(outer, 0, NULL, &image));
    if (image) {
        static unsigned char pixels[200][200][4];
        c = CGBitmapContextCreate(pixels, 200, 200, 8, 800, rgb, kCGImageAlphaPremultipliedLast);
        CGContextDrawImage(c, CGRectMake(0, 0, 200, 200), image);
        CGContextRelease(c);
        for (int y = 5; y < 60; y += 15) {
            printf("  at 30,%d ", y);
            unsigned char *p = pixels[y][30];
            printf("%s\n", p[3] < 128 ? "clear" : p[0] > 180 && p[2] < 90 ? "red" : p[2] > 180 && p[0] < 90 ? "blue" : "other");
        }
        CGImageRelease(image);
    }
    HIRect box = {{0, 0}, {1, 1}};
    printf("no context %d no image %d\n", (int)HIViewDrawCGImage(NULL, &box, picture),
           (int)HIViewDrawCGImage(NULL, &box, NULL));
    CGImageRelease(picture);
    picture = NULL;
    notes[0] = 0;

    find(root, "close box", kHIViewWindowCloseBoxID);
    find(root, "collapse box", kHIViewWindowCollapseBoxID);
    find(root, "zoom box", kHIViewWindowZoomBoxID);
    find(root, "grow box", kHIViewWindowGrowBoxID);
    find(root, "content", kHIViewWindowContentID);
    HIViewID id = {'ABCD', 7}, back = {1, 2};
    ControlID old = {1, 2};
    HIViewGetID(inner, &back);
    printf("id at first %d %d\n", (int)back.signature, (int)back.id);
    find(root, "before", id);
    printf("set id %d\n", (int)HIViewSetID(inner, id));
    find(root, "after", id);
    GetControlID(inner, &old);
    printf("control id %d %d\n", old.signature == 'ABCD', (int)old.id);
    HIViewSetID(outer, id);
    HIViewRef first = NULL;
    HIViewFindByID(root, id, &first);
    printf("two with the same id: %s\n", first == outer ? "outer" : first == inner ? "inner" : "?");

    HIViewRef grow = NULL;
    HIViewFindByID(root, kHIViewWindowGrowBoxID, &grow);
    if (grow) {
        printf("grow box transparent %d", HIGrowBoxViewIsTransparent(grow));
        printf(" set %d", (int)HIGrowBoxViewSetTransparent(grow, true));
        printf(" now %d", HIGrowBoxViewIsTransparent(grow));
        printf(" back %d", (int)HIGrowBoxViewSetTransparent(grow, false));
        printf(" now %d\n", HIGrowBoxViewIsTransparent(grow));
    }

    HIViewRef close = NULL, zoom = NULL;
    HIViewFindByID(root, kHIViewWindowCloseBoxID, &close);
    HIViewFindByID(root, kHIViewWindowZoomBoxID, &zoom);
    if (close && zoom && grow) {
        HIRect a, b, g, all;
        HIViewGetFrame(close, &a);
        HIViewGetFrame(zoom, &b);
        HIViewGetFrame(grow, &g);
        HIViewGetFrame(root, &all);
        printf("close box in the title bar %d, left of the zoom box %d\n", a.origin.y >= 0 && CGRectGetMaxY(a) <= 22,
               a.origin.x < b.origin.x);
        printf("grow box %.0f x %.0f, %.0f,%.0f from the corner\n", g.size.width, g.size.height,
               all.size.width - CGRectGetMaxX(g), all.size.height - CGRectGetMaxY(g));
        ControlKind kind = {0, 0};
        GetControlKind(close, &kind);
        printf("kinds %d", kind.kind == 'wbut');
        GetControlKind(grow, &kind);
        printf(" %d, parent is the root %d\n", kind.kind == 'grow', HIViewGetSuperview(close) == root);
        printf("visible %d enabled %d\n", HIViewIsVisible(close), HIViewIsEnabled(close, NULL));
        printf("hide close box %d", (int)HIViewSetVisible(close, false));
        printf(" visible %d\n", HIViewIsVisible(close));
        HIViewSetVisible(close, true);
        printf("same view again %d\n", HIViewFindByID(root, kHIViewWindowZoomBoxID, &first) == noErr && first == zoom);
        ChangeWindowAttributes(w, 0, kWindowResizableAttribute | kWindowFullZoomAttribute);
        printf("fixed size: grow box %d", (int)HIViewFindByID(root, kHIViewWindowGrowBoxID, &first));
        printf(" zoom box %d enabled %d\n", (int)HIViewFindByID(root, kHIViewWindowZoomBoxID, &first),
               HIViewIsEnabled(zoom, NULL));
    }

    HIWindowFlush(w);
    notes[0] = 0;
    printf("removed %d\n", (int)HIViewRemoveFromSuperview(inner));
    printf("  superview %d window %d subviews %d\n", HIViewGetSuperview(inner) != NULL, HIViewGetWindow(inner) != NULL,
           (int)HIViewCountSubviews(outer));
    show("removed", w);
    printf("removed again %d\n", (int)HIViewRemoveFromSuperview(inner));
    printf("retained %d\n", (int)CFGetRetainCount(inner));
    printf("put back %d\n", (int)HIViewAddSubview(outer, inner));
    show("put back", w);
    return 0;
}
