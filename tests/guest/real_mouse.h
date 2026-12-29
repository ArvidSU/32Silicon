// Mouse events that travel the way a person's do, so that real macOS tracks them too.
#pragma once
#include <ApplicationServices/ApplicationServices.h>
#include <pthread.h>
#include <unistd.h>

typedef struct {
    CGEventType type;
    float x, y;
} RealMouse;

static RealMouse real_mouse_steps[16];
static int real_mouse_count;

static void *real_mouse_thread(void *unused)
{
    (void)unused;
    for (int k = 0; k < real_mouse_count; ++k) {
        const RealMouse *m = &real_mouse_steps[k];
        CGMouseButton button = m->type == kCGEventRightMouseDown || m->type == kCGEventRightMouseUp ? kCGMouseButtonRight
                               : m->type == kCGEventOtherMouseDown || m->type == kCGEventOtherMouseUp ? kCGMouseButtonCenter
                                                                                                      : kCGMouseButtonLeft;
        CGEventRef event = CGEventCreateMouseEvent(NULL, m->type, CGPointMake(m->x, m->y), button);
        CGEventPost(kCGHIDEventTap, event);
        CFRelease(event);
        usleep(60000);
    }
    return NULL;
}

/* Returns at once; the events follow every 60 milliseconds. */
static inline void real_mouse(int count, const RealMouse *steps)
{
    pthread_t thread;
    real_mouse_count = count;
    memcpy(real_mouse_steps, steps, (size_t)count * sizeof(*steps));
    pthread_create(&thread, NULL, real_mouse_thread, NULL);
    pthread_detach(thread);
}
