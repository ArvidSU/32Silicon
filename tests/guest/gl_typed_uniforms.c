// sdk: 10.6
// Every typed variant of glUniform: set directly and from a display list, and read back as floats, integers and unsigned integers.
#include "gl_offscreen.h"

static const char *const vertex_text =
    "#version 120\n"
    "#extension GL_EXT_gpu_shader4 : require\n"
    "uniform float f1; uniform vec2 f2; uniform vec3 f3; uniform vec4 f4; uniform float fa[3]; uniform vec3 fb[2];\n"
    "uniform int i1; uniform ivec2 i2; uniform ivec3 i3; uniform ivec4 i4; uniform bool b1; uniform bvec4 b4;\n"
    "uniform unsigned int u1; uniform uvec2 u2; uniform uvec3 u3; uniform uvec4 u4;\n"
    "uniform mat2 m2; uniform mat3 m3; uniform mat4 m4; uniform mat2x3 m23; uniform mat3x2 m32;\n"
    "uniform mat2x4 m24; uniform mat4x2 m42; uniform mat3x4 m34; uniform mat4x3 m43;\n"
    "varying float all;\n"
    "void main() {\n"
    "    all = f1 + f2.x + f3.x + f4.x + fa[0] + fa[1] + fa[2] + fb[0].x + fb[1].y + float(i1 + i2.x + i3.x + i4.x);\n"
    "    all += (b1 ? 1.0 : 0.0) + (b4.w ? 1.0 : 0.0) + float(u1 + u2.x + u3.x + u4.x);\n"
    "    all += m2[1][1] + m3[1][1] + m4[1][1] + m23[1][1] + m32[1][1] + m24[1][1] + m42[1][1] + m34[1][1] + m43[1][1];\n"
    "    gl_Position = gl_Vertex;\n"
    "}\n";
static const char *const fragment_text = "#version 120\nvarying float all;\nvoid main() { gl_FragColor = vec4(all); }\n";

static GLuint program;

static int read_back(const char *where, char kind, char *text)
{
    GLint at = glGetUniformLocation(program, where);
    GLfloat f[16] = {0};
    GLint i[16] = {0};
    GLuint u[16] = {0};
    int n = 0, size = where[0] == 'm' ? 0 : where[1] - '0';
    if (where[0] == 'm') size = where[2] ? (where[1] - '0') * (where[2] - '0') : (where[1] - '0') * (where[1] - '0');
    if (where[0] == 'f' && where[1] == 'a') size = 1;
    if (where[0] == 'f' && where[1] == 'b') size = 3;
    if (kind == 'f') glGetUniformfv(program, at, f);
    if (kind == 'i') glGetUniformiv(program, at, i);
    if (kind == 'u') glGetUniformuivEXT(program, at, u);
    text[0] = 0;
    for (int k = 0; k < size; ++k)
        n += kind == 'f' ? sprintf(text + n, " %g", f[k]) : kind == 'i' ? sprintf(text + n, " %d", i[k]) : sprintf(text + n, " %u", u[k]);
    return n;
}

