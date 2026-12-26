#include "window.h"

#include <stdlib.h>
#include <string.h>

__attribute__((weak)) NSWindow *s32_window_host(uint32_t window_ref)
{
    (void)window_ref;
    return NULL;
}

__attribute__((weak)) NSView *s32_window_content_view(uint32_t window_ref)
{
    (void)window_ref;
    return NULL;
}

__attribute__((weak)) uint32_t s32_window_for_port(uint32_t port)
{
    return port;
}

__attribute__((weak)) uint32_t s32_window_port(uint32_t window_ref)
{
    return window_ref;
}

__attribute__((weak)) int s32_window_content_size(uint32_t window_ref, int *width, int *height)
{
    (void)window_ref;
    *width = *height = 0;
    return -1;
}

__attribute__((weak)) void s32_window_register_drawable_observer(uint32_t window_ref,
                                                               void (*changed)(uint32_t window_ref, void *context),
                                                               void *context)
{
    (void)window_ref;
    (void)changed;
    (void)context;
}

__attribute__((weak)) void s32_window_unregister_drawable_observer(uint32_t window_ref,
                                                                 void (*changed)(uint32_t window_ref, void *context),
                                                                 void *context)
{
    (void)window_ref;
    (void)changed;
    (void)context;
}
