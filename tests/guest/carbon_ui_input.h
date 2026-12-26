/* Mouse input for tests of functions that track the mouse. Real macOS tracks the real mouse only, so
   there the button goes down with ui_press, and ui_run starts a thread that moves the mouse while the
   tracking function runs. In 32Silicon's headless mode, where nothing may reach the real mouse,
   ui_run posts the same steps to the main event queue instead. Points are global. */
#ifndef CARBON_UI_INPUT_H
#define CARBON_UI_INPUT_H

#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

struct ui_step {
    UInt32 kind;
    float x, y;
};

static struct ui_step ui_steps[64];
static int ui_count, ui_running, ui_secondary, ui_pause = 120;
static UInt32 ui_modifiers;
static pthread_t ui_thread;

static inline int ui_real(void) { return !getenv("S32_HEADLESS"); }

static inline void ui_post_real(UInt32 kind, float x, float y)
{
    CGEventType type = kind == kEventMouseDown  ? (ui_secondary ? kCGEventRightMouseDown : kCGEventLeftMouseDown)
                       : kind == kEventMouseUp  ? (ui_secondary ? kCGEventRightMouseUp : kCGEventLeftMouseUp)
                       : kind == kEventMouseMoved ? kCGEventMouseMoved
                       : ui_secondary           ? kCGEventRightMouseDragged
                                                : kCGEventLeftMouseDragged;
    CGEventRef e = CGEventCreateMouseEvent(NULL, type, CGPointMake(x, y),
                                           ui_secondary ? kCGMouseButtonRight : kCGMouseButtonLeft);
    CGEventSetFlags(e, (ui_modifiers & cmdKey ? kCGEventFlagMaskCommand : 0) |
                           (ui_modifiers & shiftKey ? kCGEventFlagMaskShift : 0) |
                           (ui_modifiers & optionKey ? kCGEventFlagMaskAlternate : 0) |
                           (ui_modifiers & controlKey ? kCGEventFlagMaskControl : 0));
    CGEventPost(kCGHIDEventTap, e);
    CFRelease(e);
}

static inline void ui_post_queue(UInt32 kind, float x, float y)
{
    EventRef e = NULL;
    CreateEvent(NULL, kEventClassMouse, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
    HIPoint p = {x, y};
    EventMouseButton button = ui_secondary ? kEventMouseButtonSecondary : kEventMouseButtonPrimary;
    UInt32 clicks = 1;
    SetEventParameter(e, kEventParamMouseLocation, typeHIPoint, sizeof(p), &p);
    SetEventParameter(e, kEventParamMouseButton, typeMouseButton, sizeof(button), &button);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(ui_modifiers), &ui_modifiers);
    if (kind == kEventMouseDown || kind == kEventMouseUp)
        SetEventParameter(e, kEventParamClickCount, typeUInt32, sizeof(clicks), &clicks);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
}

/* The real mouse belongs to the frontmost program. */
static inline void ui_ready(void)
{
    if (!ui_real()) return;
    ProcessSerialNumber me = {0, kCurrentProcess}, front;
    EventRecord e;
    Boolean same = false;
    SetFrontProcess(&me);
    for (int k = 0; k < 30 && !same; ++k) {
        WaitNextEvent(everyEvent, &e, 6, NULL);
        if (GetFrontProcess(&front) == noErr) SameProcess(&me, &front, &same);
    }
    for (int k = 0; k < 10; ++k) WaitNextEvent(everyEvent, &e, 3, NULL);
}

/* A step of kind 0 only waits. */
static inline void ui_step(UInt32 kind, float x, float y)
{
    if (ui_count < 64) ui_steps[ui_count++] = (struct ui_step){kind, x, y};
}

static inline void *ui_play(void *unused)
{
    (void)unused;
    for (int k = 0; k < ui_count; ++k) {
        usleep((useconds_t)ui_pause * 1000);
        if (ui_steps[k].kind) ui_post_real(ui_steps[k].kind, ui_steps[k].x, ui_steps[k].y);
    }
    return NULL;
}

/* The mouse goes down, and the program takes that event out of the queue as it would before tracking. */
static inline int ui_press(float x, float y)
{
    ui_count = 0;
    if (!ui_real()) {
        EventRef moved = NULL;
        ui_post_queue(kEventMouseMoved, x, y);
        if (ReceiveNextEvent(0, NULL, 0, true, &moved) == noErr) ReleaseEvent(moved);
        return 1;
    }
    EventRecord e;
    ui_post_real(kEventMouseMoved, x, y);
    ui_post_real(kEventMouseDown, x, y);
    for (int k = 0; k < 60; ++k)
        if (WaitNextEvent(mDownMask, &e, 2, NULL) && e.what == mouseDown) return 1;
    return 0;
}

static inline void ui_run(void)
{
    if (ui_real()) {
        ui_running = pthread_create(&ui_thread, NULL, ui_play, NULL) == 0;
        return;
    }
    SetMouseCoalescingEnabled(false, NULL);
    for (int k = 0; k < ui_count; ++k)
        if (ui_steps[k].kind) ui_post_queue(ui_steps[k].kind, ui_steps[k].x, ui_steps[k].y);
}

static inline void ui_end(void)
{
    if (ui_running) pthread_join(ui_thread, NULL);
    ui_running = 0;
    if (ui_real()) {
        EventRecord e;
        for (int k = 0; k < 5; ++k) WaitNextEvent(mDownMask | mUpMask, &e, 1, NULL);
    }
    FlushEventQueue(GetMainEventQueue());
}

#endif
