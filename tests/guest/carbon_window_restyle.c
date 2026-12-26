// sdk: 10.6
// A window's frame follows class and attribute changes made after creation, as Grid 2's
// full-screen setup needs: kWindowNoTitleBarAttribute set with HIWindowChangeAttributes
// leaves a document window without a title bar (structure equals content), clearing it
// brings the title bar back, and SetWindowClass to kPlainWindowClass gives "a single-pixel
// window frame" (MacWindows.h, 10.6 SDK).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static void widths(WindowRef w, const char *label)
{
    Rect content, structure;
    GetWindowBounds(w, kWindowContentRgn, &content);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    printf("%s: content %dx%d, frame top %d left %d bottom %d right %d\n", label, content.right - content.left,
           content.bottom - content.top, content.top - structure.top, content.left - structure.left,
           structure.bottom - content.bottom, structure.right - content.right);
}

int main(void)
{
    Rect r = {100, 100, 400, 500};
    WindowRef w = NULL;
    OSStatus err = CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute,
                                   &r, &w);
    printf("create %d\n", (int)err);
    Rect content;
    GetWindowBounds(w, kWindowContentRgn, &content);
    Rect structure;
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    printf("titled: title bar %d\n", content.top - structure.top > 0);

    int set[] = {kHIWindowBitNoTitleBar, 0};
    err = HIWindowChangeAttributes(w, set, NULL);
    printf("no title bar %d, attribute %d\n", (int)err, HIWindowTestAttribute(w, kHIWindowBitNoTitleBar));
    widths(w, "no title bar");

    HIRect full = CGRectMake(0, 0, 800, 600);
    HIWindowSetBounds(w, kWindowContentRgn, kHICoordSpace72DPIGlobal, &full);
    widths(w, "resized");

    err = HIWindowChangeAttributes(w, NULL, set);
    GetWindowBounds(w, kWindowContentRgn, &content);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    printf("title bar back %d: title bar %d, content %dx%d\n", (int)err, content.top - structure.top > 0,
           content.right - content.left, content.bottom - content.top);

    err = SetWindowClass(w, kPlainWindowClass);
    printf("plain class %d\n", (int)err);
    widths(w, "plain");

    err = SetWindowClass(w, kDocumentWindowClass);
    GetWindowBounds(w, kWindowContentRgn, &content);
    GetWindowBounds(w, kWindowStructureRgn, &structure);
    printf("document again %d: title bar %d, content %dx%d\n", (int)err, content.top - structure.top > 0,
           content.right - content.left, content.bottom - content.top);
    DisposeWindow(w);
    return 0;
}
