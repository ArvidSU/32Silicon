#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>

#include "window_surface.h"
#include "../gmem.h"

#include <pthread.h>
#include <stdatomic.h>

enum { STALE_MAX = 32 };

/* What a program draws straight into a window, not from drawRect:, with Quartz or QuickDraw. It covers what the views drew until a view draws there again. */
@interface S32WindowSurface : NSObject {
@public
    NSData *memory;
    uint32_t *pixels;
    uint32_t guest; /* the address of the pixels for the program */
    int width, height;
    NSWindow *window;
    id held; /* the window, weakly */
    NSView *view;
    CALayer *layer;
    NSGraphicsContext *own;
    NSRect stale[STALE_MAX];
    int stale_count;
    _Atomic int waiting; /* painted, and not presented yet */
    BOOL under; /* QuickDraw drew beneath an OpenGL surface, so nothing is to show */
}
@end

@interface S32WindowSurfaceView : NSView {
@public
    CALayer *shown;
}
@end

@implementation S32WindowSurfaceView
- (void)dealloc
{
    [shown release];
    [super dealloc];
}
- (NSView *)hitTest:(NSPoint)point { (void)point; return nil; }
- (BOOL)wantsUpdateLayer { return YES; }
- (void)updateLayer {}
- (CALayer *)makeBackingLayer { return shown; }
- (void)drawRect:(NSRect)dirty
{
    (void)dirty;
    CGImageRef image = (CGImageRef)[shown contents];
    if (image) CGContextDrawImage([[NSGraphicsContext currentContext] CGContext], CGRectMake(0, 0, CGImageGetWidth(image), CGImageGetHeight(image)), image);
}
- (BOOL)mouseDownCanMoveWindow { return [[self superview] mouseDownCanMoveWindow]; }
@end

