#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Loads whose value makes the next load's address, and the ways out of such code that lead to a load that does not
   depend on it: x86 keeps them all in order. The code fills whole pages of its own, so that it counts as constant. */

#define SLOTS 256

struct line { volatile uint32_t v; uint32_t pad[31]; };
struct node { struct node *volatile next; volatile uint32_t v; uint32_t pad[30]; };

static struct line data[SLOTS] __attribute__((aligned(128)));
static struct line flag[SLOTS] __attribute__((aligned(128)));
static struct node nodes[SLOTS] __attribute__((aligned(128)));
static struct line tail __attribute__((aligned(128)));
static struct line newest __attribute__((aligned(128)));
static struct line slot __attribute__((aligned(128)));
static const uint32_t small[10];
static uint32_t rounds;

extern uint32_t to_the_end(struct node *n, volatile uint32_t *other);
extern uint32_t in_range(volatile uint32_t *index, volatile uint32_t *other, const uint32_t *table);
extern uint32_t out_of_range(volatile uint32_t *index, volatile uint32_t *other, const uint32_t *table);
extern uint32_t through(volatile uint32_t *pointer, volatile uint32_t *other, uint32_t *seen);
__asm__(".text\n .space 0x4000, 0x90\n.globl _to_the_end, _in_range, _out_of_range, _through\n"
        ".align 4, 0x90\n_to_the_end: movl 4(%esp), %eax\n movl 8(%esp), %ecx\n jmp 1f\n .align 4, 0x90\n"
        "1: movl (%eax), %eax\n testl %eax, %eax\n jne 1b\n movl (%ecx), %eax\n ret\n"
        ".align 4, 0x90\n_in_range: movl 4(%esp), %ecx\n movl 8(%esp), %edx\n pushl %ebx\n movl 16(%esp), %ebx\n jmp 1f\n .align 4, 0x90\n"
        "1: movl (%ecx), %eax\n cmpl $8, %eax\n ja 2f\n movl (%ebx,%eax,4), %eax\n jmp 1b\n"
        "2: movl (%edx), %eax\n popl %ebx\n ret\n"
        ".align 4, 0x90\n_out_of_range: movl 4(%esp), %ecx\n movl 8(%esp), %edx\n pushl %ebx\n movl 16(%esp), %ebx\n jmp 1f\n .align 4, 0x90\n"
        "1: movl (%ecx), %eax\n cmpl $8, %eax\n jbe 2f\n movl (%edx), %eax\n popl %ebx\n ret\n"
        "2: movl (%ebx,%eax,4), %eax\n jmp 1b\n"
        ".align 4, 0x90\n_through: movl 4(%esp), %ecx\n movl 8(%esp), %edx\n pushl %ebx\n movl 16(%esp), %ebx\n jmp 1f\n .align 4, 0x90\n"
        "1: movl (%ecx), %eax\n movl 4(%eax), %eax\n movl (%edx), %edx\n movl %eax, (%ebx)\n movl %edx, %eax\n popl %ebx\n ret\n"
        ".space 0x4000, 0x90\n");

static void wait_room(uint32_t i) { while (i - tail.v > SLOTS - 1) {} }

/* a node points at itself until its data is there, then at nothing */
static void *end_writer(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        wait_room(i);
        data[i * 37 % SLOTS].v = i;
        nodes[i % SLOTS].next = NULL;
    }
    return a;
}

static uint32_t end_reader(void)
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        if (to_the_end(&nodes[i % SLOTS], &data[i * 37 % SLOTS].v) != i) ++bad;
        nodes[i % SLOTS].next = &nodes[i % SLOTS];
        tail.v = i;
    }
    return bad;
}

static void *range_writer(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        wait_room(i);
        data[i * 37 % SLOTS].v = i;
        flag[i % SLOTS].v = i + 8;
    }
    return a;
}

static uint32_t range_reader(uint32_t (*read)(volatile uint32_t *, volatile uint32_t *, const uint32_t *))
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        if (read(&flag[i % SLOTS].v, &data[i * 37 % SLOTS].v, small) != i) ++bad;
        flag[i % SLOTS].v = i & 7;
        tail.v = i;
    }
    return bad;
}

static uint32_t in_reader(void) { return range_reader(in_range); }
static uint32_t out_reader(void) { return range_reader(out_of_range); }

/* a number goes up in one place, then in a node, then the node is published */
static void *publisher(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        newest.v = i;
        nodes[i % SLOTS].v = i;
        slot.v = (uint32_t)&nodes[i % SLOTS];
    }
    return a;
}

static uint32_t subscriber(void)
{
    uint32_t bad = 0, seen = 0, last = 0;
    while (last != rounds) {
        uint32_t now = through(&slot.v, &newest.v, &seen);
        if (now < seen || seen < last) ++bad;
        last = seen;
    }
    return bad;
}

static void run(const char *name, void *(*writer)(void *), uint32_t (*reader)(void))
{
    memset(data, 0, sizeof(data));
    memset(flag, 0, sizeof(flag));
    for (unsigned k = 0; k < SLOTS; ++k) nodes[k].next = &nodes[k], nodes[k].v = 0;
    tail.v = newest.v = 0;
    slot.v = (uint32_t)&nodes[0];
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
    run("end of a list", end_writer, end_reader);
    run("index in range", range_writer, in_reader);
    run("index out of range", range_writer, out_reader);
    run("published node", publisher, subscriber);
    return 0;
}
