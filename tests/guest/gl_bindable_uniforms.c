// sdk: 10.6
// GL_EXT_bindable_uniform: uniforms whose values are in a buffer object.
// Not compared, because Apple's is wrong there: glUniform on a uniform without a buffer (it ends the process), on later members of a
// structure or elements of an array (they go to the wrong place), what glMapBuffer wrote (it is not seen) and
// a uniform that gets another buffer after it was drawn (it reads zeros).
#include "gl_offscreen.h"

#define ON "#extension GL_EXT_bindable_uniform : enable\n"

static GLuint buffers[4];

static void error(const char *label) { printf("%s: error %x\n", label, glGetError()); }

static int integer(GLenum name)
{
    GLint v = -99;
    glGetIntegerv(name, &v);
    return v;
}

static GLuint made(const char *label, const char *vertex, const char *fragment)
{
    const char *texts[2] = {vertex, fragment};
    GLuint p = glCreateProgram();
    GLint ok;
    for (int k = 0; k < 2; ++k) {
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &texts[k], NULL);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) printf("%s: stage %d does not compile\n", label, k);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    printf("%s: linked %d\n", label, ok);
    glUseProgram(ok ? p : 0);
    return p;
}

static void draw(const char *label)
{
    unsigned char p[4];
    glClear(GL_COLOR_BUFFER_BIT);
    glRectf(-1, -1, 1, 1);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s: %d %d %d %d error %x\n", label, p[0], p[1], p[2], p[3], glGetError());
}

static void place(GLuint p, const char *name)
{
    GLint at = glGetUniformLocation(p, name), size = glGetUniformBufferSizeEXT(p, at);
    GLenum first = glGetError();
    long offset = (long)glGetUniformOffsetEXT(p, at);
    printf("  %s %s size %d error %x offset %ld error %x\n", name, at < 0 ? "missing" : "found", size, first, offset, glGetError());
}

static void bind(GLuint p, const char *name, GLuint buffer)
{
    glUniformBufferEXT(p, glGetUniformLocation(p, name), buffer);
    printf("  buffer for %s: error %x\n", name, glGetError());
}

static void fill(int which, int floats)
{
    GLfloat v[64];
    for (int k = 0; k < 64; ++k) v[k] = (k + 1) / 64.0f;
    glBindBuffer(GL_UNIFORM_BUFFER_EXT, buffers[which]);
    glBufferData(GL_UNIFORM_BUFFER_EXT, floats * 4, v, GL_STATIC_DRAW);
}

