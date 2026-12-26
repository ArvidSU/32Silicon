#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface NSObject (QCRenderTest)
- (id)initWithFrame:(NSRect)frame;
- (BOOL)loadCompositionFromFile:(NSString *)path;
- (void)unloadComposition;
- (BOOL)render:(NSTimeInterval)time arguments:(NSDictionary *)arguments;
- (BOOL)setValue:(id)value forInputKey:(NSString *)key;
- (void)stopRendering;
- (void)setRenderTime:(NSTimeInterval)time;
- (NSTimeInterval)renderTime;
- (id)imageWithCGImage:(CGImageRef)image;
@end

static NSDictionary *node(NSString *cls, NSString *key, NSDictionary *state)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:cls, @"class", key, @"key", state, @"state", nil];
}

static NSDictionary *published(NSString *key, NSString *node, NSString *port)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:key, @"key", node, @"node", port, @"port", nil];
}

static NSString *write_composition(NSString *name, NSArray *nodes, NSDictionary *connections, NSArray *inputs)
{
    NSMutableDictionary *state = [NSMutableDictionary dictionary];
    [state setObject:nodes forKey:@"nodes"];
    [state setObject:inputs forKey:@"publishedInputPorts"];
    if (connections) [state setObject:connections forKey:@"connections"];
    NSDictionary *root = [NSDictionary dictionaryWithObjectsAndKeys:@"QCPatch", @"class", state, @"state", nil];
    NSDictionary *file = [NSDictionary dictionaryWithObject:root forKey:@"rootPatch"];
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    [file writeToFile:path atomically:YES];
    return path;
}

static NSDictionary *clear_state(void)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithBool:YES], @"clearColorBuffer",
                                                      [NSNumber numberWithBool:YES], @"clearDepthBuffer", nil];
}

static NSDictionary *wire(NSString *from, NSString *out, NSString *to, NSString *in)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:from, @"sourceNode", out, @"sourcePort", to, @"destinationNode",
                                                      in, @"destinationPort", nil];
}

static const char *colour(NSView *view, double x, double y)
{
    NSBitmapImageRep *rep = [view bitmapImageRepForCachingDisplayInRect:[view bounds]];
    [view cacheDisplayInRect:[view bounds] toBitmapImageRep:rep];
    double scale = (double)[rep pixelsWide] / NSWidth([view bounds]);
    NSUInteger p[5] = {0};
    [rep getPixel:p atX:(NSInteger)(x * scale) y:(NSInteger)(y * scale)];
    if (p[0] > 200 && p[1] < 60 && p[2] < 60) return "red";
    if (p[0] < 60 && p[1] > 200 && p[2] < 60) return "green";
    if (p[0] < 60 && p[1] < 60 && p[2] > 200) return "blue";
    if (p[0] < 30 && p[1] < 30 && p[2] < 30) return "black";
    if (p[0] > 200 && p[1] > 200 && p[2] > 200) return "white";
    return "other";
}