#define TRY(where, kind, clear, name, ...)                                                                             \
    do {                                                                                                               \
        GLint at = glGetUniformLocation(program, where);                                                               \
        char a[256], b[256], c[256], d[256];                                                                           \
        clear;                                                                                                         \
        read_back(where, kind, d);                                                                                     \
        name(at, __VA_ARGS__);                                                                                         \
        read_back(where, kind, a);                                                                                     \
        clear;                                                                                                         \
        glNewList(1, GL_COMPILE);                                                                                      \
        name(at, __VA_ARGS__);                                                                                         \
        glEndList();                                                                                                   \
        read_back(where, kind, b);                                                                                     \
        glCallList(1);                                                                                                 \
        read_back(where, kind, c);                                                                                     \
        printf("%s%s%s%s%s", #name, a, strcmp(b, d) ? " COMPILING SETS IT" : "", strcmp(a, c) ? " FROM A LIST" : "", strcmp(a, c) ? c : ""); \
        GLenum error = glGetError();                                                                                   \
        if (error) printf(" error %x", error);                                                                         \
        printf("\n");                                                                                                  \
    } while (0)

static const GLfloat none[16];
static const GLint nothing[16];
static const GLfloat f[16] = {1.5f, -2.25f, 3, 4.5f, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
static const GLint i[8] = {-1, 20000000, -3, 4, 5, 6, 7, 8};
static const GLuint u[8] = {4000000000u, 2, 3, 4, 5, 6, 7, 8};

int main(void)
{
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, (const GLchar **)&vertex_text, NULL);
    glShaderSource(fs, 1, (const GLchar **)&fragment_text, NULL);
    glCompileShader(vs);
    glCompileShader(fs);
    program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint linked = 0;
    char log[2000] = "";
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) glGetProgramInfoLog(program, sizeof(log), NULL, log);
    printf("linked %d %s\n", linked, log);
    glUseProgram(program);

    TRY("f1", 'f', glUniform1fv(at, 1, none), glUniform1f, 1.5f);
    TRY("f1", 'f', glUniform1fv(at, 1, none), glUniform1fv, 1, f);
    TRY("i1", 'i', glUniform1iv(at, 1, nothing), glUniform1i, -1);
    TRY("i1", 'i', glUniform1iv(at, 1, nothing), glUniform1iv, 1, i);
    TRY("f2", 'f', glUniform2fv(at, 1, none), glUniform2f, 1.5f, -2.25f);
    TRY("f2", 'f', glUniform2fv(at, 1, none), glUniform2fv, 1, f);
    TRY("i2", 'i', glUniform2iv(at, 1, nothing), glUniform2i, -1, 20000000);
    TRY("i2", 'i', glUniform2iv(at, 1, nothing), glUniform2iv, 1, i);
    TRY("f3", 'f', glUniform3fv(at, 1, none), glUniform3f, 1.5f, -2.25f, 3);
    TRY("f3", 'f', glUniform3fv(at, 1, none), glUniform3fv, 1, f);
    TRY("i3", 'i', glUniform3iv(at, 1, nothing), glUniform3i, -1, 20000000, -3);
    TRY("i3", 'i', glUniform3iv(at, 1, nothing), glUniform3iv, 1, i);
    TRY("f4", 'f', glUniform4fv(at, 1, none), glUniform4f, 1.5f, -2.25f, 3, 4.5f);
    TRY("f4", 'f', glUniform4fv(at, 1, none), glUniform4fv, 1, f);
    TRY("i4", 'i', glUniform4iv(at, 1, nothing), glUniform4i, -1, 20000000, -3, 4);
    TRY("i4", 'i', glUniform4iv(at, 1, nothing), glUniform4iv, 1, i);
    TRY("f1", 'f', glUniform1fv(at, 1, none), glUniform1fARB, 1.5f);
    TRY("f1", 'f', glUniform1fv(at, 1, none), glUniform1fvARB, 1, f);
    TRY("i1", 'i', glUniform1iv(at, 1, nothing), glUniform1iARB, -1);
    TRY("i1", 'i', glUniform1iv(at, 1, nothing), glUniform1ivARB, 1, i);
    TRY("f2", 'f', glUniform2fv(at, 1, none), glUniform2fARB, 1.5f, -2.25f);
    TRY("f2", 'f', glUniform2fv(at, 1, none), glUniform2fvARB, 1, f);
    TRY("i2", 'i', glUniform2iv(at, 1, nothing), glUniform2iARB, -1, 20000000);
    TRY("i2", 'i', glUniform2iv(at, 1, nothing), glUniform2ivARB, 1, i);
    TRY("f3", 'f', glUniform3fv(at, 1, none), glUniform3fARB, 1.5f, -2.25f, 3);
    TRY("f3", 'f', glUniform3fv(at, 1, none), glUniform3fvARB, 1, f);
    TRY("i3", 'i', glUniform3iv(at, 1, nothing), glUniform3iARB, -1, 20000000, -3);
    TRY("i3", 'i', glUniform3iv(at, 1, nothing), glUniform3ivARB, 1, i);
    TRY("f4", 'f', glUniform4fv(at, 1, none), glUniform4fARB, 1.5f, -2.25f, 3, 4.5f);
    TRY("f4", 'f', glUniform4fv(at, 1, none), glUniform4fvARB, 1, f);
    TRY("i4", 'i', glUniform4iv(at, 1, nothing), glUniform4iARB, -1, 20000000, -3, 4);
    TRY("i4", 'i', glUniform4iv(at, 1, nothing), glUniform4ivARB, 1, i);
    TRY("u1", 'u', glUniform1uivEXT(at, 1, (const GLuint *)nothing), glUniform1uiEXT, 4000000000u);
    TRY("u1", 'u', glUniform1uivEXT(at, 1, (const GLuint *)nothing), glUniform1uivEXT, 1, u);
    TRY("u2", 'u', glUniform2uivEXT(at, 1, (const GLuint *)nothing), glUniform2uiEXT, 4000000000u, 2);
    TRY("u2", 'u', glUniform2uivEXT(at, 1, (const GLuint *)nothing), glUniform2uivEXT, 1, u);
    TRY("u3", 'u', glUniform3uivEXT(at, 1, (const GLuint *)nothing), glUniform3uiEXT, 4000000000u, 2, 3);
    TRY("u3", 'u', glUniform3uivEXT(at, 1, (const GLuint *)nothing), glUniform3uivEXT, 1, u);
    TRY("u4", 'u', glUniform4uivEXT(at, 1, (const GLuint *)nothing), glUniform4uiEXT, 4000000000u, 2, 3, 4);
    TRY("u4", 'u', glUniform4uivEXT(at, 1, (const GLuint *)nothing), glUniform4uivEXT, 1, u);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniformMatrix2fv, 1, GL_FALSE, f);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniformMatrix2fv, 1, GL_TRUE, f);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniformMatrix2fvARB, 1, GL_FALSE, f);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniformMatrix2fvARB, 1, GL_TRUE, f);
    TRY("m3", 'f', glUniformMatrix3fv(at, 1, GL_FALSE, none), glUniformMatrix3fv, 1, GL_FALSE, f);
    TRY("m3", 'f', glUniformMatrix3fv(at, 1, GL_FALSE, none), glUniformMatrix3fv, 1, GL_TRUE, f);
    TRY("m3", 'f', glUniformMatrix3fv(at, 1, GL_FALSE, none), glUniformMatrix3fvARB, 1, GL_FALSE, f);
    TRY("m3", 'f', glUniformMatrix3fv(at, 1, GL_FALSE, none), glUniformMatrix3fvARB, 1, GL_TRUE, f);
    TRY("m4", 'f', glUniformMatrix4fv(at, 1, GL_FALSE, none), glUniformMatrix4fv, 1, GL_FALSE, f);
    TRY("m4", 'f', glUniformMatrix4fv(at, 1, GL_FALSE, none), glUniformMatrix4fv, 1, GL_TRUE, f);
    TRY("m4", 'f', glUniformMatrix4fv(at, 1, GL_FALSE, none), glUniformMatrix4fvARB, 1, GL_FALSE, f);
    TRY("m4", 'f', glUniformMatrix4fv(at, 1, GL_FALSE, none), glUniformMatrix4fvARB, 1, GL_TRUE, f);
    TRY("m23", 'f', glUniformMatrix2x3fv(at, 1, GL_FALSE, none), glUniformMatrix2x3fv, 1, GL_FALSE, f);
    TRY("m23", 'f', glUniformMatrix2x3fv(at, 1, GL_FALSE, none), glUniformMatrix2x3fv, 1, GL_TRUE, f);
    TRY("m32", 'f', glUniformMatrix3x2fv(at, 1, GL_FALSE, none), glUniformMatrix3x2fv, 1, GL_FALSE, f);
    TRY("m32", 'f', glUniformMatrix3x2fv(at, 1, GL_FALSE, none), glUniformMatrix3x2fv, 1, GL_TRUE, f);
    TRY("m24", 'f', glUniformMatrix2x4fv(at, 1, GL_FALSE, none), glUniformMatrix2x4fv, 1, GL_FALSE, f);
    TRY("m24", 'f', glUniformMatrix2x4fv(at, 1, GL_FALSE, none), glUniformMatrix2x4fv, 1, GL_TRUE, f);
    TRY("m42", 'f', glUniformMatrix4x2fv(at, 1, GL_FALSE, none), glUniformMatrix4x2fv, 1, GL_FALSE, f);
    TRY("m42", 'f', glUniformMatrix4x2fv(at, 1, GL_FALSE, none), glUniformMatrix4x2fv, 1, GL_TRUE, f);
    TRY("m34", 'f', glUniformMatrix3x4fv(at, 1, GL_FALSE, none), glUniformMatrix3x4fv, 1, GL_FALSE, f);
    TRY("m34", 'f', glUniformMatrix3x4fv(at, 1, GL_FALSE, none), glUniformMatrix3x4fv, 1, GL_TRUE, f);
    TRY("m43", 'f', glUniformMatrix4x3fv(at, 1, GL_FALSE, none), glUniformMatrix4x3fv, 1, GL_FALSE, f);
    TRY("m43", 'f', glUniformMatrix4x3fv(at, 1, GL_FALSE, none), glUniformMatrix4x3fv, 1, GL_TRUE, f);
    TRY("fa[1]", 'f', glUniform1fv(at, 1, none), glUniform1fv, 5, f);
    TRY("fb[1]", 'f', glUniform3fv(at, 1, none), glUniform3fv, 1, f + 3);
    TRY("b1", 'i', glUniform1i(at, 0), glUniform1i, 7);
    TRY("b1", 'i', glUniform1i(at, 0), glUniform1f, 0.25f);
    TRY("b4", 'i', glUniform4iv(at, 1, nothing), glUniform4f, 0, 0.5f, -3, 0);
    TRY("f1", 'i', glUniform1f(at, 0), glUniform1f, 2.75f);
    TRY("i2", 'f', glUniform2i(at, 0, 0), glUniform2i, 7, -8);
    TRY("f2", 'f', glUniform2f(at, 1, 2), glUniform2i, 7, -8);
    TRY("i1", 'i', glUniform1i(at, 1), glUniform1f, 7);
    TRY("f3", 'f', glUniform3f(at, 1, 2, 3), glUniform4f, 7, 7, 7, 7);
    TRY("f3", 'f', glUniform3f(at, 1, 2, 3), glUniform3fv, 2, f);
    TRY("u1", 'i', glUniform1uiEXT(at, 1), glUniform1i, 7);
    TRY("i1", 'i', glUniform1i(at, 1), glUniform1uiEXT, 7);
    TRY("b1", 'i', glUniform1i(at, 0), glUniform1uiEXT, 7);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniformMatrix2x3fv, 1, GL_FALSE, f);
    TRY("m2", 'f', glUniformMatrix2fv(at, 1, GL_FALSE, none), glUniform4fv, 1, f);
    GLfloat got[4] = {0};
    GLint whole[4] = {0};
    glGetUniformfvARB((GLhandleARB)program, glGetUniformLocationARB((GLhandleARB)program, "fa[2]"), got);
    glGetUniformivARB((GLhandleARB)program, glGetUniformLocationARB((GLhandleARB)program, "i4"), whole);
    printf("glGetUniformfvARB %g glGetUniformivARB %d %d %d %d\n", got[0], whole[0], whole[1], whole[2], whole[3]);
    glUniform1f(-1, 5);
    printf("nowhere %x\n", glGetError());
    glUniform1f(4000, 5);
    printf("beyond %x\n", glGetError());
    glUseProgram(0);
    glUniform1f(0, 5);
    printf("no program %x\n", glGetError());
    offscreen_close();
    return 0;
}
