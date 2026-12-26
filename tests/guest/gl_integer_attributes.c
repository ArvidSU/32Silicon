// sdk: 10.6
// Integer vertex attributes of EXT_gpu_shader4: current values, arrays, glBegin and display lists.
#include "gl_offscreen.h"

static const char vertex_text[] = "#extension GL_EXT_gpu_shader4 : require\n"
                                  "attribute ivec4 a; attribute uvec4 b; varying vec4 color;\n"
                                  "void main() {\n"
                                  "    gl_Position = gl_Vertex;\n"
                                  "    color = vec4(float(a.x + a.y + 200) / 255.0, float(a.z * 2 + a.w) / 255.0,\n"
                                  "                 float(b.x % 100u) / 255.0, float((b.y >> 4) + b.z + b.w) / 255.0);\n}\n";
static GLuint program;
static GLint a_at, b_at;

static GLuint shader(GLenum kind, const char *text)
{
    GLuint s = glCreateShader(kind);
    GLint ok = 0;
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) printf("shader failed\n");
    return s;
}

static void current(const char *label, GLuint index)
{
    GLint i[4] = {9, 9, 9, 9};
    GLuint u[4] = {9, 9, 9, 9};
    glGetVertexAttribIivEXT(index, GL_CURRENT_VERTEX_ATTRIB, i);
    glGetVertexAttribIuivEXT(index, GL_CURRENT_VERTEX_ATTRIB, u);
    printf("%s: %d %d %d %d | %u %u %u %u error %x\n", label, i[0], i[1], i[2], i[3], u[0], u[1], u[2], u[3], glGetError());
}

