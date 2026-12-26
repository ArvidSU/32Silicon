// sdk: 10.6
// AppKit's plain C functions: frames, bezels, lists of rectangles, clips, pixels read back, and what they say about devices, windows and settings.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Cocoa/Cocoa.h>

enum { W = 24, H = 20 };
static NSBitmapImageRep *rep;

static void clear(void)
{
    [[NSColor whiteColor] set];
    NSRectFill(NSMakeRect(0, 0, W, H));
    [[NSColor blackColor] set];
}
static void show(const char *label)
{
    [[NSGraphicsContext currentContext] flushGraphics];
    printf("%s\n", label);
    for (int y = 0; y < H; ++y) {
        const unsigned char *row = [rep bitmapData] + y * [rep bytesPerRow];
        for (int x = 0; x < W; ++x) row[4 * x + 1] == 255 ? printf(" .") : printf("%02x", row[4 * x + 1]);
        printf("\n");
    }
    clear();
}
static void around(const char *label, NSRect r) { printf("%s left %.1f %.1f %.1f %.1f\n", label, r.origin.x, r.origin.y, r.size.width, r.size.height); }

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    setvbuf(stdout, NULL, _IOLBF, 0);
    rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:W pixelsHigh:H bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:32];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    clear();
    NSRect box = NSMakeRect(2, 2, 18, 14), out = NSMakeRect(0, 0, W, H);
    NSFrameRect(box);
    show("NSFrameRect");
    NSFrameRectWithWidth(box, 3);
    show("NSFrameRectWithWidth 3");
    [[NSColor colorWithDeviceWhite:0 alpha:0.5] set];
    NSFrameRectWithWidthUsingOperation(box, 2, NSCompositeSourceOver);
    show("NSFrameRectWithWidthUsingOperation");
    NSDottedFrameRect(box);
    show("NSDottedFrameRect");
    NSDrawGrayBezel(box, out);
    show("NSDrawGrayBezel");
    NSDrawGroove(box, out);
    show("NSDrawGroove");
    NSDrawWhiteBezel(box, out);
    show("NSDrawWhiteBezel");
    NSDrawDarkBezel(box, out);
    show("NSDrawDarkBezel");
    NSDrawLightBezel(box, out);
    show("NSDrawLightBezel");
    NSDrawButton(box, out);
    show("NSDrawButton");
    [[NSColor blackColor] set];
    NSRect list[] = {{{1, 1}, {4, 4}}, {{8, 8}, {5, 3}}, {{16, 2}, {3, 12}}};
    NSRectFillList(list, 3);
    show("NSRectFillList");
    [[NSColor colorWithDeviceWhite:0 alpha:0.5] set];
    NSRectFillListUsingOperation(list, 2, NSCompositeSourceOver);
    show("NSRectFillListUsingOperation");
    [[NSColor blackColor] set];
    const CGFloat grays[] = {0, 0.5, 0.75};
    NSRectFillListWithGrays(list, grays, 3);
    show("NSRectFillListWithGrays");
    NSColor *colours[] = {[NSColor blackColor], [NSColor redColor], [NSColor greenColor]};
    NSRectFillListWithColors(list, colours, 3);
    show("NSRectFillListWithColors");
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(NSMakeRect(3, 3, 8, 8));
    NSRectFill(out);
    [NSGraphicsContext restoreGraphicsState];
    show("NSRectClip");
    [NSGraphicsContext saveGraphicsState];
    [[NSColor blackColor] set];
    NSRectClipList(list, 3);
    NSRectFill(out);
    [NSGraphicsContext restoreGraphicsState];
    show("NSRectClipList");
    static const NSRectEdge sides[] = {NSMaxYEdge, NSMinXEdge, NSMinYEdge, NSMaxXEdge, NSMaxYEdge, NSMinXEdge};
    const CGFloat shades[] = {0, 0.25, 0.5, 0.75, 0.5, 0};
    around("NSDrawTiledRects", NSDrawTiledRects(box, out, sides, shades, 6));
    show("tiled");
    around("NSDrawTiledRects clipped", NSDrawTiledRects(box, NSMakeRect(0, 0, 10, H), sides, shades, 6));
    show("tiled and clipped");
    [[NSColor colorWithDeviceRed:0 green:1 blue:0 alpha:1] set];
    NSRectFill(NSMakeRect(5, 5, 5, 5));
    NSColor *c = NSReadPixel(NSMakePoint(7, 7));
    CGFloat r = -1, g = -1, b = -1, a = -1;
    if (c) [[c colorUsingColorSpaceName:NSDeviceRGBColorSpace] getRed:&r green:&g blue:&b alpha:&a];
    printf("NSReadPixel %d green %d\n", c != nil, g > 0.8 && a == 1);
    clear();
    NSHighlightRect(NSMakeRect(4, 4, 8, 8));
    show("NSHighlightRect");
    NSEraseRect(box);
    show("NSEraseRect");
    [[NSColor blackColor] set];
    NSRectFillUsingOperation(NSMakeRect(0, 0, 5, 5), NSCompositeClear);
    [[NSGraphicsContext currentContext] flushGraphics];
    printf("cleared alpha %d\n", [rep bitmapData][(H - 1) * [rep bytesPerRow] + 3]);

    NSDictionary *screen = [[NSScreen mainScreen] deviceDescription];
    printf("description says screen %d size %d colours %s bits %d resolution %d\n", [[screen objectForKey:NSDeviceIsScreen] isEqual:@"YES"], [[screen objectForKey:NSDeviceSize] sizeValue].width > 0, [[screen objectForKey:NSDeviceColorSpaceName] UTF8String],
           [[screen objectForKey:NSDeviceBitsPerSample] intValue], [[screen objectForKey:NSDeviceResolution] sizeValue].width >= 72);
    NSInteger count = -1, mine = -1, numbers[4] = {0, 0, 0, 0};
    NSCountWindows(&count);
    NSCountWindowsForContext(0, &mine);
    printf("windows %d %d\n", count >= 0, mine >= 0);
    NSWindowList(4, numbers);
    GLint version = -1, minor = -1, value = -1;
    NSOpenGLGetVersion(&version, &minor);
    printf("opengl version %d.%d", version, minor);
    static const NSOpenGLGlobalOption options[] = {NSOpenGLGOFormatCacheSize, NSOpenGLGORetainRenderers, NSOpenGLGOResetLibrary};
    for (int k = 0; k < 2; ++k) {
        NSOpenGLGetOption(options[k], &value);
        printf(" option %d is %d", options[k], value);
    }
    NSOpenGLSetOption(NSOpenGLGOFormatCacheSize, 3);
    NSOpenGLGetOption(NSOpenGLGOFormatCacheSize, &value);
    printf(" now %d\n", value);
    printf("best depth");
    static const int bits[] = {1, 2, 4, 8, 16, 24};
    for (int k = 0; k < 6; ++k) {
        BOOL exact = 9;
        NSWindowDepth d = NSBestDepth(NSDeviceRGBColorSpace, 8, bits[k], NO, &exact);
        printf(" %d:%d,%d,%d", bits[k], d, exact, (int)NSBitsPerPixelFromDepth(d));
    }
    const NSWindowDepth *depths = NSAvailableWindowDepths();
    int n = 0;
    while (depths[n]) ++n;
    printf("\ndepths %d first %x samples %d space %s planar %d components %d\n", n > 0, depths[0], (int)NSBitsPerSampleFromDepth(depths[0]), [NSColorSpaceFromDepth(depths[0]) UTF8String], NSPlanarFromDepth(depths[0]), (int)NSNumberOfColorComponents(NSDeviceCMYKColorSpace));
    [pool release];
    return 0;
}
