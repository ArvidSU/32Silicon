#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int target = 1234;
int *target_ptr = &target;
int *array_tail = &target + 1;
const char *greeting = "greetings from a data pointer";
char scratch[64];

static int square(int x) { return x * x; }
static int twice(int x) { return x + x; }
static int negate(int x) { return -x; }

struct op {
    const char *name;
    int (*fn)(int);
};

static const struct op ops[] = {
    {"square", square},
    {"twice", twice},
    {"negate", negate},
};

int (*op_table[])(int) = {square, twice, negate};

static const char *fruits[] = {"pear", "apple", "fig", "banana", "cherry"};

static int compare_strings(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int compare_ints(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

static volatile int sink;

static void dispatch(int which)
{
    switch (which) {
    case 0: puts("case zero"); break;
    case 1: printf("case one %d\n", which); break;
    case 2: sink = 2; puts("case two"); break;
    case 3: printf("case three %s\n", fruits[0]); break;
    case 4: sink = 4; printf("case four %d\n", sink); break;
    case 5: puts("case five"); break;
    case 6: printf("case six %d\n", which * 6); break;
    default: puts("default case"); break;
    }
}

static volatile unsigned long long big_dividend = 0x123456789abcdefULL;
static volatile unsigned long long big_divisor = 1000003ULL;
static volatile long long signed_dividend = -987654321012345LL;
static volatile double dvalue = 2.5;
static volatile float fvalue = 0.75f;

int main(void)
{
    printf("target via pointer: %d\n", *target_ptr);
    printf("pointer arithmetic ok: %d\n", array_tail == target_ptr + 1);
    size_t greeting_len = strlen(greeting);
    char *copy = malloc(greeting_len + 1);
    memcpy(copy, greeting, greeting_len + 1);
    printf("greeting: %s (%u chars)\n", copy, (unsigned)greeting_len);
    free(copy);

    for (unsigned i = 0; i < sizeof ops / sizeof ops[0]; i++)
        printf("%s(7) = %d, table = %d\n", ops[i].name, ops[i].fn(7), op_table[i](7));

    const char **sorted = malloc(sizeof fruits);
    memcpy(sorted, fruits, sizeof fruits);
    qsort(sorted, 5, sizeof sorted[0], compare_strings);
    for (int i = 0; i < 5; i++)
        printf("fruit %d: %s\n", i, sorted[i]);
    free(sorted);

    int numbers[] = {42, -7, 19, 0, 1000, -300, 5};
    qsort(numbers, 7, sizeof numbers[0], compare_ints);
    int len = snprintf(scratch, sizeof scratch, "%d %d %d %d %d %d %d", numbers[0], numbers[1],
                       numbers[2], numbers[3], numbers[4], numbers[5], numbers[6]);
    printf("sorted ints: %s (len %d)\n", scratch, len);

    for (int i = 0; i <= 7; i++)
        dispatch(i);

    unsigned long long q = big_dividend / big_divisor;
    unsigned long long r = big_dividend % big_divisor;
    long long sq = signed_dividend / 12345;
    long long sr = signed_dividend % 12345;
    printf("u64: %llu / %llu = %llu rem %llu\n", big_dividend, big_divisor, q, r);
    printf("s64: %lld / 12345 = %lld rem %lld\n", signed_dividend, sq, sr);

    double d = dvalue;
    float f = fvalue;
    double mixed = d * 3.0 + f / 4.0f - 1.0 / 3.0;
    printf("double: %.6f\n", mixed);
    printf("float: %.4f\n", (double)(f * f + 0.125f));
    printf("int <-> double: %d %.1f\n", (int)(d * 100.0), (double)(len * 2));
    printf("u64 -> double: %.1f\n", (double)q);
    return 0;
}
