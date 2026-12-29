#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <AppKit/AppKit.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>

#include "bridge.h"
#include "cgdisplay.h"
#include "cocoa_display.h"
#include "objc.h"
#include "window.h"
#include "../log.h"

struct cwindow *carbon_window_for_ns(NSWindow *ns);
int carbon_menu_bar_visible(void);
IMP objc_native_imp(id self, SEL sel);

/* A window that fills the screen of the mode the program switched to is shown over the picture of that mode: the program goes
   on seeing its frame in that mode, the content view's bounds do the scaling. */
@interface S32ModeWindow : NSObject {
@public
    NSRect guest;
    double scale;
    NSView *content;
    BOOL full;
}
@end

@implementation S32ModeWindow
@end

static char placed_key;
static int placed, moving;

#define NATIVE(result, self, sel, ...) ((result(*)(id, SEL, ##__VA_ARGS__))objc_native_imp(self, sel))

static S32ModeWindow *state_of(NSWindow *window)
{
    return placed && window ? objc_getAssociatedObject(window, &placed_key) : nil;
}

static NSSize mode_size(void)
{
    uint32_t w = 0, h = 0;
    s32_display_mode(&w, &h, NULL);
    return NSMakeSize(w, h);
}

static NSRect picture(void)
{
    double f[4];
    s32_display_host_frame(f);
    uint32_t w = 0, h = 0;
    s32_display_native(&w, &h);
    return NSMakeRect(f[0], h - f[1] - f[3], f[2], f[3]);
}

static BOOL fills_mode(NSRect r)
{
    NSSize size = mode_size();
    return fabs(r.origin.x) <= 1 && fabs(r.origin.y) <= 1 && fabs(r.size.width - size.width) <= 1 &&
           fabs(r.size.height - size.height) <= 1;
}

static void set_frame(NSWindow *window, NSRect frame, BOOL resize_subviews)
{
    NSView *content = [window contentView];
    BOOL resizes = [content autoresizesSubviews];
    if (!resize_subviews) [content setAutoresizesSubviews:NO];
    ++moving;
    NATIVE(void, window, @selector(setFrame:display:), NSRect, BOOL)(window, @selector(setFrame:display:), frame, NO);
    --moving;
    if (!resize_subviews) [content setAutoresizesSubviews:resizes];
}

static void scale_content(NSWindow *window, S32ModeWindow *state)
{
    NSView *content = [window contentView];
    NSSize size = [window contentRectForFrameRect:state->guest].size;
    state->content = content;
    BOOL resizes = [content autoresizesSubviews];
    [content setAutoresizesSubviews:NO];
    [content setBoundsSize:size];
    [content setAutoresizesSubviews:resizes];
    [content setNeedsDisplay:YES];
}

static void unscale_content(S32ModeWindow *state, NSWindow *window)
{
    NSView *content = state->content;
    if (!content || content != [window contentView]) return;
    BOOL resizes = [content autoresizesSubviews];
    [content setAutoresizesSubviews:NO];
    [content setBoundsSize:[content frame].size];
    [content setAutoresizesSubviews:resizes];
}

