// sdk: 10.6
// GL_ARB_vertex_blend: several model view matrices weighted per vertex.
// Not compared, because Apple's differs from the extension: raster positions (blended like vertices) and
// weight arrays with fewer weights than units (the others are zero).
#include "gl_offscreen.h"

static const GLenum modes[4] = {GL_MODELVIEW0_ARB, GL_MODELVIEW1_ARB, GL_MODELVIEW2_ARB, GL_MODELVIEW3_ARB};

static int integer(GLenum name)
{
    GLint v = -99;
    glGetIntegerv(name, &v);
    return v;
}

static void show(const char *label)
{
    static unsigned char p[32 * 32 * 4];
    int n = 0;
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s:", label);
    for (int k = 0; k < 1024; ++k)
        if ((p[4 * k] | p[4 * k + 1] | p[4 * k + 2]) && ++n < 6) printf(" (%d,%d %d %d %d)", k % 32, k / 32, p[4 * k], p[4 * k + 1], p[4 * k + 2]);
    printf(" %d error %x\n", n, glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

static void point(const char *label)
{
    glBegin(GL_POINTS);
    glVertex2f(0.03, 0.03);
    glEnd();
    show(label);
}

static void weights(int n, float a, float b, float c, float d)
{
    GLfloat w[4] = {a, b, c, d};
    glWeightfvARB(n, w);
}

static void current(const char *label)
{
    GLfloat w[4];
    glGetFloatv(GL_CURRENT_WEIGHT_ARB, w);
    printf("%s %.4f %.4f %.4f %.4f error %x\n", label, w[0], w[1], w[2], w[3], glGetError());
}

int main(void)
{
    static const GLfloat to[4][2] = {{0, 0}, {0.5, 0}, {0, 0.5}, {-0.5, -0.5}};
    GLfloat m[16], values[64];
    void *where;
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    printf("units %d active %d, blend %d unity %d array %d of %d %x %d\n", integer(GL_MAX_VERTEX_UNITS_ARB), integer(GL_ACTIVE_VERTEX_UNITS_ARB),
           glIsEnabled(GL_VERTEX_BLEND_ARB), glIsEnabled(GL_WEIGHT_SUM_UNITY_ARB), glIsEnabled(GL_WEIGHT_ARRAY_ARB),
           integer(GL_WEIGHT_ARRAY_SIZE_ARB), integer(GL_WEIGHT_ARRAY_TYPE_ARB), integer(GL_WEIGHT_ARRAY_STRIDE_ARB));
    current("weights");
    for (int k = -1; k < 6; ++k) {
        glVertexBlendARB(k);
        printf("%d units: error %x active %d\n", k, glGetError(), integer(GL_ACTIVE_VERTEX_UNITS_ARB));
    }
    glMatrixMode(GL_MODELVIEW3_ARB + 1);
    printf("mode error %x\n", glGetError());
    for (int k = 3; k >= 0; --k) {
        glMatrixMode(modes[k]);
        glLoadIdentity();
        glTranslatef(to[k][0], to[k][1], 0);
        glPushMatrix();
        glTranslatef(9, 9, 9);
        glPopMatrix();
    }
    glGetFloatv(GL_MODELVIEW1_ARB, m);
    printf("matrix %g %g %g error %x\n", m[0], m[12], m[13], glGetError());

    glVertexBlendARB(2);
    glEnable(GL_VERTEX_BLEND_ARB);
    point("first weights");
    weights(2, 0.5, 0.5, 0, 0);
    point("halves");
    weights(2, 0.25, 0.75, 0, 0);
    point("quarters");
    weights(2, 1, 1, 0, 0);
    point("two");
    weights(1, 0.75, 0, 0, 0);
    current("one weight");
    point("one weight");
    glEnable(GL_WEIGHT_SUM_UNITY_ARB);
    point("the other is the rest");
    glDisable(GL_WEIGHT_SUM_UNITY_ARB);
    glVertexBlendARB(4);
    weights(4, 0.25, 0.5, 0.25, 0);
    point("four");
    weights(4, 0.25, 0.25, 0, 0.5);
    point("four again");

    glWeightubvARB(2, (const GLubyte[]){64, 191});
    current("ubyte");
    glWeightbvARB(2, (const GLbyte[]){64, 32});
    current("byte");
    glWeightsvARB(2, (const GLshort[]){16384, 8192});
    current("short");
    glWeightivARB(2, (const GLint[]){1 << 30, 1 << 29});
    current("int");
    glWeightdvARB(3, (const GLdouble[]){0.3, 0.7, 0.1});
    current("double");
    glWeightusvARB(2, (const GLushort[]){16384, 49151});
    current("ushort");
    glWeightuivARB(2, (const GLuint[]){1u << 30, 3u << 30});
    current("uint");
    glWeightfvARB(5, values);
    printf("five weights error %x\n", glGetError());

    static const GLfloat at[8] = {-0.5, 0.03, 0.03, 0.03, 0.03, 0.4, -0.5, -0.5};
    static const GLfloat by[8] = {1, 0, 0.5, 0.5, 0, 1, 0.25, 0.75};
    static const GLubyte bytes[16] = {255, 0, 0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 0, 0, 0, 255};
    glVertexBlendARB(2);
    glVertexPointer(2, GL_FLOAT, 0, at);
    glEnableClientState(GL_VERTEX_ARRAY);
    glWeightPointerARB(2, GL_FLOAT, 0, by);
    glEnableClientState(GL_WEIGHT_ARRAY_ARB);
    glGetPointerv(GL_WEIGHT_ARRAY_POINTER_ARB, &where);
    printf("array %d of %d %x %d, %d\n", glIsEnabled(GL_WEIGHT_ARRAY_ARB), integer(GL_WEIGHT_ARRAY_SIZE_ARB), integer(GL_WEIGHT_ARRAY_TYPE_ARB),
           integer(GL_WEIGHT_ARRAY_STRIDE_ARB), where == by);
    glDrawArrays(GL_POINTS, 0, 4);
    show("arrays");
    glBegin(GL_POINTS);
    for (int k = 0; k < 4; ++k) glArrayElement(k);
    glEnd();
    show("elements");
    glFeedbackBuffer(64, GL_3D, values);
    glRenderMode(GL_FEEDBACK);
    glDrawArrays(GL_POINTS, 0, 4);
    int n = glRenderMode(GL_RENDER);
    printf("feedback");
    for (int k = 0; k < n; k += 4) printf(" (%.2f %.2f)", values[k + 1], values[k + 2]);
    printf("\n");
    glVertexBlendARB(4);
    glWeightPointerARB(4, GL_UNSIGNED_BYTE, 0, bytes);
    glDrawArrays(GL_POINTS, 0, 4);
    show("byte arrays");
    glWeightPointerARB(0, GL_FLOAT, 0, by);
    printf("size error %x\n", glGetError());
    glWeightPointerARB(2, GL_LIGHT0, 0, by);
    printf("type error %x\n", glGetError());
    glWeightPointerARB(2, GL_FLOAT, -4, by);
    printf("stride error %x\n", glGetError());
    glDisableClientState(GL_WEIGHT_ARRAY_ARB);
    glDisableClientState(GL_VERTEX_ARRAY);

    glVertexBlendARB(2);
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    weights(2, 0, 1, 0, 0);
    glBegin(GL_POINTS);
    glVertex2f(0.03, 0.03);
    glEnd();
    glEndList();
    weights(2, 1, 0, 0, 0);
    glCallList(list);
    show("list");

    weights(2, 0.5, 0.5, 0, 0);
    glMatrixMode(GL_MODELVIEW1_ARB);
    glLoadIdentity();
    glRotatef(90, 1, 0, 0);
    glMatrixMode(GL_MODELVIEW);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glNormal3f(0, 0, 1);
    point("lit");
    glEnable(GL_NORMALIZE);
    point("lit with normalized normals");
    glDisable(GL_LIGHTING);

    glPushAttrib(GL_TRANSFORM_BIT);
    glVertexBlendARB(3);
    glDisable(GL_VERTEX_BLEND_ARB);
    glPopAttrib();
    printf("popped %d %d\n", integer(GL_ACTIVE_VERTEX_UNITS_ARB), glIsEnabled(GL_VERTEX_BLEND_ARB));
    glPushAttrib(GL_ENABLE_BIT);
    glDisable(GL_VERTEX_BLEND_ARB);
    glPopAttrib();
    printf("popped %d error %x\n", glIsEnabled(GL_VERTEX_BLEND_ARB), glGetError());
    offscreen_close();
    return 0;
}