int main(void)
{
    static const char plain[] = "void main() { gl_Position = gl_Vertex; }", color[] = "void main() { gl_FragColor = gl_Color; }";
    GLfloat v[8];
    GLint at, count;
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    printf("at least eight %d %d of %d, bound %d error %x\n", integer(GL_MAX_VERTEX_BINDABLE_UNIFORMS_EXT) >= 8,
           integer(GL_MAX_FRAGMENT_BINDABLE_UNIFORMS_EXT) >= 8, integer(GL_MAX_BINDABLE_UNIFORM_SIZE_EXT), integer(GL_UNIFORM_BUFFER_BINDING_EXT),
           glGetError());
    glGenBuffers(4, buffers);
    for (int k = 0; k < 4; ++k) fill(k, 64);
    printf("bound %d\n", integer(GL_UNIFORM_BUFFER_BINDING_EXT) == (int)buffers[3]);

    GLuint p = made("a vector", plain, ON "bindable uniform vec4 tint; uniform vec4 more;\nvoid main() { gl_FragColor = tint + more; }");
    glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &count);
    printf("  uniforms %d\n", count);
    place(p, "tint");
    place(p, "more");
    place(p, "none");
    draw("without a buffer");
    bind(p, "tint", buffers[0]);
    draw("with a buffer");
    glBindBuffer(GL_UNIFORM_BUFFER_EXT, buffers[0]);
    glBufferSubData(GL_UNIFORM_BUFFER_EXT, 0, 16, (const GLfloat[]){0, 1, 0, 1});
    draw("another colour");
    at = glGetUniformLocation(p, "tint");
    glUniform4f(at, 0.5, 0.25, 0.75, 1);
    error("glUniform");
    draw("set");
    glGetBufferSubData(GL_UNIFORM_BUFFER_EXT, 0, 16, v);
    printf("in the buffer %g %g %g %g", v[0], v[1], v[2], v[3]);
    glGetUniformfv(p, at, v);
    printf(" and out %g %g %g %g error %x\n", v[0], v[1], v[2], v[3], glGetError());
    glUniform4f(glGetUniformLocation(p, "more"), 0.25, 0, 0, 0);
    draw("both");
    bind(p, "tint", buffers[1]);
    bind(p, "more", buffers[0]);
    bind(p, "tint", 999);
    glUniformBufferEXT(p, 77, buffers[0]);
    error("location 77");
    glUniformBufferEXT(999, at, buffers[0]);
    error("program 999");
    fill(1, 2);
    draw("too small");
    glUniform4f(at, 1, 1, 1, 1);
    error("glUniform in too small");
    bind(p, "tint", 0);
    draw("no buffer");
    bind(p, "tint", buffers[0]);
    draw("again");
    glLinkProgram(p);
    draw("linked again");

    fill(0, 64);
    fill(1, 64);
    p = made("in the vertex shader", ON "bindable uniform vec4 tint; void main() { gl_Position = gl_Vertex; gl_FrontColor = tint; }", color);
    bind(p, "tint", buffers[0]);
    draw("vertex");
    p = made("an array", ON "bindable uniform vec2 t[3]; void main() { gl_Position = gl_Vertex; gl_FrontColor = vec4(t[1], t[2].y, 1.0); }", color);
    place(p, "t");
    place(p, "t[1]");
    place(p, "t[2]");
    bind(p, "t", buffers[1]);
    draw("array");
    glUniform2fv(glGetUniformLocation(p, "t"), 3, (const GLfloat[]){1, 1, 0.25, 0.5, 0.75, 1});
    error("whole array");
    draw("array set");
    p = made("in both, one idle", ON "bindable uniform vec4 t, idle; void main() { gl_Position = gl_Vertex; gl_FrontColor = t; }",
             ON "bindable uniform vec4 t; void main() { gl_FragColor = t * 0.5 + gl_Color * 0.5; }");
    place(p, "t");
    place(p, "idle");
    bind(p, "t", buffers[2]);
    draw("both");

    p = made("structures", plain,
             ON "struct S { float a; vec3 b; mat3 m; vec2 c[2]; };\nbindable uniform S s; bindable uniform S r[2]; bindable uniform mat4 m;\n"
                "bindable uniform float f[5]; bindable uniform mat2 q; bindable uniform int i;\n"
                "void main() { gl_FragColor = vec4(s.a + s.b.y, s.m[1][2], s.c[1].x + r[1].b.z * 0.25, m[3][1] + f[4] + q[1][1] + float(i)); }");
    static const char *const names[] = {"s", "s.a", "s.b", "s.m", "s.c", "s.c[1]", "r", "r[0]", "r[1]", "r[1].b", "m", "f", "f[1]", "q", "i"};
    for (int k = 0; k < 15; ++k) place(p, names[k]);
    p = made("structures", plain,
             ON "struct S { float a; vec3 b; mat3 m; vec2 c[2]; };\nbindable uniform S s; bindable uniform S r[2]; bindable uniform mat4 m;\n"
                "void main() { gl_FragColor = vec4(s.a + s.b.y, s.m[1][2], s.c[1].x + r[1].b.z * 0.25, m[3][1]); }");
    bind(p, "s", buffers[0]);
    bind(p, "r", buffers[1]);
    draw("one is missing");
    bind(p, "m", buffers[1]);
    draw("one buffer twice");
    bind(p, "m", buffers[2]);
    draw("all of them");
    glBindBuffer(GL_UNIFORM_BUFFER_EXT, buffers[1]);
    glBufferData(GL_UNIFORM_BUFFER_EXT, 256, NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER_EXT, 0, 256, (const GLfloat[64]){[38] = 0.5});
    draw("other data");
    glDeleteBuffers(1, &buffers[2]);
    draw("deleted");
    made("without the extension", plain, "bindable uniform vec4 t; void main() { gl_FragColor = t; }");
    made("too large", plain, ON "bindable uniform vec4 t[5000]; void main() { gl_FragColor = t[4999]; }");
    offscreen_close();
    return 0;
}
