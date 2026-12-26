// sdk: 10.6
// GL_EXT_transform_feedback: what a vertex shader makes goes to buffers.
#include "gl_offscreen.h"

static GLuint buffers[2], queries[2];

static int integer(GLenum name)
{
    GLint v = -99;
    glGetIntegerv(name, &v);
    return v;
}

static int indexed(GLenum name, GLuint index)
{
    GLint v = -99;
    glGetIntegerIndexedvEXT(name, index, &v);
    return v;
}

static int of(GLuint program, GLenum name)
{
    GLint v = -99;
    glGetProgramiv(program, name, &v);
    return v;
}

static void error(const char *label) { printf("%s: error %x\n", label, glGetError()); }

static void fill(void)
{
    GLfloat v[64];
    for (int k = 0; k < 64; ++k) v[k] = -7;
    for (int k = 0; k < 2; ++k) {
        glBindBuffer(GL_ARRAY_BUFFER, buffers[k]);
        glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_DYNAMIC_READ);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static void show(const char *label, int which)
{
    GLfloat v[64];
    glBindBuffer(GL_ARRAY_BUFFER, buffers[which]);
    glGetBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(v), v);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    int n = 64;
    while (n && v[n - 1] == -7) --n;
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %g", v[k]);
    printf(" error %x\n", glGetError());
}

static int lit(void)
{
    static unsigned char p[32 * 32 * 4];
    int n = 0;
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < 1024; ++k) n += p[4 * k] != 0;
    glClear(GL_COLOR_BUFFER_BIT);
    return n;
}

static GLuint made(const char *vertex, const char *fragment)
{
    GLuint p = glCreateProgram(), s = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(s, 1, &vertex, NULL);
    glCompileShader(s);
    glAttachShader(p, s);
    if (!fragment) return p;
    s = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(s, 1, &fragment, NULL);
    glCompileShader(s);
    glAttachShader(p, s);
    return p;
}

static void begin(GLenum mode)
{
    fill();
    glBindBufferBaseEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0]);
    glBeginQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN_EXT, queries[0]);
    glBeginQuery(GL_PRIMITIVES_GENERATED_EXT, queries[1]);
    glBeginTransformFeedbackEXT(mode);
}

static void counts(void)
{
    GLuint written, generated;
    glEndQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN_EXT);
    glEndQuery(GL_PRIMITIVES_GENERATED_EXT);
    glGetQueryObjectuiv(queries[0], GL_QUERY_RESULT, &written);
    glGetQueryObjectuiv(queries[1], GL_QUERY_RESULT, &generated);
    printf("  written %u generated %u error %x\n", written, generated, glGetError());
}

static void draw(const char *label, GLenum kind, GLenum mode, int n)
{
    begin(kind);
    glDrawArrays(mode, 0, n);
    glEndTransformFeedbackEXT();
    show(label, 0);
    counts();
}

static void vary(const char *label, GLuint p, int n, const char **names, GLenum mode)
{
    glTransformFeedbackVaryingsEXT(p, n, names, mode);
    glLinkProgram(p);
    printf("%s: linked %d", label, of(p, GL_LINK_STATUS));
    if (!of(p, GL_LINK_STATUS)) {
        printf(" error %x\n", glGetError());
        return;
    }
    printf(" varyings %d of at most %d mode %x\n", of(p, GL_TRANSFORM_FEEDBACK_VARYINGS_EXT), of(p, GL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH_EXT),
           of(p, GL_TRANSFORM_FEEDBACK_BUFFER_MODE_EXT));
    for (int k = 0; k <= n; ++k) {
        char name[40] = "-";
        GLsizei length = -9, size = -9;
        GLenum type = 0;
        glGetTransformFeedbackVaryingEXT(p, k, 40, &length, &size, &type, name);
        printf("  %s length %d size %d type %x error %x\n", name, length, size, type, glGetError());
    }
    glUseProgram(p);
    fill();
    glBindBufferBaseEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0]);
    glBindBufferBaseEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 1, buffers[1]);
    glBeginTransformFeedbackEXT(GL_POINTS);
    glDrawArrays(GL_POINTS, 0, 1);
    glEndTransformFeedbackEXT();
    show("  first", 0);
    if (mode == GL_SEPARATE_ATTRIBS_EXT) show("  second", 1);
}

