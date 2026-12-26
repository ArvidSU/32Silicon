// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

@interface Painter : NSView
@end
@implementation Painter
- (void)drawRect:(NSRect)dirty
{
    struct { const NSRect *rects; int guard; } out = {NULL, 41};
    struct { NSInteger count; int guard; } n = {0, 42};
    [self getRectsBeingDrawn:&out.rects count:&n.count];
    printf("draw %g %g %g %g rects %d", dirty.origin.x, dirty.origin.y, dirty.size.width, dirty.size.height, (int)n.count);
    for (int k = 0; k < n.count; ++k) printf(" (%g %g %g %g)", out.rects[k].origin.x, out.rects[k].origin.y, out.rects[k].size.width, out.rects[k].size.height);
    printf(" guards %d %d needs %d %d\n", out.guard, n.guard, [self needsToDrawRect:NSMakeRect(1, 1, 2, 2)], [self needsToDrawRect:NSMakeRect(500, 500, 2, 2)]);
}
@end

@interface Pixels : NSBitmapImageRep
@end
@implementation Pixels
- (id)initWithBitmapDataPlanes:(unsigned char **)planes pixelsWide:(NSInteger)w pixelsHigh:(NSInteger)h bitsPerSample:(NSInteger)b samplesPerPixel:(NSInteger)s hasAlpha:(BOOL)a isPlanar:(BOOL)p
                colorSpaceName:(NSString *)c bytesPerRow:(NSInteger)row bitsPerPixel:(NSInteger)bits
{
    printf("subclass %d by %d\n", (int)w, (int)h);
    return [super initWithBitmapDataPlanes:planes pixelsWide:w pixelsHigh:h bitsPerSample:b samplesPerPixel:s hasAlpha:a isPlanar:p colorSpaceName:c bytesPerRow:row bitsPerPixel:bits];
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    Painter *view = [[Painter alloc] initWithFrame:NSMakeRect(0, 0, 60, 40)];
    NSBitmapImageRep *cache = [view bitmapImageRepForCachingDisplayInRect:[view bounds]];
    [view cacheDisplayInRect:[view bounds] toBitmapImageRep:cache];

    unsigned char one[4 * 3 * 2], red[6], green[6], blue[6];
    for (int k = 0; k < 24; ++k) one[k] = k;
    unsigned char *planes[5] = {one, NULL, NULL, NULL, NULL};
    NSBitmapImageRep *meshed = [[Pixels alloc] initWithBitmapDataPlanes:planes pixelsWide:3 pixelsHigh:2 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace
                                                            bytesPerRow:12 bitsPerPixel:32];
    printf("own memory %d byte %d\n", [meshed bitmapData] == one, [meshed bitmapData][5]);
    one[5] = 99;
    printf("shared %d\n", [meshed bitmapData][5]);
    unsigned char *got[5] = {NULL, NULL, NULL, NULL, NULL};
    [meshed getBitmapDataPlanes:got];
    printf("meshed planes %d %d %d\n", got[0] == one, got[1] != NULL, (int)[meshed bytesPerPlane]);
    NSColor *color = [meshed colorAtX:0 y:0];
    printf("color parts %d\n", (int)[color numberOfComponents]);
    for (int k = 0; k < 6; ++k) red[k] = 10 + k, green[k] = 20 + k, blue[k] = 30 + k;
    unsigned char *three[5] = {red, green, blue, NULL, NULL};
    NSBitmapImageRep *planar = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:three pixelsWide:3 pixelsHigh:2 bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:YES colorSpaceName:NSCalibratedRGBColorSpace
                                                                     bitmapFormat:0 bytesPerRow:3 bitsPerPixel:8];
    [planar getBitmapDataPlanes:got];
    printf("planar %d %d %d %d %d\n", got[0] == red, got[1] == green, got[2] == blue, (int)[planar numberOfPlanes], (int)[planar bytesPerPlane]);
    NSUInteger pixel[4] = {0, 0, 0, 77};
    [planar getPixel:pixel atX:1 y:1];
    printf("pixel %d %d %d guard %d\n", (int)pixel[0], (int)pixel[1], (int)pixel[2], (int)pixel[3]);
    NSBitmapImageRep *owned = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:4 pixelsHigh:4 bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:YES colorSpaceName:NSCalibratedRGBColorSpace
                                                                      bytesPerRow:0 bitsPerPixel:0];
    [owned getBitmapDataPlanes:got];
    printf("owned %d %d %d %d row %d\n", got[0] != NULL, got[1] != got[0], got[2] != NULL, got[3] != NULL, (int)[owned bytesPerRow]);

    const NSTIFFCompression *list = NULL;
    NSInteger count = 0;
    [NSBitmapImageRep getTIFFCompressionTypes:&list count:&count];
    printf("compression %d:", (int)count);
    for (int k = 0; k < count; ++k) printf(" %d", (int)list[k]);
    printf("\n");

    const NSStringEncoding *encodings = [NSString availableStringEncodings];
    int utf8 = 0, roman = 0, total = 0;
    for (; encodings[total]; ++total) utf8 |= encodings[total] == NSUTF8StringEncoding, roman |= encodings[total] == NSMacOSRomanStringEncoding;
    printf("encodings %d %d %d\n", total > 50, utf8, roman);
    const NSWindowDepth *depths = [[NSScreen mainScreen] supportedWindowDepths];
    int found = 0;
    for (int k = 0; depths[k]; ++k) found |= depths[k] == [NSWindow defaultDepthLimit] || NSBitsPerSampleFromDepth(depths[k]) == 8;
    printf("depths %d\n", found);
    const CGFloat *matrix = [[NSFont fontWithName:@"Helvetica" size:14] matrix];
    printf("matrix %g %g %g %g %g %g\n", matrix[0], matrix[1], matrix[2], matrix[3], matrix[4], matrix[5]);
    CIColor *tint = [CIColor colorWithRed:0.25 green:0.5 blue:0.75 alpha:1];
    const CGFloat *parts = [tint components];
    printf("components %d %g %g %g %g\n", (int)[tint numberOfComponents], parts[0], parts[1], parts[2], parts[3]);

    NSTextStorage *storage = [[NSTextStorage alloc] initWithString:@"first line\nsecond line\nthird" attributes:[NSDictionary dictionaryWithObject:[NSFont fontWithName:@"Courier" size:10] forKey:NSFontAttributeName]];
    NSLayoutManager *manager = [NSLayoutManager new];
    NSTextContainer *container = [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300, 1000)];
    [storage addLayoutManager:manager];
    [manager addTextContainer:container];
    struct { NSUInteger count; int guard; } lines = {0, 43};
    NSRectArray rects = [manager rectArrayForCharacterRange:NSMakeRange(2, 15) withinSelectedCharacterRange:NSMakeRange(NSNotFound, 0) inTextContainer:container rectCount:&lines.count];
    printf("text rects %u guard %d:", (unsigned)lines.count, lines.guard);
    for (unsigned k = 0; k < lines.count; ++k) printf(" (%.1f %.0f %.1f %.0f)", rects[k].origin.x, rects[k].origin.y, rects[k].size.width, rects[k].size.height);
    rects = [manager rectArrayForGlyphRange:NSMakeRange(0, 5) withinSelectedGlyphRange:NSMakeRange(NSNotFound, 0) inTextContainer:container rectCount:&lines.count];
    printf(" glyph rects %u %.1f\n", (unsigned)lines.count, rects[0].size.width);

    NSMutableData *data = [NSMutableData data];
    NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:data];
    [archiver encodeBytes:(const uint8_t *)"some bytes" length:10 forKey:@"raw"];
    [archiver encodeRect:NSMakeRect(1, 2, 3, 4) forKey:@"rect"];
    [archiver encodeDouble:1.25 forKey:@"double"];
    [archiver encodeFloat:2.5 forKey:@"float"];
    [archiver encodeInteger:-5 forKey:@"integer"];
    [archiver encodeInt64:5000000000LL forKey:@"big"];
    [archiver encodeSize:NSMakeSize(7, 8) forKey:@"size"];
    int numbers[3] = {4, 5, 6};
    [archiver encodeArrayOfObjCType:"i" count:3 at:numbers];
    [archiver finishEncoding];
    NSKeyedUnarchiver *reader = [[NSKeyedUnarchiver alloc] initForReadingWithData:data];
    struct { NSUInteger length; int guard; } raw = {0, 44};
    const uint8_t *bytes = [reader decodeBytesForKey:@"raw" returnedLength:&raw.length];
    int back[4] = {0, 0, 0, 45};
    [reader decodeArrayOfObjCType:"i" count:3 at:back];
    printf("keyed %u %.10s guard %d %g %g %g %d %lld %g array %d %d %d guard %d\n", (unsigned)raw.length, bytes, raw.guard, [reader decodeRectForKey:@"rect"].size.height, [reader decodeDoubleForKey:@"double"],
           [reader decodeFloatForKey:@"float"], (int)[reader decodeIntegerForKey:@"integer"], [reader decodeInt64ForKey:@"big"], [reader decodeSizeForKey:@"size"].height, back[0], back[1], back[2], back[3]);

    NSBezierPath *path = [NSBezierPath bezierPath];
    NSPoint points[3] = {{1, 2}, {3, 4}, {5, 7}};
    [path appendBezierPathWithPoints:points count:3];
    CGFloat dashes[4] = {1.5, 2.5, 3.5, 66}, phase = 0;
    [path setLineDash:dashes count:3 phase:0.5];
    CGFloat dash_back[4] = {0, 0, 0, 67};
    NSInteger dash_count = 3;
    [path getLineDash:dash_back count:&dash_count phase:&phase];
    printf("dash %d %g %g %g %g guard %g\n", (int)dash_count, dash_back[0], dash_back[1], dash_back[2], phase, dash_back[3]);
    NSPoint corner[3];
    NSBezierPathElement element = [path elementAtIndex:2 associatedPoints:corner];
    printf("path %d %g %g bounds %g %g\n", (int)element, corner[0].x, corner[0].y, [path bounds].size.width, [path bounds].size.height);
    NSRect some[2] = {{{0, 0}, {5, 5}}, {{10, 10}, {5, 5}}};
    NSBezierPath *boxes = [NSBezierPath bezierPath];
    for (int k = 0; k < 2; ++k) [boxes appendBezierPathWithRect:some[k]];
    printf("boxes %d %g\n", (int)[boxes elementCount], [boxes bounds].size.width);
    CGFloat positions[3] = {0, 0.5, 1};
    NSGradient *gradient = [[NSGradient alloc] initWithColors:[NSArray arrayWithObjects:[NSColor redColor], [NSColor greenColor], [NSColor blueColor], nil] atLocations:positions colorSpace:[NSColorSpace genericRGBColorSpace]];
    NSColor *middle = nil;
    CGFloat where = 0;
    [gradient getColor:&middle location:&where atIndex:1];
    printf("gradient %d %g %d\n", (int)[gradient numberOfColorStops], where, middle != nil);
    unichar text[8] = {0};
    [@"characters" getCharacters:text range:NSMakeRange(2, 5)];
    printf("unichars %c%c%c%c%c\n", text[0], text[1], text[2], text[3], text[4]);
    NSUInteger indexes[5] = {0, 0, 0, 0, 88};
    NSMutableIndexSet *set = [NSMutableIndexSet indexSetWithIndexesInRange:NSMakeRange(3, 3)];
    [set addIndex:20];
    NSRange within = {0, 100};
    NSUInteger filled = [set getIndexes:indexes maxCount:4 inIndexRange:&within];
    printf("indexes %d: %d %d %d %d guard %d left %d %d\n", (int)filled, (int)indexes[0], (int)indexes[1], (int)indexes[2], (int)indexes[3], (int)indexes[4], (int)within.location, (int)within.length);
    NSIndexPath *route = [NSIndexPath indexPathWithIndexes:indexes length:3];
    NSUInteger steps[4] = {0, 0, 0, 89};
    [route getIndexes:steps];
    printf("index path %d: %d %d %d guard %d\n", (int)[route length], (int)steps[0], (int)steps[1], (int)steps[2], (int)steps[3]);
    id objects[3] = {@"x", @"y", @"z"}, out[4] = {nil, nil, nil, (id)0x55};
    NSArray *array = [NSArray arrayWithObjects:objects count:3];
    [array getObjects:out];
    printf("objects %d %d guard %d", out[0] == objects[0], [out[2] isEqual:@"z"], (int)out[3]);
    [array getObjects:out range:NSMakeRange(1, 1)];
    printf(" range %s\n", [out[0] UTF8String]);
    NSDictionary *dictionary = [NSDictionary dictionaryWithObjects:objects forKeys:objects count:3];
    id keys[3], values[3];
    [dictionary getObjects:values andKeys:keys];
    printf("dictionary %d\n", [keys[0] isEqual:values[0]] && [keys[2] isEqual:values[2]]);
    [pool drain];
    return 0;
}
