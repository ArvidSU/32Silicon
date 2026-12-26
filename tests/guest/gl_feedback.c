// sdk: 10.6
// Feedback: the tokens and vertices each primitive sends back.
#include "gl_offscreen.h"

static GLfloat values[1024];
static GLenum type = GL_3D;

static void begin(GLenum kind)
{
    type = kind;
    for (int k = 0; k < 1024; ++k) values[k] = -777;
    glFeedbackBuffer(1024, kind, values);
    glRenderMode(GL_FEEDBACK);
}

static const GLfloat *vertex(const GLfloat *p)
{
    int n = type == GL_2D ? 2 : type == GL_4D_COLOR_TEXTURE ? 4 : 3;
    printf(" (");
    for (int k = 0; k < n; ++k) printf(k == 2 ? " %.3f" : k ? " %.2f" : "%.2f", p[k] + 0.0001);
    p += n;
    if (type == GL_3D_COLOR || type == GL_3D_COLOR_TEXTURE || type == GL_4D_COLOR_TEXTURE) {
        printf(" |");
        for (int k = 0; k < 4; ++k) printf(" %.2f", p[k]);
        p += 4;
    }
    if (type == GL_3D_COLOR_TEXTURE || type == GL_4D_COLOR_TEXTURE) {
        printf(" |");
        for (int k = 0; k < 4; ++k) printf(" %.2f", p[k] + 0.0001);
        p += 4;
    }
    printf(")");
    return p;
}

static void finish(const char *label)
{
    GLint n = glRenderMode(GL_RENDER);
    printf("%s: %d\n", label, n);
    const GLfloat *p = values, *end = values + n;
    while (p < end) {
        GLenum token = (GLenum)*p++;
        switch (token) {
        case GL_PASS_THROUGH_TOKEN: printf("  pass %.1f", *p++); break;
        case GL_POINT_TOKEN: printf("  point"); p = vertex(p); break;
        case GL_LINE_TOKEN: printf("  line"); p = vertex(vertex(p)); break;
        case GL_LINE_RESET_TOKEN: printf("  reset"); p = vertex(vertex(p)); break;
        case GL_POLYGON_TOKEN: {
            int count = (int)*p++;
            printf("  polygon %d", count);
            for (int k = 0; k < count && p < end; ++k) p = vertex(p);
            break;
        }
        case GL_BITMAP_TOKEN: printf("  bitmap"); p = vertex(p); break;
        case GL_DRAW_PIXEL_TOKEN: printf("  draw"); p = vertex(p); break;
        case GL_COPY_PIXEL_TOKEN: printf("  copy"); p = vertex(p); break;
        default: printf("  unknown %x", token); p = end; break;
        }
        printf("\n");
    }
    printf("  error %x\n", glGetError());
}

static void square(float x, float y, float size, float z)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex3f(x, y, z);
    glTexCoord2f(1, 0);
    glVertex3f(x + size, y, z);
    glTexCoord2f(1, 1);
    glVertex3f(x + size, y + size, z);
    glTexCoord2f(0, 1);
    glVertex3f(x, y + size, z);
    glEnd();
}

