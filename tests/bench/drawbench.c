/* What OpenGL calls cost the processor when a game has many uniforms, shader pairs, display lists or vertices.
   Cases with a size in their name do the same work at two sizes: the cost of a call should not grow with it. */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { UNIFORMS = 120, SAMPLERS = 8, FAR = 400000, SCATTERED = 3000 };

static void report(const char *name, clock_t start, unsigned calls)
{
    printf("%s: %.1f ns/call\n", name, (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls);
}

static GLuint glsl(int uniforms)
{
    static char text[2][32768];
    char *at = text[1];
    const char *v = "void main() { gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex; gl_TexCoord[0] = gl_Vertex; }";
    for (int k = 0; k < uniforms; ++k) at += sprintf(at, "uniform vec4 value_number_%d;\n", k);
    for (int k = 0; k < SAMPLERS; ++k) at += sprintf(at, "uniform sampler2D picture_%d;\n", k);
    at += sprintf(at, "void main() { vec4 c = vec4(0.0);\n");
    for (int k = 0; k < uniforms; ++k) at += sprintf(at, "c += value_number_%d;\n", k);
    for (int k = 0; k < SAMPLERS; ++k) at += sprintf(at, "c += texture2D(picture_%d, gl_TexCoord[0].xy);\n", k);
    sprintf(at, "gl_FragColor = c; }\n");
    const char *f = text[1];
    GLuint p = glCreateProgram(), s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    glShaderSource(s[0], 1, &v, NULL);
    glShaderSource(s[1], 1, &f, NULL);
    for (int k = 0; k < 2; ++k) {
        glCompileShader(s[k]);
        glAttachShader(p, s[k]);
    }
    glLinkProgram(p);
    glUseProgram(p);
    for (int k = 0; k < SAMPLERS; ++k) {
        char name[32];
        sprintf(name, "picture_%d", k);
        glUniform1i(glGetUniformLocation(p, name), k);
    }
    return p;
}

static void same_state(const char *name, unsigned n)
{
    for (int k = 0; k < 200; ++k) glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();
    clock_t t = clock();
    for (unsigned k = 0; k < n; ++k) {
        glDrawArrays(GL_TRIANGLES, 0, 3);
        if (k % 4000 == 3999) glFlush();
    }
    glFinish();
    report(name, t, n);
}

static void list_names(const char *name, unsigned n)
{
    clock_t t = clock();
    for (unsigned k = 0; k < n; ++k) glGenLists(1);
    report(name, t, n);
    glDeleteLists(1, (GLsizei)n);
}

static void pairs(const char *name, int side, unsigned n)
{
    static GLuint programs[2][64];
    glGenProgramsARB(64, programs[0]);
    glGenProgramsARB(64, programs[1]);
    for (int k = 0; k < side; ++k) {
        char text[256];
        sprintf(text, "!!ARBvp1.0\nMOV result.position, vertex.position;\nMOV result.color, {%d, 0, 0, 1};\nEND", k);
        glBindProgramARB(GL_VERTEX_PROGRAM_ARB, programs[0][k]);
        glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
        sprintf(text, "!!ARBfp1.0\nADD result.color, fragment.color, {0, %d, 0, 0};\nEND", k);
        glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][k]);
        glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
    }
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    clock_t t = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        unsigned draws = pass ? n : (unsigned)(side * side);
        if (pass) glFinish();
        t = clock();
        for (unsigned k = 0; k < draws; ++k) {
            glBindProgramARB(GL_VERTEX_PROGRAM_ARB, programs[0][k % (unsigned)side]);
            glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][k / (unsigned)side % (unsigned)side]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            if (k % 4000 == 3999) glFlush();
        }
    }
    glFinish();
    report(name, t, n);
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    glDeleteProgramsARB(64, programs[0]);
    glDeleteProgramsARB(64, programs[1]);
}

