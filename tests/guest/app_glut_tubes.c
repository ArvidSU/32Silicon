// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <GLUT/glsmap.h>
#include <GLUT/tube.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIZE = 200 };
static unsigned char pixels[SIZE * SIZE * 4];

static void begin(void)
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void end(const char *name)
{
    int count = 0, x0 = SIZE, y0 = SIZE, x1 = -1, y1 = -1;
    long light = 0;
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x) {
            unsigned char *p = pixels + 4 * (y * SIZE + x);
            if (!p[2]) continue;
            count++;
            light += p[0];
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    printf("%s: covers %.0f box %d %d %d %d lit %d\n", name, 100.0 * count / (SIZE * SIZE), x0 / 2, y0 / 2, x1 / 2, y1 / 2, count && light / count > 100 && light / count < 250);
    if (glGetError()) printf("gl error\n");
}

static void tubes(void)
{
    gleDouble path[6][3] = {{-2, 1, 0}, {-1.5, 0.5, 0}, {0, -1, 0}, {1, 1, 0}, {1.6, -1, 0}, {2, -2, 0}};
    gleDouble radius[6] = {0.1, 0.1, 0.4, 0.2, 0.3, 0.3};
    gleDouble square[5][2] = {{-0.2, -0.2}, {0.2, -0.2}, {0.2, 0.2}, {-0.2, 0.2}, {-0.2, -0.2}};
    gleDouble sides[5][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    gleDouble up[3] = {0, 1, 0.3}, axis[3] = {0, 0, 1}, twist[6] = {0, 0, 30, 60, 90, 90};
    float colors[6][3] = {{1, 0, 1}, {0, 0, 1}, {1, 0, 1}, {0, 0, 1}, {1, 0, 1}, {1, 0, 1}};
    const char *joins[] = {"raw", "angle", "cut", "round"};
    char name[80];
    printf("join %x slices %d\n", gleGetJoinStyle(), gleGetNumSlices());
    for (int j = 1; j <= 4; ++j)
        for (int cap = 0; cap < 2; ++cap) {
            gleSetJoinStyle(j | TUBE_NORM_EDGE | (cap ? TUBE_JN_CAP : 0));
            snprintf(name, sizeof(name), "cylinder %s %d", joins[j - 1], cap);
            begin();
            glePolyCylinder(6, path, NULL, 0.3);
            end(name);
            snprintf(name, sizeof(name), "cone %s %d", joins[j - 1], cap);
            begin();
            glePolyCone(6, path, NULL, radius);
            end(name);
            snprintf(name, sizeof(name), "extrusion %s %d", joins[j - 1], cap);
            begin();
            gleExtrusion(5, square, sides, up, 6, path, NULL);
            end(name);
        }
    printf("join %x\n", gleGetJoinStyle());
    gleSetJoinStyle(TUBE_JN_ANGLE | TUBE_NORM_FACET | TUBE_JN_CAP | TUBE_CONTOUR_CLOSED);
    begin();
    gleTwistExtrusion(4, square, sides, up, 6, path, NULL, twist);
    end("twist");
    gleSetNumSlices(8);
    begin();
    gleHelicoid(0.2, 1, 0, -1, 0.5, NULL, NULL, 0, 1080);
    end("helicoid");
    begin();
    gleToroid(0.2, 1, 0, -1, 0.5, NULL, NULL, 0, 1080);
    end("toroid");
    begin();
    gleSpiral(5, square, sides, axis, 1.2, -0.2, 0, 0.3, NULL, NULL, 0, 720);
    end("spiral");
    begin();
    gleLathe(5, square, sides, axis, 1.2, -0.2, 0, 0.3, NULL, NULL, 0, 720);
    end("lathe");
    begin();
    gleScrew(5, square, sides, up, -1, 1, 360);
    end("screw");
    glDisable(GL_LIGHTING);
    begin();
    glePolyCylinder(6, path, colors, 0.3);
    end("colored");
    printf("slices %d join %x\n", gleGetNumSlices(), gleGetJoinStyle());
}

static int views, lights, order;
static void draw_view(int view, void *context)
{
    views += context == &views;
    order = order * 10 + view;
    glColor3f(0, 0, 1);
    glBegin(GL_QUADS);
    glVertex3f(-50, -50, -10);
    glVertex3f(50, -50, -10);
    glVertex3f(50, 50, -10);
    glVertex3f(-50, 50, -10);
    glEnd();
}
static void place_lights(int view, void *context) { lights += context == &views; }

static void spheres(void)
{
    SphereMap *map = smapCreateSphereMap(NULL);
    GLfloat v[3] = {9, 9, 9}, w[3] = {9, 9, 9}, st[2] = {9, 9};
    GLint a = -1, b = -1;
    GLuint names[6] = {9, 9, 9, 9, 9, 9};
    smapGetEyeVector(map, v);
    smapGetUpVector(map, w);
    printf("eye %g %g %g up %g %g %g", v[0], v[1], v[2], w[0], w[1], w[2]);
    smapGetObjectVector(map, v);
    smapGetNearFar(map, &w[0], &w[1]);
    printf(" object %g %g %g near %g far %g\n", v[0], v[1], v[2], w[0], w[1]);
    smapGetSphereMapOrigin(map, &a, &b);
    printf("origin %d %d", a, b);
    smapGetViewOrigin(map, &a, &b);
    printf(" view %d %d", a, b);
    smapGetSphereMapTexDim(map, &a);
    smapGetViewTexDim(map, &b);
    SphereMapFlags flags = 0;
    void *context = NULL;
    smapGetFlags(map, &flags);
    smapGetContextData(map, &context);
    printf(" dimensions %d %d flags %x\n", a, b, flags);
    smapGetSphereMapTexObj(map, &names[0]);
    smapGetViewTexObj(map, &names[1]);
    printf("textures %u %u context %d\n", names[0], names[1], context != NULL);
    GLfloat rays[][3] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {0.6, 0, 0.8}, {0, 0, -0.99f}, {-0.6, 0.48, -0.64}};
    for (int k = 0; k < 6; ++k) {
        smapRvecToSt(rays[k], st);
        smapStToRvec(st, v);
        printf("ray %g %g %g: %.4f %.4f back %.3f %.3f %.3f\n", rays[k][0], rays[k][1], rays[k][2], st[0], st[1], fabsf(v[0]), fabsf(v[1]), v[2] > 0.5 ? 1.0 : v[2] < -0.5 ? -1.0 : 0.0);
    }
    GLuint made[7];
    glGenTextures(7, made);
    for (int k = 0; k < 7; ++k) {
        glBindTexture(GL_TEXTURE_2D, made[k]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    smapSetSphereMapTexObj(map, made[0]);
    smapSetViewTexObjs(map, made + 1);
    smapSetSphereMapTexDim(map, 64);
    smapSetViewTexDim(map, 64);
    smapSetNearFar(map, 1, 100);
    smapSetEye(map, 0, 0, 5);
    smapSetObject(map, 0, 0, 0);
    smapSetUp(map, 0, 1, 0);
    smapSetContextData(map, &views);
    smapSetDrawViewFunc(map, draw_view);
    smapSetPositionLightsFunc(map, place_lights);
    smapGenSphereMap(map);
    printf("views %d lights %d order %06d\n", views, lights, order);
    glBindTexture(GL_TEXTURE_2D, made[0]);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &a);
    static unsigned char image[64 * 64 * 4];
    memset(image, 0, sizeof(image));
    if (a == 64) glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    for (int k = 1; k < 7; ++k) {
        static unsigned char seen[64 * 64 * 4];
        glBindTexture(GL_TEXTURE_2D, made[k]);
        memset(seen, 0, sizeof(seen));
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, seen);
        printf("view %d: middle %d top %d bottom %d left %d right %d\n", k - 1, seen[4 * (32 * 64 + 32) + 2] > 128, seen[4 * (62 * 64 + 32) + 2] > 128,
               seen[4 * (2 * 64 + 32) + 2] > 128, seen[4 * (32 * 64 + 2) + 2] > 128, seen[4 * (32 * 64 + 62) + 2] > 128);
    }
    printf("map %d middle %d edge %d corner %d\n", a, image[4 * (32 * 64 + 32) + 2] > 128, image[4 * (32 * 64 + 3) + 2] > 128, image[2] > 128);
    if (glGetError()) printf("gl error\n");
    smapDestroySphereMap(map);
}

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
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, blue);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, red);
    tubes();
    spheres();
    exit(0);
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE | GLUT_DEPTH);
    glutInitWindowSize(SIZE, SIZE);
    glutCreateWindow("tubes");
    glutDisplayFunc(draw);
    glutMainLoop();
    return 0;
}
