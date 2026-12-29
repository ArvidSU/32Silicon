/* What pthread_create writes for its caller is there before the new thread runs, and nothing is written after that. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { ROUNDS = 2000 };

static pthread_t volatile id;
static volatile int cleared;

static void *look(void *unused)
{
    pthread_t seen = id;
    return (void *)(long)(seen && pthread_equal(seen, pthread_self()));
}

static void *clear(void *p)
{
    *(pthread_t volatile *)p = (pthread_t)0x5a5a5a5a;
    cleared = 1;
    return NULL;
}

int main(void)
{
    int known = 0, kept = 0;
    for (int k = 0; k < ROUNDS; ++k) {
        void *result = NULL;
        id = NULL;
        pthread_create((pthread_t *)&id, NULL, look, NULL);
        pthread_join(id, &result);
        known += result != NULL;
    }
    printf("known to the new thread: %d of %d\n", known, ROUNDS);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    for (int k = 0; k < ROUNDS; ++k) {
        pthread_t *mine = malloc(sizeof(*mine));
        cleared = 0;
        pthread_create(mine, &attr, clear, mine);
        while (!cleared) sched_yield();
        kept += *mine == (pthread_t)0x5a5a5a5a;
        free(mine);
    }
    printf("left alone afterwards: %d of %d\n", kept, ROUNDS);
    return 0;
}
