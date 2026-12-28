// sdk: 10.6
// Matrix calls straight after x87 code that rounds toward zero: they round to nearest, called directly or through a
// pointer.
#include <stdint.h>
#include "gl_offscreen.h"

static __attribute__((noinline)) void control(const uint16_t *word) { __asm__ volatile("fninit\n fldcw %0" : : "m"(*word)); }

static double last;

static __attribute__((noinline)) void scale(double a, double b)
{
    __asm__ volatile("fldl %1\n fdivl %2\n fmull %1\n fstpl %0" : "=m"(last) : "m"(a), "m"(b) : "st");
}

static void turn(const uint16_t *word, int pointer, GLfloat out[16])
{
    void (*volatile rotate)(GLfloat, GLfloat, GLfloat, GLfloat) = glRotatef;
    void (*volatile multiply)(const GLfloat *) = glMultMatrixf;
    static const GLfloat m[16] = {0.9f, 0.1f, 0, 0, -0.1f, 0.97f, 0.2f, 0, 0.03f, -0.2f, 0.98f, 0, 0.1f, 0.2f, 0.3f, 1};
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    control(word);
    for (int k = 0; k < 300; ++k) {
        scale(k + 0.3, 7.7);
        if (pointer) {
            rotate(37.5f, 0.3f, 0.5f, 0.7f);
            scale(last, 3.1);
            multiply(m);
        } else {
            glRotatef(37.5f, 0.3f, 0.5f, 0.7f);
            scale(last, 3.1);
            glMultMatrixf(m);
        }
    }
    glGetFloatv(GL_MODELVIEW_MATRIX, out);
    __asm__ volatile("fninit");
}

int main(void)
{
    static const uint16_t near = 0x037f, chop = 0x0f7f;
    GLfloat a[16], b[16];
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    for (int pointer = 0; pointer < 2; ++pointer) {
        turn(&near, pointer, a);
        turn(&chop, pointer, b);
        turn(&chop, pointer, b);
        printf("%s: %s\n", pointer ? "through a pointer" : "direct", memcmp(a, b, sizeof(a)) ? "different" : "the same");
    }
    return 0;
}