struct drawn_context {
    CGContextRef context;
    S32WindowSurface *surface; /* nil once the window is gone */
    NSData *memory;
    struct drawn_context *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct drawn_context *contexts;
static _Atomic int surfaces;
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static char surface_key, screen_key;

@implementation S32WindowSurface
- (void)dealloc
{
    pthread_mutex_lock(&lock);
    for (struct drawn_context *d = contexts; d; d = d->next) {
        if (d->surface == self) d->surface = nil;
    }
    pthread_mutex_unlock(&lock);
    objc_storeWeak(&held, nil);
    [view removeFromSuperview];
    [view release];
    [layer release];
    [own release];
    [memory release];
    [super dealloc];
}
@end

static S32WindowSurface *surface_of(NSWindow *window) { return window ? objc_getAssociatedObject(window, &surface_key) : nil; }

static S32WindowSurface *surface_for(NSWindow *window)
{
    @synchronized(window) {
        S32WindowSurface *s = surface_of(window);
        if (s) return s;
        NSSize size = [window frame].size;
        for (NSScreen *screen in [NSScreen screens]) {
            size.width = MAX(size.width, NSWidth([screen frame]));
            size.height = MAX(size.height, NSHeight([screen frame]));
        }
        s = [[[S32WindowSurface alloc] init] autorelease];
        s->width = (int)ceil(size.width);
        s->height = (int)ceil(size.height);
        uint32_t guest = gcalloc((size_t)s->height, (size_t)s->width * 4);
        if (!guest) return nil;
        s->guest = guest;
        s->pixels = g2h(guest);
        s->memory = [[NSData alloc] initWithBytesNoCopy:s->pixels length:(NSUInteger)s->width * (NSUInteger)s->height * 4
                                            deallocator:^(void *bytes, NSUInteger length) { (void)bytes; (void)length; gfree(guest); }];
        s->window = window;
        objc_storeWeak(&s->held, window);
        s->layer = [[CALayer alloc] init];
        [s->layer setMagnificationFilter:kCAFilterNearest];
        [s->layer setContentsGravity:kCAGravityBottomLeft];
        objc_setAssociatedObject(window, &surface_key, s, OBJC_ASSOCIATION_RETAIN);
        atomic_fetch_add(&surfaces, 1);
        return s;
    }
}

static void context_gone(void *info, void *data)
{
    (void)data;
    struct drawn_context *old = info;
    pthread_mutex_lock(&lock);
    for (struct drawn_context **p = &contexts; *p; p = &(*p)->next) {
        if (*p != old) continue;
        *p = old->next;
        break;
    }
    pthread_mutex_unlock(&lock);
    [old->memory release];
    free(old);
}

static NSGraphicsContext *context_for(NSWindow *window)
{
    S32WindowSurface *s = surface_for(window);
    struct drawn_context *d = s ? calloc(1, sizeof(*d)) : NULL;
    if (!d) return nil;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    d->surface = s;
    d->memory = [s->memory retain];
    d->context = CGBitmapContextCreateWithData(s->pixels, (size_t)s->width, (size_t)s->height, 8, (size_t)s->width * 4, space,
        (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host, context_gone, d);
    CGColorSpaceRelease(space);
    if (!d->context) {
        [d->memory release];
        free(d);
        return nil;
    }
    pthread_mutex_lock(&lock);
    d->next = contexts;
    contexts = d;
    pthread_mutex_unlock(&lock);
    NSGraphicsContext *g = [NSGraphicsContext graphicsContextWithCGContext:d->context flipped:NO];
    CGContextRelease(d->context);
    objc_setAssociatedObject(g, &screen_key, @"", OBJC_ASSOCIATION_RETAIN);
    return g;
}

static void place(S32WindowSurface *s)
{
    NSView *content = [s->window contentView];
    if (!content) return;
    if (!s->view) {
        s->view = [[S32WindowSurfaceView alloc] initWithFrame:[content bounds]];
        ((S32WindowSurfaceView *)s->view)->shown = [s->layer retain];
        [s->view setWantsLayer:YES];
        [s->view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    }
    if ([s->view superview] == content && [[content subviews] lastObject] == s->view) return;
    [s->view removeFromSuperview];
    [s->view setFrame:[content bounds]];
    [content addSubview:s->view];
}

static void release_copy(void *info, const void *data, size_t size)
{
    (void)info;
    (void)size;
    free((void *)(uintptr_t)data);
}

static void present(S32WindowSurface *s)
{
    atomic_store(&s->waiting, 0);
    if (s->under) return;
    if ([NSThread isMainThread]) place(s);
    else if (!s->view) dispatch_async(dispatch_get_main_queue(), ^{ place(s); });
    NSRect frame = [s->window frame], content = [s->window contentRectForFrameRect:frame];
    int left = (int)(NSMinX(content) - NSMinX(frame)), low = (int)(NSMinY(content) - NSMinY(frame));
    int width = MIN((int)NSWidth(content), s->width - left), height = MIN((int)NSHeight(content), s->height - low);
    if (width <= 0 || height <= 0 || left < 0 || low < 0) return;
    size_t row = (size_t)width * 4;
    uint8_t *copy = malloc(row * (size_t)height);
    if (!copy) return;
    const uint32_t *from = s->pixels + (size_t)(s->height - low - height) * (size_t)s->width + left;
    for (int y = 0; y < height; ++y) {
        const uint32_t *in = from + (size_t)y * (size_t)s->width;
        uint32_t *out = (uint32_t *)(copy + (size_t)y * row);
        for (int x = 0; x < width; ++x) out[x] = in[x] && !(in[x] >> 24) ? in[x] | 0xff000000u : in[x]; /* written to the port with the spare byte 0 */
    }
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, copy, row * (size_t)height, release_copy);
    CGColorSpaceRef space = [[s->window colorSpace] CGColorSpace];
    if (space) CGColorSpaceRetain(space);
    else space = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate((size_t)width, (size_t)height, 8, 32, row, space,
        (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host, provider, NULL, false, kCGRenderingIntentDefault);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [s->layer setContents:(id)image];
    [CATransaction commit];
    CGImageRelease(image);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
}

/* Until the program flushes, 10.6 showed what was painted when the run loop next went round. */
static void present_later(S32WindowSurface *s)
{
    if (atomic_exchange(&s->waiting, 1)) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (objc_loadWeak(&s->held) && atomic_load(&s->waiting)) present(s);
    });
}

static S32WindowSurface *surface_drawn_by(CGContextRef context)
{
    S32WindowSurface *s = nil;
    pthread_mutex_lock(&lock);
    for (struct drawn_context *d = contexts; d && !s; d = d->next) {
        if (d->context == context) s = [d->surface retain];
    }
    pthread_mutex_unlock(&lock);
    return [s autorelease];
}

void s32_window_surface_flushed(CGContextRef context)
{
    if (!atomic_load_explicit(&surfaces, memory_order_relaxed)) return;
    S32WindowSurface *s = surface_drawn_by(context);
    if (!s) return;
    present(s);
    [CATransaction flush];
}

CGRect s32_window_surface_clip(CGContextRef context, CGRect clip)
{
    if (!atomic_load_explicit(&surfaces, memory_order_relaxed)) return clip;
    S32WindowSurface *s = surface_drawn_by(context);
    if (!s) return clip;
    NSSize size = [s->window frame].size;
    CGAffineTransform back = CGAffineTransformInvert(CGContextGetCTM(context));
    return CGRectIntersection(clip, CGRectApplyAffineTransform(CGRectMake(0, 0, size.width, size.height), back));
}

BOOL s32_window_has_surface(NSWindow *window)
{
    return atomic_load_explicit(&surfaces, memory_order_relaxed) && surface_of(window);
}

static NSRect in_window(NSView *view, NSRect r)
{
    return NSIntegralRect([view convertRect:NSIntersectionRect(r, [view visibleRect]) toView:nil]);
}

void s32_window_surface_redraw(id target, const NSRect *rect)
{
    if (!atomic_load_explicit(&surfaces, memory_order_relaxed)) return;
    NSView *view = [target isKindOfClass:[NSWindow class]] ? [target contentView] : target;
    S32WindowSurface *s = [view isKindOfClass:[NSView class]] ? surface_of([view window]) : nil;
    if (!s) return;
    NSRect r = in_window(view, rect ? *rect : [view bounds]);
    if (NSIsEmptyRect(r)) return;
    pthread_mutex_lock(&lock);
    if (s->stale_count < STALE_MAX) s->stale[s->stale_count++] = r;
    else s->stale[STALE_MAX - 1] = NSUnionRect(s->stale[STALE_MAX - 1], r);
    pthread_mutex_unlock(&lock);
}

static void erase(S32WindowSurface *s, NSRect r)
{
    int left = MAX((int)NSMinX(r), 0), right = MIN((int)NSMaxX(r), s->width);
    int low = MAX((int)NSMinY(r), 0), high = MIN((int)NSMaxY(r), s->height);
    for (int y = low; left < right && y < high; ++y)
        memset(s->pixels + (size_t)(s->height - 1 - y) * (size_t)s->width + left, 0, (size_t)(right - left) * 4);
}

/* AppKit now redraws views on its own, even for a plain lockFocus, so only what the program asked for goes away. */
void s32_window_surface_view_draws(NSView *view, NSRect dirty)
{
    if (!atomic_load_explicit(&surfaces, memory_order_relaxed)) return;
    S32WindowSurface *s = surface_of([view window]);
    CGContextRef into = s && s->stale_count ? [[NSGraphicsContext currentContext] CGContext] : NULL;
    if (!into || CGBitmapContextGetData(into)) return;
    NSRect r = in_window(view, dirty);
    int erased = 0;
    pthread_mutex_lock(&lock);
    for (int k = s->stale_count - 1; k >= 0; --k) {
        if (!NSIntersectsRect(s->stale[k], r)) continue;
        erase(s, s->stale[k]);
        s->stale[k] = s->stale[--s->stale_count];
        erased = 1;
    }
    pthread_mutex_unlock(&lock);
    if (erased) present(s);
}

/* The pixels a QuickDraw port has: the window's content from its top left corner, with the port's 0,0 there */
uint32_t s32_window_surface_pixels(NSWindow *window, int32_t *row_bytes, int *width, int *height)
{
    S32WindowSurface *s = surface_for(window);
    if (!s) return 0;
    NSRect frame = [window frame], content = [window contentRectForFrameRect:frame];
    int left = (int)(NSMinX(content) - NSMinX(frame)), high = (int)(NSMaxY(content) - NSMinY(frame));
    int top = MAX(s->height - high, 0); /* a window taller than the screens loses its lowest rows */
    if (left < 0 || left >= s->width || high <= 0) return 0;
    *row_bytes = s->width * 4;
    *width = MIN((int)NSWidth(content), s->width - left);
    *height = MIN((int)NSHeight(content), s->height - top);
    if (*width <= 0 || *height <= 0) return 0;
    return s->guest + ((uint32_t)top * (uint32_t)s->width + (uint32_t)left) * 4;
}

void s32_window_surface_drawn(NSWindow *window, BOOL flush, BOOL under_opengl)
{
    S32WindowSurface *s = surface_of(window);
    if (!s) return;
    s->under = under_opengl;
    if (!flush) {
        present_later(s);
        return;
    }
    present(s);
    [CATransaction flush];
}

@implementation NSGraphicsContext (S32WindowSurface)
+ (id)s32_guestGraphicsContextWithWindow:(NSWindow *)window { return window ? context_for(window) : nil; }

- (BOOL)s32_guestIsDrawingToScreen
{
    return objc_getAssociatedObject(self, &screen_key) ? YES : [self isDrawingToScreen];
}

- (void)s32_guestFlushGraphics
{
    [self flushGraphics];
    s32_window_surface_flushed([self CGContext]);
}
@end

@implementation NSWindow (S32WindowSurface)
- (id)s32_guestGraphicsContext
{
    S32WindowSurface *s = surface_for(self);
    if (!s) return nil;
    if (!s->own) s->own = [context_for(self) retain];
    return s->own;
}

- (void)s32_guestFlushWindow
{
    [self flushWindow];
    S32WindowSurface *s = surface_of(self);
    if (!s) return;
    present(s);
    [CATransaction flush];
}
@end
