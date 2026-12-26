// sdk: 10.6
// What a program built for garbage collection calls when it stores objects, without a collector running.
#include <libkern/OSAtomic.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void *object;
extern object objc_assign_strongCast(object, object *);
extern object objc_assign_global(object, object *);
extern object objc_assign_threadlocal(object, object *);
extern object objc_assign_ivar(object, object, ptrdiff_t);
extern object objc_assign_weak(object, object *);
extern object objc_read_weak(object *);
extern void *objc_memmove_collectable(void *, const void *, size_t);
extern signed char objc_collectingEnabled(void);

typedef struct {
    void *first, *last;
    int lock;
} __attribute__((aligned(16))) queue;
extern void OSAtomicFifoEnqueue(queue *, void *, size_t);
extern void *OSAtomicFifoDequeue(queue *, size_t);

struct item {
    int value, from;
    struct item *link;
};

static queue q;
static int32_t taken, sum, made_wrong;

static void *put(void *from)
{
    for (int k = 1; k <= 5000; ++k) {
        struct item *i = malloc(sizeof(*i));
        i->value = k;
        i->from = (int)(size_t)from;
        OSAtomicFifoEnqueue(&q, i, offsetof(struct item, link));
    }
    return NULL;
}

static void *take(void *unused)
{
    int last[4] = {0};
    while (taken < 20000) {
        struct item *i = OSAtomicFifoDequeue(&q, offsetof(struct item, link));
        if (!i) continue;
        if (i->value <= last[i->from]) OSAtomicIncrement32(&made_wrong);
        last[i->from] = i->value;
        OSAtomicAdd32(i->value, &sum);
        OSAtomicIncrement32(&taken);
        free(i);
    }
    return unused;
}

int main(void)
{
    int a = 1, b = 2;
    static object global;
    object slots[4] = {0}, weak = NULL;
    printf("strong %d", objc_assign_strongCast(&a, &slots[0]) == &a && slots[0] == &a);
    printf(" global %d", objc_assign_global(&b, &global) == &b && global == &b);
    printf(" variable %d", objc_assign_ivar(&b, slots, 8) == &b && slots[2] == &b && !slots[1]);
    printf(" weak %d", objc_assign_weak(&a, &weak) == &a && objc_read_weak(&weak) == &a);
    printf(" moved %d", objc_memmove_collectable(slots + 1, slots, 12) == slots + 1 && slots[1] == &a && slots[3] == &b);
    printf(" collecting %d\n", objc_collectingEnabled());

    struct item items[3] = {{1, 0, NULL}, {2, 0, NULL}, {3, 0, NULL}};
    printf("empty %d:", OSAtomicFifoDequeue(&q, offsetof(struct item, link)) == NULL);
    for (int k = 0; k < 3; ++k) OSAtomicFifoEnqueue(&q, &items[k], offsetof(struct item, link));
    for (struct item *i; (i = OSAtomicFifoDequeue(&q, offsetof(struct item, link)));) printf(" %d", i->value);
    printf("\n");

    pthread_t t[7];
    for (size_t k = 0; k < 4; ++k) pthread_create(&t[k], NULL, put, (void *)k);
    for (int k = 4; k < 7; ++k) pthread_create(&t[k], NULL, take, NULL);
    for (int k = 0; k < 7; ++k) pthread_join(t[k], NULL);
    printf("taken %d sum %d out of order %d left %d\n", (int)taken, (int)sum, (int)made_wrong, OSAtomicFifoDequeue(&q, offsetof(struct item, link)) != NULL);
    return 0;
}
