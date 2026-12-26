// sdk: 10.6
// EXT_stencil_two_side next to the separate stencil state of OpenGL 2.0.
#include "gl_offscreen.h"

static void state(const char *label)
{
    static const GLenum names[] = {GL_STENCIL_FUNC, GL_STENCIL_REF, GL_STENCIL_FAIL, GL_STENCIL_WRITEMASK,
                                   GL_STENCIL_BACK_FUNC, GL_STENCIL_BACK_REF, GL_STENCIL_BACK_FAIL, GL_STENCIL_BACK_WRITEMASK};
    printf("%s:", label);
    for (int k = 0; k < 8; ++k) {
        GLint v = -1;
        glGetIntegerv(names[k], &v);
        printf(" %x", v);
    }
    printf(" error %x\n", glGetError());
}

static void draw(const char *label)
{
    static unsigned char out[32 * 32];
    glClear(GL_STENCIL_BUFFER_BIT);
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1);
    glVertex2f(0, -1);
    glVertex2f(-1, 2);
    glVertex2f(0, -1);
    glVertex2f(0, 2);
    glVertex2f(1, -1);
    glEnd();
    glReadPixels(0, 0, 32, 32, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, out);
    printf("%s: left %d right %d error %x\n", label, out[8 * 32 + 8], out[8 * 32 + 24], glGetError());
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 1, 0));
    GLint face = 0;
    glGetIntegerv(GL_ACTIVE_STENCIL_FACE_EXT, &face);
    printf("face %x two sides %d\n", face, glIsEnabled(GL_STENCIL_TEST_TWO_SIDE_EXT));
    glActiveStencilFaceEXT(GL_FRONT_AND_BACK);
    printf("both faces error %x\n", glGetError());
    state("start");
    glActiveStencilFaceEXT(GL_BACK);
    glStencilFunc(GL_ALWAYS, 5, 0xff);
    glStencilOp(GL_ZERO, GL_ZERO, GL_REPLACE);
    glStencilMask(0x7f);
    state("back set, back active");
    glActiveStencilFaceEXT(GL_FRONT);
    state("front active");
    glStencilFunc(GL_ALWAYS, 3, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glStencilMask(0x3f);
    state("front set");
    glEnable(GL_STENCIL_TEST);
    draw("one side");
    glEnable(GL_STENCIL_TEST_TWO_SIDE_EXT);
    draw("two sides");
    glFrontFace(GL_CW);
    draw("two sides, clockwise in front");
    glFrontFace(GL_CCW);
    glStencilFuncSeparate(GL_FRONT, GL_ALWAYS, 7, 0xff);
    glStencilFuncSeparate(GL_BACK, GL_ALWAYS, 9, 0xff);
    glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_REPLACE);
    state("set separately");
    draw("two sides");
    glPushAttrib(GL_STENCIL_BUFFER_BIT);
    glDisable(GL_STENCIL_TEST_TWO_SIDE_EXT);
    glActiveStencilFaceEXT(GL_BACK);
    draw("one side");
    glPopAttrib();
    glGetIntegerv(GL_ACTIVE_STENCIL_FACE_EXT, &face);
    printf("face %x two sides %d\n", face, glIsEnabled(GL_STENCIL_TEST_TWO_SIDE_EXT));
    glStencilFunc(GL_ALWAYS, 1, 0xff);
    draw("set for the front, two sides");
    glDisable(GL_STENCIL_TEST_TWO_SIDE_EXT);
    draw("set for the front, one side");
    offscreen_close();
    return 0;
}
