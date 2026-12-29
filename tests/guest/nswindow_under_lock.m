// sdk: 10.6
/* a thread makes and changes a window while it holds a lock the main thread waits for, as Allegro's games do */
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>

static pthread_mutex_t plain = PTHREAD_MUTEX_INITIALIZER, again;
static volatile int stage;
static NSWindow *window;

@interface Maker : NSObject
@end
@implementation Maker
+ (void)make:(id)unused
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    pthread_mutex_lock(&plain);
    pthread_mutex_lock(&again);
    pthread_mutex_lock(&again);
    stage = 1;
    usleep(100000);
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 240) styleMask:NSTitledWindowMask
                                           backing:NSBackingStoreBuffered defer:NO];
    [window setTitle:@"made under a lock"];
    pthread_mutex_unlock(&plain);
    usleep(100000);
    [window setContentSize:NSMakeSize(400, 300)];
    pthread_mutex_unlock(&again);
    pthread_mutex_unlock(&again);
    [pool release];
}
@end

static void *count(void *counter)
{
    for (int k = 0; k < 20000; ++k) {
        pthread_mutex_lock(&plain);
        ++*(int *)counter;
        pthread_mutex_unlock(&plain);
    }
    return NULL;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&again, &attr);
    [NSThread detachNewThreadSelector:@selector(make:) toTarget:[Maker class] withObject:nil];
    while (!stage) usleep(1000);
    pthread_mutex_lock(&plain);
    printf("window %d title %s\n", window != nil, [[window title] UTF8String]);
    pthread_mutex_unlock(&plain);
    pthread_mutex_lock(&again);
    NSSize size = [[window contentView] frame].size;
    printf("content %.0f x %.0f\n", size.width, size.height);
    pthread_mutex_unlock(&again);
    int counter = 0;
    pthread_t threads[3];
    for (int k = 0; k < 3; ++k) pthread_create(&threads[k], NULL, count, &counter);
    count(&counter);
    for (int k = 0; k < 3; ++k) pthread_join(threads[k], NULL);
    printf("counted %d\n", counter);
    [pool release];
    return 0;
}
