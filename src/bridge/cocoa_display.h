#ifndef S32_COCOA_DISPLAY_H
#define S32_COCOA_DISPLAY_H

#import <AppKit/AppKit.h>

int s32_mode_answers(id target, SEL sel);
void s32_mode_window_follow(NSWindow *window);
void s32_mode_window_leave(NSWindow *window);
void s32_mode_window_centered(NSWindow *window);
void s32_mode_window_fill(NSWindow *window, NSView *view);
int s32_display_is_shield(NSWindow *window);

#endif
