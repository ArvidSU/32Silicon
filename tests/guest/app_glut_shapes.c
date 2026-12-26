// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIZE = 200 };
static unsigned char pixels[SIZE * SIZE * 4];

static void begin(void)
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

/* what a shape covers, in percent, where, and how light its two halves are */
static void end(const char *name)
{
    int count = 0, x0 = SIZE, y0 = SIZE, x1 = -1, y1 = -1;
    long left = 0, right = 0, nl = 0, nr = 0;
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x) {
            unsigned char *p = pixels + 4 * (y * SIZE + x);
            if (!p[2]) continue;
            count++;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            if (x < SIZE / 2) left += p[0], nl++;
            else right += p[0], nr++;
        }
    printf("%s: covers %.1f box %d %d %d %d light %d %s\n", name, 100.0 * count / (SIZE * SIZE), x0, y0, x1, y1, nl && left / nl > 40, left * nr > right * nl * 1.05 ? "from the left" : right * nl > left * nr * 1.05 ? "from the right" : "even");
    if (glGetError()) printf("gl error\n");
}

#define SHAPE(what) (begin(), what, end(#what))

static void draw(void)
{
    const GLfloat place[] = {1, 1, 2, 0}, blue[] = {0, 0, 1, 1}, red[] = {1, 0, 0, 1};
    glViewport(0, 0, SIZE, SIZE);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-2, 2, -2, 2, -4, 4);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, place);
    glRotatef(30, 1, 0.5, 0.2);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glMaterialfv(GL_FRONT, GL_EMISSION, blue);
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, red);
    SHAPE(glutSolidSphere(1.5, 24, 16));
    SHAPE(glutSolidCone(1, 1.8, 20, 5));
    SHAPE(glutSolidCube(1.5));
    SHAPE(glutSolidTorus(0.4, 1.2, 12, 24));
    SHAPE(glutSolidDodecahedron());
    SHAPE(glutSolidTeapot(1));
    SHAPE(glutSolidOctahedron());
    SHAPE(glutSolidTetrahedron());
    SHAPE(glutSolidIcosahedron());
    glDisable(GL_LIGHTING);
    glColor3f(0, 0, 1);
    SHAPE(glutWireSphere(1.5, 12, 8));
    SHAPE(glutWireCone(1, 1.8, 10, 5));
    SHAPE(glutWireCube(1.5));
    SHAPE(glutWireTorus(0.4, 1.2, 8, 12));
    SHAPE(glutWireDodecahedron());
    SHAPE(glutWireTeapot(1));
    SHAPE(glutWireOctahedron());
    SHAPE(glutWireTetrahedron());
    SHAPE(glutWireIcosahedron());
    glColor3f(1, 1, 1);

    glLoadIdentity();
    begin();
    glRasterPos2f(-1.8, 0);
    for (const char *s = "Agj|"; *s; ++s) glutBitmapCharacter(GLUT_BITMAP_TIMES_ROMAN_24, *s);
    GLfloat at[4];
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    end("bitmap text");
    printf("moved to %g %g\n", at[0], at[1]);
    begin();
    glPushMatrix();
    glScalef(0.01, 0.01, 1);
    glutStrokeCharacter(GLUT_STROKE_ROMAN, 'H');
    glutStrokeCharacter(GLUT_STROKE_MONO_ROMAN, 'g');
    GLfloat m[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, m);
    glPopMatrix();
    end("stroke text");
    printf("moved to %.4f %.4f\n", m[12], m[13]);
    exit(0);
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE | GLUT_DEPTH);
    glutInitWindowSize(SIZE, SIZE);
    glutCreateWindow("shapes");
    glutDisplayFunc(draw);
    glutMainLoop();
    return 0;
}
