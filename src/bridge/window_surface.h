#pragma once
#include <CoreGraphics/CoreGraphics.h>

void s32_window_surface_flushed(CGContextRef context);
CGRect s32_window_surface_clip(CGContextRef context, CGRect clip);
#ifdef __OBJC__
#import <AppKit/AppKit.h>
BOOL s32_window_has_surface(NSWindow *window);
void s32_window_surface_redraw(id target, const NSRect *rect);
void s32_window_surface_view_draws(NSView *view, NSRect dirty);
uint32_t s32_window_surface_pixels(NSWindow *window, int32_t *row_bytes, int *width, int *height);
void s32_window_surface_drawn(NSWindow *window, BOOL flush, BOOL under_opengl);
#endif
