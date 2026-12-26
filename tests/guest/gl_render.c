#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#ifdef GL_RENDER_MACRO
#include <OpenGL/CGLMacro.h>
#endif
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

enum { W = 64, H = 64 };

static uint32_t checksum(const unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t k = 0; k < n; ++k) h = (h ^ p[k]) * 16777619u;
    return h;
}

static unsigned char pixels[W * H * 4];

static void report(CGLContextObj cgl_ctx, const char *label)
{
    memset(pixels, 0, sizeof(pixels));
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    const unsigned char *a = pixels + (8 * W + 8) * 4, *b = pixels + (32 * W + 32) * 4;
    printf("%-12s %08x  (8,8)=%02x%02x%02x%02x (32,32)=%02x%02x%02x%02x err=%x\n", label,
           checksum(pixels, sizeof(pixels)), a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], glGetError());
}

static const char *vertex_shader =
    "#version 120\n"
    "void main() { gl_FrontColor = gl_Color; gl_Position = ftransform(); }\n";
static const char *fragment_head = "#version 120\n";
static const char *fragment_body = "void main() { gl_FragColor = vec4(gl_Color.b, gl_Color.r, gl_Color.g, 1.0); }\n";

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {
        kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 16, 0,
    };
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLError error = CGLChoosePixelFormat(attributes, &format, &screens);
    printf("choose %d format=%d screens>0=%d\n", error, format != NULL, screens > 0);
    CGLContextObj ctx = NULL;
    error = CGLCreateContext(format, NULL, &ctx);
    printf("create %d\n", error);
    CGLSetCurrentContext(ctx);
    CGLContextObj cgl_ctx = CGLGetCurrentContext();
    printf("current matches %d\n", cgl_ctx == ctx);
    GLint depth = 0;
    CGLDescribePixelFormat(format, 0, kCGLPFADepthSize, &depth);
    printf("depth>=16 %d\n", depth >= 16);
    printf("vendor %s\n", (const char *)glGetString(GL_VENDOR));
    printf("version starts with 2.1 %d\n", strncmp((const char *)glGetString(GL_VERSION), "2.1", 3) == 0);

    GLuint fbo, color, zbuf;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glGenRenderbuffersEXT(1, &zbuf);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, W, H);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, zbuf);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT24, W, H);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, zbuf);
    printf("fbo complete %d\n", glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT);
    GLint bound = -1;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT, &bound);
    printf("bound is fbo %d\n", (GLuint)bound == fbo);

    glViewport(0, 0, W, H);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, W, 0, H, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    GLdouble projection[16];
    glGetDoublev(GL_PROJECTION_MATRIX, projection);
    printf("ortho %.5f %.5f %.1f\n", projection[0], projection[5], projection[15]);

    glClearColor(0.25f, 0.5f, 0.75f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    report(cgl_ctx, "clear");

    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0);
    glVertex2f(4, 4);
    glColor3f(0, 1, 0);
    glVertex2f(60, 4);
    glColor3f(0, 0, 1);
    glVertex2f(32, 60);
    glEnd();
    glColor4ub(255, 255, 0, 255);
    glBegin(GL_QUADS);
    glVertex2i(28, 28);
    glVertex2i(36, 28);
    glVertex2i(36, 36);
    glVertex2i(28, 36);
    glEnd();
    report(cgl_ctx, "immediate");

    static const GLfloat quad[] = {0, 0, 16, 0, 16, 16, 0, 16};
    static const GLubyte quad_colors[] = {255, 0, 255, 255, 255, 0, 255, 255, 0, 255, 255, 255, 0, 255, 255, 255};
    static const GLushort indices[] = {0, 1, 2, 0, 2, 3};
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, quad);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, quad_colors);
    GLvoid *pointer = NULL;
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &pointer);
    printf("vertex pointer round trip %d\n", pointer == (const GLvoid *)quad);
    glDrawArrays(GL_QUADS, 0, 4);
    glTranslatef(40, 40, 0);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, indices);
    glLoadIdentity();
    glDisableClientState(GL_COLOR_ARRAY);
    report(cgl_ctx, "arrays");

    GLuint buffers[2];
    glGenBuffers(2, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad) * 2, NULL, GL_DYNAMIC_DRAW);
    GLfloat *mapped = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
    GLvoid *map_pointer = NULL;
    glGetBufferPointerv(GL_ARRAY_BUFFER, GL_BUFFER_MAP_POINTER, &map_pointer);
    printf("map pointer matches %d\n", map_pointer == mapped);
    for (int k = 0; k < 8; ++k) {
        mapped[k] = quad[k] + 44;
        mapped[8 + k] = quad[k] * 0.5f + 4;
    }
    printf("unmap %d\n", glUnmapBuffer(GL_ARRAY_BUFFER));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, (const GLvoid *)(8 * sizeof(GLfloat)));
    glColor3f(1, 1, 1);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, (const GLvoid *)0);
    glVertexPointer(2, GL_FLOAT, 0, (const GLvoid *)0);
    glColor3f(0, 0, 0);
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, (const GLvoid *)(3 * sizeof(GLushort)));
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &pointer);
    printf("offset pointer round trip %d\n", pointer == (const GLvoid *)0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    report(cgl_ctx, "buffers");

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    unsigned char checker[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) {
        int on = ((k & 3) ^ (k >> 2)) & 1;
        checker[k * 4 + 0] = on ? 255 : 20;
        checker[k * 4 + 1] = on ? 128 : 40;
        checker[k * 4 + 2] = on ? 0 : 200;
        checker[k * 4 + 3] = 255;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, checker);
    unsigned char patch[4] = {0, 255, 0, 255};
    glTexSubImage2D(GL_TEXTURE_2D, 0, 1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, patch);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(40, 4);
    glTexCoord2f(1, 0);
    glVertex2f(60, 4);
    glTexCoord2f(1, 1);
    glVertex2f(60, 24);
    glTexCoord2f(0, 1);
    glVertex2f(40, 24);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    unsigned char texels[4 * 4 * 4];
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    printf("texels %08x\n", checksum(texels, sizeof(texels)));
    report(cgl_ctx, "texture");

    GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &vertex_shader, NULL);
    const char *fragment[2] = {fragment_head, fragment_body};
    glShaderSource(fs, 2, fragment, NULL);
    glCompileShader(vs);
    glCompileShader(fs);
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    char source[256];
    GLsizei length = 0;
    glGetShaderSource(fs, sizeof(source), &length, source);
    printf("program linked %d source %d bytes\n", linked, (int)length);
    glUseProgram(program);
    glColor3f(1, 0.5f, 0.25f);
    glRecti(4, 40, 20, 56);
    glUseProgram(0);
    report(cgl_ctx, "shader");

    GLhandleARB arb_program = glCreateProgramObjectARB();
    GLhandleARB arb_shader = glCreateShaderObjectARB(GL_FRAGMENT_SHADER_ARB);
    const GLcharARB *arb_source[2] = {fragment_head, fragment_body};
    glShaderSourceARB(arb_shader, 2, arb_source, NULL);
    glCompileShaderARB(arb_shader);
    glAttachObjectARB(arb_program, arb_shader);
    GLhandleARB attached[4] = {0};
    GLsizei attached_count = 0;
    glGetAttachedObjectsARB(arb_program, 4, &attached_count, attached);
    GLint compiled = 0;
    glGetObjectParameterivARB(arb_shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled);
    printf("arb objects %d attached %d same %d compiled %d\n", arb_program != arb_shader, (int)attached_count,
           attached[0] == arb_shader, compiled);
    glDeleteObjectARB(arb_shader);
    glDeleteObjectARB(arb_program);
    GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    GLenum waited = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ull);
    printf("fence %d is sync %d waited %d\n", fence != NULL, glIsSync(fence),
           waited == GL_ALREADY_SIGNALED || waited == GL_CONDITION_SATISFIED);
    glDeleteSync(fence);

    GLuint pack;
    glGenBuffers(1, &pack);
    glBindBuffer(GL_PIXEL_PACK_BUFFER_ARB, pack);
    glBufferData(GL_PIXEL_PACK_BUFFER_ARB, 16 + W * H * 4, NULL, GL_STREAM_READ);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, (GLvoid *)16);
    const unsigned char *packed = glMapBuffer(GL_PIXEL_PACK_BUFFER_ARB, GL_READ_ONLY);
    uint32_t pbo_sum = packed ? checksum(packed + 16, W * H * 4) : 0;
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER_ARB);
    glBindBuffer(GL_PIXEL_PACK_BUFFER_ARB, 0);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    printf("pbo readback matches %d\n", pbo_sum == checksum(pixels, sizeof(pixels)));

    glDeleteBuffers(2, buffers);
    glDeleteBuffers(1, &pack);
    glDeleteTextures(1, &texture);
    glDeleteProgram(program);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glDeleteFramebuffersEXT(1, &fbo);
    printf("final error %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(format);
    printf("done\n");
    return 0;
}
