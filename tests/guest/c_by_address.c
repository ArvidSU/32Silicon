// sdk: 10.6
// functions that headers and compilers replace with their own code, called in the library
#include <complex.h>
#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <search.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <wctype.h>
#include <xlocale.h>
#include <mach-o/i386/swap.h>

static void *F(const char *name)
{
    void *f = dlsym(RTLD_DEFAULT, name);
    if (!f) printf("(no %s) ", name);
    return f;
}
#define I1(name, a) ((int (*)(int))F(#name))(a)

static void kinds(void)
{
    static const char *const names[] = {"isascii", "digittoint", "toascii", "isrune", "iswalnum", "iswcntrl", "iswgraph", "iswlower", "iswupper", "iswxdigit", "iswphonogram", "iswrune", "iswspecial"};
    static const int letters[] = {0, 9, ' ', '0', 'A', 'f', 'z', 0x7f, 0x80, 0xe9, 0x3b1, 0x4e00};
    for (int k = 0; k < 13; ++k) {
        int (*f)(int) = F(names[k]);
        printf("%s", names[k]);
        for (int n = 0; f && n < 12; ++n) printf(" %d", k == 1 || k == 2 ? f(letters[n]) : f(letters[n]) != 0);
        printf("\n");
    }
    int (*type)(int, unsigned long) = F("__istype"), (*ctype)(int, unsigned long) = F("__isctype"), (*wide)(wint_t, wctype_t) = F("iswctype");
    int (*type_l)(int, unsigned long, locale_t) = F("__istype_l");
    printf("istype %x %x isctype %x %x iswctype %d %d istype_l %x\n", type('A', _CTYPE_A), type('1', _CTYPE_A), ctype('7', _CTYPE_D), ctype(0xe9, _CTYPE_A), wide('a', wctype("alpha")) != 0, wide('1', wctype("alpha")) != 0, type_l('q', _CTYPE_A, NULL));
    int (*l1)(wint_t, locale_t) = F("iswhexnumber_l"), (*l2)(int, locale_t) = F("isrune_l"), (*l3)(wint_t, locale_t) = F("iswrune_l"), (*l4)(wint_t, locale_t) = F("iswspecial_l");
    printf("with a locale %d %d %d %d %d\n", l1('f', NULL) != 0, l1('g', NULL) != 0, l2('a', NULL) != 0, l3('a', NULL) != 0, l4('a', NULL) != 0);
}

static void bytes(void)
{
    char a[9] = "abcdefgh", b[9] = "abcdefgh";
    int (*compare)(const void *, const void *, size_t) = F("bcmp");
    void (*zero)(void *, size_t) = F("bzero");
    printf("bcmp %d", compare(a, b, 8) != 0);
    b[6] = 'x';
    printf(" %d %d %d", compare(a, b, 6) != 0, compare(a, b, 8) != 0, compare(a, b, 0) != 0);
    zero(a + 2, 3), zero(a, 0);
    printf(" bzero %d%d%d%d%d%d", a[0] != 0, a[1] != 0, a[2], a[3], a[4], a[5] != 0);
    printf(" ffs %d %d %d %d", I1(ffs, 0), I1(ffs, 1), I1(ffs, 0x80), I1(ffs, (int)0x80000000));
    printf(" ffsl %d %d\n", ((int (*)(long))F("ffsl"))(0), ((int (*)(long))F("ffsl"))(0x600));
    void *(*again)(void *, size_t) = F("reallocf");
    char *p = strcpy(malloc(8), "seven77");
    p = again(p, 5000);
    printf("reallocf %s", p);
    free(p);
    p = malloc(8);
    printf(" too big %d\n", again(p, 0xfffff000u) == NULL);
    sigset_t s = 0;
    int r = ((int (*)(sigset_t *))F("sigfillset"))(&s);
    printf("sigfillset %d %x", r, s);
    r = ((int (*)(sigset_t *, int))F("sigdelset"))(&s, SIGINT);
    printf(" sigdelset %d %x", r, s);
    printf(" is member %d %d\n", ((int (*)(const sigset_t *, int))F("sigismember"))(&s, SIGINT), ((int (*)(const sigset_t *, int))F("sigismember"))(&s, SIGHUP));
    static const int numbers[] = {-1, 0, 31, 32, 33, 99};
    static const char *const names[] = {"sigaddset", "sigdelset", "sigismember"};
    for (int k = 0; k < 3; ++k) {
        printf("%s", names[k]);
        for (int n = 0; n < 6; ++n) {
            s = 0, errno = 0;
            r = ((int (*)(sigset_t *, int))F(names[k]))(&s, numbers[n]);
            printf(" %d/%d/%x", r, errno, s);
        }
        printf("\n");
    }
}

