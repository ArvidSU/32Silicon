/* The context of kEventControlDraw, kept and used after the draw, is in root view coordinates; the port's own context is not changed. */
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

struct event_type { unsigned cls, kind; };
extern int CreateNewWindow(unsigned cls, unsigned attributes, const short *bounds, void **window);
extern int CreateUserPaneControl(void *window, const short *bounds, unsigned features, void **control);
extern int HIViewSetNeedsDisplay(void *view, unsigned char needs);
extern void *GetControlEventTarget(void *control);
extern int InstallEventHandler(void *target, void *handler, unsigned long n, const struct event_type *types, void *data, void **ref);
extern int GetEventParameter(void *event, unsigned name, unsigned type, void *actual, unsigned long size, void *got, void *data);
extern int GetWindowBounds(void *window, unsigned short region, short *bounds);
extern void *GetWindowPort(void *window);
extern void QDFlushPortBuffer(void *port, void *region);
extern int QDBeginCGContext(void *port, CGContextRef *context);
extern int QDEndCGContext(void *port, CGContextRef *context);
extern void ShowWindow(void *window);

static CGContextRef kept;

static int draw(void *call, void *event, void *data)
{
    (void)call, (void)data;
    GetEventParameter(event, 'cntx', 'cntx', NULL, sizeof(kept), NULL, &kept);
    return 0;
}

int main(void)
{
    short bounds[4] = {100, 100, 300, 400}, at[4] = {10, 20, 60, 90}, outer[4], inner[4];
    void *window = NULL, *pane = NULL;
    CreateNewWindow(6, 1u << 19, bounds, &window);
    CreateUserPaneControl(window, at, 0, &pane);
    struct event_type type = {'cntl', 4};
    InstallEventHandler(GetControlEventTarget(pane), (void *)draw, 1, &type, NULL, NULL);
    ShowWindow(window);
    HIViewSetNeedsDisplay(pane, 1);
    QDFlushPortBuffer(GetWindowPort(window), NULL);
    GetWindowBounds(window, 32, outer);
    GetWindowBounds(window, 33, inner);
    CGAffineTransform m = CGContextGetCTM(kept);
    CGPoint top = CGPointApplyAffineTransform(CGPointMake(inner[1] - outer[1], inner[0] - outer[0]), m);
    printf("kept: %g %g, content starts at %g,%g\n", m.a, m.d, top.x, top.y);
    CGContextSetRGBFillColor(kept, 1, 0, 0, 1);
    CGContextFillRect(kept, CGRectMake(inner[1] - outer[1] + 5, inner[0] - outer[0] + 3, 2, 2));
    CGContextRef port = NULL;
    QDBeginCGContext(GetWindowPort(window), &port);
    m = CGContextGetCTM(port);
    printf("port: %g %g, starts at %g,%g\n", m.a, m.d, m.tx, m.ty);
    QDEndCGContext(GetWindowPort(window), &port);
    return 0;
}
