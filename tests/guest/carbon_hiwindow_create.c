// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static OSStatus create(WindowRef *out, uint32_t *after)
{
    int attributes[] = {kHIWindowBitCloseBox, kHIWindowBitCollapseBox, 0};
    HIRect bounds = CGRectMake(100, 120, 300, 200);
    volatile uint32_t guard[2] = {0x5a5a5a5a, 0x5a5a5a5a};
    OSStatus err = HIWindowCreate(kDocumentWindowClass, attributes, NULL, kHICoordSpaceScreenPixel, &bounds, out);
    *after = guard[0] & guard[1];
    return err;
}

int main(void)
{
    WindowRef window = NULL;
    uint32_t guard = 0;
    OSStatus err = create(&window, &guard);
    Rect r = {0, 0, 0, 0};
    OSStatus bounds = window ? GetWindowBounds(window, kWindowContentRgn, &r) : -1;
    printf("create %d window %d guard intact %d\n", (int)err, window != NULL, guard == 0x5a5a5a5a);
    printf("bounds %d %d %d %d %d\n", (int)bounds, r.left, r.top, r.right - r.left, r.bottom - r.top);
    if (window) DisposeWindow(window);
    return 0;
}
