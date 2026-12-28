// sdk: 10.6
// Controls keep an object of the program in a property, and the program deletes it when it hears that the
// control is being disposed. Only reading the property works by then.
#include <Carbon/Carbon.h>
#include <stdio.h>

static WindowRef window;
static int alive;

static OSStatus disposed(EventHandlerCallRef next, EventRef event, void *context)
{
    (void)next;
    ControlRef control = NULL;
    GetEventParameter(event, kEventParamDirectObject, typeControlRef, NULL, sizeof(control), NULL, &control);
    char text[8] = "none";
    UInt32 size = 0;
    int err = GetControlProperty(control, 'Test', 'name', sizeof(text), &size, text);
    printf("%s disposed: property %d %s size %u, no such property %d", (const char *)context, err, text, (unsigned)size,
           (int)GetControlProperty(control, 'Test', 'none', sizeof(text), &size, text));
    printf(", valid %d, remove %d\n", IsValidControlHandle(control), (int)RemoveControlProperty(control, 'Test', 'name'));
    if (!err) --alive;
    return eventNotHandledErr;
}

static ControlRef add(ControlRef parent, const char *name, short left)
{
    static const EventTypeSpec dispose = {kEventClassControl, kEventControlDispose};
    Rect r = {10, left, 90, left + 80};
    ControlRef control = NULL;
    CreateUserPaneControl(window, &r, kControlSupportsEmbedding, &control);
    if (parent) HIViewAddSubview(parent, control);
    SetControlProperty(control, 'Test', 'name', strlen(name) + 1, name);
    InstallControlEventHandler(control, disposed, 1, &dispose, (void *)name, NULL);
    ++alive;
    return control;
}

static void build(void)
{
    Rect r = {100, 100, 300, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowCompositingAttribute, &r, &window);
}

int main(void)
{
    build();
    add(add(NULL, "page", 10), "inside", 20);
    DisposeWindow(window);
    printf("after DisposeWindow %d left\n", alive);
    build();
    add(add(NULL, "page", 10), "inside", 20);
    CFRelease(window);
    printf("after CFRelease %d left\n", alive);
    build();
    DisposeControl(add(NULL, "single", 10));
    printf("after DisposeControl %d left\n", alive);
    DisposeWindow(window);
    return 0;
}
