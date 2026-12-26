// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>

static unsigned sum(const void *p, size_t n)
{
    unsigned s = 0;
    for (size_t k = 0; k < n; ++k) s = s * 31 + ((const unsigned char *)p)[k];
    return s;
}

static void churn(void)
{
    void *kept[64];
    for (int k = 0; k < 64; ++k) memset(kept[k] = malloc((size_t)(16 << (k % 14))), 0xaa, (size_t)(16 << (k % 14)));
    for (int k = 0; k < 64; ++k) free(kept[k]);
}

static void held(const char *what, NSData *data)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    const void *first = [data bytes];
    unsigned before = sum(first, [data length]);
    [pool drain];
    churn();
    pool = [[NSAutoreleasePool alloc] init];
    printf("%s: %lu bytes, same pointer %d same content %d\n", what, (unsigned long)[data length], [data bytes] == first, sum(first, [data length]) == before);
    [pool drain];
}

static void written(const char *what, NSMutableData *data)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [data setLength:64];
    char *p = [data mutableBytes];
    memset(p, 'a', 64);
    printf("%s: seen %.4s", what, (const char *)[[data subdataWithRange:NSMakeRange(60, 4)] bytes] ? [[[[NSString alloc] initWithData:[data subdataWithRange:NSMakeRange(60, 4)] encoding:NSASCIIStringEncoding] autorelease] UTF8String] : "");
    char out[5] = "";
    [data getBytes:out length:4];
    printf(" got %s same %d", out, [data mutableBytes] == p);
    p[0] = 'b';
    [data getBytes:out length:4];
    printf(" then %s", out);
    [data appendBytes:"tail" length:4];
    p = [data mutableBytes];
    p[1] = 'c';
    NSData *copy = [NSData dataWithData:data];
    p[2] = 'd';
    [copy getBytes:out length:4];
    printf(" copy %s", out);
    [data setLength:8];
    printf(" short %.8s", (const char *)[data bytes]);
    [data setLength:12];
    p = [data mutableBytes];
    printf(" zero %d%d", p[8], p[11]);
    [data increaseLengthBy:100000];
    p = [data mutableBytes];
    p[100011] = 'z';
    [data replaceBytesInRange:NSMakeRange(0, 4) withBytes:NULL length:0];
    printf(" big %lu %c", (unsigned long)[data length], ((const char *)[data bytes])[100007]);
    [data resetBytesInRange:NSMakeRange(100007, 1)];
    [data appendData:copy];
    printf(" reset %d all %lu kind %d\n", ((const char *)[data bytes])[100007], (unsigned long)[data length], [data isKindOfClass:[NSMutableData class]]);
    [data setData:[NSData dataWithBytes:"new" length:3]];
    [pool drain];
    churn();
    printf("  later %.3s %lu", (const char *)[data bytes], (unsigned long)[data length]);
    CFDataAppendBytes((CFMutableDataRef)data, (const UInt8 *)"cf", 2);
    ((char *)CFDataGetMutableBytePtr((CFMutableDataRef)data))[0] = 'N';
    printf(" as cf %.5s %ld", (const char *)[data bytes], (long)CFDataGetLength((CFDataRef)data));
    NSMutableData *again = [[data mutableCopy] autorelease];
    ((char *)[again mutableBytes])[1] = 'E';
    printf(" copied %.5s from %.5s equal %d\n", (const char *)[again bytes], (const char *)[data bytes], [again isEqual:data]);
}

static void pixel(const char *what, NSBitmapImageRep *rep, NSInteger x, NSInteger y)
{
    NSUInteger v[5] = {0};
    [rep getPixel:v atX:x y:y];
    printf(" %s %lu,%lu,%lu,%lu", what, (unsigned long)v[0], (unsigned long)v[1], (unsigned long)v[2], (unsigned long)v[3]);
}

static NSBitmapImageRep *tight(void)
{
    return [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:4 pixelsHigh:4 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
                                                      isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:16 bitsPerPixel:32] autorelease];
}

static NSBitmapImageRep *blank(int wide, int high, BOOL planar)
{
    return [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:wide pixelsHigh:high bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
                                                      isPlanar:planar colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0] autorelease];
}

