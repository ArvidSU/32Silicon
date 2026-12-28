#import <AppKit/AppKit.h>
#include <objc/runtime.h>

#include "window_surface.h"
#include "bridge.h"
#include "handles.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int s32_image_packs(CGImageRef image)
{
    if (!image || CGImageGetBitsPerComponent(image) != 8 || CGImageGetBitsPerPixel(image) != 32) return 0;
    CGBitmapInfo info = CGImageGetBitmapInfo(image), order = info & kCGBitmapByteOrderMask;
    if ((info & kCGBitmapAlphaInfoMask) != kCGImageAlphaNoneSkipLast || (order && order != kCGBitmapByteOrder32Big)) return 0;
    CFStringRef type = CGImageGetUTType(image);
    return type && !CFEqual(type, CFSTR("public.jpeg")) && !CFEqual(type, CFSTR("com.microsoft.bmp")) &&
           !CFEqual(type, CFSTR("com.compuserve.gif"));
}

int s32_image_pads(CGImageRef image)
{
    if (!image || CGImageGetBitsPerComponent(image) != 8 || CGImageGetBitsPerPixel(image) != 32) return 0;
    CGBitmapInfo info = CGImageGetBitmapInfo(image), order = info & kCGBitmapByteOrderMask;
    if ((info & kCGBitmapAlphaInfoMask) != kCGImageAlphaNoneSkipLast || (order && order != kCGBitmapByteOrder32Big)) return 0;
    CFStringRef type = CGImageGetUTType(image);
    return type && CFEqual(type, CFSTR("com.microsoft.bmp"));
}

CGBitmapInfo s32_image_info(CGImageRef image)
{
    CGBitmapInfo info = CGImageGetBitmapInfo(image);
    int natural = image && CGImageGetBitsPerPixel(image) == 32 && (info & kCGBitmapByteOrderMask) == kCGBitmapByteOrder32Big;
    return natural && CGImageGetUTType(image) ? info & ~(CGBitmapInfo)kCGBitmapByteOrderMask : info;
}

static char incremental;

void s32_image_source_grows(CGImageSourceRef source, int started)
{
    objc_setAssociatedObject((id)source, &incremental, started ? @"started" : @"empty", OBJC_ASSOCIATION_RETAIN);
}

int s32_image_source_status(CGImageSourceRef source)
{
    int status = CGImageSourceGetStatus(source);
    if (!source || status != kCGImageStatusInvalidData || CGImageSourceGetType(source)) return status;
    NSString *state = objc_getAssociatedObject((id)source, &incremental);
    if (!state) return kCGImageStatusUnknownType;
    return [state isEqualToString:@"empty"] ? kCGImageStatusUnexpectedEOF : kCGImageStatusReadingHeader;
}

static void pack(uint8_t *to, const uint8_t *from, size_t width)
{
    for (size_t x = 0; x < width; ++x, to += 3, from += 4) {
        to[0] = from[0];
        to[1] = from[1];
        to[2] = from[2];
    }
}

CGDataProviderRef s32_image_packed_provider(CGImageRef image)
{
    static char key;
    size_t each = s32_image_packs(image) ? 3 : 4;
    @synchronized((id)image) {
        CGDataProviderRef source = CGImageGetDataProvider(image);
        NSArray *known = objc_getAssociatedObject((id)image, &key);
        if ([known firstObject] == (id)source) return (CGDataProviderRef)[known lastObject];
        CFDataRef data = CGDataProviderCopyData(source);
        size_t width = CGImageGetWidth(image), height = CGImageGetHeight(image), row = CGImageGetBytesPerRow(image);
        if (!data || (size_t)CFDataGetLength(data) < row * (height - 1) + width * 4) {
            if (data) CFRelease(data);
            return NULL;
        }
        CFMutableDataRef packed = CFDataCreateMutable(NULL, 0);
        CFDataSetLength(packed, (CFIndex)(each == 3 ? width * 3 * height : row * height));
        uint8_t *to = CFDataGetMutableBytePtr(packed);
        const uint8_t *from = CFDataGetBytePtr(data);
        for (size_t y = 0; y < height; ++y, from += row) {
            if (each == 3) pack(to + y * width * 3, from, width);
            else for (size_t x = 0; x < width; ++x) {
                memcpy(to + y * row + 4 * x, from + 4 * x, 3);
                to[y * row + 4 * x + 3] = 0xff;
            }
        }
        CFRelease(data);
        CGDataProviderRef provider = CGDataProviderCreateWithCFData(packed);
        CFRelease(packed);
        NSArray *pair = [[NSArray alloc] initWithObjects:(id)source, (id)provider, nil];
        objc_setAssociatedObject((id)image, &key, pair, OBJC_ASSOCIATION_RETAIN);
        [pair release];
        CGDataProviderRelease(provider);
        return provider;
    }
}

