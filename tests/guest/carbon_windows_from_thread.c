// sdk: 10.6
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdio.h>

/* Feral's games run their WinMain on a thread of its own, which names the window while the main thread waits for events */
static WindowRef window;
static volatile int done, renamed;
static pthread_t worker;

static void show_title(const char *what)
{
    CFStringRef title = NULL;
    char text[64] = "?";
    CopyWindowTitleAsCFString(window, &title);
    if (title) {
        CFStringGetCString(title, text, sizeof(text), kCFStringEncodingUTF8);
        CFRelease(title);
    }
    printf("%s: %s\n", what, text);
}

static OSStatus on_title(EventHandlerCallRef next, EventRef event, void *data)
{
    ++renamed;
    return eventNotHandledErr;
}

static void *work(void *unused)
{
    Rect r;
    printf("title %d\n", (int)SetWindowTitleWithCFString(window, CFSTR("From a thread")));
    show_title("title");
    SetWTitle(window, (ConstStr255Param)"\11Old style");
    show_title("title");
    MoveWindow(window, 200, 220, false);
    SizeWindow(window, 300, 150, true);
    GetWindowBounds(window, kWindowContentRgn, &r);
    printf("moved to %d %d %d %d\n", r.left, r.top, r.right, r.bottom);
    SetRect(&r, 240, 260, 640, 460);
    printf("bounds %d\n", (int)SetWindowBounds(window, kWindowContentRgn, &r));
    HideWindow(window);
    printf("visible %d\n", IsWindowVisible(window));
    ShowWindow(window);
    printf("visible %d\n", IsWindowVisible(window));
    printf("alpha %d\n", (int)SetWindowAlpha(window, 0.5f));
    SelectWindow(window);
    printf("change %d\n", (int)ChangeWindowAttributes(window, kWindowNoAttributes, kWindowResizableAttribute));
    done = 1;
    return unused;
}

static void *rename_only(void *unused)
{
    SetWindowTitleWithCFString(window, CFSTR("While the main thread waits"));
    return unused;
}

int main(void)
{
    EventTypeSpec type = {kEventClassWindow, kEventWindowTitleChanged};
    Rect r = {100, 100, 300, 500};
    EventRef event;
    int k;
    setvbuf(stdout, NULL, _IONBF, 0);
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, &r, &window);
    InstallWindowEventHandler(window, NewEventHandlerUPP(on_title), 1, &type, NULL, NULL);
    SetWindowTitleWithCFString(window, CFSTR("Main"));
    ShowWindow(window);
    pthread_create(&worker, NULL, work, NULL);
    for (k = 0; k < 400 && !done; ++k)
        if (!ReceiveNextEvent(0, NULL, 0.02, true, &event)) {
            SendEventToEventTarget(event, GetEventDispatcherTarget());
            ReleaseEvent(event);
        }
    pthread_join(worker, NULL);
    for (k = 0; k < 5; ++k) ReceiveNextEvent(0, NULL, 0.02, false, &event);
    show_title("main");
    pthread_create(&worker, NULL, rename_only, NULL);
    pthread_join(worker, NULL);
    for (k = 0; k < 5; ++k) ReceiveNextEvent(0, NULL, 0.02, false, &event);
    show_title("main");
    printf("renamed %d times\n", renamed);
    DisposeWindow(window);
    return 0;
}