static void images(void)
{
    static const int sizes[][2] = {{1, 1}, {3, 2}, {5, 5}, {16, 4}, {33, 7}, {100, 3}};
    for (int k = 0; k < 6; ++k)
        for (int planar = 0; planar < 2; ++planar) {
            NSBitmapImageRep *r = blank(sizes[k][0], sizes[k][1], planar);
            printf("%dx%d planar %d: row %ld plane %ld bits %ld planes %ld\n", sizes[k][0], sizes[k][1], planar, (long)[r bytesPerRow], (long)[r bytesPerPlane], (long)[r bitsPerPixel], (long)[r numberOfPlanes]);
        }
    NSBitmapImageRep *grey = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:13 pixelsHigh:3 bitsPerSample:1 samplesPerPixel:1 hasAlpha:NO
                                                                       isPlanar:NO colorSpaceName:NSDeviceWhiteColorSpace bytesPerRow:0 bitsPerPixel:0] autorelease];
    printf("one bit row %ld bits %ld", (long)[grey bytesPerRow], (long)[grey bitsPerPixel]);
    grey = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:13 pixelsHigh:3 bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO
                                                      isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:0 bitsPerPixel:0] autorelease];
    printf(" rgb row %ld bits %ld", (long)[grey bytesPerRow], (long)[grey bitsPerPixel]);
    grey = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:13 pixelsHigh:3 bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO
                                                      isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:64 bitsPerPixel:32] autorelease];
    printf(" rgbx row %ld bits %ld\n", (long)[grey bytesPerRow], (long)[grey bitsPerPixel]);

    NSBitmapImageRep *rep = [tight() retain];
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    unsigned char *p = [rep bitmapData];
    int zero = 1;
    for (int k = 0; k < 64; ++k) zero &= p[k] == 0;
    printf("starts empty %d", zero);
    memset(p, 255, 64);
    p[0] = 10, p[1] = 20, p[2] = 30;
    pixel("written", rep, 0, 0);
    NSUInteger v[4] = {40, 50, 60, 255};
    [rep setPixel:v atX:1 y:0];
    printf(" set %d,%d,%d,%d", p[4], p[5], p[6], p[7]);
    [pool drain];
    churn();
    pool = [[NSAutoreleasePool alloc] init];
    p[8] = 70;
    pixel("later", rep, 2, 0);
    printf(" same %d\n", [rep bitmapData] == p);
    NSBitmapImageRep *twin = [[rep copy] autorelease];
    p[0] = 99;
    pixel("copy", twin, 0, 0);
    pixel("own", rep, 0, 0);
    unsigned char *planes[5];
    [rep getBitmapDataPlanes:planes];
    printf(" planes %d %d\n", planes[0] == p, planes[1] == NULL);

    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    [[NSColor colorWithDeviceRed:0 green:1 blue:0 alpha:1] set];
    NSRectFill(NSMakeRect(0, 0, 2, 2));
    [[NSGraphicsContext currentContext] flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    p = [rep bitmapData];
    printf("drawn %d,%d,%d,%d kept %d,%d,%d,%d\n", p[48], p[49], p[50], p[51], p[0], p[1], p[2], p[3]);

    NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(4, 4)] autorelease];
    [image addRepresentation:rep];
    p = [rep bitmapData];
    memset(p, 0, 64);
    for (int k = 0; k < 16; ++k) p[4 * k + 2] = p[4 * k + 3] = 255;
    NSBitmapImageRep *target = tight();
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:target]];
    [image drawInRect:NSMakeRect(0, 0, 4, 4) fromRect:NSZeroRect operation:NSCompositeCopy fraction:1];
    [NSGraphicsContext restoreGraphicsState];
    pixel("image drew", target, 1, 1);
    CGImageRef cg = [rep CGImage];
    printf(" cg %ldx%ld row %ld\n", (long)CGImageGetWidth(cg), (long)CGImageGetHeight(cg), (long)CGImageGetBytesPerRow(cg));

    p = [rep bitmapData];
    memset(p, 0, 64);
    for (int k = 0; k < 16; ++k) p[4 * k] = (unsigned char)(k * 16), p[4 * k + 3] = 255;
    NSData *png = [rep representationUsingType:NSPNGFileType properties:nil], *tiff = [rep TIFFRepresentation];
    NSBitmapImageRep *loaded = [[NSBitmapImageRep alloc] initWithData:png], *other = [[NSBitmapImageRep imageRepWithData:tiff] retain];
    printf("loaded %ldx%ld row %ld bits %ld samples %ld alpha %d", (long)[loaded pixelsWide], (long)[loaded pixelsHigh], (long)[loaded bytesPerRow], (long)[loaded bitsPerPixel], (long)[loaded samplesPerPixel], [loaded hasAlpha]);
    unsigned char *q = [loaded bitmapData], *t = [other bitmapData];
    printf(" %d %d %d tiff row %ld %d %d %d", q[0], q[4], q[3], (long)[other bytesPerRow], t[0], t[4], t[3]);
    [pool drain];
    churn();
    pool = [[NSAutoreleasePool alloc] init];
    printf(" later %d %d %d same %d\n", q[0], q[4], q[60], [loaded bitmapData] == q);
    q[4] = 200;
    t[4] = 201;
    pixel("changed", loaded, 1, 0);
    pixel("tiff", other, 1, 0);
    target = tight();
    q[4] = 202;
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:target]];
    [loaded drawInRect:NSMakeRect(0, 0, 4, 4)];
    [NSGraphicsContext restoreGraphicsState];
    NSUInteger drawn[4];
    [target getPixel:drawn atX:1 y:0];
    printf(" drew %d", drawn[0] > 190 && drawn[0] < 215);
    [loaded setPixel:v atX:2 y:0];
    q = [loaded bitmapData];
    printf(" set %d,%d,%d", q[8], q[9], q[10]);
    NSBitmapImageRep *third = [[loaded copy] autorelease];
    pixel("copy", third, 1, 0);
    printf("\n");
    [loaded release];
    [other release];
    [rep release];
    [pool drain];
}

