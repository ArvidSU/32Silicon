// sdk: 10.6
// kEventControlBoundsChanged goes to the view whose frame changed and stops there, even when that
// view's handlers leave it unhandled: Feral's views move their subviews by their own change and
// return eventNotHandledErr, so a superview that also saw the event would move them again.
#include <Carbon/Carbon.h>
#include "carbon_ui_check.h"

static HIViewRef content, button;

static OSStatus changed(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    HIViewRef subject = NULL;
    GetEventParameter(event, kEventParamDirectObject, typeControlRef, NULL, sizeof(subject), NULL, &subject);
    Rect before, after;
    GetEventParameter(event, kEventParamOriginalBounds, typeQDRectangle, NULL, sizeof(before), NULL, &before);
    GetEventParameter(event, kEventParamCurrentBounds, typeQDRectangle, NULL, sizeof(after), NULL, &after);
    printf("%s handler: subject %s, %d %d %d %d -> %d %d %d %d\n", (const char *)user,
           subject == button ? "button" : subject == content ? "content" : "other", before.top, before.left,
           before.bottom, before.right, after.top, after.left, after.bottom, after.right);
    return eventNotHandledErr;
}

int main(void)
{
    WindowRef w = ui_window(kMovableModalWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, 100,
                            100, 110, 574, 'A');
    HIViewFindByID(HIViewGetRoot(w), kHIViewWindowContentID, &content);
    Rect r = {0, 0, 20, 80};
    CreatePushButtonControl(w, &r, CFSTR("Continue"), &button);
    static const EventTypeSpec spec = {kEventClassControl, kEventControlBoundsChanged};
    InstallEventHandler(GetControlEventTarget(content), NewEventHandlerUPP(changed), 1, &spec, (void *)"content", NULL);
    InstallEventHandler(GetControlEventTarget(button), NewEventHandlerUPP(changed), 1, &spec, (void *)"button", NULL);
    InstallEventHandler(GetWindowEventTarget(w), NewEventHandlerUPP(changed), 1, &spec, (void *)"window", NULL);
    printf("set button bounds\n");
    SetRect(&r, 10, 30, 93, 50);
    SetControlBounds(button, &r);
    printf("move button frame\n");
    HIRect frame = CGRectMake(20, 40, 83, 20);
    HIViewSetFrame(button, &frame);
    printf("grow the window\n");
    Rect bounds = {100, 100, 302, 574};
    SetWindowBounds(w, kWindowContentRgn, &bounds);
    return 0;
}
