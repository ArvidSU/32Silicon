// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static void frame(const char *label, HIViewRef v)
{
    HIRect r = CGRectZero;
    HIViewGetFrame(v, &r);
    printf("%s %d %d %d %d\n", label, (int)r.origin.x, (int)r.origin.y, (int)r.size.width, (int)r.size.height);
}

static void content_size(WindowRef win, short width, short height)
{
    Rect r = {100, 100, (short)(100 + height), (short)(100 + width)};
    SetWindowBounds(win, kWindowContentRgn, &r);
}

int main(void)
{
    WindowRef win = NULL;
    Rect bounds = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, &bounds, &win);
    HIViewRef content = NULL;
    HIViewFindByID(HIViewGetRoot(win), kHIViewWindowContentID, &content);
    ControlRef pane = NULL;
    Rect inside = {0, 0, 300, 400};
    CreateUserPaneControl(win, &inside, 0, &pane);
    HILayoutInfo info;
    info.version = kHILayoutInfoVersionZero;
    HIViewGetLayoutInfo(pane, &info);
    info.binding.top.kind = kHILayoutBindTop;
    info.binding.left.kind = kHILayoutBindLeft;
    info.binding.bottom.kind = kHILayoutBindBottom;
    info.binding.right.kind = kHILayoutBindRight;
    HIViewSetLayoutInfo(pane, &info);
    frame("filling the content:", pane);
    content_size(win, 200, 150);
    frame("after halving the window:", pane);
    content_size(win, 0, 0);
    frame("after shrinking the content to nothing:", pane);
    content_size(win, 400, 300);
    frame("after restoring the window:", pane);
    content_size(win, 0, 0);
    content_size(win, 640, 480);
    frame("after growing from nothing:", pane);
    DisposeWindow(win);
    return 0;
}