static void *bytes(const char *s, size_t n)
{
    void *p = malloc(n);
    memcpy(p, s, n);
    return p;
}

static void given(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    static const unichar wide[] = {'w', 0x4e2d, 'x'};
    NSData *d[6] = {[NSData dataWithBytesNoCopy:bytes("one!", 4) length:4], [NSData dataWithBytesNoCopy:bytes("two!", 4) length:4 freeWhenDone:YES],
                    [[[NSData alloc] initWithBytesNoCopy:bytes("three", 5) length:5] autorelease], [[[NSData alloc] initWithBytesNoCopy:bytes("four", 4) length:4 freeWhenDone:YES] autorelease],
                    [NSMutableData dataWithBytesNoCopy:bytes("five", 4) length:4], [[[NSMutableData alloc] initWithBytesNoCopy:bytes("six", 3) length:3 freeWhenDone:YES] autorelease]};
    for (int k = 0; k < 6; ++k) printf("%.*s ", (int)[d[k] length], (const char *)[d[k] bytes]);
    [(NSMutableData *)d[4] appendBytes:"+5" length:2];
    printf("%.*s\n", (int)[d[4] length], (const char *)[d[4] bytes]);
    NSString *s[4] = {[[[NSString alloc] initWithBytesNoCopy:bytes("caf\xc3\xa9", 5) length:5 encoding:NSUTF8StringEncoding freeWhenDone:YES] autorelease],
                      [[[NSString alloc] initWithCharactersNoCopy:bytes((const char *)wide, 6) length:3 freeWhenDone:YES] autorelease],
                      [[[NSString alloc] initWithCStringNoCopy:bytes("plain", 5) length:5 freeWhenDone:YES] autorelease],
                      [[[NSMutableString alloc] initWithBytesNoCopy:bytes("change", 6) length:6 encoding:NSASCIIStringEncoding freeWhenDone:YES] autorelease]};
    [(NSMutableString *)s[3] appendString:@"d"];
    for (int k = 0; k < 4; ++k) printf("%s ", [s[k] UTF8String]);
    char *bad = bytes("\xff\xfe", 2);
    printf("bad %d", [[NSString alloc] initWithBytesNoCopy:bad length:2 encoding:NSUTF8StringEncoding freeWhenDone:YES] != nil);
    [pool drain];
    churn();
    printf(" gone\n");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    char big[5000];
    for (int k = 0; k < 5000; ++k) big[k] = (char)(k * 7);
    held("small", [[NSData alloc] initWithBytes:"0123456789" length:10]);
    held("big", [[NSData alloc] initWithBytes:big length:5000]);
    held("text", [[@"some text turned into data, long enough" dataUsingEncoding:NSUTF16StringEncoding] retain]);
    held("list", [[NSPropertyListSerialization dataFromPropertyList:[NSArray arrayWithObjects:@"a", @"b", nil] format:NSPropertyListBinaryFormat_v1_0 errorDescription:NULL] retain]);
    held("mutable", [[NSMutableData alloc] initWithBytes:big length:5000]);
    held("part", [[[NSData dataWithBytes:big length:5000] subdataWithRange:NSMakeRange(100, 2000)] retain]);
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"s32-memory-%d", (int)getpid()]];
    printf("file %d\n", [[NSData dataWithBytes:big length:5000] writeToFile:path atomically:YES]);
    held("read", [[NSData alloc] initWithContentsOfFile:path]);
    held("mapped", [[NSData alloc] initWithContentsOfMappedFile:path]);
    written("alloc init", [[NSMutableData alloc] init]);
    written("data", [NSMutableData data]);
    written("capacity", [NSMutableData dataWithCapacity:10]);
    written("length", [NSMutableData dataWithLength:10]);
    written("bytes", [NSMutableData dataWithBytes:"1234" length:4]);
    written("file", [NSMutableData dataWithContentsOfFile:path]);
    written("copy", [[[NSData dataWithBytes:big length:50] mutableCopy] autorelease]);
    written("init capacity", [[NSMutableData alloc] initWithCapacity:3000]);
    written("init length", [[NSMutableData alloc] initWithLength:3000]);
    written("init data", [[NSMutableData alloc] initWithData:[NSData dataWithBytes:big length:50]]);
    unlink([path fileSystemRepresentation]);
    given();
    images();
    [pool drain];
    printf("done\n");
    return 0;
}
