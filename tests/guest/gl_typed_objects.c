// sdk: 10.6
// Buffers, queries, shaders, framebuffers and fences through each of the names their calls have had.
#include "gl_offscreen.h"

enum { SIZE = 16 };

static void done(const char *name)
{
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("  %s\n", name);
}

static void pixel(int x, int y)
{
    GLubyte p[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
}

static void buffers(void)
{
    GLuint b[2];
    GLint v = -1;
    GLubyte bytes[8] = {0};
    void *p;
    glGenBuffersARB(2, b), printf("%d", b[0] && b[1] && b[0] != b[1]), done("glGenBuffersARB");
    printf("%d", glIsBufferARB(b[0])), done("glIsBufferARB of a new name");
    glBindBufferARB(GL_ARRAY_BUFFER, b[0]), printf("%d %d", glIsBufferARB(b[0]), glIsBuffer(b[1])), done("glBindBufferARB");
    glBufferDataARB(GL_ARRAY_BUFFER, 8, "abcdefg", GL_STATIC_DRAW), done("glBufferDataARB");
    glBufferSubDataARB(GL_ARRAY_BUFFER, 2, 3, "XYZ"), done("glBufferSubDataARB");
    glGetBufferSubDataARB(GL_ARRAY_BUFFER, 1, 6, bytes), printf("%.6s", bytes), done("glGetBufferSubDataARB");
    glGetBufferParameterivARB(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &v), printf("%d", v), done("glGetBufferParameterivARB");
    p = glMapBufferARB(GL_ARRAY_BUFFER, GL_READ_WRITE), printf("%.7s", (char *)p), memcpy(p, "map", 3), done("glMapBufferARB");
    void *q = NULL;
    glGetBufferPointervARB(GL_ARRAY_BUFFER, GL_BUFFER_MAP_POINTER, &q), printf("%d", p == q), done("glGetBufferPointervARB");
    glGetBufferParameterivARB(GL_ARRAY_BUFFER, GL_BUFFER_MAPPED, &v), printf("%d", v), done("mapped");
    printf("%d", glUnmapBufferARB(GL_ARRAY_BUFFER)), done("glUnmapBufferARB");
    glGetBufferPointervARB(GL_ARRAY_BUFFER, GL_BUFFER_MAP_POINTER, &q), printf("%d", q == NULL), done("no pointer");
    glGetBufferSubData(GL_ARRAY_BUFFER, 0, 7, bytes), printf("%.7s", bytes), done("what was written");
    glBufferParameteriAPPLE(GL_ARRAY_BUFFER, GL_BUFFER_FLUSHING_UNMAP_APPLE, GL_FALSE), done("glBufferParameteriAPPLE");
    p = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY), memcpy(p, "FLUSH", 5);
    glFlushMappedBufferRangeAPPLE(GL_ARRAY_BUFFER, 0, 5), done("glFlushMappedBufferRangeAPPLE");
    glUnmapBuffer(GL_ARRAY_BUFFER);
    glGetBufferSubData(GL_ARRAY_BUFFER, 0, 7, bytes), printf("%.7s", bytes), done("what was flushed");
    GLenum kept = glObjectPurgeableAPPLE(GL_BUFFER_OBJECT_APPLE, b[0], GL_VOLATILE_APPLE);
    printf("%d", kept == GL_VOLATILE_APPLE || kept == GL_RELEASED_APPLE), done("glObjectPurgeableAPPLE");
    glGetObjectParameterivAPPLE(GL_BUFFER_OBJECT_APPLE, b[0], GL_PURGEABLE_APPLE, &v), printf("%d", v), done("glGetObjectParameterivAPPLE");
    printf("%x", glObjectUnpurgeableAPPLE(GL_BUFFER_OBJECT_APPLE, b[0], GL_RETAINED_APPLE)), done("glObjectUnpurgeableAPPLE");
    glDeleteBuffersARB(2, b), printf("%d", glIsBuffer(b[0])), done("glDeleteBuffersARB");
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &v), printf("%d", v), done("unbound");
}

