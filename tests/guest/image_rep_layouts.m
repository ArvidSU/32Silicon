// sdk: 10.6
// The pixel layout of bitmaps read from image files and from drawn images, which programs
// hand to OpenGL as they are.
#import <AppKit/AppKit.h>

static void show(const char *label, NSBitmapImageRep *rep, int values)
{
    if (![rep isKindOfClass:[NSBitmapImageRep class]]) {
        printf("%s %s\n", label, rep ? "another class" : "none");
        return;
    }
    const unsigned char *p = [rep bitmapData];
    int row = (int)[rep bytesPerRow];
    printf("%s bits %d of %d samples %d row %d alpha %d planar %d format %d pixels %dx%d", label, (int)[rep bitsPerSample], (int)[rep bitsPerPixel],
           (int)[rep samplesPerPixel], row, [rep hasAlpha], [rep isPlanar], (int)[rep bitmapFormat], (int)[rep pixelsWide], (int)[rep pixelsHigh]);
    if (values && p) {
        printf(" values");
        for (int k = 0; k < 8; ++k) printf(" %d", p[k]);
    }
    printf("\n");
}

static CFDataRef file(CFStringRef type, int samples, CGImageAlphaInfo alpha)
{
    static unsigned char pixels[6 * 4 * 4];
    for (int k = 0; k < 96; ++k) pixels[k] = samples == 4 && (k & 3) == 3 ? 128 : (unsigned char)((k * 7) % 128);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, pixels, sizeof(pixels), NULL);
    CGColorSpaceRef space = samples == 1 ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(6, 4, 8, (size_t)samples * 8, (size_t)samples * 6, space, (CGBitmapInfo)alpha, provider, NULL, false, kCGRenderingIntentDefault);
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef to = CGImageDestinationCreateWithData(data, type, 1, NULL);
    CGImageDestinationAddImage(to, image, NULL);
    CGImageDestinationFinalize(to);
    CFRelease(to);
    CGImageRelease(image);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
    return data;
}

static void describe(const char *label, CFDataRef data, int values)
{
    NSData *bytes = (NSData *)data;
    printf("%s\n", label);
    show("  rep", [NSBitmapImageRep imageRepWithData:bytes], values);
    show("  first of all", [[NSBitmapImageRep imageRepsWithData:bytes] objectAtIndex:0], values);
    show("  made", [[[NSBitmapImageRep alloc] initWithData:bytes] autorelease], values);
    NSImage *image = [[[NSImage alloc] initWithData:bytes] autorelease];
    show("  of an image", [[image representations] objectAtIndex:0], values);
    show("  again as TIFF", [NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]], values);
    CGImageSourceRef source = CGImageSourceCreateWithData(data, NULL);
    CGImageRef cg = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    show("  of a CGImage", [[[NSBitmapImageRep alloc] initWithCGImage:cg] autorelease], values);
    CGImageRelease(cg);
    CFRelease(source);
    CFRelease(data);
}

static const char *edges(NSBitmapImageRep *rep)
{
    const unsigned char *p = [rep bitmapData], *last = p + [rep bytesPerRow] * ([rep pixelsHigh] - 1);
    int alpha = (int)[rep samplesPerPixel] - 1;
    return p[alpha] ? last[alpha] ? "both" : "top" : last[alpha] ? "bottom" : "neither";
}

@interface Bar : NSView {
  @public
    BOOL flipped;
}
@end
@implementation Bar
- (BOOL)isFlipped { return flipped; }
- (void)drawRect:(NSRect)r
{
    [[NSColor redColor] set];
    NSRectFill(NSMakeRect(0, 0, 8, 2));
}
@end

