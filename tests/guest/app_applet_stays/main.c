// sdk: 10.6
/* What Script Editor puts into an application it saves: a program that hands everything to the 'aplt' component. */
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show_notes(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef info)
{
    char path[1024], line[256];
    snprintf(path, sizeof(path), "%s/applet.txt", getenv("TMPDIR"));
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof(line), f)) printf("script: %s", line);
    if (f) fclose(f);
    fflush(stdout);
}

int main(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &main, show_notes, CFSTR("NSApplicationWillTerminateNotification"),
                                    NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    ComponentInstance applet = OpenDefaultComponent('aplt', 'scpt');
    printf("applet %d\n", applet != NULL);
    fflush(stdout);
    if (!applet) return 1;
    struct { ComponentParameters head; long instance; } call = {{0, 0, 0, {0}}, 0};
    call.head.params[0] = (long)applet;
    printf("result %ld\n", (long)CallComponentDispatch(&call.head));
    return 0;
}
