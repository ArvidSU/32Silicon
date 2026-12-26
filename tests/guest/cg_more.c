// sdk: 10.6
// The deprecated Quartz calls: sequential and direct-access data providers read through
// their callbacks, display palettes (CGDirectPalette.h: the default palette is the standard
// 8-bit Mac color table with black first and white last; no palette in the 32-bit display
// modes), the best display mode with a property, a scroll wheel event, OpenGL-backed
// contexts ("do not work as expected in Mac OS X 10.5 or later", NULL), and synthesized
// mouse and wheel events, which reach the window under them (CGRemoteOperation.h: down, up,
// move or drag "by comparing the new state with the current state"). See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include "carbon_ui_check.h"

static WindowRef win;
static const char text[] = "0123456789abcdef";
static size_t at, skipped;
static int rewound, released;

static size_t get(void *info, void *buffer, size_t count)
{
    size_t n = sizeof(text) - 1 - at;
    if (n > count) n = count;
    memcpy(buffer, text + at, n);
    at += n;
    return n;
}

static void skip(void *info, size_t count)
{
    skipped += count;
    at += count;
}

static void rewind_it(void *info)
{
    ++rewound;
    at = 0;
}

static void release_it(void *info) { released += (int)(intptr_t)info; }

static const void *pointer(void *info) { return text; }
static void release_pointer(void *info, const void *p) {}

static size_t get_at(void *info, void *buffer, size_t offset, size_t count)
{
    memcpy(buffer, text + offset, count);
    return count;
}