int main(void)
{
    static const GLfloat square[16] = {-0.5, -0.5, 0.5, -0.5, 0.5, 0.5, -0.5, 0.5, 0, 0, 0.1, 0.1, 0.2, 0.2, 0.3, 0.3};
    static const char *pair[] = {"a", "b"};
    GLfloat row[14];
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glGenBuffers(2, buffers);
    glGenQueries(2, queries);
    printf("most %d interleaved, %d of %d separate, error %x\n", integer(GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS_EXT),
           integer(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS_EXT), integer(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS_EXT), glGetError());
    GLuint p = made("varying vec2 a; varying vec4 b;\nvoid main() { gl_Position = gl_Vertex; a = gl_Vertex.xy * 10.0; b = vec4(1, 2, 3, gl_Vertex.x); }",
                    "varying vec2 a; varying vec4 b;\nvoid main() { gl_FragColor = vec4(1, a.x * 0.0 + b.x, 1, 1); }");
    glVertexPointer(2, GL_FLOAT, 0, square);
    glEnableClientState(GL_VERTEX_ARRAY);
    glTransformFeedbackVaryingsEXT(p, 2, pair, GL_INTERLEAVED_ATTRIBS_EXT);
    printf("before the link %d\n", of(p, GL_TRANSFORM_FEEDBACK_VARYINGS_EXT));
    glLinkProgram(p);
    glUseProgram(p);
    glBeginTransformFeedbackEXT(GL_POINTS);
    error("no buffer");
    glEndTransformFeedbackEXT();
    error("not begun");
    fill();
    glBindBufferBaseEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0]);
    printf("bound %d, %d from %d size %d", integer(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING_EXT) == (int)buffers[0],
           indexed(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING_EXT, 0) == (int)buffers[0], indexed(GL_TRANSFORM_FEEDBACK_BUFFER_START_EXT, 0),
           indexed(GL_TRANSFORM_FEEDBACK_BUFFER_SIZE_EXT, 0));
    error("");
    indexed(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING_EXT, 99);
    error("binding 99");

    begin(GL_POINTS);
    glBeginTransformFeedbackEXT(GL_POINTS);
    error("begun twice");
    glDrawArrays(GL_POINTS, 0, 3);
    error("points");
    glDrawArrays(GL_TRIANGLES, 0, 3);
    error("triangles as points");
    glUseProgram(0);
    error("another program");
    glLinkProgram(p);
    error("linked again");
    glBindBufferBaseEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[1]);
    error("another buffer");
    glEndTransformFeedbackEXT();
    show("points", 0);
    counts();
    printf("lit %d\n", lit());
    glEnable(GL_RASTERIZER_DISCARD_EXT);
    draw("discarded", GL_POINTS, GL_POINTS, 2);
    printf("lit %d, %d\n", lit(), glIsEnabled(GL_RASTERIZER_DISCARD_EXT));
    glDisable(GL_RASTERIZER_DISCARD_EXT);

    fill();
    glBindBufferRangeEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0], 8, 100);
    printf("range %d %d\n", indexed(GL_TRANSFORM_FEEDBACK_BUFFER_START_EXT, 0), indexed(GL_TRANSFORM_FEEDBACK_BUFFER_SIZE_EXT, 0));
    glBeginQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN_EXT, queries[0]);
    glBeginQuery(GL_PRIMITIVES_GENERATED_EXT, queries[1]);
    glBeginTransformFeedbackEXT(GL_TRIANGLES);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glEndTransformFeedbackEXT();
    show("no room for the second", 0);
    counts();
    static const int ranges[][3] = {{0, 2, 100}, {0, 4, 101}, {0, 0, 0}, {4, 0, 4}};
    for (int k = 0; k < 4; ++k) {
        glBindBufferRangeEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, ranges[k][0], buffers[0], ranges[k][1], ranges[k][2]);
        printf("range %d", k);
        error("");
    }
    glBindBufferOffsetEXT(GL_ARRAY_BUFFER, 0, buffers[0], 16);
    error("offset of an array");
    glBindBufferOffsetEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0], 6);
    error("offset 6");
    fill();
    glBindBufferOffsetEXT(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, buffers[0], 16);
    printf("offset %d %d\n", indexed(GL_TRANSFORM_FEEDBACK_BUFFER_START_EXT, 0), indexed(GL_TRANSFORM_FEEDBACK_BUFFER_SIZE_EXT, 0));
    glBeginTransformFeedbackEXT(GL_POINTS);
    glDrawElements(GL_POINTS, 3, GL_UNSIGNED_SHORT, (const GLushort[]){2, 0, 1});
    glBegin(GL_POINTS);
    glVertex2f(0.7, 0.6);
    glVertex2f(0.8, 0.6);
    glEnd();
    glEndTransformFeedbackEXT();
    show("elements and glBegin", 0);

    GLuint simple = made("varying float n; void main() { gl_Position = gl_Vertex; n = gl_Vertex.x * 10.0; gl_FrontColor = vec4(1); }", NULL);
    static const char *one[] = {"n"};
    glTransformFeedbackVaryingsEXT(simple, 1, one, GL_INTERLEAVED_ATTRIBS_EXT);
    glLinkProgram(simple);
    glUseProgram(simple);
    for (int k = 0; k < 7; ++k) row[2 * k] = k / 10.0f, row[2 * k + 1] = 0;
    glVertexPointer(2, GL_FLOAT, 0, row);
    draw("lines", GL_LINES, GL_LINES, 7);
    draw("line strip", GL_LINES, GL_LINE_STRIP, 4);
    draw("line loop", GL_LINES, GL_LINE_LOOP, 4);
    draw("triangles", GL_TRIANGLES, GL_TRIANGLES, 7);
    draw("triangle strip", GL_TRIANGLES, GL_TRIANGLE_STRIP, 7);
    draw("triangle fan", GL_TRIANGLES, GL_TRIANGLE_FAN, 7);
    draw("quads", GL_TRIANGLES, GL_QUADS, 7);
    draw("quad strip", GL_TRIANGLES, GL_QUAD_STRIP, 7);
    draw("polygon", GL_TRIANGLES, GL_POLYGON, 7);
    begin(GL_POINTS);
    glEndTransformFeedbackEXT();
    glDrawArrays(GL_QUADS, 0, 4);
    glBegin(GL_POLYGON);
    for (int k = 0; k < 5; ++k) glVertex2f(k, 0);
    glEnd();
    printf("nothing recorded\n");
    counts();

    glVertexPointer(2, GL_FLOAT, 0, square);
    vary("separate", p, 2, pair, GL_SEPARATE_ATTRIBS_EXT);
    GLuint many = made("#extension GL_EXT_gpu_shader4 : enable\nvarying float n[3]; varying mat3 m; varying mat2 k; flat varying ivec2 i;\n"
                       "void main() { gl_Position = gl_Vertex; n[0] = 1.0; n[1] = 2.0; n[2] = 3.0; m = mat3(1, 2, 3, 4, 5, 6, 7, 8, 9);\n"
                       "k = mat2(1, 2, 3, 4); i = ivec2(0x40000000, 0x40400000); gl_FrontColor = vec4(1); gl_BackColor = vec4(2);\n"
                       "gl_TexCoord[0] = vec4(5); gl_TexCoord[1] = vec4(6); gl_FogFragCoord = 3.0; gl_PointSize = 2.0; }", NULL);
    vary("an array", many, 1, one, GL_INTERLEAVED_ATTRIBS_EXT);
    vary("elements", many, 2, (const char *[]){"n[2]", "n[1]"}, GL_INTERLEAVED_ATTRIBS_EXT);
    vary("matrices", many, 2, (const char *[]){"m", "k"}, GL_INTERLEAVED_ATTRIBS_EXT);
    vary("integers", many, 2, (const char *[]){"i", "n"}, GL_SEPARATE_ATTRIBS_EXT);
    vary("texture coordinates", many, 1, (const char *[]){"gl_TexCoord"}, GL_INTERLEAVED_ATTRIBS_EXT);
    vary("the usual", many, 5, (const char *[]){"gl_Position", "gl_TexCoord[1]", "gl_FogFragCoord", "gl_PointSize", "gl_BackColor"},
         GL_INTERLEAVED_ATTRIBS_EXT);
    vary("a big one", many, 1, (const char *[]){"m"}, GL_SEPARATE_ATTRIBS_EXT);
    vary("an unknown one", many, 1, (const char *[]){"nothing"}, GL_INTERLEAVED_ATTRIBS_EXT);
    vary("one twice", many, 2, (const char *[]){"n", "n"}, GL_INTERLEAVED_ATTRIBS_EXT);
    glTransformFeedbackVaryingsEXT(p, 2, pair, 0x99);
    error("mode");
    glTransformFeedbackVaryingsEXT(999, 2, pair, GL_INTERLEAVED_ATTRIBS_EXT);
    error("program");
    glTransformFeedbackVaryingsEXT(p, 5, one, GL_SEPARATE_ATTRIBS_EXT);
    error("five");
    glUseProgram(0);
    glBeginTransformFeedbackEXT(GL_POINTS);
    error("without a program");
    glBeginTransformFeedbackEXT(GL_QUADS);
    error("quads");

    GLboolean mask[4];
    glColorMaskIndexedEXT(0, 1, 0, 1, 0);
    glGetBooleanIndexedvEXT(GL_COLOR_WRITEMASK, 0, mask);
    printf("mask %d %d %d %d", mask[0], mask[1], mask[2], mask[3]);
    error("");
    offscreen_close();
    return 0;
}
