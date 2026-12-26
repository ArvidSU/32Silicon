#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

static NSImage *red_image(void)
{
    NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(16, 12)];
    [image lockFocus];
    [[NSColor colorWithDeviceRed:1 green:0 blue:0 alpha:1] set];
    NSRectFill(NSMakeRect(0, 0, 16, 12));
    [image unlockFocus];
    return [image autorelease];
}

static void describe(const char *label, id object)
{
    if (![object isKindOfClass:[NSImage class]]) {
        printf("%s: not an image\n", label);
        return;
    }
    NSImage *image = object;
    NSBitmapImageRep *rep = [NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]];
    NSColor *c = [[rep colorAtX:[rep pixelsWide] / 2 y:[rep pixelsHigh] / 2]
        colorUsingColorSpace:[NSColorSpace deviceRGBColorSpace]];
    printf("%s: size %.0fx%.0f, centre red %d\n", label, [image size].width, [image size].height,
           c && [c redComponent] > 0.8 && [c greenComponent] < 0.3 && [c blueComponent] < 0.3);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSImage *image = red_image();
    NSArray *root = [NSArray arrayWithObjects:image, @"tail", nil];
    NSData *data = nil;
    @try {
        data = [NSArchiver archivedDataWithRootObject:root];
    } @catch (NSException *e) {
        printf("archiving raised %s\n", [[e reason] UTF8String]);
    }
    printf("archived %d\n", data != nil);
    NSArray *back = nil;
    @try {
        back = data ? [NSUnarchiver unarchiveObjectWithData:data] : nil;
    } @catch (NSException *e) {
        printf("unarchiving raised %s\n", [[e reason] UTF8String]);
    }
    describe("non-keyed", [back count] ? [back objectAtIndex:0] : nil);
    printf("non-keyed tail %s\n", [back count] > 1 ? [[back objectAtIndex:1] UTF8String] : "(none)");
    NSImage *keyed = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:image]];
    describe("keyed", keyed);
    [pool release];
    return 0;
}
