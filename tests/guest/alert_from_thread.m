// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>
static volatile int done;
static void *worker(void *a)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:@"A check failed"];
    [alert setInformativeText:@"details"];
    [alert addButtonWithTitle:@"Abort"];
    [alert addButtonWithTitle:@"Ignore"];
    int r = (int)[alert runModal];
    printf("answer %d\n", r);
    [alert release];
    [pool release];
    done = 1;
    return 0;
}
int main(void)
{
    [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    pthread_t t;
    pthread_create(&t, 0, worker, 0);
    pthread_join(t, 0);
    printf("done %d\n", done);
    return 0;
}
