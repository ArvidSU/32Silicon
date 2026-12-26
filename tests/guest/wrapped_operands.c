// sdk: 10.6
// Operands whose base, index and displacement only meet the data after wrapping around 4 GB: a table entered from its
// middle with a negative row, a pointer in the index's place, an index too large for its scale. Every kind of access must
// give what the same loop gives with a plain pointer, with one thread, while a second one starts, and after it.
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t loop(uint32_t base, uint32_t index, uint32_t count);

uint32_t area[2048] __attribute__((aligned(4096)));

#define ENTER " pushl %ebx\n pushl %esi\n pushl %edi\n movl 16(%esp), %esi\n movl 20(%esp), %ecx\n movl 24(%esp), %ebx\n" \
              " xorl %eax, %eax\n xorl %edx, %edx\n movl $77, %edi\n movd %edi, %xmm1\n pshufd $0, %xmm1, %xmm1\n" \
              " pxor %xmm0, %xmm0\n pxor %xmm2, %xmm2\n fldz\n"
#define LEAVE " fstps 16(%esp)\n addl 16(%esp), %eax\n movd %xmm0, %edx\n addl %edx, %eax\n psrldq $5, %xmm0\n" \
              " movd %xmm0, %edx\n addl %edx, %eax\n popl %edi\n popl %esi\n popl %ebx\n ret\n"
