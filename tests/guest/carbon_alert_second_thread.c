// sdk: 10.6
/* A second thread asks something with a standard alert while the main thread runs the application. */
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdio.h>

static OSStatus done(EventHandlerCallRef next, EventRef event, void *user)
{
    QuitApplicationEventLoop();
    return noErr;
}

static void *game(void *unused)
{
    AlertStdCFStringAlertParamRec with;
    DialogRef alert = NULL;
    DialogItemIndex hit = 0;
    GetStandardAlertDefaultParams(&with, kStdCFStringAlertVersionOne);
    with.cancelText = CFSTR("Cancel");
    with.cancelButton = kAlertStdAlertCancelButton;
    with.defaultButton = kAlertStdAlertOKButton;
    OSStatus made = CreateStandardAlert(kAlertNoteAlert, CFSTR("Quit?"), CFSTR("Are you sure?"), &with, &alert);
    OSStatus ran = RunStandardAlert(alert, NULL, &hit);
    printf("alert %d %d, answer %d\n", (int)made, (int)ran, hit);
    EventRef quit = NULL;
    CreateEvent(NULL, 'S32t', 1, 0, kEventAttributeNone, &quit);
    PostEventToQueue(GetMainEventQueue(), quit, kEventPriorityLow);
    ReleaseEvent(quit);
    return NULL;
}

int main(void)
{
    pthread_t thread;
    EventTypeSpec ours = {'S32t', 1};
    InstallApplicationEventHandler(NewEventHandlerUPP(done), 1, &ours, NULL, NULL);
    pthread_create(&thread, NULL, game, NULL);
    RunApplicationEventLoop();
    pthread_join(thread, NULL);
    printf("end\n");
    return 0;
}
