#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int freed, same;

static void let_go(void *info, const void *data, size_t size)
{
    memset((void *)data, 0xee, size);
    free((void *)data);
    ++freed;
}

static NSCursor *make(unsigned char red)
{
    unsigned char *pixels = malloc(32 * 32 * 4);
    for (int k = 0; k < 32 * 32; ++k) {
        pixels[4 * k] = red;
        pixels[4 * k + 1] = 40;
        pixels[4 * k + 2] = 80;
        pixels[4 * k + 3] = 255;
    }
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, pixels, 32 * 32 * 4, let_go);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(32, 32, 8, 32, 128, space, kCGImageAlphaLast, provider, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
    NSImage *shown = [[NSImage alloc] initWithCGImage:image size:NSMakeSize(32, 32)];
    NSImage *other = [[[NSImage alloc] initWithCGImage:image size:NSMakeSize(32, 32)] autorelease];
    NSRect twice = NSMakeRect(0, 0, 64, 64);
    CGImageRef drawn = [other CGImageForProposedRect:&twice context:[NSGraphicsContext currentContext] hints:nil];
    if (drawn == image) ++same;
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:drawn] autorelease];
    [shown addRepresentation:rep];
    CFRelease(drawn);
    NSCursor *cursor = [[NSCursor alloc] initWithImage:shown hotSpot:NSMakePoint(1, 1)];
    [shown release];
    CGImageRelease(image);
    return cursor;
}

static NSCursor *cursors[40];

static void *maker(void *unused)
{
    for (int k = 0; k < 40; ++k) {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        cursors[k] = make((unsigned char)(k * 5));
        [pool drain];
        void *stir[200];
        for (int j = 0; j < 200; ++j) stir[j] = memset(malloc(16 + 8 * j), 0x5a, 16 + 8 * j);
        for (int j = 0; j < 200; ++j) free(stir[j]);
    }
    return NULL;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    pthread_t thread;
    int right = 0;
    [NSApplication sharedApplication];
    pthread_create(&thread, NULL, maker, NULL);
    pthread_join(thread, NULL);
    for (int k = 0; k < 40; ++k) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        [cursors[k] set];
        NSArray *reps = [[cursors[k] image] representations];
        for (NSBitmapImageRep *rep in reps) {
            if (![rep isKindOfClass:[NSBitmapImageRep class]] || rep != [reps lastObject]) continue;
            NSUInteger pixel[5] = {0};
            [rep getPixel:pixel atX:3 y:3];
            right += pixel[3] == 255 && abs((int)pixel[0] - k * 5) < 30;
        }
        [inner drain];
    }
    printf("the image itself: %d of 40\n", same);
    printf("pointers with the right picture: %d of 40\n", right);
    [pool drain];
    return 0;
}