static BOOL fill_from_table(uint8_t *to, NSInteger to_row, CGImageRef image, CGColorSpaceRef space)
{
    uint8_t table[256 * 3] = {0};
    size_t count = CGColorSpaceGetColorTableCount(space), width = CGImageGetWidth(image), height = CGImageGetHeight(image);
    size_t row = CGImageGetBytesPerRow(image);
    if (count > 256 || CGImageGetBitsPerPixel(image) != 8) return NO;
    CGColorSpaceGetColorTable(space, table);
    CFDataRef data = CGDataProviderCopyData(CGImageGetDataProvider(image));
    BOOL ok = data && (size_t)CFDataGetLength(data) >= row * (height - 1) + width;
    for (size_t y = 0; ok && y < height; ++y) {
        const uint8_t *from = CFDataGetBytePtr(data) + y * row;
        for (size_t x = 0; x < width; ++x) memcpy(to + y * (size_t)to_row + x * 3, table + from[x] * 3, 3);
    }
    if (data) CFRelease(data);
    return ok;
}

static id packed_rep(id candidate)
{
    if (!candidate || object_getClass(candidate) != [NSBitmapImageRep class]) return candidate;
    NSBitmapImageRep *rep = candidate;
    if ([rep hasAlpha] || [rep bitsPerSample] != 8 || [rep samplesPerPixel] != 3 || [rep isPlanar] || [rep bitmapFormat]) return rep;
    if ([rep valueForProperty:NSImageFrameCount]) return rep;
    CGImageRef image = [rep CGImage];
    CGColorSpaceRef space = image ? CGImageGetColorSpace(image) : NULL, base = space ? CGColorSpaceGetBaseColorSpace(space) : NULL;
    BOOL indexed = space && CGColorSpaceGetModel(space) == kCGColorSpaceModelIndexed && CGImageGetUTType(image) &&
                   CGColorSpaceGetModel(base) == kCGColorSpaceModelRGB;
    if (!indexed && !s32_image_packs(image)) return rep;
    NSInteger width = [rep pixelsWide], height = [rep pixelsHigh];
    NSBitmapImageRep *made = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:width pixelsHigh:height
        bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace
        bytesPerRow:width * 3 bitsPerPixel:24];
    uint8_t *to = [made bitmapData];
    if (!to) {
        [made release];
        return rep;
    }
    if (indexed) {
        if (!fill_from_table(to, [made bytesPerRow], image, space)) {
            [made release];
            return rep;
        }
    } else {
        CFDataRef data = CGDataProviderCopyData(CGImageGetDataProvider(image));
        size_t row = CGImageGetBytesPerRow(image);
        if (!data || (size_t)CFDataGetLength(data) < row * (size_t)(height - 1) + (size_t)width * 4) {
            if (data) CFRelease(data);
            [made release];
            return rep;
        }
        for (NSInteger y = 0; y < height; ++y) pack(to + y * [made bytesPerRow], CFDataGetBytePtr(data) + (size_t)y * row, (size_t)width);
        CFRelease(data);
    }
    NSColorSpace *tag = [[[NSColorSpace alloc] initWithCGColorSpace:indexed ? base : space] autorelease];
    NSBitmapImageRep *tagged = tag ? [made bitmapImageRepByRetaggingWithColorSpace:tag] : nil;
    NSBitmapImageRep *result = tagged ? [tagged retain] : [made retain];
    [made release];
    [result setSize:[rep size]];
    [result setOpaque:[rep isOpaque]];
    for (NSBitmapImageRepPropertyKey property in @[NSImageCompressionMethod, NSImageCompressionFactor, NSImageGamma, NSImageColorSyncProfileData, NSImageEXIFData]) {
        id value = [rep valueForProperty:property];
        if (value) [result setProperty:property withValue:value];
    }
    return [result autorelease];
}

