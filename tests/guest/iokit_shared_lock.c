// sdk: 10.6
// IOSharedLock.h: "exact same stuff & implementation" for ev_lock; a zero word is unlocked and
// IOSpinLockInit stores 0. 10.7's versions trap, so this program is apart from longtail_system.
#include <mach/boolean.h>
#include <IOKit/IOSharedLock.h>
#include <pthread.h>
#include <stdio.h>

static IOSharedLockData lock_word;
static volatile int counter;

static void *worker(void *arg)
{
    for (int k = 0; k < 2000; ++k) {
        IOSpinLock(&lock_word);
        int v = counter;
        counter = v + 1;
        IOSpinUnlock(&lock_word);
    }
    return NULL;
}

int main(void)
{
    IOSpinLockInit(&lock_word);
    int got = IOTrySpinLock(&lock_word);
    int word = lock_word != 0;
    int again = IOTrySpinLock(&lock_word);
    IOSpinUnlock(&lock_word);
    int cleared = lock_word == 0;
    IOSpinLock(&lock_word);
    int held = lock_word != 0 && !IOTrySpinLock(&lock_word);
    IOSpinUnlock(&lock_word);
    printf("spin: try %d set %d again %d unlock clears %d lock holds %d\n", got, word, again, cleared, held);
    int spins = held;
    ev_lock_data_t ev;
    ev_init_lock(&ev);
    got = ev_try_lock(&ev);
    again = ev_try_lock(&ev);
    ev_unlock(&ev);
    cleared = ev == 0;
    ev_lock(&ev);
    printf("ev: try %d again %d unlock clears %d lock holds %d\n", got, again, cleared, ev != 0);
    ev_unlock(&ev);
    if (!spins) return 0;
    pthread_t a, b;
    pthread_create(&a, NULL, worker, NULL);
    pthread_create(&b, NULL, worker, NULL);
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    printf("two threads under the lock %d\n", counter);
    return 0;
}