static void numbers(void)
{
    double (*add)(double, double, double) = F("fma");
    long long (*round)(float) = F("llrintf");
    printf("fma %g %g %g", add(2, 3, 4), add(1 + 0x1p-30, 1 - 0x1p-30, -1), add(INFINITY, 1, -1));
    printf(" llrintf %lld %lld %lld", round(2.5f), round(-3.5f), round(1e12f));
    printf(" isinf %d %d %d\n", ((int (*)(double))F("isinf"))(INFINITY) != 0, ((int (*)(double))F("isinf"))(-INFINITY) != 0, ((int (*)(double))F("isinf"))(1) != 0);
    float complex (*conj1)(float complex) = F("conjf");
    float complex z = conj1(1 + 2 * I);
    printf("conjf %g %g\n", crealf(z), cimagf(z));
}

static void streams(void)
{
    FILE *f = tmpfile();
    int (*put)(int, FILE *) = F("putc_unlocked"), (*get)(FILE *) = F("getc_unlocked");
    int a = put('x', f), b = put(0xff, f);
    rewind(f);
    printf("put %d %d", a, b);
    a = get(f), b = get(f);
    int end = get(f);
    printf(" get %d %d %d eof %d", a, b, end, feof(f) != 0);
    ((void (*)(FILE *))F("clearerr_unlocked"))(f);
    printf(" cleared %d\n", feof(f) != 0);
    fclose(f);
    fflush(stdout);
    a = ((int (*)(int))F("putchar_unlocked"))('!');
    printf(" putchar %d\n", a);
    int fds[2];
    pipe(fds);
    write(fds[1], "q", 1);
    close(fds[1]);
    dup2(fds[0], 0);
    a = ((int (*)(void))F("getchar_unlocked"))(), b = ((int (*)(void))F("getchar_unlocked"))();
    printf("getchar %d %d\n", a, b);
}

static void rest(void)
{
    ENTRY e = {"key", "value"}, other = {"key", "second"}, *found;
    printf("hcreate %d again %d", hcreate(10), hcreate(20));
    found = hsearch(e, ENTER);
    printf(" entered %s", found ? (char *)found->data : "none");
    found = hsearch(other, ENTER);
    printf(" twice %s", found ? (char *)found->data : "none");
    if (found) found->data = "changed";
    char same[4] = "key";
    other.key = same;
    found = hsearch(other, FIND);
    printf(" found %s own key %d", found ? (char *)found->data : "none", found && found->key == e.key);
    char names[200][8];
    int held = 0;
    for (long k = 0; k < 200; ++k) {
        snprintf(names[k], 8, "n%ld", k);
        ENTRY one = {names[k], (void *)k};
        hsearch(one, ENTER);
    }
    for (long k = 0; k < 200; ++k) {
        ENTRY one = {names[k], NULL};
        found = hsearch(one, FIND);
        held += found && (long)found->data == k;
    }
    hdestroy();
    printf(" held %d create %d", held, hcreate(10));
    errno = 0;
    printf(" after hdestroy %d", hsearch(e, FIND) != NULL);
    printf(" missing %d\n", errno);
    hdestroy();
    i386_thread_state_t state;
    memset(&state, 0, sizeof(state));
    state.__eax = 0x01020304, state.__gs = 0x0a0b;
    swap_i386_thread_state(&state, NX_BigEndian);
    printf("swapped state %x %x %x\n", state.__eax, state.__ebx, state.__gs);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    kinds();
    bytes();
    numbers();
    streams();
    rest();
    return 0;
}
