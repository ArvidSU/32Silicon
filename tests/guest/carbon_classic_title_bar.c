// sdk: 10.6
// Document windows have the 22-point title bar of Mac OS X 10.6 whatever height macOS draws, so a
// program that hides the title bar above the screen (Zuma's Revenge's full screen sets the structure
// to (-22, 0, height, width)) gets content that covers the display exactly, which SmartDX checks
// before it lays out its full-screen picture. The rest of the taller host title bar still drags.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    Rect r = {100, 100, 400, 500};
    WindowRef w = NULL;
    OSStatus err = CreateNewWindow(kDocumentWindowClass, kWindowCloseBoxAttribute | kWindowStandardHandlerAttribute, &r, &w);
    ShowWindow(w);
    printf("create %d\n", (int)err);
    Rect widths;
    GetWindowStructureWidths(w, &widths);
    printf("structure widths top %d left %d bottom %d right %d\n", widths.top, widths.left, widths.bottom, widths.right);
    Rect content, structure;
    GetWindowBounds(w, kWindowContentRgn, &content);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    printf("title bar above the content %d\n", content.top - structure.top);
    CGRect display = CGDisplayBounds(CGMainDisplayID());
    short width = (short)display.size.width, height = (short)display.size.height;
    Rect cover = {-22, 0, height, width};
    SetWindowBounds(w, kWindowStructureRgn, &cover);
    GetWindowBounds(w, kWindowContentRgn, &content);
    printf("content covers the display %d\n", content.top == 0 && content.left == 0 && content.bottom == height && content.right == width);
    Rect port;
    GetWindowPortBounds(w, &port);
    printf("port is the display's size %d\n", port.right - port.left == width && port.bottom - port.top == height);
    Rect moved = {200, 200, 500, 600};
    SetWindowBounds(w, kWindowContentRgn, &moved);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    WindowRef found = NULL;
    Point inside = {(short)(structure.top + 2), 300};
    WindowPartCode part = FindWindow(inside, &found);
    printf("title bar click: part %d, this window %d\n", part, found == w);
    Point content_point = {350, 300};
    part = FindWindow(content_point, &found);
    printf("content click: part %d, this window %d\n", part, found == w);
    DisposeWindow(w);
    return 0;
}
