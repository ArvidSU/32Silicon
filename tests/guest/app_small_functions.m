// sdk: 10.6
// framework: Carbon
// framework: Cocoa
// framework: QTKit
// framework: ScreenSaver
// framework: ExceptionHandling
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <ExceptionHandling/ExceptionHandling.h>
#import <QTKit/QTKit.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

extern Boolean GetAuxiliaryControlRecord(ControlRef, Handle *);
extern float SSRandomFloatBetween(float, float);
extern CGError misspelt(CGEventFilterMask, CGEventSuppressionState) __asm__("_CGSetLocalEventsFilterDuringSupressionState");

typedef void *upp;
extern upp NewCMConcatCallBackUPP_(void *) __asm__("_NewCMConcatCallBackUPP");
extern Boolean InvokeCMConcatCallBackUPP_(SInt32, void *, upp) __asm__("_InvokeCMConcatCallBackUPP");
extern void DisposeCMConcatCallBackUPP_(upp) __asm__("_DisposeCMConcatCallBackUPP");
extern upp NewCMFlattenUPP_(void *) __asm__("_NewCMFlattenUPP");
extern OSErr InvokeCMFlattenUPP_(SInt32, long *, void *, void *, upp) __asm__("_InvokeCMFlattenUPP");
extern upp NewCMProfileAccessUPP_(void *) __asm__("_NewCMProfileAccessUPP");
extern OSErr InvokeCMProfileAccessUPP_(SInt32, SInt32, SInt32 *, void *, void *, upp) __asm__("_InvokeCMProfileAccessUPP");

static Boolean progress(SInt32 done, void *user) { return done == 7 && user == &NSApp; }
static OSErr flatten(SInt32 command, long *size, void *data, void *user) { return (OSErr)(command + *size + (data == NULL) + (user == &NSApp)); }
static OSErr reach(SInt32 command, SInt32 offset, SInt32 *size, void *data, void *user)
{
    return (OSErr)(command + offset + *size + (data == NULL) + (user == &NSApp));
}

static void show(const char *name, const unsigned char *pixels)
{
    printf("%s\n", name);
    for (int y = 0; y < 10; y += 3) {
        for (int x = 0; x < 12; ++x) {
            const unsigned char *p = pixels + y * 80 + x * 4;
            printf("%c", !p[3] ? '.' : p[0] > 128 ? p[1] > 128 ? 'Y' : 'R' : p[1] > 128 ? 'G' : 'K');
        }
        printf("\n");
    }
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    SMPTETime t = {0, 0, 0, 0, kSMPTETimeValid, 1, 2, 3, 4};
    for (; t.mType < 11; ++t.mType) printf("%s ", [QTStringFromSMPTETime(t) UTF8String]);
    t.mHours = 123, t.mMinutes = -5, t.mFrames = 140, t.mFlags = 0;
    printf("\n%s\n", [QTStringFromSMPTETime(t) UTF8String]);
    NSExceptionHandlerResume();

    unsigned char pixels[20 * 10 * 4];
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef g = CGBitmapContextCreate(pixels, 20, 10, 8, 80, rgb, kCGImageAlphaPremultipliedLast);
    static unsigned char colors[64], *planes[1] = {colors};
    for (int k = 0; k < 16; ++k) {
        unsigned char *p = colors + 4 * k;
        p[0] = k < 8 ? 255 : 0, p[1] = k % 4 < 2 ? 255 : 0, p[2] = 0, p[3] = 255;
    }
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:planes pixelsWide:4 pixelsHigh:4 bitsPerSample:8 samplesPerPixel:4
                                                                      hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:16 bitsPerPixel:32];
    NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(4, 4)];
    [image addRepresentation:rep];
    HIRect box = {{2, 1}, {8, 8}};
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithGraphicsPort:g flipped:NO]];
    memset(pixels, 0, sizeof(pixels));
    printf("draw %d", (int)HIViewDrawNSImage(g, &box, image));
    show("", pixels);
    [image setFlipped:YES];
    memset(pixels, 0, sizeof(pixels));
    printf("a flipped image %d", (int)HIViewDrawNSImage(g, &box, image));
    show("", pixels);
    CGAffineTransform m = CGContextGetCTM(g);
    printf("%g %g %g %g %g %g\n", m.a, m.b, m.c, m.d, m.tx, m.ty);
    printf("no image %d no context %d\n", (int)HIViewDrawNSImage(g, &box, nil), (int)HIViewDrawNSImage(NULL, &box, image));

    Rect r = {50, 50, 200, 200}, inside = {10, 10, 30, 100};
    WindowRef w;
    ControlRef button;
    CreateNewWindow(kDocumentWindowClass, 0, &r, &w);
    CreatePushButtonControl(w, &inside, CFSTR("a"), &button);
    Handle record = (Handle)5;
    printf("colors of a control %d", GetAuxiliaryControlRecord(button, &record));
    printf(" %d\n", record != NULL);
    int in = 1, varies = 0;
    float before = 0;
    for (int k = 0; k < 1000; ++k) {
        float f = SSRandomFloatBetween(2, 5);
        in &= f >= 2 && f <= 5;
        varies += f != before;
        before = f;
    }
    printf("random %d %d\n", in, varies > 900);
    printf("events filter %d\n", (int)misspelt(kCGEventFilterMaskPermitAllEvents, kCGEventSuppressionStateRemoteMouseDrag));

    long size = 30;
    SInt32 size32 = 30;
    upp concat = NewCMConcatCallBackUPP_(progress);
    printf("callbacks %d", InvokeCMConcatCallBackUPP_(7, &NSApp, concat));
    printf(" %d", InvokeCMConcatCallBackUPP_(8, &NSApp, concat));
    printf(" %d", InvokeCMFlattenUPP_(100, &size, NULL, &NSApp, NewCMFlattenUPP_(flatten)));
    printf(" %d\n", InvokeCMProfileAccessUPP_(1000, 200, &size32, NULL, &NSApp, NewCMProfileAccessUPP_(reach)));
    DisposeCMConcatCallBackUPP_(concat);
    [pool drain];
    return 0;
}
