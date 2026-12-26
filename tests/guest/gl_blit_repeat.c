// Blits repeated with only binding, attachment, buffer selection, unrelated enables and draws into other textures
// between them give the same picture; anything that changes the source, the destination or what the blit reads must
// still take effect.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>

static GLuint tex_a, tex_b, tex_c, tex_d, src_fb, dst_fb, paint_fb, other_fb;

static GLuint make_texture(void)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

static void paint(GLuint texture, float r, float g, float b)
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, paint_fb);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glClearColor(r, g, b, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void draw_quad(GLuint texture, float r, float g, float b)
{
    static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, paint_fb);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glColor4f(r, g, b, 1);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void setup_blit(GLuint source, GLenum read_buffer)
{
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, src_fb);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, 0, 0);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, source, 0);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT1_EXT, GL_TEXTURE_2D, tex_c, 0);
    glReadBuffer(read_buffer);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, dst_fb);
    glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, 0, 0);
    glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_b, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
}

static void blit(void)
{
    glBlitFramebufferEXT(0, 0, 16, 16, 0, 0, 16, 16, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

static unsigned read_b(void)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, dst_fb);
    glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj context = NULL;
    printf("create %d\n", CGLCreateContext(format, NULL, &context));
    CGLSetCurrentContext(context);
    tex_a = make_texture();
    tex_b = make_texture();
    tex_c = make_texture();
    tex_d = make_texture();
    glGenFramebuffersEXT(1, &src_fb);
    glGenFramebuffersEXT(1, &dst_fb);
    glGenFramebuffersEXT(1, &paint_fb);
    glGenFramebuffersEXT(1, &other_fb);
    glViewport(0, 0, 16, 16);
    paint(tex_c, 0, 1, 1);

    paint(tex_a, 1, 0, 0);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("repeated blit %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    paint(tex_a, 0, 0, 1);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("source cleared between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    unsigned char yellow[16 * 16 * 4];
    for (int k = 0; k < 16 * 16; ++k) {
        yellow[4 * k] = yellow[4 * k + 1] = 255;
        yellow[4 * k + 2] = 0;
        yellow[4 * k + 3] = 255;
    }
    glBindTexture(GL_TEXTURE_2D, tex_a);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, yellow);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("source uploaded between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    paint(tex_b, 0, 0, 0);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("destination cleared between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    setup_blit(tex_c, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("other source attached %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT1_EXT);
    blit();
    printf("other read buffer %08x\n", read_b());

    paint(tex_a, 0.5f, 0.5f, 0.5f);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    glEnable(GL_FRAMEBUFFER_SRGB);
    blit();
    glDisable(GL_FRAMEBUFFER_SRGB);
    printf("srgb turned on between %08x\n", read_b());

    paint(tex_a, 1, 0, 0);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    draw_quad(tex_c, 0, 1, 0);
    paint(tex_d, 1, 1, 1);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("other textures drawn between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    draw_quad(tex_a, 0, 0, 1);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("source drawn between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, other_fb);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_d, 0);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT1_EXT, GL_TEXTURE_2D, tex_a, 0);
    GLenum both[] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT};
    glDrawBuffers(2, both);
    glColor4f(1, 0, 1, 1);
    glBegin(GL_TRIANGLE_STRIP);
    glVertex2f(-1, -1);
    glVertex2f(1, -1);
    glVertex2f(-1, 1);
    glVertex2f(1, 1);
    glEnd();
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT1_EXT, GL_TEXTURE_2D, 0, 0);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("source drawn as a second attachment %08x\n", read_b());

    paint(tex_a, 1, 1, 0);
    paint(tex_c, 0, 1, 1);
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, src_fb);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_c, 0);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, other_fb);
    glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_d, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
    blit();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("another blit between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, src_fb);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_c, 0);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, other_fb);
    glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex_b, 0);
    blit();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("destination written by another blit between %08x\n", read_b());

    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, dst_fb);
    glDrawBuffers(2, both);
    glColor4f(0, 0, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1);
    glVertex2f(3, -1);
    glVertex2f(-1, 3);
    glEnd();
    setup_blit(tex_a, GL_COLOR_ATTACHMENT0_EXT);
    blit();
    printf("destination drawn through two draw buffers between %08x\n", read_b());
    return 0;
}