static void shape(GLenum mode, int n)
{
    static const GLfloat at[8][3] = {{1, 1, -1}, {4, 1, -2}, {5, 5, -3}, {1, 6, -4}, {7, 7, -5}, {2, 9, -6}, {9, 9, -7}, {3, 12, -8}};
    glBegin(mode);
    for (int k = 0; k < n; ++k) {
        glColor3f(k * 0.125f, 0, 1);
        glVertex3fv(at[k]);
    }
    glEnd();
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glRenderMode(GL_FEEDBACK);
    printf("without a buffer error %x\n", glGetError());
    glFeedbackBuffer(-1, GL_2D, values);
    printf("negative size error %x", glGetError());
    glFeedbackBuffer(4, 5, values);
    printf(" bad type error %x\n", glGetError());
    glFeedbackBuffer(64, GL_3D_COLOR, values);
    GLint size = 0, kind = 0;
    GLvoid *pointer = NULL;
    glGetIntegerv(GL_FEEDBACK_BUFFER_SIZE, &size);
    glGetIntegerv(GL_FEEDBACK_BUFFER_TYPE, &kind);
    glGetPointerv(GL_FEEDBACK_BUFFER_POINTER, &pointer);
    printf("buffer %d size %d type %x error %x\n", pointer == values, size, kind, glGetError());
    glRenderMode(GL_FEEDBACK);
    glFeedbackBuffer(64, GL_2D, values);
    glGetIntegerv(GL_RENDER_MODE, &kind);
    printf("mode %x buffer while feeding back error %x\n", kind, glGetError());
    glRenderMode(GL_RENDER);

    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 32, 0, 32, 0, 10);
    glMatrixMode(GL_MODELVIEW);
    glPassThrough(5);
    begin(GL_2D);
    glPassThrough(1);
    square(2, 3, 8, -1);
    glPassThrough(2.5f);
    finish("2d");
    begin(GL_3D);
    square(2, 3, 8, -1);
    square(28, 28, 8, -2);
    square(40, 28, 8, -2);
    finish("3d and clipped");

    begin(GL_3D_COLOR);
    shape(GL_POINTS, 2);
    shape(GL_LINES, 5);
    shape(GL_LINE_STRIP, 4);
    shape(GL_LINE_LOOP, 3);
    finish("points and lines");
    begin(GL_3D_COLOR);
    shape(GL_TRIANGLES, 7);
    shape(GL_TRIANGLE_STRIP, 5);
    shape(GL_TRIANGLE_FAN, 4);
    finish("triangles");
    begin(GL_3D_COLOR);
    shape(GL_QUADS, 7);
    shape(GL_QUAD_STRIP, 6);
    shape(GL_POLYGON, 5);
    finish("quads and polygons");
    glShadeModel(GL_FLAT);
    begin(GL_3D_COLOR);
    shape(GL_LINE_STRIP, 3);
    shape(GL_TRIANGLES, 3);
    shape(GL_TRIANGLE_STRIP, 4);
    shape(GL_QUADS, 4);
    shape(GL_POLYGON, 5);
    finish("flat");
    glShadeModel(GL_SMOOTH);

    glColor4f(0.25f, 0.5f, 0.75f, 1);
    begin(GL_3D_COLOR);
    glBegin(GL_TRIANGLES);
    glColor4f(1, 0, 0, 1);
    glVertex3f(24, 8, -5);
    glColor4f(0, 1, 0, 1);
    glVertex3f(40, 8, -5);
    glColor4f(0, 0, 1, 0);
    glVertex3f(24, 24, -5);
    glEnd();
    glBegin(GL_LINES);
    glColor4f(1, 0, 0, 1);
    glVertex3f(16, 16, -5);
    glColor4f(0, 1, 0, 1);
    glVertex3f(48, 16, -5);
    glEnd();
    finish("clipped colors");

    glColor4f(0.25f, 0.5f, 0.75f, 1);
    begin(GL_3D_COLOR_TEXTURE);
    square(2, 3, 8, -1);
    finish("texture coordinates");
    glMatrixMode(GL_TEXTURE);
    glScalef(2, 3, 1);
    glMatrixMode(GL_MODELVIEW);
    begin(GL_4D_COLOR_TEXTURE);
    square(2, 3, 8, -1);
    finish("four components and a texture matrix");
    static const GLfloat plane[4] = {0.125f, 0, 0, 1};
    glTexGenfv(GL_S, GL_OBJECT_PLANE, plane);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    glEnable(GL_TEXTURE_GEN_S);
    begin(GL_3D_COLOR_TEXTURE);
    square(2, 3, 8, -1);
    finish("generated coordinates");
    glDisable(GL_TEXTURE_GEN_S);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);

    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    begin(GL_3D);
    square(2, 3, 8, -1);
    shape(GL_TRIANGLES, 3);
    finish("polygon mode line");
    glPolygonMode(GL_FRONT_AND_BACK, GL_POINT);
    begin(GL_3D);
    square(2, 3, 8, -1);
    finish("polygon mode point");
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    glEnable(GL_CULL_FACE);
    begin(GL_2D);
    square(2, 3, 8, -1);
    glCullFace(GL_FRONT);
    square(4, 3, 8, -1);
    finish("culled");
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);

    static const GLfloat position[4] = {0, 0, 1, 0}, half[4] = {0.5f, 0.5f, 0.5f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, position);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, half);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
    glNormal3f(0, 0, 1);
    begin(GL_3D_COLOR);
    square(2, 3, 8, -1);
    glNormal3f(0.6f, 0, 0.8f);
    glBegin(GL_POINTS);
    glVertex3f(1, 1, -1);
    glEnd();
    glEnable(GL_COLOR_MATERIAL);
    glColor3f(1, 0, 0);
    glBegin(GL_POINTS);
    glVertex3f(1, 1, -1);
    glEnd();
    glDisable(GL_COLOR_MATERIAL);
    finish("lit");
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1);
    static const GLfloat green[4] = {0, 1, 0, 1};
    glMaterialfv(GL_BACK, GL_EMISSION, green);
    glNormal3f(0, 0, 1);
    begin(GL_3D_COLOR);
    square(2, 3, 8, -1);
    glFrontFace(GL_CW);
    square(2, 3, 8, -1);
    finish("two sides");
    glFrontFace(GL_CCW);
    glDisable(GL_LIGHTING);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 0);

    static const unsigned char bits[8] = {255}, texels[16];
    glColor3f(0.25f, 0.5f, 1);
    glTexCoord2f(0.5f, 0.25f);
    glRasterPos3f(4, 5, -2);
    begin(GL_3D_COLOR_TEXTURE);
    glDrawPixels(2, 2, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glBitmap(8, 1, 0, 0, 3, 1, bits);
    glCopyPixels(0, 0, 2, 2, GL_COLOR);
    glRasterPos3f(50, 5, -2);
    glDrawPixels(2, 2, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glBitmap(8, 1, 0, 0, 3, 1, bits);
    finish("rectangles");

    static const GLfloat corners[] = {2, 2, 10, 2, 2, 10, 10, 10};
    static const GLubyte order[] = {3, 2, 1};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    begin(GL_2D);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_BYTE, order);
    glDrawArrays(GL_LINE_STRIP, 0, 3);
    finish("arrays");
    glDisableClientState(GL_VERTEX_ARRAY);

    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glPassThrough(9);
    square(1, 1, 2, -3);
    glEndList();
    begin(GL_2D);
    glCallList(list);
    finish("a list");

    glLineStipple(2, 0x5555);
    glEnable(GL_LINE_STIPPLE);
    begin(GL_2D);
    shape(GL_LINE_STRIP, 4);
    finish("stippled strip");
    glDisable(GL_LINE_STIPPLE);

    static const GLboolean flags[4] = {1, 0, 0, 1};
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_EDGE_FLAG_ARRAY);
    glEdgeFlagPointer(0, flags);
    glPolygonMode(GL_FRONT, GL_LINE);
    glPolygonMode(GL_BACK, GL_POINT);
    begin(GL_2D);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_BYTE, order);
    glDisableClientState(GL_EDGE_FLAG_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBegin(GL_POLYGON);
    glEdgeFlag(GL_FALSE);
    glVertex2f(1, 1);
    glEdgeFlag(GL_TRUE);
    glVertex2f(4, 1);
    glVertex2f(40, 4);
    glEdgeFlag(GL_FALSE);
    glVertex2f(1, 4);
    glEnd();
    GLint modes[2] = {0}, flag = 1;
    glGetIntegerv(GL_POLYGON_MODE, modes);
    glGetIntegerv(GL_EDGE_FLAG, &flag);
    glEdgeFlag(GL_TRUE);
    finish("edge flags");
    printf("modes %x %x flag %d\n", modes[0], modes[1], flag);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    static const GLfloat side[4] = {0, 0.6f, 0.8f, 0}, grey[4] = {0.5f, 0.25f, 0.5f, 1};
    static const GLdouble keep_right[4] = {1, 0, 0, -8};
    glEnable(GL_LIGHTING);
    glLightfv(GL_LIGHT0, GL_POSITION, side);
    glMaterialfv(GL_FRONT, GL_SPECULAR, grey);
    glMaterialf(GL_FRONT, GL_SHININESS, 3);
    glNormal3f(0, 0, 1);
    glClipPlane(GL_CLIP_PLANE0, keep_right);
    glMatrixMode(GL_TEXTURE);
    glTranslatef(3, 0, 0);
    glMatrixMode(GL_MODELVIEW);
    glTexCoord2f(0.5f, 0.25f);
    glRasterPos4f(8, 16, -4, 2);
    GLfloat p[4], c[4], t[4], distance;
    GLint valid[2];
    glGetFloatv(GL_CURRENT_RASTER_POSITION, p);
    glGetFloatv(GL_CURRENT_RASTER_COLOR, c);
    glGetFloatv(GL_CURRENT_RASTER_TEXTURE_COORDS, t);
    glGetFloatv(GL_CURRENT_RASTER_DISTANCE, &distance);
    glGetIntegerv(GL_CURRENT_RASTER_POSITION_VALID, valid);
    glEnable(GL_CLIP_PLANE0);
    glRasterPos2f(4, 16);
    glGetIntegerv(GL_CURRENT_RASTER_POSITION_VALID, valid + 1);
    printf("raster (%.2f %.2f %.2f %.2f) (%.3f %.3f %.3f) (%.2f %.2f) %.2f valid %d then %d\n", p[0], p[1], p[2], p[3], c[0], c[1], c[2], t[0],
           t[1], distance, valid[0], valid[1]);
    glDisable(GL_CLIP_PLANE0);
    glDisable(GL_LIGHTING);

    for (int k = 0; k < 1024; ++k) values[k] = -777;
    glFeedbackBuffer(7, GL_2D, values);
    glRenderMode(GL_FEEDBACK);
    square(1, 1, 2, -3);
    int n = glRenderMode(GL_RENDER);
    printf("overflow %d last %d after %.0f error %x\n", n, values[6] != -777, values[7], glGetError());
    offscreen_close();
    return 0;
}
