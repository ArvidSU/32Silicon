// sdk: 10.6
// The indexed viewport and scissor calls set the first viewport. Expected output is the program built natively for arm64.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#define FUNCTION(result, name, ...) result (*name)(__VA_ARGS__) = dlsym(RTLD_DEFAULT, #name)

static unsigned char pixels[16 * 16 * 4];

static void draw(const char *what)
{
    int count = 0, first = -1;
    glClearColor(0, 0, 0, 1);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int k = 0; k < 256; ++k)
        if (pixels[4 * k]) {
            if (first < 0) first = k;
            ++count;
        }
    printf("%s: %d pixels from %d,%d\n", what, count, first % 16, first / 16);
}

int main(void)
{
    CGLPixelFormatAttribute wanted[] = {99, 0x3200, kCGLPFAAccelerated, 0};
    CGLPixelFormatObj format = NULL;
    CGLContextObj context = NULL;
    GLint n = 0, box[4] = {0}, patch = 0;
    GLfloat view[4] = {0};
    GLdouble range[2] = {0};
    CGLChoosePixelFormat(wanted, &format, &n);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    FUNCTION(void, glViewportIndexedf, GLuint, GLfloat, GLfloat, GLfloat, GLfloat);
    FUNCTION(void, glViewportIndexedfv, GLuint, const GLfloat *);
    FUNCTION(void, glViewportArrayv, GLuint, GLsizei, const GLfloat *);
    FUNCTION(void, glScissorIndexed, GLuint, GLint, GLint, GLsizei, GLsizei);
    FUNCTION(void, glScissorIndexedv, GLuint, const GLint *);
    FUNCTION(void, glScissorArrayv, GLuint, GLsizei, const GLint *);
    FUNCTION(void, glDepthRangeIndexed, GLuint, GLdouble, GLdouble);
    FUNCTION(void, glGetFloati_v, GLenum, GLuint, GLfloat *);
    FUNCTION(void, glGetDoublei_v, GLenum, GLuint, GLdouble *);
    FUNCTION(void, glGetIntegeri_v, GLenum, GLuint, GLint *);
    FUNCTION(void, glDisablei, GLenum, GLuint);
    FUNCTION(GLboolean, glIsEnabledi, GLenum, GLuint);
    FUNCTION(void, glGenVertexArrays, GLsizei, GLuint *);
    FUNCTION(void, glBindVertexArray, GLuint);
    FUNCTION(GLuint, glCreateShader, GLenum);
    FUNCTION(void, glShaderSource, GLuint, GLsizei, const GLchar *const *, const GLint *);

    const GLchar *text[2] = {"#version 410 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n",
                             "#version 410 core\nlayout(location = 0) out vec4 color;\nvoid main() { color = vec4(1.0); }\n"};
    GLuint program = glCreateProgram(), texture, target, array;
    for (int k = 0; k < 2; ++k) {
        GLuint shader = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(shader, 1, &text[k], NULL);
        glCompileShader(shader);
        glAttachShader(program, shader);
    }
    glLinkProgram(program);
    glUseProgram(program);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &target);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);

    glViewportIndexedf(0, 2, 3, 8, 9);
    glScissorIndexed(0, 0, 0, 16, 16);
    draw("viewport");
    glScissorIndexed(0, 4, 5, 3, 2);
    draw("scissor");
    glGetFloati_v(GL_VIEWPORT, 0, view);
    glGetIntegeri_v(GL_SCISSOR_BOX, 0, box);
    printf("viewport %g %g %g %g, scissor %d %d %d %d\n", view[0], view[1], view[2], view[3], box[0], box[1], box[2], box[3]);
    glScissorIndexedv(0, (GLint[]){0, 0, 5, 5});
    glViewportIndexedfv(0, (GLfloat[]){1, 1, 14, 14});
    draw("vectors");
    glViewportIndexedf(1, 0, 0, 2, 2);
    glScissorIndexed(1, 0, 0, 1, 1);
    draw("another viewport");
    glViewportArrayv(0, 2, (GLfloat[]){6, 6, 4, 4, 0, 0, 1, 1});
    glScissorArrayv(0, 2, (GLint[]){0, 0, 16, 16, 0, 0, 1, 1});
    draw("arrays");
    glScissorIndexed(0, 0, 0, 8, 8);
    glEnable(GL_SCISSOR_TEST);
    glDisablei(GL_SCISSOR_TEST, 1);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissorIndexed(0, 0, 0, 16, 16);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissorIndexed(0, 0, 0, 8, 8);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    printf("first scissor test %d, outside it %d\n", glIsEnabledi(GL_SCISSOR_TEST, 0), pixels[0]);
    glDepthRangeIndexed(0, 0.25, 0.5);
    glGetDoublei_v(GL_DEPTH_RANGE, 0, range);
    printf("depth range %g %g\n", range[0], range[1]);
    glGetIntegerv(0x8E72, &patch);
    printf("patch vertices %d, error %x\n", patch, glGetError());
    glViewportIndexedf(16, 0, 0, 1, 1);
    printf("no such viewport: error %x\n", glGetError());
    return 0;
}
