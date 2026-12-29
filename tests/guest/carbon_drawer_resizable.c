// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

/* A drawer that can be resized, as Qt 4 makes all of them */

int main(void)
{
    Rect big = {100, 300, 400, 700}, small = {0, 0, 1, 1}, size = {0, 0, 200, 150};
    WindowRef parent = NULL, drawer = NULL, held = NULL;
    WindowAttributes attributes = 0;
    HIViewRef root = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute, &big, &parent);
    OSStatus err = CreateNewWindow(kDrawerWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute | kWindowLiveResizeAttribute | kWindowResizableAttribute, &small, &drawer);
    printf("drawer %d %d\n", (int)err, drawer != NULL);
    if (!drawer) return 1;
    GetWindowAttributes(drawer, &attributes);
    printf("resizable %d compositing %d\n", (attributes & kWindowResizableAttribute) != 0, (attributes & kWindowCompositingAttribute) != 0);
    printf("root %d %d\n", (int)GetRootControl(drawer, &root), root != NULL);
    printf("bounds %d parent %d\n", (int)SetWindowBounds(drawer, kWindowContentRgn, &size), (int)SetDrawerParent(drawer, parent));
    printf("its parent %d\n", (held = GetDrawerParent(drawer)) == parent);
    DisposeWindow(drawer);
    DisposeWindow(parent);
    return 0;
}
