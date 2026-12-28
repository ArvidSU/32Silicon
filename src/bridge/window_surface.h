#pragma once
#include <CoreGraphics/CoreGraphics.h>

void s32_window_surface_flushed(CGContextRef context);
CGRect s32_window_surface_clip(CGContextRef context, CGRect clip);
#ifdef __OBJC__
#import <AppKit/AppKit.h>
BOOL s32_window_has_surface(NSWindow *window);
void s32_window_surface_redraw(id target, const NSRect *rect);
void s32_window_surface_uncover(NSView *view, const NSRect *rect);
NSGraphicsContext *s32_window_surface_beneath(NSWindow *window);
void s32_window_surface_view_draws(NSView *view, NSRect dirty);
#endif