void s32_mode_window_leave(NSWindow *window)
{
    S32ModeWindow *state = state_of(window);
    if (!state) return;
    [state retain];
    objc_setAssociatedObject(window, &placed_key, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    --placed;
    unscale_content(state, window);
    set_frame(window, state->guest, NO);
    [state release];
}

static BOOL is_program_window(NSWindow *window)
{
    return !carbon_window_for_ns(window) && !s32_cgl_is_fullscreen_window(window) && !s32_display_is_shield(window) &&
           !([window styleMask] & NSWindowStyleMaskFullScreen);
}

static void place(NSWindow *window, NSRect guest, BOOL full)
{
    S32ModeWindow *state = [[[S32ModeWindow alloc] init] autorelease];
    NSRect to = picture();
    state->guest = guest;
    state->scale = to.size.width / mode_size().width;
    state->full = full;
    objc_setAssociatedObject(window, &placed_key, state, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    ++placed;
    set_frame(window, [window frameRectForContentRect:to], NO);
    scale_content(window, state);
    s32_debug("display: window %p of %.0fx%.0f is shown at %.0fx%.0f", (void *)window, guest.size.width, guest.size.height,
              to.size.width, to.size.height);
    s32_display_check_cover();
}

void s32_mode_window_follow(NSWindow *window)
{
    if (moving || !pthread_main_np() || !s32_display_mode_switched() || state_of(window) || !is_program_window(window)) return;
    NSRect frame = [window frame];
    if (fills_mode([window contentRectForFrameRect:frame])) place(window, frame, NO);
}

void s32_mode_window_centered(NSWindow *window)
{
    if (!s32_display_mode_switched() || !pthread_main_np() || !is_program_window(window)) return;
    NSRect content = [window contentRectForFrameRect:[window frame]];
    NSSize size = mode_size();
    content.origin = NSMakePoint(floor((size.width - content.size.width) / 2), floor((size.height - content.size.height) / 2));
    if (fills_mode(content)) set_frame(window, [window frameRectForContentRect:content], NO);
}

void s32_mode_window_fill(NSWindow *window, NSView *view)
{
    S32ModeWindow *state = state_of(window);
    if (state) return;
    NSSize size = mode_size();
    if ([window contentView] != view) [view setFrameSize:size];
    place(window, NSMakeRect(0, 0, size.width, size.height), YES);
}

static void mode_changed(void *unused)
{
    (void)unused;
    if (!pthread_main_np()) {
        dispatch_async(dispatch_get_main_queue(), ^{ mode_changed(NULL); });
        return;
    }
    for (NSWindow *window in [NSApp windows]) {
        S32ModeWindow *state = state_of(window);
        NSView *full = state && state->full ? state->content : nil;
        s32_mode_window_leave(window);
        if (full && s32_display_mode_switched()) s32_mode_window_fill(window, full);
        else if (full) set_frame(window, [[window screen] ?: [NSScreen mainScreen] frame], YES);
        else s32_mode_window_follow(window);
    }
}

int s32_mode_answers(id target, SEL sel)
{
    if (!s32_display_mode_switched()) return 0;
    if ([target isKindOfClass:[NSScreen class]]) return [target isEqual:[[NSScreen screens] firstObject]];
    if ([target isKindOfClass:[NSEvent class]]) {
        NSEventType type = [(NSEvent *)target type];
        if (type == NSEventTypePeriodic) return 0;
        NSWindow *window = [(NSEvent *)target window];
        return window && (state_of(window) || s32_cgl_is_fullscreen_window(window));
    }
    if (!placed) return 0;
    if ([target isKindOfClass:[NSWindow class]]) return state_of(target) != nil;
    if (![target isKindOfClass:[NSView class]]) return 0;
    S32ModeWindow *state = state_of([(NSView *)target window]);
    return state && (sel != @selector(frame) || state->content == target);
}

@implementation NSScreen (S32Mode)
- (NSRect)s32_modeFrame
{
    NSSize size = mode_size();
    return NSMakeRect(0, 0, size.width, size.height);
}
- (NSRect)s32_modeVisibleFrame
{
    NSSize size = mode_size();
    return NSMakeRect(0, 0, size.width, size.height - (carbon_menu_bar_visible() ? 22 : 0));
}
- (NSDictionary *)s32_modeDeviceDescription
{
    NSMutableDictionary *d = [[[self deviceDescription] mutableCopy] autorelease];
    [d setObject:[NSValue valueWithSize:mode_size()] forKey:NSDeviceSize];
    return d;
}
@end

@implementation NSEvent (S32Mode)
- (NSWindow *)s32_modeWindow
{
    NSWindow *window = [self window];
    return s32_cgl_is_fullscreen_window(window) ? nil : window;
}
- (NSPoint)s32_modeLocationInWindow
{
    NSPoint p = [self locationInWindow];
    S32ModeWindow *state = state_of([self window]);
    if (state) return NSMakePoint(p.x / state->scale, p.y / state->scale);
    NSPoint host = [[self window] convertPointToScreen:p];
    NSRect to = picture();
    double scale = to.size.width / mode_size().width;
    return NSMakePoint((host.x - to.origin.x) / scale, (host.y - to.origin.y) / scale);
}
@end

@implementation NSWindow (S32Mode)
- (NSRect)s32_modeFrame { return state_of(self)->guest; }
- (NSPoint)s32_modeConvertBaseToScreen:(NSPoint)p
{
    NSPoint origin = state_of(self)->guest.origin;
    return NSMakePoint(p.x + origin.x, p.y + origin.y);
}
- (NSPoint)s32_modeConvertScreenToBase:(NSPoint)p
{
    NSPoint origin = state_of(self)->guest.origin;
    return NSMakePoint(p.x - origin.x, p.y - origin.y);
}
- (NSRect)s32_modeConvertRectToScreen:(NSRect)r
{
    NSPoint origin = state_of(self)->guest.origin;
    return NSOffsetRect(r, origin.x, origin.y);
}
- (NSRect)s32_modeConvertRectFromScreen:(NSRect)r
{
    NSPoint origin = state_of(self)->guest.origin;
    return NSOffsetRect(r, -origin.x, -origin.y);
}
- (NSPoint)s32_modeMouseLocation
{
    NSPoint p = [self mouseLocationOutsideOfEventStream];
    double scale = state_of(self)->scale;
    return NSMakePoint(p.x / scale, p.y / scale);
}
@end

static NSPoint times(NSPoint p, double scale) { return NSMakePoint(p.x * scale, p.y * scale); }
static NSSize size_times(NSSize s, double scale) { return NSMakeSize(s.width * scale, s.height * scale); }
static NSRect rect_times(NSRect r, double scale) { return (NSRect){times(r.origin, scale), size_times(r.size, scale)}; }

@implementation NSView (S32Mode)
- (NSRect)s32_modeFrame
{
    return (NSRect){NSZeroPoint, [[self window] contentRectForFrameRect:state_of([self window])->guest].size};
}
- (NSPoint)s32_modeConvertPoint:(NSPoint)p fromView:(NSView *)view
{
    if (!view) p = times(p, state_of([self window])->scale);
    return NATIVE(NSPoint, self, @selector(convertPoint:fromView:), NSPoint, NSView *)(self, @selector(convertPoint:fromView:), p, view);
}
- (NSPoint)s32_modeConvertPoint:(NSPoint)p toView:(NSView *)view
{
    p = NATIVE(NSPoint, self, @selector(convertPoint:toView:), NSPoint, NSView *)(self, @selector(convertPoint:toView:), p, view);
    return view ? p : times(p, 1 / state_of([self window])->scale);
}
- (NSSize)s32_modeConvertSize:(NSSize)s fromView:(NSView *)view
{
    if (!view) s = size_times(s, state_of([self window])->scale);
    return NATIVE(NSSize, self, @selector(convertSize:fromView:), NSSize, NSView *)(self, @selector(convertSize:fromView:), s, view);
}
- (NSSize)s32_modeConvertSize:(NSSize)s toView:(NSView *)view
{
    s = NATIVE(NSSize, self, @selector(convertSize:toView:), NSSize, NSView *)(self, @selector(convertSize:toView:), s, view);
    return view ? s : size_times(s, 1 / state_of([self window])->scale);
}
- (NSRect)s32_modeConvertRect:(NSRect)r fromView:(NSView *)view
{
    if (!view) r = rect_times(r, state_of([self window])->scale);
    return NATIVE(NSRect, self, @selector(convertRect:fromView:), NSRect, NSView *)(self, @selector(convertRect:fromView:), r, view);
}
- (NSRect)s32_modeConvertRect:(NSRect)r toView:(NSView *)view
{
    r = NATIVE(NSRect, self, @selector(convertRect:toView:), NSRect, NSView *)(self, @selector(convertRect:toView:), r, view);
    return view ? r : rect_times(r, 1 / state_of([self window])->scale);
}
@end

static NSRect (*original_constrain)(id, SEL, NSRect, NSScreen *);

static NSRect constrain(NSWindow *self, SEL _cmd, NSRect frame, NSScreen *screen)
{
    if (state_of(self) || (s32_display_mode_switched() && fills_mode([self contentRectForFrameRect:frame]))) return frame;
    return original_constrain(self, _cmd, frame, screen);
}

__attribute__((constructor)) static void install_mode_windows(void)
{
    s32_display_add_observer(mode_changed, NULL);
    Method m = class_getInstanceMethod(objc_getClass("NSWindow"), @selector(constrainFrameRect:toScreen:));
    if (m) original_constrain = (NSRect(*)(id, SEL, NSRect, NSScreen *))method_setImplementation(m, (IMP)constrain);
}