static void color(const char *label)
{
    unsigned char p[8];
    glReadPixels(8, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    glReadPixels(24, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p + 4);
    printf("%s: %d %d %d %d | %d %d %d %d error %x\n", label, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

static void half(int right)
{
    float x = right ? 0 : -1;
    glVertex2f(x, -1);
    glVertex2f(x + 1, -1);
    glVertex2f(x + 1, 1);
    glVertex2f(x, 1);
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    static const GLint i[] = {-1, 2, -3, 4};
    static const GLuint u[] = {1, 4000000000u, 3, 4};
    static const GLbyte b[] = {-128, 127, -1, 0};
    static const GLshort s[] = {-32768, 32767, -1, 0};
    static const GLubyte ub[] = {255, 127, 1, 0};
    static const GLushort us[] = {65535, 32767, 1, 0};
    glVertexAttribI1iEXT(3, -7);
    current("1i", 3);
    glVertexAttribI2iEXT(3, -7, 8);
    current("2i", 3);
    glVertexAttribI3iEXT(3, -7, 8, -9);
    current("3i", 3);
    glVertexAttribI4iEXT(3, -7, 8, -9, 10);
    current("4i", 3);
    glVertexAttribI1uiEXT(3, 3000000000u);
    current("1ui", 3);
    glVertexAttribI2uiEXT(3, 1, 2);
    current("2ui", 3);
    glVertexAttribI3uiEXT(3, 1, 2, 3);
    current("3ui", 3);
    glVertexAttribI4uiEXT(3, 1, 2, 3, 4);
    current("4ui", 3);
    glVertexAttribI1ivEXT(3, i);
    current("1iv", 3);
    glVertexAttribI2ivEXT(3, i);
    current("2iv", 3);
    glVertexAttribI3ivEXT(3, i);
    current("3iv", 3);
    glVertexAttribI4ivEXT(3, i);
    current("4iv", 3);
    glVertexAttribI1uivEXT(3, u);
    current("1uiv", 3);
    glVertexAttribI2uivEXT(3, u);
    current("2uiv", 3);
    glVertexAttribI3uivEXT(3, u);
    current("3uiv", 3);
    glVertexAttribI4uivEXT(3, u);
    current("4uiv", 3);
    glVertexAttribI4bvEXT(3, b);
    current("4bv", 3);
    glVertexAttribI4svEXT(3, s);
    current("4sv", 3);
    glVertexAttribI4ubvEXT(3, ub);
    current("4ubv", 3);
    glVertexAttribI4usvEXT(3, us);
    current("4usv", 3);
    glVertexAttribI1iEXT(16, 1);
    printf("attribute 16 error %x\n", glGetError());

    program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, vertex_text));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, "varying vec4 color; void main() { gl_FragColor = color; }"));
    glBindAttribLocation(program, 5, "a");
    glBindAttribLocation(program, 6, "b");
    glLinkProgram(program);
    glUseProgram(program);
    a_at = glGetAttribLocation(program, "a");
    b_at = glGetAttribLocation(program, "b");
    GLint size, type;
    char name[32];
    for (int k = 0; k < 3; ++k) {
        glGetActiveAttrib(program, k, 32, NULL, &size, (GLenum *)&type, name);
        if (!strcmp(name, "a") || !strcmp(name, "b")) printf("%s: size %d type %x\n", name, size, type);
    }
    printf("at %d %d error %x\n", a_at, b_at, glGetError());

    glVertexAttribI4iEXT(a_at, -100, 20, 30, 40);
    glVertexAttribI4uiEXT(b_at, 4000000050u, 160, 3, 4);
    glRectf(-1, -1, 1, 1);
    color("current values");
    glBegin(GL_QUADS);
    glVertexAttribI4iEXT(a_at, -50, 20, 60, 40);
    half(0);
    glVertexAttribI4uiEXT(b_at, 70, 1600, 30, 4);
    half(1);
    glEnd();
    color("inside glBegin");
    glVertexAttribI2iEXT(a_at, 5, 5);
    glVertexAttribI1uiEXT(b_at, 5);
    glRectf(-1, -1, 1, 1);
    color("fewer components");

    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glBegin(GL_QUADS);
    glVertexAttribI4iEXT(a_at, 1, 2, 3, 4);
    glVertexAttribI4uiEXT(b_at, 5, 96, 7, 8);
    half(0);
    glVertexAttribI4iEXT(a_at, 11, 12, 13, 14);
    half(1);
    glEnd();
    glEndList();
    current("compiled", a_at);
    glCallList(list);
    color("a list");
    current("called", a_at);

    static const GLfloat corners[] = {-1, -1, 0, -1, 0, 1, -1, 1, 0, -1, 1, -1, 1, 1, 0, 1};
    static GLshort as[8][4];
    static GLubyte ab[8][4];
    static GLuint wide[8][4];
    static GLint wide_i[8][4];
    for (int k = 0; k < 8; ++k)
        for (int c = 0; c < 4; ++c) {
            as[k][c] = (GLshort)((k / 4 * 10 + 5) * (c == 0 ? -1 : 1));
            wide_i[k][c] = as[k][c];
            ab[k][c] = (GLubyte)(k / 4 * 20 + 100);
            wide[k][c] = ab[k][c];
        }
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glEnableVertexAttribArray(a_at);
    glEnableVertexAttribArray(b_at);
    glVertexAttribIPointerEXT(a_at, 4, GL_INT, 0, wide_i);
    glVertexAttribIPointerEXT(b_at, 4, GL_UNSIGNED_INT, 0, wide);
    glDrawArrays(GL_QUADS, 0, 8);
    color("32-bit arrays");
    glVertexAttribIPointerEXT(a_at, 4, GL_SHORT, 0, as);
    glVertexAttribIPointerEXT(b_at, 4, GL_UNSIGNED_BYTE, 0, ab);
    glDrawArrays(GL_QUADS, 0, 8);
    color("smaller arrays");
    glBegin(GL_QUADS);
    for (int k = 0; k < 8; ++k) glArrayElement(k);
    glEnd();
    color("array elements");
    GLint v[4] = {-1, -1, -1, -1};
    glGetVertexAttribIivEXT(a_at, GL_VERTEX_ATTRIB_ARRAY_INTEGER_EXT, &v[0]);
    glGetVertexAttribIivEXT(a_at, GL_VERTEX_ATTRIB_ARRAY_TYPE, &v[1]);
    glGetVertexAttribIuivEXT(b_at, GL_VERTEX_ATTRIB_ARRAY_SIZE, (GLuint *)&v[2]);
    glGetVertexAttribIuivEXT(a_at, GL_VERTEX_ATTRIB_ARRAY_ENABLED, (GLuint *)&v[3]);
    printf("array: integer %d type %x size %d enabled %d error %x\n", v[0], v[1], v[2], v[3], glGetError());
    offscreen_close();
    return 0;
}