static void queries(void)
{
    GLuint q[2], u = 0;
    GLint v = -1;
    glGenQueriesARB(2, q), printf("%d", q[0] && q[1]), done("glGenQueriesARB");
    printf("%d", glIsQueryARB(q[0])), done("glIsQueryARB of a new name");
    glBeginQueryARB(GL_SAMPLES_PASSED, q[0]);
    glGetQueryivARB(GL_SAMPLES_PASSED, GL_CURRENT_QUERY, &v), printf("%d", v == (GLint)q[0]), done("glGetQueryivARB");
    glRectf(-1, -1, 0, 0);
    glEndQueryARB(GL_SAMPLES_PASSED), printf("%d %d", glIsQueryARB(q[0]), glIsQuery(q[1])), done("glEndQueryARB");
    glGetQueryiv(GL_SAMPLES_PASSED, GL_CURRENT_QUERY, &v), printf("%d", v), done("glGetQueryiv");
    glGetQueryObjectivARB(q[0], GL_QUERY_RESULT, &v), printf("%d", v), done("glGetQueryObjectivARB");
    glGetQueryObjectuivARB(q[0], GL_QUERY_RESULT_AVAILABLE, &u), printf("%u", u), done("glGetQueryObjectuivARB");
    glGetQueryObjectiv(q[0], GL_QUERY_RESULT, &v), printf("%d", v), done("glGetQueryObjectiv");
    glBeginQuery(GL_SAMPLES_PASSED, q[1]), glEndQuery(GL_SAMPLES_PASSED);
    glClear(GL_COLOR_BUFFER_BIT);
    glBeginConditionalRenderNV(q[1], GL_QUERY_WAIT_NV), glRectf(-1, -1, 1, 1), glEndConditionalRenderNV(), pixel(8, 8), done("glBeginConditionalRenderNV, nothing passed");
    glBeginConditionalRenderNV(q[0], GL_QUERY_WAIT_NV), glRectf(-1, -1, 1, 1), glEndConditionalRenderNV(), pixel(8, 8), done("glEndConditionalRenderNV, something passed");
    glDeleteQueriesARB(1, q), printf("%d", glIsQuery(q[0])), done("glDeleteQueriesARB");
    glDeleteQueries(1, q + 1), printf("%d", glIsQuery(q[1])), done("glDeleteQueries");
}

