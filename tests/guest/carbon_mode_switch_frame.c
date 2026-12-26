// sdk: 10.6
// A window's frame keeps its size when the program switches the display mode: Zuma measures
// its title bar with GetWindowBounds before it switches to 640x480 and subtracts it from every
// click's kEventParamWindowMouseLocation, which is relative to the structure's top left.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

static void frame(WindowRef w, int out[4])
{
    Rect content, structure;
    GetWindowBounds(w, kWindowContentRgn, &content);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    out[0] = content.top - structure.top;
    out[1] = content.left - structure.left;
    out[2] = structure.bottom - content.bottom;
    out[3] = structure.right - content.right;
}

int main(void)
{
    Rect r = {0, 0, 480, 640};
    WindowRef w = NULL;
    OSStatus err = CreateNewWindow(kDocumentWindowClass,
                                   kWindowCloseBoxAttribute | kWindowCollapseBoxAttribute | kWindowStandardHandlerAttribute,
                                   &r, &w);
    ShowWindow(w);
    int before[4], after[4];
    frame(w, before);
    printf("create %d title bar %d\n", (int)err, before[0] > 0);
    CGDirectDisplayID display = CGMainDisplayID();
    CGDisplayCapture(display);
    boolean_t exact = 0;
    CFDictionaryRef mode = CGDisplayBestModeForParameters(display, 32, 640, 480, &exact);
    err = CGDisplaySwitchToMode(display, mode);
    printf("switch %d now %zux%zu\n", (int)err, CGDisplayPixelsWide(display), CGDisplayPixelsHigh(display));
    frame(w, after);
    printf("same frame %d\n", before[0] == after[0] && before[1] == after[1] && before[2] == after[2] &&
                                  before[3] == after[3]);
    GetWindowBounds(w, kWindowContentRgn, &r);
    printf("content %d,%d %dx%d\n", r.left, r.top, r.right - r.left, r.bottom - r.top);
    CGDisplayRelease(display);
    frame(w, after);
    printf("released, same frame %d\n", before[0] == after[0] && before[1] == after[1] && before[2] == after[2] &&
                                             before[3] == after[3]);
    return 0;
}
