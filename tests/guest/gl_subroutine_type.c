// sdk: 10.6
// Shaders that declare a subroutine type without using it, as the eON games do. Expected output is the program built natively for arm64.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#define FUNCTION(result, name, ...) result (*name)(__VA_ARGS__) = dlsym(RTLD_DEFAULT, #name)
#define HEADER "#version 410\n#extension GL_ARB_explicit_attrib_location : require\n#ifdef GL_ARB_separate_shader_objects\n" \
               "#extension GL_ARB_separate_shader_objects : enable\n#endif\nsubroutine void SubroutineType();\n"            \
               "vec4 InstrHelper;\nlayout(std140) uniform;\n"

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
    FUNCTION(void, glGenProgramPipelines, GLsizei, GLuint *);
    FUNCTION(void, glBindProgramPipeline, GLuint);
    FUNCTION(void, glUseProgramStages, GLuint, GLbitfield, GLuint);
    FUNCTION(void, glGenVertexArrays, GLsizei, GLuint *);
    FUNCTION(void, glBindVertexArray, GLuint);
    FUNCTION(GLuint, glGetUniformBlockIndex, GLuint, const GLchar *);
    FUNCTION(void, glUniformBlockBinding, GLuint, GLuint, GLuint);
    FUNCTION(void, glBindBufferBase, GLenum, GLuint, GLuint);

    const GLchar *vertex[] = {HEADER "out gl_PerVertex { vec4 gl_Position; };\n"
                                     "layout(location = 3) centroid out vec4 VtxGeoOutput3;\n"
                                     "vec4 Temp[2];\n"
                                     "void main() {\n"
                                     "  Temp[0] = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
                                     "  VtxGeoOutput3 = Temp[0]; gl_Position = Temp[0];\n}\n"};
    const GLchar *fragment[] = {HEADER "uniform cbuffer_0 { // $Globals\n vec4 Const0[3];\n};\n"
                                       "layout(location = 3) centroid in vec4 VtxGeoOutput3;\n"
                                       "layout(location = 0) out vec4 PixOutput0;\n"
                                       "#define Output0 PixOutput0\n"
                                       "void main() {\n"
                                       "  Output0 = Const0[2] * uintBitsToFloat(1056964608u);\n"
                                       "  if (VtxGeoOutput3.x < 0.0) Output0.x = 1.0;\n}\n"};
    GLuint programs[2] = {glCreateShaderProgramv(GL_VERTEX_SHADER, 1, vertex), glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, fragment)};
    for (int k = 0; k < 2; ++k) {
        GLint linked = 0;
        glGetProgramiv(programs[k], GL_LINK_STATUS, &linked);
        printf("program %d linked %d\n", k, linked);
    }
    GLuint texture, target, pipeline, array, buffer;
    unsigned char pixel[8 * 8 * 4];
    memset(pixel, 0, sizeof(pixel));
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &target);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 8, 8);
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    float block[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0.4f, 0.8f, 1.2f, 2.0f};
    glGenBuffers(1, &buffer);
    glBindBuffer(0x8A11, buffer);
    glBufferData(0x8A11, sizeof(block), block, GL_STATIC_DRAW);
    glBindBufferBase(0x8A11, 5, buffer);
    glUniformBlockBinding(programs[1], glGetUniformBlockIndex(programs[1], "cbuffer_0"), 5);
    glGenProgramPipelines(1, &pipeline);
    glBindProgramPipeline(pipeline);
    glUseProgramStages(pipeline, 1, programs[0]);
    glUseProgramStages(pipeline, 2, programs[1]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("left %d %d %d %d\n", pixel[0], pixel[1], pixel[2], pixel[3]);
    printf("right %d %d %d %d\n", pixel[28], pixel[29], pixel[30], pixel[31]);
    printf("error %x\n", glGetError());
    return 0;
}