static NSArray *packed_reps(NSArray *reps)
{
    NSMutableArray *out = nil;
    for (NSUInteger k = 0; k < [reps count]; ++k) {
        id rep = [reps objectAtIndex:k], packed = packed_rep(rep);
        if (packed != rep && !out) out = [[reps mutableCopy] autorelease];
        if (packed != rep) [out replaceObjectAtIndex:k withObject:packed];
    }
    return out ? out : reps;
}

static id started(id rep)
{
    id packed = packed_rep(rep);
    if (packed == rep) return rep;
    [packed retain];
    [rep release];
    return packed;
}

static char upside_down;

static NSBitmapImageRep *drawn_rep(NSInteger width, NSInteger height, BOOL flip, void (^draw)(NSRect all))
{
    if (width <= 0 || height <= 0) return nil;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:width pixelsHigh:height
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:width * 4 bitsPerPixel:32];
    if (!rep) return nil;
    memset([rep bitmapData], 0, (size_t)([rep bytesPerRow] * height));
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    [[NSGraphicsContext currentContext] setImageInterpolation:NSImageInterpolationHigh];
    if (flip) {
        NSAffineTransform *turn = [NSAffineTransform transform];
        [turn translateXBy:0 yBy:height];
        [turn scaleXBy:1 yBy:-1];
        [turn concat];
    }
    draw(NSMakeRect(0, 0, width, height));
    [[NSGraphicsContext currentContext] flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    NSBitmapImageRep *tagged = [rep bitmapImageRepByRetaggingWithColorSpace:[NSColorSpace sRGBColorSpace]];
    NSBitmapImageRep *result = tagged ? tagged : rep;
    [result retain];
    [rep release];
    return [result autorelease];
}

static BOOL snapshot(NSImageRep *rep)
{
    return rep && ![rep isKindOfClass:[NSBitmapImageRep class]] && [rep pixelsWide] > 0 && [rep bitsPerSample] > 0;
}

@implementation NSImageRep (S32Guest)
+ (id)s32_guestImageRepWithContentsOfFile:(NSString *)path { return packed_rep([self imageRepWithContentsOfFile:path]); }
+ (id)s32_guestImageRepWithContentsOfURL:(NSURL *)url { return packed_rep([self imageRepWithContentsOfURL:url]); }
+ (id)s32_guestImageRepsWithContentsOfFile:(NSString *)path { return packed_reps([self imageRepsWithContentsOfFile:path]); }
+ (id)s32_guestImageRepsWithContentsOfURL:(NSURL *)url { return packed_reps([self imageRepsWithContentsOfURL:url]); }
@end

@implementation NSBitmapImageRep (S32Guest)
+ (id)s32_guestImageRepWithData:(NSData *)data { return packed_rep([self imageRepWithData:data]); }
+ (id)s32_guestImageRepsWithData:(NSData *)data { return packed_reps([self imageRepsWithData:data]); }

- (id)s32_guestInitWithData:(NSData *)data
{
    IMP init = [NSBitmapImageRep instanceMethodForSelector:@selector(initWithData:)];
    return started(((id (*)(id, SEL, NSData *))init)(self, @selector(initWithData:), data));
}

- (id)s32_guestInitWithCGImage:(CGImageRef)image
{
    IMP init = [NSBitmapImageRep instanceMethodForSelector:@selector(initWithCGImage:)];
    return started(((id (*)(id, SEL, CGImageRef))init)(self, @selector(initWithCGImage:), image));
}