static void orphans(const char *name, GLuint buffer, unsigned n)
{
    static GLfloat data[4096];
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    glFinish();
    clock_t t = clock();
    for (unsigned k = 0; k < n; ++k) {
        glBufferData(GL_ARRAY_BUFFER, sizeof(data), data, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glFinish();
    report(name, t, n);
}

static void scattered(const char *name, const GLfloat *vertices, const GLubyte *colors, GLuint reach, int count, unsigned n)
{
    static GLuint index[SCATTERED];
    for (int k = 0; k < count; ++k) index[k] = (GLuint)k % 3 == 2 ? reach - 1 - (GLuint)k / 6 : (GLuint)k / 2;
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexPointer(2, GL_FLOAT, 0, vertices);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors);
    glEnableClientState(GL_COLOR_ARRAY);
    glFinish();
    clock_t t = clock();
    for (unsigned k = 0; k < n; ++k) {
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, index);
        if (k % 32 == 31) glFlush();
    }
    glFinish();
    report(name, t, n);
    glDisableClientState(GL_COLOR_ARRAY);
}

int main(int argc, char **argv)
{
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, 0};
    CGLPixelFormatObj format;
    CGLContextObj ctx;
    GLint screens;
    GLuint fbo, color, buffer[2], textures[SAMPLERS];
    GLfloat triangle[4096] = {0, 0, 1, 0, 0, 1};
    if (CGLChoosePixelFormat(attributes, &format, &screens) || CGLCreateContext(format, NULL, &ctx)) return 1;
    CGLSetCurrentContext(ctx);
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 4, 4);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, 4, 4);
    glGenTextures(SAMPLERS, textures);
    for (int k = 0; k < SAMPLERS; ++k) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)k);
        glBindTexture(GL_TEXTURE_2D, textures[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, triangle);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    }
    glGenBuffers(2, buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(triangle), triangle, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    glEnableClientState(GL_VERTEX_ARRAY);

    same_state("draw, fixed function", 200000 * scale);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    same_state("draw, fixed function with a light", 200000 * scale);
    glDisable(GL_LIGHTING);
    glsl(4);
    same_state("draw, 4 uniforms", 200000 * scale);
    GLuint p = glsl(UNIFORMS);
    same_state("draw, 120 uniforms", 200000 * scale);

    int found = 0;
    clock_t t = clock();
    for (unsigned k = 0; k < 200000 * scale; ++k) {
        static char names[UNIFORMS][24];
        if (!names[k % UNIFORMS][0]) sprintf(names[k % UNIFORMS], "value_number_%u", k % UNIFORMS);
        found += glGetUniformLocation(p, names[k % UNIFORMS]) >= 0;
    }
    report("glGetUniformLocation, 120 uniforms", t, 200000 * scale);
    glUseProgram(0);

    list_names("glGenLists(1), 5000 lists", 5000);
    list_names("glGenLists(1), 40000 lists", 40000);
    pairs("draw, 16 pairs of ARB programs", 4, 100000 * scale);
    pairs("draw, 1600 pairs of ARB programs", 40, 100000 * scale);
    orphans("glBufferData and draw, 500 in use", buffer[1], 500);
    orphans("glBufferData and draw, 8000 in use", buffer[1], 8000);

    GLfloat *vertices = calloc(FAR, 8);
    GLubyte *colors = calloc(FAR, 4);
    scattered("glDrawElements, 6 indices within 1000", vertices, colors, 1000, 6, 1000 * scale);
    scattered("glDrawElements, 6 indices within 400000", vertices, colors, FAR, 6, 1000 * scale);
    scattered("glDrawElements, 3000 indices within 3000", vertices, colors, 3000, SCATTERED, 1000 * scale);
    scattered("glDrawElements, 3000 indices within 400000", vertices, colors, FAR, SCATTERED, 1000 * scale);
    GLenum error = glGetError();
    printf("lookups found: %s, GL error %x\n", found == (int)(200000 * scale) ? "all" : "not all", error);
    return 0;
}
