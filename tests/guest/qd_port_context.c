// sdk: 10.6
// Core Graphics contexts on QuickDraw ports, locked port pixels and cursors.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static const Rect box = {0, 0, 40, 60};

static void pixel(const char *label, CGrafPtr port, int h, int v)
{
    PixMapHandle map = GetPortPixMap(port);
    unsigned char *p = (unsigned char *)GetPixBaseAddr(map) + v * GetPixRowBytes(map);
    int depth = GetPixDepth(map);
    if (depth == 32) printf("%s %02x%02x%02x\n", label, p[4 * h + 1], p[4 * h + 2], p[4 * h + 3]);
    else if (depth == 16) printf("%s %04x\n", label, *(unsigned short *)(p + 2 * h) & 0x7fff);
    else printf("%s %02x\n", label, p[h]);
}

static void transform(const char *label, CGContextRef context)
{
    CGAffineTransform m = CGContextGetCTM(context);
    CGRect clip = CGContextGetClipBoundingBox(context);
    printf("%s ctm %g %g %g %g %g %g clip %g %g %g %g\n", label, m.a, m.b, m.c, m.d, m.tx, m.ty, clip.origin.x, clip.origin.y,
           clip.size.width, clip.size.height);
}

static GWorldPtr world(int depth)
{
    GWorldPtr made = NULL;
    NewGWorld(&made, (short)depth, &box, NULL, NULL, 0);
    if (!made) return NULL;
    SetGWorld(made, NULL);
    LockPixels(GetPortPixMap(made));
    RGBColor white = {0xffff, 0xffff, 0xffff}, black = {0, 0, 0};
    RGBBackColor(&white);
    RGBForeColor(&black);
    EraseRect(&box);
    return made;
}

static void draw(int depth)
{
    GWorldPtr port = world(depth);
    printf("%d bits: depth %d port depth %d\n", depth, GetPixDepth(GetPortPixMap(port)), GetPortPixMap(port) != NULL);
    CGContextRef context = NULL;
    OSStatus err = QDBeginCGContext(port, &context);
    printf("begin %d context %d\n", (int)err, context != NULL);
    if (err || !context) return;
    transform("drawing", context);
    CGContextRef second = NULL;
    err = QDBeginCGContext(port, &second);
    printf("begin again %d context %d\n", (int)err, second != NULL);
    if (!err) QDEndCGContext(port, &second);
    CGContextSetRGBFillColor(context, 1, 0, 0, 1);
    CGContextFillRect(context, CGRectMake(5, 5, 10, 10));
    CGContextSetRGBFillColor(context, 0, 0, 1, 1);
    CGContextFillRect(context, CGRectMake(40, 30, 10, 10));
    CGContextSynchronize(context);
    err = QDEndCGContext(port, &context);
    printf("end %d context %d\n", (int)err, context != NULL);
    pixel("red", port, 8, 32);
    pixel("blue", port, 45, 5);
    pixel("white", port, 30, 20);

    Rect half = {0, 0, 40, 30};
    ClipRect(&half);
    err = QDBeginCGContext(port, &context);
    if (!err) {
        transform("clipped", context);
        CGContextSetRGBFillColor(context, 0, 1, 0, 1);
        CGContextFillRect(context, CGRectMake(0, 0, 60, 40));
        QDEndCGContext(port, &context);
    }
    pixel("the port's clip does not count", port, 45, 20);
    SetOrigin(10, 20);
    err = QDBeginCGContext(port, &context);
    if (!err) {
        transform("moved origin", context);
        QDEndCGContext(port, &context);
    }
    SetOrigin(0, 0);
    SetGWorld(NULL, NULL);
    DisposeGWorld(port);
}

static void created(void)
{
    GWorldPtr port = world(32);
    CGContextRef context = NULL;
    OSStatus err = CreateCGContextForPort(port, &context);
    printf("create %d context %d\n", (int)err, context != NULL);
    if (err || !context) return;
    transform("created", context);
    Rect bounds = {0, 0, 40, 60}, clip = {10, 10, 30, 30};
    err = SyncCGContextOriginWithPort(context, port);
    printf("sync origin %d\n", (int)err);
    RgnHandle rgn = NewRgn();
    RectRgn(rgn, &clip);
    CGContextSaveGState(context);
    err = ClipCGContextToRegion(context, &bounds, rgn);
    printf("clip to a region %d\n", (int)err);
    transform("in the region", context);
    CGContextSetRGBFillColor(context, 1, 0, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, 60, 40));
    CGContextRestoreGState(context);
    CGContextFlush(context);
    CGContextRelease(context);
    pixel("inside", port, 15, 15);
    pixel("outside", port, 5, 5);
    pixel("below", port, 15, 35);
    DisposeRgn(rgn);
    SetGWorld(NULL, NULL);
    DisposeGWorld(port);
    printf("no context %d no port %d\n", (int)CreateCGContextForPort(GetQDGlobalsThePort(), NULL), (int)QDEndCGContext(NULL, NULL));
}