- (id)s32_guestInitWithFocusedViewRect:(NSRect)rect
{
    IMP init = [NSBitmapImageRep instanceMethodForSelector:@selector(initWithFocusedViewRect:)];
    NSView *view = [NSView focusView];
    NSGraphicsContext *context = [NSGraphicsContext currentContext];
    BOOL flip = context && objc_getAssociatedObject(context, &upside_down);
    Class class = object_getClass(self);
    NSInteger width = (NSInteger)ceil(rect.size.width), height = (NSInteger)ceil(rect.size.height);
    NSGraphicsContext *beneath = s32_window_surface_beneath([view window]);
    if (beneath) [NSGraphicsContext setCurrentContext:beneath];
    NSBitmapImageRep *rep = ((id (*)(id, SEL, NSRect))init)(self, @selector(initWithFocusedViewRect:), rect);
    if (beneath) [NSGraphicsContext setCurrentContext:context];
    if (class != [NSBitmapImageRep class] || width <= 0 || height <= 0) return rep;
    BOOL covered = s32_window_has_surface([view window]);
    if (rep && !covered && !flip && [rep bitsPerSample] == 8 && [rep pixelsWide] == width && [rep pixelsHigh] == height) return rep;
    if (!rep && !view) return nil;
    NSBitmapImageRep *plain;
    if (rep && !covered) {
        plain = drawn_rep(width, height, flip, ^(NSRect all) {
            [rep drawInRect:all fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:NO hints:nil];
        });
    } else {
        NSBitmapImageRep *shown = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:width pixelsHigh:height
            bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
            bytesPerRow:width * 4 bitsPerPixel:32] autorelease];
        NSView *all = covered ? [[view window] contentView] : view; /* the surface is in the content view */
        if (![view isDescendantOf:all]) all = view;
        [all cacheDisplayInRect:[view convertRect:rect toView:all] toBitmapImageRep:shown];
        NSColor *behind = [[view window] isOpaque] ? [[view window] backgroundColor] : nil;
        plain = drawn_rep(width, height, NO, ^(NSRect all) {
            if (behind) {
                [behind set];
                NSRectFill(all);
            }
            [shown drawInRect:all];
        });
    }
    if (!plain) return rep;
    [plain retain];
    [rep release];
    return plain;
}
@end

@implementation NSImage (S32GuestReps)
static char focus_key;

static void note_focus(NSImage *image, int change)
{
    objc_setAssociatedObject(image, &focus_key, [NSNumber numberWithInt:[objc_getAssociatedObject(image, &focus_key) intValue] + change], OBJC_ASSOCIATION_RETAIN);
}

- (void)s32_guestLockFocusFlipped:(BOOL)flipped
{
    [self lockFocusFlipped:flipped];
    note_focus(self, 1);
}

- (void)s32_guestUnlockFocus
{
    if ([objc_getAssociatedObject(self, &focus_key) intValue] < 1) return;
    note_focus(self, -1);
    [self unlockFocus];
}

- (void)s32_guestLockFocus
{
    [self lockFocus];
    note_focus(self, 1);
    if ([self isFlipped]) objc_setAssociatedObject([NSGraphicsContext currentContext], &upside_down, @"", OBJC_ASSOCIATION_RETAIN);
}

- (void)s32_packReps
{
    NSArray *reps = [self representations], *packed = packed_reps(reps);
    if (packed == reps) return;
    reps = [[reps copy] autorelease];
    NSSize size = [self size];
    for (NSImageRep *rep in reps) [self removeRepresentation:rep];
    [self addRepresentations:packed];
    [self setSize:size];
}

- (NSBitmapImageRep *)s32_snapshotRep
{
    NSArray *reps = [self representations];
    NSImageRep *rep = [reps count] == 1 ? [reps objectAtIndex:0] : nil;
    NSSize size = [self size];
    if (!snapshot(rep)) return nil;
    return drawn_rep((NSInteger)ceil(size.width), (NSInteger)ceil(size.height), [self isFlipped], ^(NSRect all) {
        [rep drawInRect:all fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:NO hints:nil];
    });
}

- (NSData *)s32_guestTIFFRepresentation
{
    NSBitmapImageRep *rep = [self s32_snapshotRep];
    return rep ? [rep TIFFRepresentation] : [self TIFFRepresentation];
}

- (CGImageRef)s32_guestCGImageForProposedRect:(NSRect *)rect context:(NSGraphicsContext *)context hints:(NSDictionary *)hints
{
    NSRect asked = rect ? *rect : NSZeroRect;
    CGImageRef image = [self CGImageForProposedRect:rect context:context hints:hints];
    /* The program's own image comes back as itself: DiRT 3 releases it once too often, which a copy would not survive. */
    if (image && handle_existing(image)) return image;
    NSBitmapImageRep *rep = [self s32_snapshotRep];
    if (!rep) return image;
    if (rect) *rect = asked;
    return [rep CGImage];
}

- (NSArray *)s32_guestRepresentations
{
    [self s32_packReps];
    return [self representations];
}

- (NSImageRep *)s32_guestBestRepresentationForDevice:(NSDictionary *)device
{
    [self s32_packReps];
    return [self bestRepresentationForDevice:device];
}

- (NSImageRep *)s32_guestBestRepresentationForRect:(NSRect)rect context:(NSGraphicsContext *)context hints:(NSDictionary *)hints
{
    [self s32_packReps];
    return [self bestRepresentationForRect:rect context:context hints:hints];
}
@end
