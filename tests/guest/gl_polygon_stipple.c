// sdk: 10.6
// Polygon stipple: the pattern in every pixel store mode, and what it applies to.
#include "gl_offscreen.h"

static GLubyte pattern[128], out[1024];
static unsigned char pixels[64 * 64 * 4];

static unsigned sum(const GLubyte *p, int n)
{
    unsigned s = 0;
    for (int k = 0; k < n; ++k) s = s * 31 + p[k];
    return s;
}

static void picture(const char *label, int rows)
{
    int lit = 0;
    glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int k = 0; k < 64 * 64; ++k) lit += pixels[4 * k] != 0;
    printf("%s: %d lit error %x\n", label, lit, glGetError());
    for (int y = 0; y < rows; ++y) {
        printf("  ");
        for (int x = 0; x < 48; ++x) putchar(pixels[(y * 64 + x) * 4] ? '#' : '.');
        printf("\n");
    }
    glClear(GL_COLOR_BUFFER_BIT);
}

static GLuint shader(GLenum kind, const char *text)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    return s;
}

int main(void)
{
    printf("context %d\n", offscreen_open(64, 64, 1, 0));
    printf("enabled %d\n", glIsEnabled(GL_POLYGON_STIPPLE));
    glGetPolygonStipple(out);
    printf("start %x %x error %x\n", sum(out, 128), out[77], glGetError());
    for (int k = 0; k < 128; ++k) pattern[k] = (GLubyte)(k < 4 ? 0x81 : k / 4 % 4 == 0 ? 0xf0 : k / 4 % 4 == 1 ? 0x3c : k % 4 == 1 ? 0xff : 0x01);
    glPolygonStipple(pattern);
    glGetPolygonStipple(out);
    printf("same %d error %x\n", !memcmp(pattern, out, 128), glGetError());
    glRectf(-1, -1, 1, 1);
    picture("disabled", 0);
    glEnable(GL_POLYGON_STIPPLE);
    glRectf(-1, -1, 1, 1);
    picture("enabled", 8);

    glPushAttrib(GL_POLYGON_STIPPLE_BIT);
    glPixelStorei(GL_UNPACK_LSB_FIRST, 1);
    glPolygonStipple(pattern);
    glPixelStorei(GL_UNPACK_LSB_FIRST, 0);
    glGetPolygonStipple(out);
    printf("lowest bit first %x\n", sum(out, 128));
    glPixelStorei(GL_PACK_LSB_FIRST, 1);
    glGetPolygonStipple(out);
    glPixelStorei(GL_PACK_LSB_FIRST, 0);
    printf("and back %d\n", !memcmp(pattern, out, 128));
    for (int k = 0; k < 1024; ++k) out[k] = (GLubyte)(k * 7);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 50);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 5);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 3);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
    glPolygonStipple(out);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGetPolygonStipple(out);
    printf("part of a larger bitmap %x %02x %02x %02x %02x\n", sum(out, 128), out[0], out[1], out[2], out[3]);
    memset(out, 0, sizeof(out));
    glPixelStorei(GL_PACK_ROW_LENGTH, 40);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 8);
    glPixelStorei(GL_PACK_SKIP_ROWS, 1);
    glGetPolygonStipple(out);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    printf("into a larger bitmap %x: %02x %02x %02x %02x %02x %02x error %x\n", sum(out, 1024), out[7], out[8], out[9], out[10], out[12], out[13],
           glGetError());
    glPopAttrib();
    glGetPolygonStipple(out);
    printf("popped %d\n", !memcmp(pattern, out, 128));

    GLuint buffer;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffer);
    glBufferData(GL_PIXEL_UNPACK_BUFFER, 256, NULL, GL_STATIC_DRAW);
    for (int k = 0; k < 128; ++k) out[k] = (GLubyte)(k * 5);
    glBufferSubData(GL_PIXEL_UNPACK_BUFFER, 16, 128, out);
    glPolygonStipple((const GLubyte *)16);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    glGetPolygonStipple((GLubyte *)100);
    glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 100, 128, out);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    printf("through a buffer %x error %x\n", sum(out, 128), glGetError());

    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glPolygonStipple(pattern);
    glEndList();
    glGetPolygonStipple(out);
    printf("compiled %d", !memcmp(pattern, out, 128));
    glCallList(list);
    glGetPolygonStipple(out);
    printf(" called %d error %x\n", !memcmp(pattern, out, 128), glGetError());

    static const GLfloat corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    static const GLushort order[] = {0, 1, 2, 3};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    picture("arrays", 0);
    glDrawElements(GL_TRIANGLE_STRIP, 4, GL_UNSIGNED_SHORT, order);
    picture("elements", 0);
    glPointSize(8);
    glBegin(GL_POINTS);
    glVertex2f(0, 0);
    glEnd();
    picture("a point", 0);
    glBegin(GL_LINES);
    glVertex2f(-1, 1 / 64.0f);
    glVertex2f(1, 1 / 64.0f);
    glEnd();
    picture("a line", 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    picture("a polygon after them", 0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glBegin(GL_TRIANGLES);
    glVertex2f(-1 + 1 / 64.0f, 1 / 64.0f);
    glVertex2f(1 - 1 / 64.0f, 1 / 64.0f);
    glVertex2f(1 - 1 / 64.0f, 1 / 64.0f);
    glEnd();
    glReadPixels(0, 32, 64, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    int solid = 1;
    for (int k = 2; k < 62; ++k) solid &= pixels[4 * k] != 0;
    printf("outlines are solid %d\n", solid);
    glClear(GL_COLOR_BUFFER_BIT);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    memset(pixels, 255, sizeof(pixels));
    glRasterPos2f(-1, -1);
    glDrawPixels(64, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    picture("an image", 0);

    GLuint program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, "void main() { gl_Position = gl_Vertex; }"));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, "void main() { if (gl_FragCoord.x > 32.0) discard; gl_FragColor = vec4(1.0); }"));
    glLinkProgram(program);
    glUseProgram(program);
    glRectf(-1, -1, 1, 1);
    picture("a program", 4);
    glUseProgram(0);
    glDisable(GL_POLYGON_STIPPLE);
    glRectf(-1, -1, 1, 1);
    picture("disabled again", 0);
    glBegin(GL_POINTS);
    glPolygonStipple(pattern);
    glEnd();
    printf("inside glBegin error %x\n", glGetError());
    offscreen_close();
    return 0;
}
