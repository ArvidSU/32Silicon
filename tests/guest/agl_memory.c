// sdk: 10.6
// framework: AGL
#include <AGL/agl.h>
#include <AGL/glm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int pages, freed, zeroed;

static GLvoid *page_alloc(GLsizei size)
{
    if (!pages++) printf("  asked for a page of %s\n", size >= 32768 ? "at least the page size" : "less than the page size");
    return malloc((size_t)size);
}

static void page_free(GLvoid *ptr)
{
    ++freed;
    free(ptr);
}

static void my_zero(GLubyte *buffer, GLsizei width, GLsizei height, GLsizei skip)
{
    ++zeroed;
    printf("  zero %d %d %d\n", (int)width, (int)height, (int)skip);
    for (int y = 0; y < height; ++y) memset(buffer + y * skip, 0, (size_t)width);
}

static void numbers(const char *name)
{
    printf("%s: page size %d pages %d current %d maximum %d error %d\n", name, (int)glmGetInteger(GLM_PAGE_SIZE),
           (int)glmGetInteger(GLM_NUMBER_PAGES), (int)glmGetInteger(GLM_CURRENT_MEMORY), (int)glmGetInteger(GLM_MAXIMUM_MEMORY),
           (int)glmGetError());
}

static void show(const char *name, const unsigned char *p, int n)
{
    printf("%s:", name);
    for (int k = 0; k < n; ++k) printf(" %02x", p[k]);
    printf(" error %d\n", (int)glmGetError());
}

int main(void)
{
    static unsigned char a[64], b[64];
    static unsigned short s[32];
    static unsigned int u[16];
    static double d[16];
    numbers("start");

    unsigned char *p = glmMalloc(100);
    printf("malloc %d aligned %d\n", p != NULL, p && ((unsigned long)p & 7) == 0);
    memset(p, 7, 100);
    numbers("one block");
    p = glmRealloc(p, 5000);
    printf("realloc %d keeps %d %d\n", p != NULL, p[0], p[99]);
    unsigned char *q = glmCalloc(10, 30);
    int sum = 0;
    for (int k = 0; k < 300; ++k) sum += q[k];
    printf("calloc %d sum %d\n", q != NULL, sum);
    unsigned char *v = glmVecAlloc(50), *w = glmDCBAlloc(50);
    printf("vec %d dcb %d\n", ((unsigned long)v & 15) == 0, ((unsigned long)w & 31) == 0);
    memset(v, 1, 50);
    memset(w, 2, 64);
    numbers("five blocks");
    glmVecFree(v);
    glmDCBFree(w);
    glmFree(q);
    glmFree(p);
    glmFree(NULL);
    numbers("freed");
    p = glmRealloc(NULL, 10);
    printf("realloc of nothing %d\n", p != NULL);
    glmFree(p);
    p = glmMalloc(0);
    printf("malloc 0: %d error %d\n", p != NULL, (int)glmGetError());
    p = glmMalloc(-1);
    printf("malloc -1: %d error %d\n", p != NULL, (int)glmGetError());
    p = glmMalloc(200000);
    printf("malloc large: %d error %d\n", p != NULL, (int)glmGetError());
    memset(p, 1, 200000);
    numbers("large");
    glmFree(p);
    numbers("large freed");

    glmSetInteger(GLM_PAGE_SIZE, 65536);
    numbers("page size set");
    glmSetInteger(GLM_PAGE_SIZE, -1);
    numbers("page size -1");
    glmSetInteger(GLM_NUMBER_PAGES, 3);
    printf("set a number that is only read: error %d\n", (int)glmGetError());
    printf("get unknown %d error %d again %d\n", (int)glmGetInteger(99), (int)glmGetError(), (int)glmGetError());
    glmSetMode(GLM_SYSTEM_HEAP_MODE);
    printf("system heap error %d\n", (int)glmGetError());
    glmSetMode(GLM_APPLICATION_HEAP_MODE);
    printf("application heap error %d\n", (int)glmGetError());
    glmSetMode(GLM_MULTIPROCESSOR_MODE);
    printf("multiprocessor error %d\n", (int)glmGetError());
    glmSetMode(99);
    printf("unknown mode error %d\n", (int)glmGetError());

    memset(a, 0xee, sizeof(a));
    glmSetUByte(a, 3, 4, 5, 0x11);
    show("ubyte", a, 24);
    glmZero(a, 2, 3, 6);
    show("zero", a, 24);
    for (int k = 0; k < 64; ++k) b[k] = (unsigned char)k;
    glmCopy(b, a, 4, 3, 10, 6);
    show("copy", a, 24);
    memset(s, 0xee, sizeof(s));
    glmSetUShort(s, 3, 2, 5, 0x1234);
    show("ushort", (unsigned char *)s, 24);
    memset(u, 0xee, sizeof(u));
    glmSetUInt(u, 2, 2, 3, 0x12345678);
    show("uint", (unsigned char *)u, 28);
    memset(d, 0xee, sizeof(d));
    glmSetDouble(d, 1, 2, 2, 1.0);
    show("double", (unsigned char *)d, 32);
    glmZero(a, 0, 0, 0);
    glmZero(a, -1, 3, 6);
    show("nothing", a, 4);

    GLMfunctions f;
    f.zero_func = my_zero;
    glmSetFunc(GLM_ZERO_FUNC_PTR, f);
    printf("set zero error %d\n", (int)glmGetError());
    glmZero(a, 2, 1, 6);
    printf("own zero used %d error %d\n", zeroed, (int)glmGetError());
    f.zero_func = NULL;
    glmSetFunc(GLM_ZERO_FUNC_PTR, f);
    printf("set nothing error %d\n", (int)glmGetError());
    glmSetFunc(99, f);
    printf("unknown function error %d\n", (int)glmGetError());
    glmPageFreeAll();
    numbers("all freed");
    f.page_alloc_func = page_alloc;
    glmSetFunc(GLM_PAGE_ALLOCATION_FUNC_PTR, f);
    f.page_free_func = page_free;
    glmSetFunc(GLM_PAGE_FREE_FUNC_PTR, f);
    printf("page functions error %d\n", (int)glmGetError());
    p = glmMalloc(100);
    printf("malloc %d own pages %d\n", p != NULL, pages > 0);
    glmFree(p);
    glmPageFreeAll();
    printf("own pages freed %d\n", pages && freed == pages);
    return 0;
}