static void shaders(void)
{
    const char *vertex = "#version 120\nattribute vec4 place; attribute vec2 more; varying vec2 v; void main() { gl_Position = place; v = more; }",
               *fragment = "#version 120\nvarying vec2 v; uniform float f; void main() { gl_FragColor = vec4(v, f, 1.0); }";
    GLuint p = glCreateProgram(), s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)}, found[4] = {0};
    GLint v = -1, size = 0;
    GLfloat f[4] = {-1};
    GLenum type = 0;
    char text[256] = "";
    GLsizei n = 0;
    glShaderSource(s[0], 1, &vertex, NULL), glShaderSource(s[1], 1, &fragment, NULL);
    glCompileShader(s[0]), glCompileShader(s[1]);
    glAttachShader(p, s[0]), glAttachShader(p, s[1]);
    glBindAttribLocation(p, 3, "more");
    glLinkProgram(p);
    printf("%d %d %d %d", glIsShader(s[0]), glIsShader(p), glIsProgram(p), glIsProgram(s[1])), done("glIsShader, glIsProgram");
    glGetAttachedShaders(p, 4, &n, found), printf("%d %d", n, found[0] + found[1] == s[0] + s[1]), done("glGetAttachedShaders");
    printf("%d %d", glGetAttribLocationARB((GLhandleARB)p, "more"), glGetAttribLocationARB((GLhandleARB)p, "none")), done("glGetAttribLocationARB");
    for (GLuint k = 0; k < 2; ++k) {
        glGetActiveAttribARB((GLhandleARB)p, k, sizeof(text), &n, &size, &type, text);
        if (!strcmp(text, "more")) printf("%d %d %x %s", n, size, type, text);
    }
    done("glGetActiveAttribARB");
    glGetShaderSourceARB((GLhandleARB)s[1], sizeof(text), &n, text), printf("%d %d", n, !strcmp(text, fragment)), done("glGetShaderSourceARB");
    glGetInfoLogARB((GLhandleARB)p, sizeof(text), &n, text), printf("%d", n == (GLsizei)strlen(text)), done("glGetInfoLogARB");
    glGetObjectParameterfvARB((GLhandleARB)p, GL_OBJECT_LINK_STATUS_ARB, f), printf("%g", f[0]), done("glGetObjectParameterfvARB");
    glValidateProgram(p), glGetProgramiv(p, GL_VALIDATE_STATUS, &v), printf("%d", v), done("glValidateProgram");
    glValidateProgramARB((GLhandleARB)p), glGetProgramiv(p, GL_VALIDATE_STATUS, &v), printf("%d", v), done("glValidateProgramARB");
    glDetachShader(p, s[0]), glGetAttachedShaders(p, 4, &n, found), printf("%d %d", n, found[0] == s[1]), done("glDetachShader");
    glDetachObjectARB((GLhandleARB)p, (GLhandleARB)s[1]), glGetAttachedShaders(p, 4, &n, found), printf("%d", n), done("glDetachObjectARB");
    glDeleteShader(s[0]), printf("%d", glIsShader(s[0])), done("glDeleteShader");
    glBindFragDataLocationEXT(p, 0, "nothing"), done("glBindFragDataLocationEXT");
    printf("%d", glGetFragDataLocationEXT(p, "nothing")), done("glGetFragDataLocationEXT");
    static const GLfloat place[] = {-1, -1, 1, -1, 1, 1, -1, 1}, more[] = {1, 0, 1, 0, 1, 0, 1, 0};
    GLvoid *at = NULL;
    GLdouble d[4] = {0};
    GLint where = glGetAttribLocation(p, "place");
    glUseProgram(p);
    glUniform1f(glGetUniformLocation(p, "f"), 1);
    glVertexAttribPointer((GLuint)where, 2, GL_FLOAT, GL_FALSE, 0, place), glEnableVertexAttribArray((GLuint)where);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 8, more), glEnableVertexAttribArray(3);
    glGetVertexAttribPointerv(3, GL_VERTEX_ATTRIB_ARRAY_POINTER, &at), printf("%d", at == more), done("glGetVertexAttribPointerv");
    at = NULL, glGetVertexAttribPointervARB(3, GL_VERTEX_ATTRIB_ARRAY_POINTER, &at), printf("%d", at == more), done("glGetVertexAttribPointervARB");
    glGetVertexAttribivARB(3, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &v), printf("%d", v), done("glGetVertexAttribivARB");
    glGetVertexAttribfvARB(3, GL_VERTEX_ATTRIB_ARRAY_SIZE, f), printf("%g", f[0]), done("glGetVertexAttribfvARB");
    glGetVertexAttribdv(3, GL_VERTEX_ATTRIB_ARRAY_ENABLED, d), printf("%g", d[0]), done("glGetVertexAttribdv");
    glVertexAttrib4f(5, 1, 2, 3, 4), glGetVertexAttribdvARB(5, GL_CURRENT_VERTEX_ATTRIB, d), printf("%g %g %g %g", d[0], d[1], d[2], d[3]), done("glGetVertexAttribdvARB");
    glClear(GL_COLOR_BUFFER_BIT), glDrawArrays(GL_TRIANGLE_FAN, 0, 4), pixel(8, 8), done("with two arrays");
    glDisableVertexAttribArray(3), glVertexAttrib2f(3, 0, 1), glDrawArrays(GL_TRIANGLE_FAN, 0, 4), pixel(8, 8), done("glDisableVertexAttribArray");
    glVertexAttribDivisorARB(3, 1), glGetVertexAttribiv(3, GL_VERTEX_ATTRIB_ARRAY_DIVISOR_ARB, &v), printf("%d", v), done("glVertexAttribDivisorARB");
    static const GLfloat shades[] = {1, 0, 0, 1};
    static const GLubyte order[] = {0, 1, 2, 3};
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 0, shades), glEnableVertexAttribArray(3);
    glDrawArraysInstancedARB(GL_TRIANGLE_FAN, 0, 4, 2), pixel(8, 8), done("glDrawArraysInstancedARB");
    glDrawElementsInstancedARB(GL_TRIANGLE_FAN, 4, GL_UNSIGNED_BYTE, order, 1), pixel(8, 8), done("glDrawElementsInstancedARB");
    glVertexAttribDivisorARB(3, 0);
    glDisableVertexAttribArrayARB(3), glGetVertexAttribiv(3, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &v), printf("%d", v), done("glDisableVertexAttribArrayARB");
    glDisableVertexAttribArray((GLuint)where);
    glUseProgram(0);
    static const char arb[] = "!!ARBvp1.0\nMOV result.position, vertex.position;\nEND\n";
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 7);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, strlen(arb), arb);
    memset(text, 0, sizeof(text));
    glGetProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_STRING_ARB, text), printf("%d", !strcmp(text, arb)), done("glGetProgramStringARB");
    glProgramParameteriEXT(p, GL_GEOMETRY_VERTICES_OUT_EXT, 3), done("glProgramParameteriEXT");
}

