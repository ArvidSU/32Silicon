// sdk: 10.6
#import <Foundation/Foundation.h>
#include <objc/objc-sync.h>
#include <pthread.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static id shared;
static int ready, waiting, woken;

static void *waiter(void *unused)
{
    objc_sync_enter(shared);
    objc_sync_enter(shared);
    ++waiting;
    while (!ready) {
        int r = objc_sync_wait(shared, 0);
        if (r) printf("wait failed %d\n", r);
    }
    ++woken;
    objc_sync_exit(shared);
    int r = objc_sync_exit(shared);
    if (r) printf("lost the lock %d\n", r);
    return 0;
}

static int now(int *value)
{
    objc_sync_enter(shared);
    int v = *value;
    objc_sync_exit(shared);
    return v;
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    shared = [NSObject new];
    int r = objc_sync_wait(shared, 10);
    printf("not owned %d", r);
    r = objc_sync_notify(shared);
    printf(" %d", r);
    r = objc_sync_notifyAll(shared);
    printf(" %d\n", r);
    objc_sync_enter(shared);
    r = objc_sync_wait(shared, 20);
    printf("alone %d", r);
    r = objc_sync_notify(shared);
    printf(" notify %d", r);
    r = objc_sync_exit(shared);
    printf(" exit %d", r);
    r = objc_sync_exit(shared);
    printf(" again %d\n", r);

    pthread_t threads[3];
    for (int k = 0; k < 3; ++k) pthread_create(&threads[k], 0, waiter, 0);
    while (now(&waiting) < 3) usleep(1000);
    objc_sync_enter(shared);
    ready = 1;
    objc_sync_notify(shared);
    objc_sync_exit(shared);
    while (now(&woken) < 1) usleep(1000);
    usleep(50000);
    printf("one woken %d\n", now(&woken));
    objc_sync_enter(shared);
    r = objc_sync_notifyAll(shared);
    objc_sync_exit(shared);
    for (int k = 0; k < 3; ++k) pthread_join(threads[k], 0);
    printf("all woken %d %d\n", r, woken);
    [pool drain];
    return 0;
}
