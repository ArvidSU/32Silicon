// sdk: 10.6
#include <ffi/ffi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int a, b; } pair;
typedef struct { char a, b, c; } three;
typedef struct { short v; } two;
typedef struct { float f; } single;
typedef struct { double d; int i; } mixed;
typedef struct { char c; double d; pair p; } nested;

static int add(int a, int b, int c) { return a * 100 + b * 10 + c; }
static double floats(float f, double d, int i, long double l) { return f * 1000 + d * 100 + i * 10 + (double)l; }
static float half(float f) { return f / 2; }
static long double longer(long double l) { return l * 3; }
static long long wide(long long a, int b, unsigned long long c) { return a + b - (long long)c; }
static int small(signed char a, unsigned char b, short c, unsigned short d) { return a * 1000000 + b * 10000 + c * 100 + d; }
static signed char minus(void) { return -5; }
static unsigned short many(void) { return 0xfff0; }
static pair swap(pair p) { return (pair){p.b, p.a}; }
static three turn(three t) { return (three){t.c, t.b, t.a}; }
static two twice(two t) { return (two){(short)(t.v * 2)}; }
static single one(single s) { return (single){s.f + 1}; }
static mixed grow(mixed m, int by) { return (mixed){m.d * by, m.i + by}; }
static double inside(nested n) { return n.c + n.d + n.p.a * 10 + n.p.b * 100; }
static void nothing(int *p) { *p = 77; }

static ffi_type *pair_parts[] = {&ffi_type_sint32, &ffi_type_sint32, 0}, *three_parts[] = {&ffi_type_schar, &ffi_type_schar, &ffi_type_schar, 0}, *two_parts[] = {&ffi_type_sshort, 0},
                *single_parts[] = {&ffi_type_float, 0}, *mixed_parts[] = {&ffi_type_double, &ffi_type_sint32, 0};
static ffi_type pair_type = {0, 0, FFI_TYPE_STRUCT, pair_parts}, three_type = {0, 0, FFI_TYPE_STRUCT, three_parts}, two_type = {0, 0, FFI_TYPE_STRUCT, two_parts}, single_type = {0, 0, FFI_TYPE_STRUCT, single_parts},
                mixed_type = {0, 0, FFI_TYPE_STRUCT, mixed_parts};
static ffi_type *nested_parts[] = {&ffi_type_schar, &ffi_type_double, &pair_type, 0};
static ffi_type nested_type = {0, 0, FFI_TYPE_STRUCT, nested_parts};

static ffi_cif prepare(ffi_type *result, unsigned count, ffi_type **types, const char *what)
{
    ffi_cif c;
    ffi_status s = ffi_prep_cif(&c, FFI_DEFAULT_ABI, count, result, types);
    printf("%s %d args %d:", what, s, c.nargs);
    return c;
}

static void raw(const void *p, int n)
{
    for (int k = 0; k < n; ++k) printf(" %02x", ((const unsigned char *)p)[k]);
    printf("\n");
}

static void sum(ffi_cif *cif, void *result, void **args, void *data)
{
    printf("[sum of %d with %s]", cif->nargs, (char *)data);
    *(ffi_arg *)result = (ffi_arg)(*(int *)args[0] + *(signed char *)args[1] + *(short *)args[2]);
}
static void compare(ffi_cif *cif, void *result, void **args, void *data)
{
    ++*(int *)data;
    *(ffi_sarg *)result = **(int **)args[0] - **(int **)args[1];
}
static void middle(ffi_cif *cif, void *result, void **args, void *data) { *(double *)result = (*(double *)args[0] + *(float *)args[1]) / 2; }
static void widened(ffi_cif *cif, void *result, void **args, void *data) { *(long long *)result = *(long long *)args[0] * *(int *)args[1]; }
static void bigger(ffi_cif *cif, void *result, void **args, void *data)
{
    mixed m = *(mixed *)args[0];
    m.d += *(int *)args[1];
    *(mixed *)result = m;
}
static void crossed(ffi_cif *cif, void *result, void **args, void *data) { *(pair *)result = (pair){((pair *)args[0])->b, ((pair *)args[0])->a}; }
static void minus_one(ffi_cif *cif, void *result, void **args, void *data) { *(ffi_sarg *)result = -1; }
static void quarter(ffi_cif *cif, void *result, void **args, void *data) { *(float *)result = *(float *)args[0] / 4; }

