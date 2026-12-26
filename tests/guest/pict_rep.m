// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

static void show(const char *label, NSPICTImageRep *rep)
{
    if (!rep) {
        printf("%s: no rep\n", label);
        return;
    }
    NSRect box = [rep boundingBox];
    NSBitmapImageRep *bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:64 pixelsHigh:48
                                                                    bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
                                                                         isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                      bytesPerRow:0 bitsPerPixel:0];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap]];
    BOOL drew = [rep drawInRect:NSMakeRect(0, 0, 64, 48)];
    [NSGraphicsContext restoreGraphicsState];
    unsigned char *p = [bitmap bitmapData] + 24 * [bitmap bytesPerRow] + 32 * 4;
    printf("%s: %.0f x %.0f, drew %d, red %d\n", label, box.size.width, box.size.height, drew,
           p[0] > 200 && p[1] < 60 && p[2] < 60 && p[3] > 200);
    [bitmap release];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Rect box = {0, 0, 48, 64};
    GWorldPtr world = NULL;
    NewGWorld(&world, 32, &box, NULL, NULL, 0);
    SetGWorld(world, NULL);
    RGBColor red = {0xFFFF, 0, 0};
    PicHandle picture = OpenPicture(&box);
    RGBForeColor(&red);
    PaintRect(&box);
    ClosePicture();
    HLock((Handle)picture);
    NSData *bare = [NSData dataWithBytes:*picture length:GetHandleSize((Handle)picture)];
    show("bare data", [NSPICTImageRep imageRepWithData:bare]);
    show("bare init", [[[NSPICTImageRep alloc] initWithData:bare] autorelease]);
    NSMutableData *file = [NSMutableData dataWithLength:512];
    [file appendData:bare];
    show("file data", [NSPICTImageRep imageRepWithData:file]);
    [pool release];
    return 0;
}
