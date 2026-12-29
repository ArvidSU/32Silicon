// sdk: 10.6
/* the full screen of Mac OS X 10.7 for Carbon windows */
#include <Carbon/Carbon.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>

static OSStatus (*toggle)(WindowRef);
static Boolean (*is_full)(WindowRef);
static WindowRef window;
static int last;

static OSStatus handle(EventHandlerCallRef next, EventRef event, void *user)
{
    static const char *const names[] = {"content size", "enter started", "enter completed", "exit started", "exit completed"};
    WindowRef which = NULL;
    HISize size = {0, 0};
    GetEventParameter(event, kEventParamDirectObject, typeWindowRef, NULL, sizeof(which), NULL, &which);
    last = GetEventKind(event);
    printf("%s, window %d, full screen %d", names[last - 240], which == window, is_full(window));
    if (last == 240) printf(", a size %d", !GetEventParameter(event, kEventParamDimensions, typeHISize, NULL, sizeof(size), NULL, &size) &&
                            size.width >= 640 && size.height >= 400);
    printf(", main thread %d\n", pthread_main_np());
    return eventNotHandledErr;
}

static void wait_for(int kind)
{
    for (int k = 0; k < 100 && last != kind; ++k) RunCurrentEventLoop(0.02);
}

static void *second(void *result)
{
    *(OSStatus *)result = toggle(window);
    return NULL;
}

int main(void)
{
    toggle = (OSStatus(*)(WindowRef))dlsym(RTLD_DEFAULT, "HIWindowToggleFullScreen");
    is_full = (Boolean(*)(WindowRef))dlsym(RTLD_DEFAULT, "HIWindowIsFullScreen");
    printf("functions %d %d\n", toggle != NULL, is_full != NULL);
    setvbuf(stdout, NULL, _IOLBF, 0);
    Rect bounds = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, &bounds, &window);
    EventTypeSpec kinds[5];
    for (int k = 0; k < 5; ++k) kinds[k] = (EventTypeSpec){kEventClassWindow, 240 + k};
    InstallWindowEventHandler(window, NewEventHandlerUPP(handle), 5, kinds, NULL, NULL);
    ShowWindow(window);
    printf("without the attribute %d %d\n", toggle(window) != noErr, is_full(window));
    int primary[] = {45, 0};
    printf("attribute %d", (int)HIWindowChangeAttributes(window, primary, NULL));
    printf(" %d\n", HIWindowTestAttribute(window, 45));
    printf("toggle %d\n", (int)toggle(window));
    wait_for(242);
    printf("full screen %d\n", is_full(window));
    pthread_t thread;
    OSStatus result = -1;
    pthread_create(&thread, NULL, second, &result);
    wait_for(244);
    pthread_join(thread, NULL);
    printf("from another thread %d, full screen %d\n", (int)result, is_full(window));
    printf("no window %d %d\n", (int)toggle(NULL), is_full(NULL));
    return 0;
}
