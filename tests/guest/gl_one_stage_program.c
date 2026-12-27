// sdk: 10.6
// Programs made in one go with glCreateShaderProgramv. Expected output is the program built natively for arm64.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <dlfcn.h>
#include <stdio.h>

#define FUNCTION(result, name, ...) result (*name)(__VA_ARGS__) = dlsym(RTLD_DEFAULT, #name)

int main(void)
{
    CGLPixelFormatAttribute wanted[] = {99, 0x3200, kCGLPFAAccelerated, 0};
    CGLPixelFormatObj format = NULL;
    CGLContextObj context = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(wanted, &format, &n);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    FUNCTION(GLuint, glCreateShaderProgramv, GLenum, GLsizei, const GLchar *const *);
    FUNCTION(void, glTransformFeedbackVaryings, GLuint, GLsizei, const GLchar *const *, GLenum);
    FUNCTION(void, glGenProgramPipelines, GLsizei, GLuint *);
    FUNCTION(void, glBindProgramPipeline, GLuint);
    FUNCTION(void, glUseProgramStages, GLuint, GLbitfield, GLuint);
    FUNCTION(void, glGenVertexArrays, GLsizei, GLuint *);
    FUNCTION(void, glBindVertexArray, GLuint);
    FUNCTION(void, glProgramUniform4f, GLuint, GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    printf("found %d %d\n", glCreateShaderProgramv != NULL, glTransformFeedbackVaryings != NULL);

    const GLchar *vertex[] = {"#version 410 core\nout gl_PerVertex { vec4 gl_Position; };\n",
                              "void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n"};
    const GLchar *fragment[] = {"#version 410 core\nuniform vec4 tint;\nlayout(location = 0) out vec4 color;\nvoid main() { color = tint; }\n"};
    const GLchar *broken[] = {"#version 410 core\nvoid main() { nothing; }\n"};
    GLuint vs = glCreateShaderProgramv(GL_VERTEX_SHADER, 2, vertex), fs = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, fragment);
    GLint linked = 0, shaders = -1, separable = 0;
    glGetProgramiv(vs, GL_LINK_STATUS, &linked);
    glGetProgramiv(vs, GL_ATTACHED_SHADERS, &shaders);
    glGetProgramiv(vs, 0x8258, &separable);
    printf("vertex %d linked %d shaders %d separable %d\n", vs != 0, linked, shaders, separable);
    glGetProgramiv(fs, GL_LINK_STATUS, &linked);
    printf("fragment %d linked %d\n", fs != 0, linked);
    GLuint bad = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, broken);
    glGetProgramiv(bad, GL_LINK_STATUS, &linked);
    printf("broken %d linked %d\n", bad != 0, linked);
    printf("no such stage %u error %x\n", glCreateShaderProgramv(0x1234, 1, fragment), glGetError());

    GLuint texture, target, pipeline, array;
    unsigned char pixel[4] = {0};
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &target);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 8, 8);
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenProgramPipelines(1, &pipeline);
    glBindProgramPipeline(pipeline);
    glUseProgramStages(pipeline, 1, vs);
    glUseProgramStages(pipeline, 2, fs);
    glProgramUniform4f(fs, glGetUniformLocation(fs, "tint"), 1.0f, 0.0f, 0.4f, 1.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("pixel %d %d %d %d error %x\n", pixel[0], pixel[1], pixel[2], pixel[3], glGetError());
    return 0;
}
