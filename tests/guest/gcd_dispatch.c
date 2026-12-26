// sdk: 10.6
#include <dispatch/dispatch.h>
#include <libkern/OSAtomic.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int order[16];
static int order_count;
static volatile int32_t finalized;
static dispatch_once_t once_predicate;
static int once_runs;

static void append(void *context)
{
    order[order_count++] = (int)(long)context;
}

static void finalizer(void *context)
{
    OSAtomicIncrement32(&finalized);
    free(context);
}

static void once_function(void *context)
{
    *(int *)context += 1;
}

static void apply_function(void *context, size_t index)
{
    OSAtomicAdd32((int32_t)index, (volatile int32_t *)context);
}

static void source_function(void *context)
{
    ++*(int *)context;
}

int main(void)
{
    dispatch_queue_t serial = dispatch_queue_create("com.example.serial", NULL);
    printf("label: %s\n", dispatch_queue_get_label(serial));
    for (long k = 0; k < 6; ++k) dispatch_async_f(serial, (void *)k, append);
    dispatch_async(serial, ^{ append((void *)6L); });
    dispatch_sync(serial, ^{ append((void *)7L); });
    printf("serial order:");
    for (int k = 0; k < order_count; ++k) printf(" %d", order[k]);
    printf("\n");

    __block dispatch_queue_t seen = NULL;
    dispatch_sync(serial, ^{ seen = dispatch_get_current_queue(); });
    printf("current queue inside: %d\n", seen == serial);

    dispatch_queue_t global = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    printf("global stable: %d, high differs: %d\n", global == dispatch_get_global_queue(0, 0),
           global != dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0));

    dispatch_group_t group = dispatch_group_create();
    __block int32_t sum = 0;
    for (int k = 1; k <= 100; ++k) dispatch_group_async(group, global, ^{ OSAtomicAdd32(k, &sum); });
    long waited = dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
    printf("group: %ld sum %d\n", waited, sum);
    dispatch_group_enter(group);
    printf("group timeout: %d\n", dispatch_group_wait(group, dispatch_time(DISPATCH_TIME_NOW, 1000000)) != 0);
    dispatch_group_leave(group);
    printf("group after leave: %ld\n", dispatch_group_wait(group, DISPATCH_TIME_FOREVER));

    int32_t applied = 0;
    dispatch_apply_f(50, global, &applied, apply_function);
    __block int32_t applied_block = 0;
    dispatch_apply(20, global, ^(size_t i) { OSAtomicAdd32((int32_t)i * 2, &applied_block); });
    printf("apply: %d %d\n", applied, applied_block);

    dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
    printf("semaphore timeout: %d\n", dispatch_semaphore_wait(semaphore, DISPATCH_TIME_NOW) != 0);
    dispatch_async(global, ^{ dispatch_semaphore_signal(semaphore); });
    printf("semaphore wait: %ld\n", dispatch_semaphore_wait(semaphore, DISPATCH_TIME_FOREVER));

    __block int after_ran = 0;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 20 * 1000000ull), global, ^{
        after_ran = 1;
        dispatch_semaphore_signal(semaphore);
    });
    dispatch_semaphore_wait(semaphore, DISPATCH_TIME_FOREVER);
    int after_f_value = 0;
    dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 0), serial, &after_f_value, once_function);
    dispatch_sync(serial, ^{});
    printf("after: %d %d\n", after_ran, after_f_value);

    for (int k = 0; k < 3; ++k) dispatch_once(&once_predicate, ^{ ++once_runs; });
    dispatch_once_t predicate_f = 0;
    int once_f_runs = 0;
    for (int k = 0; k < 3; ++k) dispatch_once_f(&predicate_f, &once_f_runs, once_function);
    printf("once: %d %d done %d\n", once_runs, once_f_runs, predicate_f == ~0l);

    int *payload = malloc(sizeof(int));
    *payload = 42;
    dispatch_queue_t finalized_queue = dispatch_queue_create("com.example.finalized", NULL);
    dispatch_set_context(finalized_queue, payload);
    dispatch_set_finalizer_f(finalized_queue, finalizer);
    printf("context: %d\n", *(int *)dispatch_get_context(finalized_queue));
    dispatch_release(finalized_queue);
    for (int k = 0; k < 200 && !finalized; ++k) usleep(5000);
    printf("finalized: %d\n", finalized);

    order_count = 0;
    dispatch_suspend(serial);
    dispatch_async_f(serial, (void *)1L, append);
    usleep(20000);
    printf("suspended ran: %d\n", order_count);
    dispatch_resume(serial);
    dispatch_sync(serial, ^{});
    printf("resumed ran: %d\n", order_count);

    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, serial);
    __block int ticks = 0;
    dispatch_source_set_event_handler(timer, ^{
        if (++ticks == 3) {
            dispatch_source_cancel(timer);
        }
    });
    dispatch_source_set_cancel_handler(timer, ^{ dispatch_semaphore_signal(semaphore); });
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 0), 5 * 1000000ull, 0);
    dispatch_resume(timer);
    dispatch_semaphore_wait(semaphore, DISPATCH_TIME_FOREVER);
    printf("timer: %d cancelled %d\n", ticks, dispatch_source_testcancel(timer) != 0);
    dispatch_release(timer);

    dispatch_source_t adder = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0, serial);
    __block unsigned long total = 0;
    dispatch_source_set_event_handler(adder, ^{ total += dispatch_source_get_data(adder); });
    dispatch_suspend(serial);
    dispatch_resume(adder);
    dispatch_source_merge_data(adder, 5);
    dispatch_source_merge_data(adder, 7);
    dispatch_resume(serial);
    for (int k = 0; k < 200 && total != 12; ++k) usleep(5000);
    dispatch_sync(serial, ^{});
    printf("data add: %lu\n", total);

    int fired = 0;
    dispatch_source_t orer = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_OR, 0, 0, serial);
    dispatch_set_context(orer, &fired);
    dispatch_source_set_event_handler_f(orer, source_function);
    dispatch_resume(orer);
    dispatch_source_merge_data(orer, 2);
    for (int k = 0; k < 200 && !fired; ++k) usleep(5000);
    dispatch_sync(serial, ^{});
    printf("data or: %d mask %lu handle %lu\n", fired, dispatch_source_get_mask(orer), (unsigned long)dispatch_source_get_handle(orer));
    dispatch_source_cancel(orer);
    dispatch_release(orer);

    int fds[2];
    pipe(fds);
    dispatch_source_t reader = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fds[0], 0, global);
    __block unsigned long readable = 0;
    dispatch_source_set_event_handler(reader, ^{
        readable = dispatch_source_get_data(reader);
        dispatch_source_cancel(reader);
        dispatch_semaphore_signal(semaphore);
    });
    dispatch_resume(reader);
    write(fds[1], "hello", 5);
    dispatch_semaphore_wait(semaphore, DISPATCH_TIME_FOREVER);
    printf("read source: %lu bytes, handle ok %d\n", readable, dispatch_source_get_handle(reader) == (uintptr_t)fds[0]);

    struct timespec epoch = {1000000, 0};
    dispatch_time_t wall = dispatch_walltime(&epoch, 0);
    printf("walltime set: %d\n", wall != DISPATCH_TIME_NOW && wall != DISPATCH_TIME_FOREVER);
    printf("forever: %d\n", dispatch_time(DISPATCH_TIME_FOREVER, 5) == DISPATCH_TIME_FOREVER);

    dispatch_release(group);
    dispatch_release(semaphore);
    dispatch_release(serial);

    dispatch_async(dispatch_get_main_queue(), ^{
        printf("main queue ran\n");
        exit(0);
    });
    dispatch_main();
}