int main(void)
{
    static const struct { const char *name; ffi_type *type; } types[] = {
        {"void", &ffi_type_void}, {"u8", &ffi_type_uint8}, {"s8", &ffi_type_sint8}, {"u16", &ffi_type_uint16}, {"s16", &ffi_type_sint16}, {"u32", &ffi_type_uint32}, {"s32", &ffi_type_sint32},
        {"u64", &ffi_type_uint64}, {"s64", &ffi_type_sint64}, {"float", &ffi_type_float}, {"double", &ffi_type_double}, {"long double", &ffi_type_longdouble}, {"pointer", &ffi_type_pointer},
    };
    for (int k = 0; k < 13; ++k) printf("%s %d %d %d %d\n", types[k].name, (int)types[k].type->size, types[k].type->alignment, types[k].type->type, types[k].type->elements != 0);

    int a = 1, b = 2, c = 3, r = 0;
    ffi_type *ints[] = {&ffi_type_sint32, &ffi_type_sint32, &ffi_type_sint32};
    ffi_cif cif = prepare(&ffi_type_sint32, 3, ints, "add");
    ffi_call(&cif, FFI_FN(add), &r, (void *[]){&a, &b, &c});
    printf(" %d\n", r);
    float f = 1.5f, fr = 0;
    double d = 2.25, dr = 0;
    long double l = 0.125L, lr = 0;
    cif = prepare(&ffi_type_double, 4, (ffi_type *[]){&ffi_type_float, &ffi_type_double, &ffi_type_sint32, &ffi_type_longdouble}, "floats");
    ffi_call(&cif, FFI_FN(floats), &dr, (void *[]){&f, &d, &c, &l});
    printf(" %.4f\n", dr);
    cif = prepare(&ffi_type_float, 1, (ffi_type *[]){&ffi_type_float}, "half");
    ffi_call(&cif, FFI_FN(half), &fr, (void *[]){&f});
    printf(" %.3f\n", fr);
    cif = prepare(&ffi_type_longdouble, 1, (ffi_type *[]){&ffi_type_longdouble}, "longer");
    ffi_call(&cif, FFI_FN(longer), &lr, (void *[]){&l});
    printf(" %.4Lf\n", lr);
    long long big = 5000000000ll, back = 0;
    unsigned long long less = 7;
    cif = prepare(&ffi_type_sint64, 3, (ffi_type *[]){&ffi_type_sint64, &ffi_type_sint32, &ffi_type_uint64}, "wide");
    ffi_call(&cif, FFI_FN(wide), &back, (void *[]){&big, &a, &less});
    printf(" %lld\n", back);
    signed char sc = -1;
    unsigned char uc = 200;
    short ss = -300;
    unsigned short us = 60000;
    cif = prepare(&ffi_type_sint32, 4, (ffi_type *[]){&ffi_type_sint8, &ffi_type_uint8, &ffi_type_sint16, &ffi_type_uint16}, "small");
    ffi_call(&cif, FFI_FN(small), &r, (void *[]){&sc, &uc, &ss, &us});
    printf(" %d same %d\n", r, r == small(sc, uc, ss, us));
    unsigned char cells[8];
    memset(cells, 0xee, 8);
    cif = prepare(&ffi_type_sint8, 0, 0, "minus");
    ffi_call(&cif, FFI_FN(minus), cells, 0);
    printf(" %d", (signed char)cells[0]);
    raw(cells + 4, 4);
    memset(cells, 0xee, 8);
    cif = prepare(&ffi_type_uint16, 0, 0, "many");
    ffi_call(&cif, FFI_FN(many), cells, 0);
    printf(" %d", *(unsigned short *)cells);
    raw(cells + 4, 4);

    pair p = {3, 4}, pr;
    cif = prepare(&pair_type, 1, (ffi_type *[]){&pair_type}, "pair");
    ffi_call(&cif, FFI_FN(swap), &pr, (void *[]){&p});
    printf(" %d %d size %d %d\n", pr.a, pr.b, (int)pair_type.size, pair_type.alignment);
    three t = {5, 6, 7}, tr;
    cif = prepare(&three_type, 1, (ffi_type *[]){&three_type}, "three");
    ffi_call(&cif, FFI_FN(turn), &tr, (void *[]){&t});
    printf(" %d %d %d size %d %d\n", tr.a, tr.b, tr.c, (int)three_type.size, three_type.alignment);
    two w = {21}, wr;
    cif = prepare(&two_type, 1, (ffi_type *[]){&two_type}, "two");
    ffi_call(&cif, FFI_FN(twice), &wr, (void *[]){&w});
    printf(" %d size %d %d\n", wr.v, (int)two_type.size, two_type.alignment);
    single s = {2.5f}, sr;
    cif = prepare(&single_type, 1, (ffi_type *[]){&single_type}, "single");
    ffi_call(&cif, FFI_FN(one), &sr, (void *[]){&s});
    printf(" %.1f\n", sr.f);
    mixed m = {1.5, 4}, mr;
    cif = prepare(&mixed_type, 2, (ffi_type *[]){&mixed_type, &ffi_type_sint32}, "mixed");
    ffi_call(&cif, FFI_FN(grow), &mr, (void *[]){&m, &b});
    printf(" %.1f %d size %d %d\n", mr.d, mr.i, (int)mixed_type.size, mixed_type.alignment);
    nested n = {1, 0.5, {2, 3}};
    cif = prepare(&ffi_type_double, 1, (ffi_type *[]){&nested_type}, "nested");
    ffi_call(&cif, FFI_FN(inside), &dr, (void *[]){&n});
    printf(" %.1f size %d %d real %d\n", dr, (int)nested_type.size, nested_type.alignment, (int)sizeof(nested));
    int *where = &r;
    cif = prepare(&ffi_type_void, 1, (ffi_type *[]){&ffi_type_pointer}, "nothing");
    ffi_call(&cif, FFI_FN(nothing), 0, (void *[]){&where});
    printf(" %d\n", r);
    const char *word = "seven";
    size_t length = 0;
    cif = prepare(&ffi_type_uint32, 1, (ffi_type *[]){&ffi_type_pointer}, "system function");
    ffi_call(&cif, FFI_FN(strlen), &length, (void *[]){&word});
    printf(" %d\n", (int)length);
    ffi_status bad = ffi_prep_cif(&cif, (ffi_abi)77, 0, &ffi_type_void, 0);
    ffi_type *none[] = {0};
    ffi_type empty = {0, 0, FFI_TYPE_STRUCT, none};
    printf("wrong %d", bad);
    bad = ffi_prep_cif(&cif, FFI_DEFAULT_ABI, 0, &empty, 0);
    printf(" %d\n", bad);

    ffi_closure *closure = valloc(sizeof(*closure) * 8);
    printf("closure size %d\n", (int)sizeof(*closure));
    ffi_cif shape;
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 3, &ffi_type_sint32, (ffi_type *[]){&ffi_type_sint32, &ffi_type_sint8, &ffi_type_sint16});
    ffi_status status = ffi_prep_closure(&closure[0], &shape, sum, "data");
    r = ((int (*)(int, signed char, short))&closure[0])(100, -20, 3);
    printf("closure %d %d\n", status, r);
    int calls = 0, numbers[] = {5, 3, 9, 1, 7};
    ffi_type *pointers[] = {&ffi_type_pointer, &ffi_type_pointer};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 2, &ffi_type_sint32, pointers);
    ffi_prep_closure(&closure[1], &shape, compare, &calls);
    qsort(numbers, 5, sizeof(int), (int (*)(const void *, const void *))&closure[1]);
    printf("sorted %d %d %d %d %d called %d\n", numbers[0], numbers[1], numbers[2], numbers[3], numbers[4], calls > 0);
    ffi_type *reals[] = {&ffi_type_double, &ffi_type_float};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 2, &ffi_type_double, reals);
    ffi_prep_closure(&closure[2], &shape, middle, 0);
    dr = ((double (*)(double, float))&closure[2])(3.0, 4.0f);
    printf("double %.2f\n", dr);
    ffi_type *longs[] = {&ffi_type_sint64, &ffi_type_sint32};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 2, &ffi_type_sint64, longs);
    ffi_prep_closure(&closure[3], &shape, widened, 0);
    back = ((long long (*)(long long, int))&closure[3])(3000000000ll, -3);
    printf("long %lld\n", back);
    ffi_type *structs[] = {&mixed_type, &ffi_type_sint32};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 2, &mixed_type, structs);
    ffi_prep_closure(&closure[4], &shape, bigger, 0);
    mr = ((mixed(*)(mixed, int))&closure[4])((mixed){1.25, 6}, 2);
    printf("struct %.2f %d\n", mr.d, mr.i);
    ffi_type *pairs[] = {&pair_type};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 1, &pair_type, pairs);
    ffi_prep_closure(&closure[5], &shape, crossed, 0);
    pr = ((pair(*)(pair))&closure[5])((pair){8, 9});
    printf("pair %d %d\n", pr.a, pr.b);
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 0, &ffi_type_sint8, 0);
    ffi_prep_closure(&closure[6], &shape, minus_one, 0);
    r = ((signed char (*)(void))&closure[6])();
    printf("char %d\n", r);
    ffi_type *floats_type[] = {&ffi_type_float};
    ffi_prep_cif(&shape, FFI_DEFAULT_ABI, 1, &ffi_type_float, floats_type);
    ffi_prep_closure(&closure[6], &shape, quarter, 0);
    fr = ((float (*)(float))&closure[6])(3.0f);
    printf("the same place again %.2f\n", fr);
    return 0;
}
