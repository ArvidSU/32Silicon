/* A view of a compositing window that flushes the window's port from its draw handler is drawn once, not again and again. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>

struct event_type { unsigned cls, kind; };
extern int CreateNewWindow(unsigned cls, unsigned attributes, const short *bounds, void **window);
extern int CreateUserPaneControl(void *window, const short *bounds, unsigned features, void **control);
extern int HIViewSetNeedsDisplay(void *view, unsigned char needs);
extern void *GetControlEventTarget(void *control);
extern int InstallEventHandler(void *target, void *handler, unsigned long n, const struct event_type *types, void *data, void **ref);
extern void *GetWindowPort(void *window);
extern void QDFlushPortBuffer(void *port, void *region);
extern void ShowWindow(void *window);

static void *window;
static int draws, depth, deepest;

static int draw(void *call, void *event, void *data)
{
    (void)call, (void)event, (void)data;
    if (++depth > deepest) deepest = depth;
    if (++draws > 50) {
        printf("drawn over and over\n");
        exit(0);
    }
    QDFlushPortBuffer(GetWindowPort(window), NULL);
    --depth;
    return 0;
}

int main(void)
{
    short bounds[4] = {100, 100, 300, 300}, at[4] = {10, 10, 60, 60};
    void *pane = NULL;
    printf("window %d\n", CreateNewWindow(6, 1u << 19, bounds, &window));
    printf("pane %d\n", CreateUserPaneControl(window, at, 0, &pane));
    struct event_type type = {'cntl', 4};
    printf("handler %d\n", InstallEventHandler(GetControlEventTarget(pane), (void *)draw, 1, &type, NULL, NULL));
    ShowWindow(window);
    draws = 0;
    HIViewSetNeedsDisplay(pane, 1);
    QDFlushPortBuffer(GetWindowPort(window), NULL);
    printf("draws %d, deepest %d\n", draws, deepest);
    draws = 0;
    QDFlushPortBuffer(GetWindowPort(window), NULL);
    printf("nothing left to draw %d\n", draws);
    return 0;
}