static void show_mouse(void)
{
    EventTypeSpec types[] = {{kEventClassMouse, kEventMouseDown}, {kEventClassMouse, kEventMouseUp},
                             {kEventClassMouse, kEventMouseMoved}, {kEventClassMouse, kEventMouseDragged},
                             {kEventClassMouse, kEventMouseWheelMoved}};
    EventRef e;
    while (ReceiveNextEvent(5, types, 0.2, true, &e) == noErr) {
        HIPoint p = {0, 0};
        EventMouseButton b = 0;
        SInt32 delta = 0;
        EventMouseWheelAxis axis = 9;
        WindowRef over = NULL;
        HIPoint in_window = {0, 0}, moved = {0, 0};
        GetEventParameter(e, kEventParamWindowRef, typeWindowRef, NULL, sizeof(over), NULL, &over);
        GetEventParameter(e, kEventParamWindowMouseLocation, typeHIPoint, NULL, sizeof(in_window), NULL, &in_window);
        GetEventParameter(e, kEventParamMouseDelta, typeHIPoint, NULL, sizeof(moved), NULL, &moved);
        GetEventParameter(e, kEventParamMouseLocation, typeHIPoint, NULL, sizeof(p), NULL, &p);
        GetEventParameter(e, kEventParamMouseButton, typeMouseButton, NULL, sizeof(b), NULL, &b);
        GetEventParameter(e, kEventParamMouseWheelDelta, typeSInt32, NULL, sizeof(delta), NULL, &delta);
        GetEventParameter(e, kEventParamMouseWheelAxis, typeMouseWheelAxis, NULL, sizeof(axis), NULL, &axis);
        printf(" kind %d", (int)GetEventKind(e));
        if (GetEventKind(e) == kEventMouseWheelMoved) printf(" axis %d delta %d", (int)axis, (int)delta);
        else
            printf(" at %g %g button %d, in the window %d %g %g, moved %g %g", (double)p.x, (double)p.y, (int)b, over == win,
                   (double)in_window.x, (double)in_window.y, (double)moved.x, (double)moved.y);
        ReleaseEvent(e);
    }
    printf("\n");
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    CGDataProviderCallbacks seq = {get, skip, rewind_it, release_it};
    CGDataProviderRef p = CGDataProviderCreate((void *)1, &seq);
    CFDataRef d = CGDataProviderCopyData(p);
    printf("sequential %d %.*s\n", d ? (int)CFDataGetLength(d) : -1, d ? (int)CFDataGetLength(d) : 0,
           d ? (const char *)CFDataGetBytePtr(d) : "");
    CFRelease(d);
    CGDataProviderRelease(p);
    printf("released %d\n", released);
    CGDataProviderDirectAccessCallbacks direct = {pointer, release_pointer, get_at, release_it};
    p = CGDataProviderCreateDirectAccess((void *)2, 16, &direct);
    d = CGDataProviderCopyData(p);
    printf("direct %d %.*s\n", d ? (int)CFDataGetLength(d) : -1, d ? (int)CFDataGetLength(d) : 0,
           d ? (const char *)CFDataGetBytePtr(d) : "");
    CFRelease(d);
    CGDataProviderDirectAccessCallbacks bytes_only = {NULL, NULL, get_at, release_it};
    CGDataProviderRef q = CGDataProviderCreateDirectAccess((void *)4, 8, &bytes_only);
    d = CGDataProviderCopyData(q);
    printf("direct bytes %d %.*s\n", d ? (int)CFDataGetLength(d) : -1, d ? (int)CFDataGetLength(d) : 0,
           d ? (const char *)CFDataGetBytePtr(d) : "");
    CFRelease(d);
    CGDataProviderRelease(p);
    CGDataProviderRelease(q);
    printf("released %d\n", released);
    CGDataProviderDirectAccessCallbacks none = {NULL, NULL, NULL, NULL};
    printf("no callbacks %d\n", CGDataProviderCreateDirectAccess(NULL, 8, &none) == NULL);

    CGDirectPaletteRef pal = CGPaletteCreateDefaultColorPalette();
    CGDeviceColor first = CGPaletteGetColorAtIndex(pal, 0), last = CGPaletteGetColorAtIndex(pal, 255);
    printf("default %u first %g %g %g last %g %g %g\n", (unsigned)CGPaletteGetNumberOfSamples(pal), first.red, first.green,
           first.blue, last.red, last.green, last.blue);
    CGDeviceColor black = {0, 0, 0}, red = {1, 0, 0};
    printf("index of black %u of white %u\n", (unsigned)CGPaletteGetIndexForColor(pal, black),
           (unsigned)CGPaletteGetIndexForColor(pal, first));
    CGDirectPaletteRef copy = CGPaletteCreateCopy(pal);
    printf("copy equal %d", CGPaletteIsEqualToPalette(pal, copy));
    CGPaletteSetColorAtIndex(copy, red, 0);
    CGDeviceColor now = CGPaletteGetColorAtIndex(copy, 0);
    printf(" set %g %g %g equal %d\n", now.red, now.green, now.blue, CGPaletteIsEqualToPalette(pal, copy));
    CGDirectPaletteRef tint = CGPaletteCreateFromPaletteBlendedWithColor(pal, 0.5f, black);
    now = CGPaletteGetColorAtIndex(tint, 0);
    printf("blended %g %g %g\n", now.red, now.green, now.blue);
    CGDeviceByteColor bytes[2] = {{255, 0, 51}, {0, 255, 0}};
    CGDirectPaletteRef from_bytes = CGPaletteCreateWithByteSamples(bytes, 2);
    now = CGPaletteGetColorAtIndex(from_bytes, 0);
    printf("bytes %u %g %g %g\n", (unsigned)CGPaletteGetNumberOfSamples(from_bytes), now.red, now.green, now.blue);
    CGDeviceColor samples[3] = {{0.25f, 0.5f, 0.75f}, {1, 1, 1}, {0, 0, 0}};
    CGDirectPaletteRef from_samples = CGPaletteCreateWithSamples(samples, 3);
    now = CGPaletteGetColorAtIndex(from_samples, 0);
    printf("samples %u %g %g %g past end %g\n", (unsigned)CGPaletteGetNumberOfSamples(from_samples), now.red, now.green,
           now.blue, CGPaletteGetColorAtIndex(from_samples, 7).red);
    CGDeviceColor three[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, grey = {0.5f, 0.5f, 0.5f};
    CGDirectPaletteRef primaries = CGPaletteCreateWithSamples(three, 3);
    CGDirectPaletteRef small = CGPaletteCreateWithCapacity(4);
    now = CGPaletteGetColorAtIndex(small, 0);
    printf("capacity %u first %g\n", (unsigned)CGPaletteGetNumberOfSamples(small), now.red);
    printf("display palette %d\n", CGPaletteCreateWithDisplay(CGMainDisplayID()) == NULL);
    CGPaletteRelease(copy);
    CGPaletteRelease(tint);
    CGPaletteRelease(from_bytes);
    CGPaletteRelease(from_samples);
    CGPaletteRelease(small);

    boolean_t exact = 0;
    CFDictionaryRef mode = CGDisplayBestModeForParametersAndRefreshRateWithProperty(
        CGMainDisplayID(), 32, 800, 600, 60.0, kCGDisplayModeIsSafeForHardware, &exact);
    int width = 0;
    CFNumberRef w = mode ? CFDictionaryGetValue(mode, kCGDisplayWidth) : NULL;
    if (w) CFNumberGetValue(w, kCFNumberIntType, &width);
    printf("best mode %d exact %d\n", width, (int)exact);
    printf("nearest to grey %d, too far from every sample %d\n", (int)CGPaletteGetIndexForColor(pal, grey),
           (int)CGPaletteGetIndexForColor(primaries, black));
    CGPaletteRelease(pal);
    CGPaletteRelease(primaries);

    CGEventRef wheel = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, 3, -1);
    printf("wheel event %d type %d axis1 %d axis2 %d\n", wheel != NULL, (int)CGEventGetType(wheel),
           (int)CGEventGetIntegerValueField(wheel, kCGScrollWheelEventDeltaAxis1),
           (int)CGEventGetIntegerValueField(wheel, kCGScrollWheelEventDeltaAxis2));
    CFRelease(wheel);
    printf("gl context %d\n", CGGLContextCreate(NULL, CGSizeMake(10, 10), NULL) == NULL);

    win = ui_window(kDocumentWindowClass, 0, 100, 100, 400, 500, 'W');
    ShowWindow(win);
    SelectWindow(win);
    CGPostMouseEvent(CGPointMake(200, 190), true, 1, false);
    EventRef early;
    while (ReceiveNextEvent(0, NULL, 0.3, true, &early) == noErr) {
        SendEventToEventTarget(early, GetEventDispatcherTarget());
        ReleaseEvent(early);
    }
    printf("post move %d", (int)CGPostMouseEvent(CGPointMake(250, 260), true, 1, false));
    show_mouse();
    printf("post down %d", (int)CGPostMouseEvent(CGPointMake(250, 260), true, 2, true, false));
    show_mouse();
    printf("post drag %d", (int)CGPostMouseEvent(CGPointMake(251, 261), true, 2, true, false));
    show_mouse();
    printf("post up and right down %d", (int)CGPostMouseEvent(CGPointMake(252, 262), true, 2, false, true));
    show_mouse();
    printf("post right up %d", (int)CGPostMouseEvent(CGPointMake(252, 262), true, 2, false, false));
    show_mouse();
    printf("post the same again %d", (int)CGPostMouseEvent(CGPointMake(252, 262), true, 2, false, false));
    show_mouse();
    printf("post wheel %d", (int)CGPostScrollWheelEvent(2, 4, -2));
    show_mouse();
    printf("post sideways %d", (int)CGPostScrollWheelEvent(2, 0, -2));
    show_mouse();
    printf("bad counts %d %d\n", (int)CGPostMouseEvent(CGPointMake(0, 0), false, 0, false),
           (int)CGPostScrollWheelEvent(4, 1, 1, 1, 1));
    return 0;
}