static void framebuffers(void)
{
    GLuint f[2], r[2], t[3];
    GLint v = -1;
    glGenFramebuffers(2, f), glGenRenderbuffers(2, r), glGenTextures(3, t);
    printf("%d %d", glIsFramebuffer(f[0]), glIsRenderbuffer(r[0])), done("glIsFramebuffer, glIsRenderbuffer of new names");
    glBindFramebuffer(GL_FRAMEBUFFER, f[0]), glBindRenderbuffer(GL_RENDERBUFFER, r[0]);
    printf("%d %d %d", glIsFramebufferEXT(f[0]), glIsRenderbufferEXT(r[0]), glIsRenderbuffer(r[1])), done("glIsFramebufferEXT, glIsRenderbufferEXT");
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 16, 8);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &v), printf("%d", v), done("glGetRenderbufferParameteriv");
    glGetRenderbufferParameterivEXT(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &v), printf("%d", v), done("glGetRenderbufferParameterivEXT");
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_ALPHA_SIZE, &v), printf("%d", v), done("alpha bits");
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r[0]);
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &v), printf("%x", v), done("glGetFramebufferAttachmentParameteriv");
    glBindRenderbuffer(GL_RENDERBUFFER, r[1]);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, 16, 16), glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &v), printf("%d", v), done("glRenderbufferStorageMultisample");

    glBindTexture(GL_TEXTURE_1D, t[0]), glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTexture1D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_1D, t[0], 0), printf("%x", glCheckFramebufferStatus(GL_FRAMEBUFFER));
    glClearColor(0, 1, 0, 1), glClear(GL_COLOR_BUFFER_BIT), printf(" "), pixel(3, 0), done("glFramebufferTexture1D");
    glFramebufferTexture1DEXT(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_1D, 0, 0), printf("%x", glCheckFramebufferStatus(GL_FRAMEBUFFER)), done("glFramebufferTexture1DEXT");
    glBindTexture(GL_TEXTURE_3D, t[1]), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA, 4, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTexture3D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_3D, t[1], 0, 2), glClearColor(1, 0, 0, 1), glClear(GL_COLOR_BUFFER_BIT), pixel(1, 1), done("glFramebufferTexture3D");
    glFramebufferTexture3DEXT(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_3D, t[1], 0, 1), glClearColor(0, 0, 1, 1), glClear(GL_COLOR_BUFFER_BIT), pixel(1, 1), done("glFramebufferTexture3DEXT");
    GLubyte all[4 * 4 * 4 * 4];
    glGetTexImage(GL_TEXTURE_3D, 0, GL_RGBA, GL_UNSIGNED_BYTE, all);
    printf("%d %d", all[4 * 16 * 1 + 2], all[4 * 16 * 2]), done("the slices");
    glBindTexture(GL_TEXTURE_2D_ARRAY_EXT, t[2]), glTexParameteri(GL_TEXTURE_2D_ARRAY_EXT, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage3D(GL_TEXTURE_2D_ARRAY_EXT, 0, GL_RGBA, 4, 4, 3, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t[2], 0, 1), glClearColor(1, 1, 0, 1), glClear(GL_COLOR_BUFFER_BIT), pixel(1, 1), done("glFramebufferTextureLayer");

    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r[0]);
    glClearColor(1, 0, 1, 1), glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0), glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT);
    GLint offscreen = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &offscreen);
    glBlitFramebuffer(0, 0, 16, 8, 0, 0, 8, 8, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    done("glBlitFramebuffer");
    glDeleteFramebuffers(2, f), printf("%d", glIsFramebuffer(f[0])), done("glDeleteFramebuffers");
    glDeleteRenderbuffers(1, r), printf("%d", glIsRenderbuffer(r[0])), done("glDeleteRenderbuffers");
    glDeleteRenderbuffersEXT(1, r + 1), printf("%d", glIsRenderbuffer(r[1])), done("glDeleteRenderbuffersEXT");
    glDeleteTextures(3, t);
}

