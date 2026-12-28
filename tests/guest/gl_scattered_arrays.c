// Draws whose few indices lie far apart, from arrays in memory, in buffers and in both at once.
#include "gl_offscreen.h"

enum { SIZE = 32, FAR = 30000 };

static void picture(const char *name)
{
    GLubyte p[4];
    printf("%s", name);
    for (int y = SIZE - 4; y > 0; y -= 8) {
        printf(" ");
        for (int x = 4; x < SIZE; x += 8) {
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
            int v = (p[0] > 127) | (p[1] > 127) << 1 | (p[2] > 127) << 2;
            printf("%c", v ? "0123456789"[v] : '.');
        }
    }
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
    glClear(GL_COLOR_BUFFER_BIT);
}

static struct {
    GLfloat at[2];
    GLubyte color[4];
    GLdouble place[3];
    GLbyte small[2], fill;
} mixed[FAR];
static GLfloat points[FAR][2];
static GLubyte paint[FAR][3];
static GLuint quad[4] = {3, 9000, 20001, 29999}, two[8] = {3, 9000, 20001, 29999, 5, 9001, 20005, 29990};
static GLushort narrow[6] = {3, 9000, 20001, 3, 20001, 29999};

static void put(GLuint k, float x, float y, int color)
{
    points[k][0] = mixed[k].at[0] = x;
    points[k][1] = mixed[k].at[1] = y;
    mixed[k].place[0] = -x;
    mixed[k].place[1] = -y;
    mixed[k].small[0] = (GLbyte)(x == 0 ? 0 : x > 0 ? 1 : -1);
    mixed[k].small[1] = (GLbyte)(y == 0 ? 0 : y > 0 ? 1 : -1);
    for (int c = 0; c < 3; ++c) paint[k][c] = mixed[k].color[c] = color >> c & 1 ? 255 : 0;
    mixed[k].color[3] = 255;
}

static void fill(void)
{
    for (int k = 0; k < FAR; ++k) put((GLuint)k, 5, 5, 7);
    const float x[4] = {-1, 0, 0, -1}, y[4] = {-1, -1, 0, 0};
    for (int k = 0; k < 4; ++k) {
        put(two[k], x[k], y[k], 1);
        put(two[k + 4], x[k] + 1, y[k] + 1, 2);
    }
}

static void separate(void)
{
    glVertexPointer(2, GL_FLOAT, 0, points);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, paint);
}

static GLuint compile(GLenum kind, const char *text)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    return s;
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    fill();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    separate();
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_INT, quad);
    picture("a quad");
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, narrow);
    picture("triangles");
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    picture("two quads");
    glDrawElements(GL_TRIANGLE_FAN, 4, GL_UNSIGNED_INT, quad);
    picture("a fan");
    glDrawElements(GL_POLYGON, 4, GL_UNSIGNED_INT, quad);
    picture("a polygon");
    glDrawRangeElements(GL_TRIANGLES, 3, 29999, 6, GL_UNSIGNED_SHORT, narrow);
    picture("with its range");
    glVertexPointer(2, GL_FLOAT, sizeof(mixed[0]), mixed[0].at);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(mixed[0]), mixed[0].color);
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    picture("one structure");
    glVertexPointer(3, GL_DOUBLE, sizeof(mixed[0]), mixed[0].place);
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_INT, quad);
    picture("doubles");
    separate();

    static GLuint many[6000];
    for (int k = 0; k < 6000; ++k) many[k] = k % 6 < 6 ? narrow[k % 6] : 0;
    glDrawElements(GL_TRIANGLES, 6000, GL_UNSIGNED_INT, many);
    picture("many of the same");

    GLuint buffers[2];
    glGenBuffers(2, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(paint), paint, GL_STATIC_DRAW);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    picture("colours in a buffer");
    GLfloat near[20][2];
    for (int k = 0; k < 4; ++k) memcpy(near[k + 10], points[two[k + 4]], 8);
    GLubyte colors[20][4];
    memset(colors, 0, sizeof(colors));
    for (int k = 0; k < 4; ++k) colors[k + 10][2] = colors[k + 10][3] = 255;
    glBindBuffer(GL_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexPointer(2, GL_FLOAT, 0, near);
    glDrawArrays(GL_QUADS, 10, 4);
    picture("glDrawArrays from 10, colours in a buffer");
    GLubyte close[4] = {10, 11, 12, 13};
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_BYTE, close);
    picture("glDrawElements from 10, colours in a buffer");

    separate();
    glNewList(1, GL_COMPILE);
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    glEndList();
    for (int k = 0; k < 8; ++k) memset(points[two[k]], 0, 8);
    glCallList(1);
    picture("a display list");
    fill();

    GLuint program = glCreateProgram();
    glAttachShader(program, compile(GL_VERTEX_SHADER, "varying vec4 c;\nvoid main() { gl_Position = vec4(-gl_Vertex.xy, 0.0, 1.0); c = gl_Color.bgra; gl_FrontColor = gl_Color; }"));
    glAttachShader(program, compile(GL_FRAGMENT_SHADER, "varying vec4 c;\nvoid main() { gl_FragColor = c; }"));
    glLinkProgram(program);
    glUseProgram(program);
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    picture("a program");
    GLfloat values[64];
    glFeedbackBuffer(64, GL_3D, values);
    glRenderMode(GL_FEEDBACK);
    glDrawElements(GL_QUADS, 8, GL_UNSIGNED_INT, two);
    GLint n = glRenderMode(GL_RENDER);
    printf("feedback of a program %d:", n);
    for (GLint k = 0; k < n && k < 64; ++k) printf(" %g", values[k]);
    printf("\n");
    glUseProgram(0);
    offscreen_close();
    return 0;
}