#define LOOP(kind, form, body, times, step) \
    loop kind##_##form; \
    __asm__(".text\n .p2align 4, 0x90\n.globl _" #kind "_" #form "\n_" #kind "_" #form ":\n" ENTER " .set scale, " #times "\n .p2align 2, 0x90\n1:\n" \
            body " addl $" #step ", %ecx\n decl %ebx\n jne 1b\n" LEAVE);

#define NEAR(more) #more "(%esi,%ecx,scale)"
#define FAR(more) "5000+" #more "(%esi,%ecx,scale)"
#define TABLE(more) "_area+4096+" #more "(%esi,%ecx,scale)"
#define BYTES(more) "300+" #more "(%esi,%ecx)"
#define TURNED(more) #more "(%ecx,%esi)"

/* name, scale, what the loop's index is stepped by with it and with the scale 1, one turn */
#define KINDS(K) \
    K(load32, 4, 1, 1, " addl " A(0) ", %eax\n") \
    K(loadz8, 4, 1, 1, " movzbl " A(1) ", %edx\n addl %edx, %eax\n") \
    K(loadz16, 2, 1, 1, " movzwl " A(1) ", %edx\n addl %edx, %eax\n") \
    K(loads8, 2, 1, 1, " movsbl " A(2) ", %edx\n addl %edx, %eax\n") \
    K(loads16, 2, 1, 1, " movswl " A(2) ", %edx\n addl %edx, %eax\n") \
    K(loads8w, 1, 1, 1, " movsbw " A(0) ", %dx\n addl %edx, %eax\n") \
    K(load8, 8, 1, 1, " movb " A(3) ", %dh\n addl %edx, %eax\n") \
    K(load16, 2, 1, 1, " movw " A(0) ", %dx\n addl %edx, %eax\n") \
    K(store32, 4, 1, 1, " movl %edi, " A(0) "\n leal 5(%edi,%edi,2), %edi\n") \
    K(store16, 2, 1, 1, " movw %di, " A(2) "\n leal 5(%edi,%edi,2), %edi\n") \
    K(store8, 1, 1, 1, " movl %edi, %edx\n movb %dh, " A(1) "\n leal 5(%edi,%edi,2), %edi\n") \
    K(const32, 4, 1, 1, " movl $0x12345678, " A(0) "\n") \
    K(const16, 2, 1, 1, " movw $0x1234, " A(0) "\n") \
    K(const8, 4, 1, 1, " movb $0, " A(2) "\n") \
    K(add32, 4, 1, 1, " addl %edi, " A(0) "\n leal 5(%edi,%edi,2), %edi\n") \
    K(copy32, 4, 1, 1, " movl " A(0) ", %edx\n xorl %edi, %edx\n movl %edx, " A(4) "\n") \
    K(inc16, 2, 1, 1, " incw " A(0) "\n sete %dl\n addl %edx, %eax\n") \
    K(cmp8, 1, 1, 1, " cmpb $64, " A(0) "\n adcl $1, %eax\n") \
    K(shift32, 4, 1, 1, " shll $3, " A(0) "\n adcl $0, %eax\n") \
    K(locked, 4, 1, 4, " lock\n addl %edi, " A(0) "\n movl %edi, %edx\n lock\n xaddl %edx, " A(4) "\n addl %edx, %eax\n") \
    K(swap, 8, 1, 4, " xchgl %edi, " A(0) "\n") \
    K(product, 4, 1, 1, " imull $77, " A(0) ", %edx\n addl %edx, %eax\n") \
    K(float32, 4, 1, 1, " movss " A(0) ", %xmm2\n paddd %xmm2, %xmm0\n movss %xmm1, " A(4) "\n") \
    K(float64, 8, 1, 1, " movsd " A(0) ", %xmm2\n paddd %xmm2, %xmm0\n movsd %xmm0, " A(8) "\n") \
    K(vector, 4, 1, 1, " movups " A(0) ", %xmm2\n paddd %xmm2, %xmm0\n movdqu %xmm0, " A(4) "\n") \
    K(aligned, 8, 2, 16, " movaps " A(0) ", %xmm2\n paddd %xmm2, %xmm0\n movdqa %xmm0, " A(16) "\n") \
    K(halves, 8, 1, 1, " movhps " A(0) ", %xmm2\n movlps " A(8) ", %xmm2\n paddd %xmm2, %xmm0\n movhps %xmm0, " A(4) "\n") \
    K(integers, 8, 1, 1, " movq " A(0) ", %xmm2\n paddb %xmm2, %xmm0\n movd %xmm0, " A(8) "\n cvtsi2sdl " A(4) ", %xmm3\n" \
                      " paddb %xmm3, %xmm0\n") \
    K(x87, 4, 1, 1, " fildl " A(0) "\n fistpl " A(4) "\n filds " A(8) "\n faddp\n flds " A(8) "\n fstps " A(0) "\n") \
    K(pushed, 4, 1, 1, " pushl " A(0) "\n popl %edx\n addl %edx, %eax\n pushl %eax\n popl " A(4) "\n") \
    K(pair, 4, 1, 1, " movl " A(0) ", %edx\n addl " A(4) ", %edx\n movl %edx, " A(0) "\n movb %dl, " A(9) "\n") \
    K(several, 2, 1, 1, " movswl " A(0) ", %edx\n addl %edx, %eax\n movl " A(4) ", %edx\n addl %edx, " A(8) "\n" \
                     " movzbl " A(12) ", %edx\n addl %edx, %eax\n movss " A(16) ", %xmm2\n paddd %xmm2, %xmm0\n")

#define A NEAR
#define NEAR_LOOP(kind, scale, step, one, body) LOOP(kind, near, body, scale, step)
KINDS(NEAR_LOOP)
#undef A
#define A FAR
#define FAR_LOOP(kind, scale, step, one, body) LOOP(kind, far, body, scale, step)
KINDS(FAR_LOOP)
#undef A
#define A TABLE
#define TABLE_LOOP(kind, scale, step, one, body) LOOP(kind, table, body, scale, step)
KINDS(TABLE_LOOP)
#undef A
#define A BYTES
#define BYTES_LOOP(kind, scale, step, one, body) LOOP(kind, bytes, body, 1, one)
KINDS(BYTES_LOOP)
#undef A
#define A TURNED
#define TURNED_LOOP(kind, scale, step, one, body) LOOP(kind, turned, body, 1, one)
KINDS(TURNED_LOOP)

#define ROW(kind, scale, step, one, body) {#kind, scale, {kind##_near, kind##_far, kind##_table, kind##_bytes, kind##_turned}},
static const struct kind { const char *name; uint32_t scale; loop *form[5]; } kinds[] = {KINDS(ROW)};
enum { KIND_COUNT = sizeof(kinds) / sizeof(kinds[0]) };

/* many small functions, each with operands of its own to set right */
#define SITES 3000
#define TEXT(x) #x
#define COUNT(x) TEXT(x)
uint32_t sites(uint32_t base, uint32_t index);
__asm__(".text\n .p2align 5, 0x90\n.globl _sites\n_sites:\n .rept " COUNT(SITES) "\n .p2align 5, 0x90\n movl 4(%esp), %ecx\n"
        " movl 8(%esp), %edx\n movswl 8(%ecx,%edx), %eax\n addl 4(%ecx,%edx), %eax\n movl %eax, 12(%ecx,%edx)\n ret\n .endr\n");

static uint32_t call_sites(uint32_t from, uint32_t to)
{
    uint32_t bad = 0;
    for (uint32_t k = from; k < to; ++k) {
        uint32_t (*f)(uint32_t, uint32_t) = (uint32_t (*)(uint32_t, uint32_t))((uintptr_t)sites + 32 * k);
        area[0] = k;
        area[1] = 0xfffe8000 + k;
        area[2] = 0;
        bad += f((uint32_t)-4, (uint32_t)(uintptr_t)area) != k + 0xffff8000 + k || area[2] != 2 * k - 0x8000;
    }
    return bad;
}

static uint32_t run(loop *f, uint32_t base, uint32_t index, uint32_t count)
{
    for (uint32_t k = 0; k < 2048; ++k) area[k] = k * 2654435761u >> (k & 7);
    uint32_t h = f(base, index, count);
    for (uint32_t k = 960; k < 1120; ++k) h = h * 31 + area[k];
    return h;
}

static uint32_t compare(int from, int step)
{
    static const uint32_t starts[] = {0, 1000, -1000u, 0x40000000, 0x3ffffff8, 0x80000000, -8u, 0xc0000004, 0x7ffffff0, 70000, 0xfffeee90, 0x1ffffff8};
    const uint32_t at = (uint32_t)(uintptr_t)area + 4096, gone[] = {0, 5000, at, 300, 0};
    uint32_t wrong = 0;
    for (int k = from; k < KIND_COUNT; k += step) {
        uint32_t bad = 0;
        for (uint32_t turn = 0; turn < 3; ++turn) {
            uint32_t p = at + 16 * turn, count = 9 + turn;
            uint32_t words = run(kinds[k].form[0], p, 0, count), bytes = run(kinds[k].form[4], p, 0, count);
            for (int form = 0; form < 5; ++form)
                for (uint32_t i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i)
                    bad += run(kinds[k].form[form], p - gone[form] - starts[i] * (form < 3 ? kinds[k].scale : 1), starts[i], count) != (form < 3 ? words : bytes);
        }
        if (bad) printf("%s: %u wrong\n", kinds[k].name, bad);
        wrong += bad;
    }
    return wrong;
}

static void nothing(void *unused) { (void)unused; }

int main(void)
{
    uint32_t bad = 0;
    printf("one thread: %u wrong\n", compare(0, 2));
    for (int k = 0; k < 20; ++k) bad += call_sites(0, SITES / 2);
    dispatch_group_t group = dispatch_group_create();
    dispatch_group_async_f(group, dispatch_get_global_queue(0, 0), NULL, nothing);
    for (int k = 0; k < 20; ++k) bad += call_sites(0, SITES);
    dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
    for (int k = 0; k < 2; ++k) bad += call_sites(0, SITES);
    printf("many places: %u wrong\n", bad);
    printf("two threads: %u wrong\n", compare(0, 1));
    return 0;
}
