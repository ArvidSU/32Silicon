/* Integer, memory and call-heavy work in the style of game engine code:
   a chained hash table of structs, calls through function pointers, a
   switch-dispatched bytecode loop, recursion, and byte/string loops. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct entry {
    uint32_t key;
    uint32_t value;
    struct entry *next;
    char name[12];
};

struct table {
    struct entry **buckets;
    unsigned mask;
    struct entry *pool;
    unsigned used;
};

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

static struct entry *lookup(struct table *t, uint32_t key)
{
    for (struct entry *e = t->buckets[mix(key) & t->mask]; e; e = e->next)
        if (e->key == key) return e;
    return NULL;
}

static void insert(struct table *t, uint32_t key, uint32_t value)
{
    struct entry *e = lookup(t, key);
    if (e) {
        e->value += value;
        return;
    }
    e = &t->pool[t->used++];
    e->key = key;
    e->value = value;
    snprintf(e->name, sizeof(e->name), "k%u", key % 100000);
    unsigned b = mix(key) & t->mask;
    e->next = t->buckets[b];
    t->buckets[b] = e;
}

static uint32_t hash_work(unsigned n)
{
    struct table t;
    t.mask = 65535;
    t.buckets = calloc(t.mask + 1, sizeof(*t.buckets));
    t.pool = calloc(n, sizeof(*t.pool));
    t.used = 0;
    uint32_t seed = 7, sum = 0;
    for (unsigned i = 0; i < n; ++i) {
        seed = seed * 1103515245u + 12345u;
        insert(&t, (seed >> 8) % (n / 2 + 1), i);
    }
    for (unsigned i = 0; i < n; ++i) {
        struct entry *e = lookup(&t, i);
        if (e) sum += e->value + (uint32_t)strlen(e->name);
    }
    free(t.buckets);
    free(t.pool);
    return sum + t.used;
}

typedef uint32_t (*op_fn)(uint32_t, uint32_t);
static uint32_t op_add(uint32_t a, uint32_t b) { return a + b; }
static uint32_t op_sub(uint32_t a, uint32_t b) { return a - b; }
static uint32_t op_mul(uint32_t a, uint32_t b) { return a * b; }
static uint32_t op_xor(uint32_t a, uint32_t b) { return a ^ b; }
static uint32_t op_shl(uint32_t a, uint32_t b) { return a << (b & 7); }
static uint32_t op_max(uint32_t a, uint32_t b) { return (int32_t)a > (int32_t)b ? a : b; }

static uint32_t calls(uint32_t n)
{
    static op_fn ops[] = {op_add, op_sub, op_mul, op_xor, op_shl, op_max};
    uint32_t acc = 1;
    for (uint32_t i = 0; i < n; ++i) acc = ops[(acc ^ i) % 6](acc, i) & 0xffffff;
    return acc;
}

enum { OP_PUSH, OP_ADD, OP_SUB, OP_MUL, OP_DUP, OP_SWAP, OP_DROP, OP_JNZ, OP_DEC, OP_HALT };

static uint32_t vm(const unsigned char *code, uint32_t arg)
{
    uint32_t stack[16];
    int sp = 0, pc = 0;
    stack[sp++] = arg;
    for (;;) {
        switch (code[pc++]) {
        case OP_PUSH: stack[sp++] = code[pc++]; break;
        case OP_ADD: sp--; stack[sp - 1] += stack[sp]; break;
        case OP_SUB: sp--; stack[sp - 1] -= stack[sp]; break;
        case OP_MUL: sp--; stack[sp - 1] *= stack[sp]; break;
        case OP_DUP: stack[sp] = stack[sp - 1]; sp++; break;
        case OP_SWAP: { uint32_t t = stack[sp - 1]; stack[sp - 1] = stack[sp - 2]; stack[sp - 2] = t; break; }
        case OP_DROP: sp--; break;
        case OP_JNZ: { int target = code[pc++]; if (stack[sp - 1]) pc = target; break; }
        case OP_DEC: stack[sp - 1]--; break;
        default: return stack[0];
        }
    }
}

static int fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static uint32_t bytes(unsigned n)
{
    char *a = malloc(n), *b = malloc(n);
    uint32_t sum = 0;
    for (unsigned i = 0; i < n; ++i) a[i] = (char)('a' + (i * 7) % 26);
    a[n - 1] = 0;
    for (int round = 0; round < 8; ++round) {
        memcpy(b, a, n);
        for (unsigned i = round; i < n - 1; i += 9) b[i] = (char)(b[i] ^ 0x20);
        sum += (uint32_t)strlen(b) + (uint32_t)(strcmp(a, b) > 0);
        unsigned count = 0;
        for (const char *p = b; *p; ++p) count += *p >= 'a' && *p <= 'z';
        sum = sum * 31u + count;
        memset(b, round, n / 2);
        for (unsigned i = 0; i < n; i += 4) {
            uint32_t w;
            memcpy(&w, b + i, 4);
            sum += w;
        }
    }
    free(a);
    free(b);
    return sum;
}

int main(int argc, char **argv)
{
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    static const unsigned char program[] = {
        OP_PUSH, 1, OP_SWAP, OP_SWAP, OP_PUSH, 3, OP_MUL, OP_PUSH, 1, OP_ADD, OP_SWAP, OP_DEC,
        OP_JNZ, 3, OP_DROP, OP_HALT,
    };
    printf("hash: %u\n", hash_work(200000u * (unsigned)scale));
    printf("calls: %u\n", calls(3000000u * (unsigned)scale));
    uint32_t v = 0;
    for (int i = 0; i < 20000 * scale; ++i) v += vm(program, 50 + (uint32_t)(i & 15));
    printf("vm: %u\n", v);
    printf("fib: %d\n", fib(24 + (scale > 1) + (scale > 3)));
    printf("bytes: %u\n", bytes(1u << 20 << (scale > 3)));
    return 0;
}
