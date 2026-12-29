// sdk: 10.6
/* The root control of a window without compositing spans QuickDraw's space. Feral's games take a root of 65535 or more for that
   and place their buttons in the window's bounds. That it is 65535 follows from their code; it was not measured on an old Mac. */
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>

static void size_of(WindowRef window, ControlRef root, int *width, int *height)
{
    HIRect bounds;
    HIViewGetBounds(root, &bounds);
    if (bounds.size.width < 65535 || bounds.size.height < 65535) {
        *width = (int)bounds.size.width;
        *height = (int)bounds.size.height;
        return;
    }
    Rect content;
    GetWindowBounds(window, kWindowContentRgn, &content);
    *width = content.right - content.left;
    *height = content.bottom - content.top;
}

static int drawn(const Rect *area)
{
    RGBColor plain, here;
    int count = 0;
    GetCPixel(4, 4, &plain);
    for (int y = area->top; y < area->bottom; ++y)
        for (int x = area->left; x < area->right; ++x) {
            GetCPixel(x, y, &here);
            count += abs((here.red >> 8) - (plain.red >> 8)) + abs((here.blue >> 8) - (plain.blue >> 8)) > 8;
        }
    return count > 40;
}

static void show(const char *name, WindowAttributes attributes)
{
    Rect bounds = {100, 100, 244, 574}, small = {0, 0, 50, 50}, best = {0}, now;
    WindowRef window;
    ControlRef root = NULL, button = NULL;
    SInt16 base;
    int width, height;
    CreateNewWindow(kMovableModalWindowClass, attributes, &bounds, &window);
    if (GetRootControl(window, &root) || !root) CreateRootControl(window, &root);
    CreatePushButtonControl(window, &small, CFSTR("Quit"), &button);
    HIViewAddSubview(root, button);
    GetBestControlRect(button, &best, &base);
    size_of(window, root, &width, &height);
    SetRect(&now, width - 20 - (best.right - best.left), height - 20 - (best.bottom - best.top), width - 20, height - 20);
    SetControlBounds(button, &now);
    GetControlBounds(button, &now);
    printf("%s: button ends 20 from the corner %d", name, now.right == 474 - 20 && now.bottom == 144 - 20);
    ShowWindow(window);
    RunCurrentEventLoop(0.2);
    SetPortWindowPort(window);
    Rect corner = {104, 400, 124, 454};
    printf(", is seen %d\n", drawn(&corner));
    if (!(attributes & kWindowCompositingAttribute)) {
        HIRect inside;
        GetControlBounds(root, &now);
        HIViewGetBounds(root, &inside);
        printf("root %d %d %d %d, %.0f by %.0f\n", now.top, now.left, now.bottom, now.right, inside.size.width, inside.size.height);
    }
    DisposeWindow(window);
}

int main(void)
{
    show("compositing", kWindowStandardHandlerAttribute | kWindowCompositingAttribute);
    show("without compositing", kWindowStandardHandlerAttribute);
    return 0;
}
