#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* x86 keeps one thread's loads in order, its stores in order, and its loads before its later stores, so a value
   written before a flag is there when another thread sees the flag. No fences and no locked instructions here. */

#define SLOTS 256

struct line { volatile uint32_t v; uint32_t pad[31]; };
struct vec { uint32_t v[4]; uint32_t pad[28]; };
struct split { uint8_t pad[14]; volatile uint32_t v; uint8_t rest[110]; } __attribute__((packed));

static struct line data[SLOTS] __attribute__((aligned(128)));
static struct line ready[SLOTS] __attribute__((aligned(128)));
static struct line released[SLOTS] __attribute__((aligned(128)));
static struct vec payload[SLOTS] __attribute__((aligned(128)));
static struct split packed[SLOTS] __attribute__((aligned(128)));
static struct line tail __attribute__((aligned(128)));
static struct line sequence __attribute__((aligned(128)));
static struct line pair[2] __attribute__((aligned(128)));
static volatile uint32_t stop;
static uint32_t rounds;

static void copy16(void *to, const void *from)
{
    __asm__ volatile("movaps (%1), %%xmm0; movaps %%xmm0, (%0)" : : "r"(to), "r"(from) : "xmm0", "memory");
}

static void wait_room(uint32_t i) { while (i - tail.v > SLOTS - 1) {} }

static void *flag_writer(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        wait_room(i);
        data[i * 37 % SLOTS].v = i;
        ready[i % SLOTS].v = i;
    }
    return a;
}

static uint32_t flag_reader(void)
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (ready[i % SLOTS].v != i) {}
        if (data[i * 37 % SLOTS].v != i) ++bad;
        tail.v = i;
    }
    return bad;
}

/* the flag straddles a 16-byte boundary */
static void *split_writer(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        wait_room(i);
        data[i * 37 % SLOTS].v = i;
        packed[i % SLOTS].v = i;
    }
    return a;
}

static uint32_t split_reader(void)
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (packed[i % SLOTS].v != i) {}
        if (data[i * 37 % SLOTS].v != i) ++bad;
        tail.v = i;
    }
    return bad;
}

/* the reader copies the slot with sse and gives it back at once; the writer reuses it as soon as it is back */
static void *vector_writer(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        uint32_t s = i % 8, k = i * 37 % 8;
        while (released[s].v != ready[s].v) {}
        uint32_t v[4] __attribute__((aligned(16))) = {i, i, i, i};
        copy16(&payload[k], v);
        ready[s].v = i;
    }
    return a;
}

static uint32_t vector_reader(void)
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        uint32_t s = i % 8, k = i * 37 % 8, v[4] __attribute__((aligned(16)));
        while (ready[s].v != i) {}
        copy16(v, &payload[k]);
        released[s].v = i;
        if (v[0] != i || v[3] != i) ++bad;
    }
    return bad;
}

/* a sequence lock: the reader's three loads stay in order on both sides */
static void *seq_writer(void *a)
{
    for (uint32_t i = 1; !stop; ++i) {
        sequence.v = 2 * i - 1;
        pair[0].v = i;
        pair[1].v = i;
        sequence.v = 2 * i;
        for (volatile int k = 0; k < 20; ++k) {}
    }
    return a;
}

static uint32_t seq_reader(void)
{
    uint32_t bad = 0;
    for (uint32_t i = 0; i < rounds; ++i) {
        uint32_t before = sequence.v, a = pair[0].v, b = pair[1].v, after = sequence.v;
        if (before == after && !(before & 1) && (a != b || a != before / 2)) ++bad;
    }
    stop = 1;
    return bad;
}

static void run(const char *name, void *(*writer)(void *), uint32_t (*reader)(void))
{
    memset(data, 0, sizeof(data));
    memset(ready, 0, sizeof(ready));
    memset(released, 0, sizeof(released));
    memset(payload, 0, sizeof(payload));
    memset(packed, 0, sizeof(packed));
    memset(pair, 0, sizeof(pair));
    tail.v = sequence.v = stop = 0;
    pthread_t thread;
    if (pthread_create(&thread, NULL, writer, NULL)) exit(1);
    uint32_t bad = reader();
    pthread_join(thread, NULL);
    if (bad) printf("%s: %u stale reads in %u\n", name, bad, rounds);
    else printf("%s: in order\n", name);
}

int main(void)
{
    const char *count = getenv("MEMORY_ORDER_ROUNDS");
    rounds = count ? (uint32_t)strtoul(count, NULL, 10) : 2000000;
    run("flag", flag_writer, flag_reader);
    run("split flag", split_writer, split_reader);
    run("vector payload", vector_writer, vector_reader);
    run("sequence lock", seq_writer, seq_reader);
    return 0;
}