static void fences(void)
{
    GLuint f[2];
    glGenFencesAPPLE(2, f), printf("%d", f[0] != f[1]), done("glGenFencesAPPLE");
    glSetFenceAPPLE(f[0]), printf("%d", glIsFenceAPPLE(f[0])), done("glSetFenceAPPLE, glIsFenceAPPLE");
    glFinishFenceAPPLE(f[0]), printf("%d", glTestFenceAPPLE(f[0])), done("glFinishFenceAPPLE, glTestFenceAPPLE");
    glDeleteFencesAPPLE(2, f), printf("%d", glIsFenceAPPLE(f[0])), done("glDeleteFencesAPPLE");
    GLuint t;
    glGenTextures(1, &t), glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFinishObjectAPPLE(GL_TEXTURE, (GLint)t), printf("%d", glTestObjectAPPLE(GL_TEXTURE, t)), done("glFinishObjectAPPLE, glTestObjectAPPLE");
    static GLfloat place[] = {-1, -1, 1, -1, 1, 1, -1, 1};
    glVertexArrayRangeAPPLE(sizeof(place), place), done("glVertexArrayRangeAPPLE");
    glVertexArrayParameteriAPPLE(GL_VERTEX_ARRAY_STORAGE_HINT_APPLE, GL_STORAGE_SHARED_APPLE), done("glVertexArrayParameteriAPPLE");
    glEnableClientState(GL_VERTEX_ARRAY_RANGE_APPLE), glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, place);
    place[0] = place[6] = 0;
    glFlushVertexArrayRangeAPPLE(sizeof(place), place), glClear(GL_COLOR_BUFFER_BIT), glDrawArrays(GL_QUADS, 0, 4), pixel(4, 8), printf(" "), pixel(12, 8), done("glFlushVertexArrayRangeAPPLE");
    glDisableClientState(GL_VERTEX_ARRAY_RANGE_APPLE), glDisableClientState(GL_VERTEX_ARRAY);
    glSwapAPPLE(), done("glSwapAPPLE");
    glProvokingVertexEXT(GL_FIRST_VERTEX_CONVENTION_EXT);
    glShadeModel(GL_FLAT);
    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0), glVertex2f(-1, -1), glColor3f(0, 1, 0), glVertex2f(1, -1), glColor3f(0, 0, 1), glVertex2f(0, 1);
    glEnd();
    pixel(8, 6), done("glProvokingVertexEXT, the first");
    glProvokingVertexEXT(GL_LAST_VERTEX_CONVENTION_EXT);
    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0), glVertex2f(-1, -1), glColor3f(0, 1, 0), glVertex2f(1, -1), glColor3f(0, 0, 1), glVertex2f(0, 1);
    glEnd();
    pixel(8, 6), done("glProvokingVertexEXT, the last");
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    glColor3f(1, 1, 1);
    buffers();
    queries();
    shaders();
    glColor3f(1, 1, 1);
    fences();
    framebuffers();
    offscreen_close();
    return 0;
}