static CGImageRef halves(void)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef bitmap = CGBitmapContextCreate(NULL, 64, 48, 8, 0, space, (CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
    CGContextSetRGBFillColor(bitmap, 0, 1, 0, 1);
    CGContextFillRect(bitmap, CGRectMake(0, 0, 32, 48));
    CGContextSetRGBFillColor(bitmap, 0, 0, 1, 1);
    CGContextFillRect(bitmap, CGRectMake(32, 0, 32, 48));
    CGImageRef image = CGBitmapContextCreateImage(bitmap);
    CGContextRelease(bitmap);
    CGColorSpaceRelease(space);
    return image;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    printf("loaded %d\n", (int)[[NSBundle bundleWithPath:@"/System/Library/Frameworks/Quartz.framework"] load]);
    Class cls = NSClassFromString(@"QCView");
    printf("class %d\n", cls != Nil);
    NSView *view = [[cls alloc] initWithFrame:NSMakeRect(0, 0, 64, 48)];
    printf("view %d\n", view != nil);
    NSView *container = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 64, 48)];
    [container addSubview:view];
    printf("hit test before %d\n", [container hitTest:NSMakePoint(10, 10)] == view);
    printf("missing file %d\n", (int)[view loadCompositionFromFile:@"/nonexistent/composition.qtz"]);
    BOOL first = [view render:0 arguments:nil];
    BOOL second = [view render:1.0 / 30 arguments:[NSDictionary dictionary]];
    printf("render %d %d\n", (int)first, (int)second);

    NSString *fill = write_composition(@"s32-fill.qtz", [NSArray arrayWithObject:node(@"QCClear", @"Clear_1", clear_state())],
                                       nil, [NSArray arrayWithObject:published(@"Color", @"Clear_1", @"inputColor")]);
    printf("fill load %d\n", (int)[view loadCompositionFromFile:fill]);
    printf("set %d\n", (int)[view setValue:[NSColor colorWithCalibratedRed:1 green:0 blue:0 alpha:1] forInputKey:@"Color"]);
    printf("fill render %d %s\n", (int)[view render:0 arguments:nil], colour(view, 32, 24));
    [view setValue:[NSColor colorWithCalibratedRed:0 green:0 blue:1 alpha:1] forInputKey:@"Color"];
    first = [view render:1.0 / 30 arguments:nil];
    printf("second fill render %d %s\n", (int)first, colour(view, 32, 24));
    [view setRenderTime:0.25];
    double rt = [view renderTime];
    printf("render time %g\n", rt);
    printf("timed render %d\n", (int)[view render:[view renderTime] arguments:nil]);
    printf("third fill render %d %s\n", (int)[view render:2.0 / 30 arguments:[NSDictionary dictionary]], colour(view, 32, 24));
    printf("hit test after %d\n", [container hitTest:NSMakePoint(10, 10)] == view);

    NSArray *nodes = [NSArray arrayWithObjects:node(@"QCClear", @"Clear_1", clear_state()),
                                               node(@"QCSprite", @"Sprite_1", [NSDictionary dictionary]),
                                               node(@"QCScreenInfo", @"ScreenInfo_1", [NSDictionary dictionary]), nil];
    NSDictionary *links = [NSDictionary dictionaryWithObjectsAndKeys:
        wire(@"ScreenInfo_1", @"outputWidth", @"Sprite_1", @"inputWidth"), @"connection_1",
        wire(@"ScreenInfo_1", @"outputHeight", @"Sprite_1", @"inputHeight"), @"connection_2", nil];
    NSString *picture = write_composition(@"s32-picture.qtz", nodes, links,
                                          [NSArray arrayWithObject:published(@"Image", @"Sprite_1", @"inputImage")]);
    printf("picture load %d\n", (int)[view loadCompositionFromFile:picture]);
    CGImageRef image = halves();
    id frame = [NSClassFromString(@"CIImage") imageWithCGImage:image];
    printf("image set %d\n", (int)[view setValue:frame forInputKey:@"Image"]);
    printf("picture render %d\n", (int)[view render:0 arguments:nil]);
    printf("left %s right %s\n", colour(view, 12, 24), colour(view, 52, 24));

    NSDictionary *white = [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:1], @"red",
        [NSNumber numberWithInt:1], @"green", [NSNumber numberWithInt:1], @"blue", [NSNumber numberWithInt:1], @"alpha", nil];
    NSDictionary *ports = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSDictionary dictionaryWithObject:white forKey:@"value"], @"inputColor",
        [NSDictionary dictionaryWithObject:[NSNumber numberWithInt:2] forKey:@"value"], @"inputHeight", nil];
    NSArray *timed_nodes = [NSArray arrayWithObjects:node(@"QCClear", @"Clear_1", clear_state()),
        node(@"QCSprite", @"Sprite_1", [NSDictionary dictionaryWithObject:ports forKey:@"ivarInputPortStates"]),
        node(@"QCTime", @"Time_1", [NSDictionary dictionaryWithObject:@"parent" forKey:@"timebase"]), nil];
    NSString *timed = write_composition(@"s32-timed.qtz", timed_nodes,
        [NSDictionary dictionaryWithObject:wire(@"Time_1", @"outputTime", @"Sprite_1", @"inputWidth") forKey:@"connection_1"],
        [NSArray array]);
    printf("timed load %d\n", (int)[view loadCompositionFromFile:timed]);
    printf("at 0.5 %d centre %s edge %s\n", (int)[view render:0.5 arguments:nil], colour(view, 32, 24), colour(view, 4, 24));
    printf("at 2 %d centre %s edge %s\n", (int)[view render:2.0 arguments:nil], colour(view, 32, 24), colour(view, 4, 24));
    printf("picture reload %d\n", (int)[view loadCompositionFromFile:picture]);
    [view setValue:frame forInputKey:@"Image"];

    [view setFrameSize:NSMakeSize(128, 96)];
    printf("resized render %d left %s right %s\n", (int)[view render:1.0 / 30 arguments:nil], colour(view, 24, 48),
           colour(view, 104, 48));

    [view stopRendering];
    printf("stopped %s\n", colour(view, 24, 48));
    [view unloadComposition];
    printf("unloaded render %d %s\n", (int)[view render:2.0 / 30 arguments:nil], colour(view, 24, 48));
    CGImageRelease(image);
    unlink([fill fileSystemRepresentation]);
    unlink([picture fileSystemRepresentation]);
    unlink([timed fileSystemRepresentation]);
    [view release];
    [container release];
    [pool release];
    return 0;
}