static void locks(void)
{
    GWorldPtr port = world(32);
    printf("lock %d", LockPortBits(port));
    printf(" lock again %d", LockPortBits(port));
    printf(" base %d", GetPixBaseAddr(GetPortPixMap(port)) != NULL);
    printf(" unlock %d", UnlockPortBits(port));
    printf(" unlock again %d", UnlockPortBits(port));
    printf(" unlock too often %d\n", UnlockPortBits(port));
    printf("buffered %d dirty %d", QDIsPortBuffered(port), QDIsPortBufferDirty(port));
    QDFlushPortBuffer(port, NULL);
    printf(" after a flush %d error %d\n", QDIsPortBufferDirty(port), QDError());
    SetGWorld(NULL, NULL);
    DisposeGWorld(port);

    Rect r = {100, 100, 140, 160};
    WindowRef window = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    CGrafPtr wport = GetWindowPort(window);
    SetPort(wport);
    printf("window: lock %d", LockPortBits(wport));
    printf(" base %d depth %d", GetPixBaseAddr(GetPortPixMap(wport)) != NULL, GetPixDepth(GetPortPixMap(wport)));
    printf(" unlock %d\n", UnlockPortBits(wport));
    CGContextRef context = NULL;
    OSStatus err = QDBeginCGContext(wport, &context);
    printf("window: begin %d context %d", (int)err, context != NULL);
    if (!err) {
        CGContextTranslateCTM(context, 10, 10);
        CGContextClipToRect(context, CGRectMake(0, 0, 5, 5));
        printf(" end %d", (int)QDEndCGContext(wport, &context));
    }
    printf(" end again %d\n", (int)QDEndCGContext(wport, &context));
    SetOrigin(10, 20);
    err = QDBeginCGContext(wport, &context);
    if (!err) {
        transform("window: every context is new", context);
        SetOrigin(0, 0);
        printf("sync origin %d\n", (int)SyncCGContextOriginWithPort(context, wport));
        transform("window: back at the origin", context);
        QDEndCGContext(wport, &context);
    }
    ClipRect(&(Rect){0, 0, 10, 10});
    err = CreateCGContextForPort(wport, &context);
    if (!err) {
        transform("window: created", context);
        CGContextRelease(context);
    }
    DisposeWindow(window);
}

static void cursors(void)
{
    InitCursor();
    Cursor arrow, cross, got;
    memset(&arrow, 0, sizeof(arrow));
    for (int k = 0; k < 16; ++k) arrow.data[k] = arrow.mask[k] = (short)(0xffff << (15 - k));
    arrow.hotSpot.h = 1;
    arrow.hotSpot.v = 2;
    memset(&cross, 0x55, sizeof(cross));
    cross.hotSpot.h = cross.hotSpot.v = 8;
    SetCursor(&arrow);
    SetCursor(&cross);
    memset(&got, 0, sizeof(got));
    GetQDGlobalsArrow(&got);
    printf("arrow data %d hot spot %d %d\n", got.data[1] != 0, got.hotSpot.h, got.hotSpot.v);
    printf("error %d\n", QDError());

    GWorldPtr data = NULL, mask = NULL;
    Rect r = {0, 0, 16, 16};
    NewGWorld(&data, 32, &r, NULL, NULL, 0);
    NewGWorld(&mask, 1, &r, NULL, NULL, 0);
    PixMapHandle dm = GetGWorldPixMap(data), mm = GetGWorldPixMap(mask);
    LockPixels(dm);
    LockPixels(mm);
    memset(GetPixBaseAddr(dm), 0xff, (size_t)(16 * GetPixRowBytes(dm)));
    memset(GetPixBaseAddr(mm), 0xff, (size_t)(16 * GetPixRowBytes(mm)));
    Point hot = {3, 4}, outside = {30, 40};
    char name[] = "com.32silicon.test.cursor";
    printf("set before register %d\n", (int)QDSetNamedPixMapCursor(name));
    printf("register %d", (int)QDRegisterNamedPixMapCursor(dm, mm, hot, name));
    printf(" again %d", (int)QDRegisterNamedPixMapCursor(dm, mm, hot, name));
    printf(" set %d", (int)QDSetNamedPixMapCursor(name));
    printf(" unregister %d", (int)QDUnregisterNamedPixMapCursor(name));
    printf(" again %d\n", (int)QDUnregisterNamedPixMapCursor(name));
    printf("no mask %d", (int)QDRegisterNamedPixMapCursor(dm, NULL, hot, name));
    printf(" unregister %d", (int)QDUnregisterNamedPixMapCursor(name));
    printf(" far hot spot %d", (int)QDRegisterNamedPixMapCursor(dm, mm, outside, name));
    printf(" unregister %d\n", (int)QDUnregisterNamedPixMapCursor(name));
    printf("supported %d\n", QDIsNamedPixMapCursorRegistered(name));
    InitCursor();
    DisposeGWorld(data);
    DisposeGWorld(mask);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    draw(32);
    draw(16);
    for (int depth = 1; depth <= 8; depth *= 2) {
        GWorldPtr port = world(depth);
        CGContextRef context = NULL;
        OSStatus err = QDBeginCGContext(port, &context);
        printf("%d bits: begin %d context %d\n", depth, (int)err, context != NULL);
        if (!err) QDEndCGContext(port, &context);
        SetGWorld(NULL, NULL);
        DisposeGWorld(port);
    }
    created();
    locks();
    cursors();
    return 0;
}
