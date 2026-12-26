#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

// The 10.4 to 10.6 SDKs that 32-bit apps were built with; today's SDK gives i386 the arm64 values.
enum { OLD_LEFT = 0, OLD_RIGHT = 1, OLD_CENTER = 2, OLD_JUSTIFIED = 3, OLD_NATURAL = 4 };
enum { WIDTH = 200, HEIGHT = 30 };

static const char *placement(int alignment)
{
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:WIDTH pixelsHigh:HEIGHT
                                                                bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
                                                                     isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                  bytesPerRow:WIDTH * 4 bitsPerPixel:32];
    memset([rep bitmapData], 0, WIDTH * HEIGHT * 4);
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    NSMutableParagraphStyle *style = [[NSMutableParagraphStyle alloc] init];
    [style setAlignment:alignment];
    NSDictionary *attributes = [NSDictionary dictionaryWithObjectsAndKeys:style, NSParagraphStyleAttributeName,
                                                                          [NSFont systemFontOfSize:18], NSFontAttributeName,
                                                                          [NSColor blackColor],
                                                                          NSForegroundColorAttributeName, nil];
    [@"MMM" drawInRect:CGRectMake(0, 0, WIDTH, HEIGHT) withAttributes:attributes];
    [NSGraphicsContext restoreGraphicsState];
    [style release];
    int left = WIDTH, right = -1;
    const unsigned char *data = [rep bitmapData];
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x)
            if (data[(y * WIDTH + x) * 4 + 3] > 64) {
                if (x < left) left = x;
                if (x > right) right = x;
            }
    [rep release];
    if (right < 0) return "nothing drawn";
    int gap_left = left, gap_right = WIDTH - 1 - right;
    if (gap_left < 8) return "left";
    if (gap_right < 8) return "right";
    return abs(gap_left - gap_right) < 8 ? "centred" : "elsewhere";
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    printf("drawn: left %s, right %s, centre %s\n", placement(OLD_LEFT), placement(OLD_RIGHT), placement(OLD_CENTER));

    NSMutableParagraphStyle *style = [[NSMutableParagraphStyle alloc] init];
    printf("paragraph style:");
    for (int k = OLD_LEFT; k <= OLD_NATURAL; ++k) {
        [style setAlignment:k];
        printf(" %d", (int)[style alignment]);
    }
    printf("\n");
    NSTextTab *tab = [[NSTextTab alloc] initWithTextAlignment:OLD_CENTER location:40 options:[NSDictionary dictionary]];
    printf("text tab %d\n", (int)[tab alignment]);

    NSTextFieldCell *cell = [[NSTextFieldCell alloc] initTextCell:@"title"];
    [cell setAlignment:OLD_RIGHT];
    NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    [field setAlignment:OLD_CENTER];
    printf("cell %d, field %d\n", (int)[cell alignment], (int)[field alignment]);

    NSMutableAttributedString *text = [[NSMutableAttributedString alloc] initWithString:@"abc"];
    [text setAlignment:OLD_CENTER range:NSMakeRange(0, 3)];
    NSParagraphStyle *applied = [text attribute:NSParagraphStyleAttributeName atIndex:1 effectiveRange:NULL];
    printf("attributed string %d\n", (int)[applied alignment]);
    [text release];
    [field release];
    [cell release];
    [tab release];
    [style release];
    [pool release];
    return 0;
}