static void drawn(void)
{
    NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(7, 5)] autorelease];
    [image lockFocus];
    [[NSColor colorWithDeviceRed:1 green:0.5 blue:0 alpha:0.5] set];
    NSRectFill(NSMakeRect(0, 0, 7, 5));
    show("focused", [[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(0, 0, 7, 5)] autorelease], 1);
    show("focused part", [[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(1, 1, 3, 2)] autorelease], 1);
    [image unlockFocus];
    show("drawn as TIFF", [NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]], 1);

    for (int flip = 0; flip < 2; ++flip) {
        image = [[[NSImage alloc] initWithSize:NSMakeSize(4, 4)] autorelease];
        [image setFlipped:flip];
        [image lockFocus];
        [[NSColor redColor] set];
        NSRectFill(NSMakeRect(0, 0, 4, 1));
        printf("flipped image %d: focused %s", flip, edges([[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(0, 0, 4, 4)] autorelease]));
        [image unlockFocus];
        printf(" as TIFF %s\n", edges([NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]]));
    }
    image = [[[NSImage alloc] initWithSize:NSMakeSize(4, 4)] autorelease];
    [image lockFocusFlipped:YES];
    [[NSColor redColor] set];
    NSRectFill(NSMakeRect(0, 0, 4, 1));
    printf("focused flipped: %s", edges([[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(0, 0, 4, 4)] autorelease]));
    [image unlockFocus];
    printf(" as TIFF %s\n", edges([NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]]));

    for (int flip = 0; flip < 2; ++flip) {
        NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 8, 8) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
        [window setBackgroundColor:[NSColor clearColor]];
        [window setOpaque:NO];
        Bar *view = [[[Bar alloc] initWithFrame:NSMakeRect(0, 0, 8, 8)] autorelease];
        view->flipped = flip;
        [window setContentView:view];
        [window display];
        [view lockFocus];
        NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(0, 0, 8, 8)] autorelease];
        [view unlockFocus];
        show("view", rep, 0);
        printf("flipped view %d: %s\n", flip, rep ? edges(rep) : "nothing");
        [window release];
    }

    NSString *text = @"Hill";
    NSDictionary *look = [NSDictionary dictionaryWithObjectsAndKeys:[NSFont fontWithName:@"Helvetica" size:20], NSFontAttributeName,
                                                                    [NSColor whiteColor], NSForegroundColorAttributeName, nil];
    NSSize size = [text sizeWithAttributes:look];
    size = NSMakeSize(ceil(size.width), ceil(size.height));
    image = [[[NSImage alloc] initWithSize:size] autorelease];
    [image lockFocus];
    [text drawAtPoint:NSZeroPoint withAttributes:look];
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(0, 0, size.width, size.height)] autorelease];
    [image unlockFocus];
    int solid = 0, white = 0;
    const unsigned char *p = [rep bitmapData];
    for (int y = 0; y < [rep pixelsHigh]; ++y) {
        for (int x = 0; x < [rep pixelsWide]; ++x) {
            const unsigned char *q = p + y * [rep bytesPerRow] + x * 4;
            solid += q[3] > 250;
            white += q[3] > 250 && q[0] > 250 && q[1] > 250 && q[2] > 250;
        }
    }
    printf("text: as wide as asked %d, samples %d, solid pixels %d, all white %d\n", [rep pixelsWide] == (int)size.width, (int)[rep samplesPerPixel],
           solid > 40 && solid < 200, white == solid);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    describe("png", file(CFSTR("public.png"), 4, kCGImageAlphaNoneSkipLast), 1);
    describe("png with alpha", file(CFSTR("public.png"), 4, kCGImageAlphaLast), 1);
    describe("gray png", file(CFSTR("public.png"), 1, kCGImageAlphaNone), 1);
    describe("tiff", file(CFSTR("public.tiff"), 4, kCGImageAlphaNoneSkipLast), 1);
    describe("premultiplied tiff", file(CFSTR("public.tiff"), 4, kCGImageAlphaPremultipliedLast), 1);
    describe("jpeg", file(CFSTR("public.jpeg"), 4, kCGImageAlphaNoneSkipLast), 0);
    describe("bmp", file(CFSTR("com.microsoft.bmp"), 4, kCGImageAlphaNoneSkipLast), 1);
    describe("tga", file(CFSTR("com.truevision.tga-image"), 4, kCGImageAlphaNoneSkipLast), 1);
    drawn();
    [pool drain];
    return 0;
}
