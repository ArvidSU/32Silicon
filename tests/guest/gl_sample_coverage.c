// sdk: 10.6
// Sample coverage, alpha to coverage and alpha to one, seen through the resolved image.
#include "gl_offscreen.h"

static GLuint framebuffers[2], buffers[2];

static void state(const char *label)
{
    GLfloat value = -1;
    GLint invert = -1;
    glGetFloatv(GL_SAMPLE_COVERAGE_VALUE, &value);
    glGetIntegerv(GL_SAMPLE_COVERAGE_INVERT, &invert);
    printf("%s: %.2f %d enabled %d error %x\n", label, value, invert, glIsEnabled(GL_SAMPLE_COVERAGE), glGetError());
}

static void resolved(int alpha)
{
    unsigned char p[16];
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffers[0]);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, framebuffers[1]);
    glBlitFramebufferEXT(0, 0, 32, 32, 0, 0, 32, 32, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[1]);
    glReadPixels(4, 4, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < 4; ++k) {
        printf(" %d", (p[k * 4] + 16) / 32);
        if (alpha) printf("/%d", (p[k * 4 + 3] + 16) / 32);
    }
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[0]);
    glClear(GL_COLOR_BUFFER_BIT);
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    state("start");
    glSampleCoverage(1.5f, 2);
    state("limited");
    glSampleCoverageARB(0.3f, 0);
    state("set");
    glPushAttrib(GL_MULTISAMPLE_BIT);
    glEnable(GL_SAMPLE_COVERAGE);
    glSampleCoverage(0.5f, 1);
    state("pushed");
    glPopAttrib();
    state("popped");
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glSampleCoverage(0.75f, 1);
    glEndList();
    state("compiled");
    glCallList(list);
    state("called");

    glGenFramebuffersEXT(2, framebuffers);
    glGenRenderbuffersEXT(2, buffers);
    for (int k = 1; k >= 0; --k) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[k]);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, buffers[k]);
        if (k) glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 32, 32);
        else glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, 4, GL_RGBA8, 32, 32);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, buffers[k]);
    }
    printf("framebuffer %x\n", glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT));
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SAMPLE_COVERAGE);
    for (int invert = 0; invert < 2; ++invert)
        for (int k = 0; k <= 16; ++k) {
            glSampleCoverage(k / 16.0f, invert);
            glRectf(-1, -1, 1, 1);
            printf("%.4f %d:", k / 16.0, invert);
            resolved(0);
            printf("\n");
        }
    glSampleCoverage(0.5f, 0);
    glRectf(-1, -1, 1, 1);
    glSampleCoverage(0.5f, 1);
    glRectf(-1, -1, 1, 1);
    printf("both halves:");
    resolved(0);
    glColor4f(1, 1, 1, 0.5f);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glSampleCoverage(0.25f, 0);
    glRectf(-1, -1, 1, 1);
    printf("\nwith half from alpha:");
    resolved(1);
    glSampleCoverage(0.75f, 1);
    glRectf(-1, -1, 1, 1);
    printf(", inverted");
    resolved(1);
    /* Apple's OpenGL covers nothing when the test is disabled while the coverage is inverted. */
    glSampleCoverage(1, 0);
    glDisable(GL_SAMPLE_COVERAGE);
    glEnable(GL_SAMPLE_ALPHA_TO_ONE);
    glRectf(-1, -1, 1, 1);
    printf(", with alpha to one");
    resolved(1);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glRectf(-1, -1, 1, 1);
    printf("\nalpha to one:");
    resolved(1);
    glDisable(GL_SAMPLE_ALPHA_TO_ONE);
    glEnable(GL_SAMPLE_COVERAGE);
    glSampleCoverage(0.25f, 0);
    glDisable(GL_MULTISAMPLE);
    glRectf(-1, -1, 1, 1);
    printf("\nwithout multisampling:");
    resolved(1);
    glEnable(GL_MULTISAMPLE);
    printf(" error %x\n", glGetError());

    unsigned char p[4];
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[1]);
    glClear(GL_COLOR_BUFFER_BIT);
    glRectf(-1, -1, 1, 1);
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("a buffer with one sample %d error %x\n", p[0], glGetError());
    offscreen_close();
    return 0;
}
