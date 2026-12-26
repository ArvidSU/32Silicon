#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <stdio.h>

@interface NSObject (CIGLTest)
+ (id)contextWithCGLContext:(CGLContextObj)context pixelFormat:(CGLPixelFormatObj)format options:(NSDictionary *)options;
+ (id)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b;
+ (id)imageWithColor:(id)color;
- (id)imageByCroppingToRect:(CGRect)rect;
- (CGImageRef)createCGImage:(id)image fromRect:(CGRect)rect;
@end

static void centre(CGImageRef image, const char *label)
{
    unsigned char px[4] = {0, 0, 0, 0};
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef bitmap = CGBitmapContextCreate(px, 1, 1, 8, 4, space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    if (image) CGContextDrawImage(bitmap, CGRectMake(0, 0, 1, 1), image);
    printf("%s image %d red %d green %d blue %d\n", label, image != NULL, px[0] > 200, px[1] > 200, px[2] > 200);
    CGContextRelease(bitmap);
    CGColorSpaceRelease(space);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    printf("quartz core %d\n", (int)[[NSBundle bundleWithPath:@"/System/Library/Frameworks/QuartzCore.framework"] load]);
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFAAccelerated, NSOpenGLPFAColorSize, 24, NSOpenGLPFADepthSize, 16, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    CGLContextObj cgl = [context CGLContextObj];
    CGLPixelFormatObj cgl_format = [format CGLPixelFormatObj];
    printf("context %d format %d\n", cgl != NULL, cgl_format != NULL);
    [context makeCurrentContext];
    printf("current is the context %d\n", CGLGetCurrentContext() == cgl);
    printf("format of context %d\n", CGLGetPixelFormat(cgl) != NULL);

    Class ci = NSClassFromString(@"CIContext");
    id red = [NSClassFromString(@"CIImage") imageWithColor:[NSClassFromString(@"CIColor") colorWithRed:1 green:0 blue:0]];
    red = [red imageByCroppingToRect:CGRectMake(0, 0, 8, 8)];
    id from_objects = [ci contextWithCGLContext:cgl pixelFormat:cgl_format options:nil];
    printf("ci context from the context's objects %d\n", from_objects != nil);
    CGImageRef image = from_objects ? [from_objects createCGImage:red fromRect:CGRectMake(0, 0, 8, 8)] : NULL;
    centre(image, "objects");
    if (image) CGImageRelease(image);
    id from_calls = [ci contextWithCGLContext:CGLGetCurrentContext() pixelFormat:CGLGetPixelFormat(cgl) options:nil];
    printf("ci context from CGL calls %d\n", from_calls != nil);
    image = from_calls ? [from_calls createCGImage:red fromRect:CGRectMake(0, 0, 8, 8)] : NULL;
    centre(image, "calls");
    if (image) CGImageRelease(image);
    [NSOpenGLContext clearCurrentContext];
    [context release];
    [format release];
    [pool release];
    return 0;
}
