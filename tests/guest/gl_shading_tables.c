// sdk: 10.6
// Lights, fog, made coordinates, mipmaps, cube maps, volumes and depth in the fixed function, one line of pixels each.
#include "gl_offscreen.h"

enum { SIZE = 8 };
#define COUNT(a) ((int)(sizeof(a) / sizeof(*(a))))

static void show(const char *name)
{
    GLubyte p[SIZE][4];
    glReadPixels(0, 4, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s:", name);
    for (int k = 1; k < SIZE; k += 2) printf(" %x%x%x%x", (p[k][0] + 8) / 17, (p[k][1] + 8) / 17, (p[k][2] + 8) / 17, (p[k][3] + 8) / 17);
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void grid(float z0, float z1)
{
    glBegin(GL_QUAD_STRIP);
    for (int k = 0; k <= 8; ++k) {
        float x = k / 4.f - 1, z = z0 + (z1 - z0) * k / 8;
        glNormal3f(x * .6f, .2f, .8f), glTexCoord3f(k / 8.f, 0, k / 8.f), glFogCoordf(-z), glVertex3f(x, -1, z), glTexCoord3f(k / 8.f, 1, k / 8.f), glVertex3f(x, 1, z);
    }
    glEnd();
}

static void lights(void)
{
    static const GLfloat position[] = {.5f, .5f, 1, 1}, sun[] = {.3f, .2f, 1, 0}, diffuse[] = {.8f, .6f, .4f, 1}, specular[] = {0, .9f, .9f, 1}, ambient[] = {.1f, .1f, .3f, 1}, down[] = {-.4f, -.3f, -1};
    static const GLfloat grey[] = {.7f, .7f, .7f, .5f}, back[] = {.9f, .1f, .1f, 1}, emission[] = {.1f, 0, 0, 1};
    glEnable(GL_LIGHTING), glEnable(GL_LIGHT0);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse), glLightfv(GL_LIGHT0, GL_AMBIENT, ambient), glLightfv(GL_LIGHT0, GL_POSITION, sun);
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, grey), glMaterialfv(GL_BACK, GL_AMBIENT_AND_DIFFUSE, back);
    grid(0, 0), show("a sun");
    glLightfv(GL_LIGHT0, GL_POSITION, position), grid(0, 0), show("a lamp");
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, .5f), glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, .4f), glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, .3f), grid(0, 0), show("attenuated");
    glLightfv(GL_LIGHT0, GL_SPOT_DIRECTION, down), glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 35), glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 4), grid(0, 0), show("a spot");
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 180), glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 0);
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, 1), glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, 0), glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0);
    glLightfv(GL_LIGHT0, GL_SPECULAR, specular), glMaterialfv(GL_FRONT, GL_SPECULAR, specular), glMaterialf(GL_FRONT, GL_SHININESS, 12), grid(0, 0), show("shining");
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, 1), grid(-2, -1), show("a local viewer"), glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, 0);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SEPARATE_SPECULAR_COLOR), grid(0, 0), show("separate"), glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SINGLE_COLOR);
    glMaterialfv(GL_FRONT, GL_EMISSION, emission), grid(0, 0), show("glowing");
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1), glFrontFace(GL_CW), grid(0, 0), show("the back"), glFrontFace(GL_CCW), glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 0);
    glEnable(GL_COLOR_MATERIAL), glColorMaterial(GL_FRONT, GL_DIFFUSE), glColor4f(.1f, .9f, .5f, .8f), grid(0, 0), show("the colour is the material"), glDisable(GL_COLOR_MATERIAL);
    glPushMatrix(), glScalef(1, 1, .5f), grid(0, 0), show("scaled normals"), glEnable(GL_NORMALIZE), grid(0, 0), show("normalized"), glDisable(GL_NORMALIZE);
    glEnable(GL_RESCALE_NORMAL), grid(0, 0), show("rescaled"), glDisable(GL_RESCALE_NORMAL), glPopMatrix();
    glDisable(GL_LIGHTING);
}

static void fogs(void)
{
    static const GLfloat color[] = {.2f, .4f, .8f, 1};
    glMatrixMode(GL_PROJECTION), glLoadIdentity(), glOrtho(-1, 1, -1, 1, 0, 10), glMatrixMode(GL_MODELVIEW);
    glEnable(GL_FOG), glFogfv(GL_FOG_COLOR, color), glColor4f(1, .5f, 0, .5f);
    glFogi(GL_FOG_MODE, GL_LINEAR), glFogf(GL_FOG_START, 2), glFogf(GL_FOG_END, 8), grid(-1, -9), show("linear fog");
    glFogi(GL_FOG_MODE, GL_EXP), glFogf(GL_FOG_DENSITY, .2f), grid(-1, -9), show("exp fog");
    glFogi(GL_FOG_MODE, GL_EXP2), grid(-1, -9), show("exp2 fog");
    glFogi(GL_FOG_COORDINATE_SOURCE, GL_FOG_COORDINATE), grid(-1, -9), show("fog coordinates"), glFogi(GL_FOG_COORDINATE_SOURCE, GL_FRAGMENT_DEPTH);
    glDisable(GL_FOG);
    glMatrixMode(GL_PROJECTION), glLoadIdentity(), glMatrixMode(GL_MODELVIEW);
}

static void coordinates(GLuint *t)
{
    static const struct { const char *name; GLint mode; } modes[] = {{"object linear", GL_OBJECT_LINEAR}, {"eye linear", GL_EYE_LINEAR}, {"sphere map", GL_SPHERE_MAP}};
    static const GLfloat sp[] = {.5f, .1f, 0, .5f}, tp[] = {0, .5f, .3f, .5f};
    GLubyte ramp[16][4];
    for (int k = 0; k < 16; ++k) ramp[k][0] = (GLubyte)(k * 17), ramp[k][1] = (GLubyte)(255 - k * 17), ramp[k][2] = (GLubyte)(k & 1 ? 200 : 50), ramp[k][3] = 255;
    glEnable(GL_TEXTURE_2D), glBindTexture(GL_TEXTURE_2D, t[0]), glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, ramp);
    grid(0, 0), show("a ramp");
    glPushMatrix(), glRotatef(25, 0, 1, 0), glEnable(GL_TEXTURE_GEN_S), glEnable(GL_TEXTURE_GEN_T);
    glTexGenfv(GL_S, GL_OBJECT_PLANE, sp), glTexGenfv(GL_T, GL_OBJECT_PLANE, tp), glTexGenfv(GL_S, GL_EYE_PLANE, sp), glTexGenfv(GL_T, GL_EYE_PLANE, tp);
    for (int k = 0; k < COUNT(modes); ++k) glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, modes[k].mode), glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, modes[k].mode), grid(-.5f, .4f), show(modes[k].name);
    glDisable(GL_TEXTURE_GEN_S), glDisable(GL_TEXTURE_GEN_T), glPopMatrix();
    glMatrixMode(GL_TEXTURE), glTranslatef(.25f, 0, 0), glScalef(.5f, 1, 1), grid(0, 0), show("a texture matrix"), glLoadIdentity(), glMatrixMode(GL_MODELVIEW);
    glBegin(GL_QUADS), glTexCoord4f(0, 0, 0, 1), glVertex2f(-1, -1), glTexCoord4f(2, 0, 0, 2), glVertex2f(1, -1), glTexCoord4f(2, 2, 0, 2), glVertex2f(1, 1), glTexCoord4f(0, 1, 0, 1), glVertex2f(-1, 1), glEnd(), show("projected");
    glDisable(GL_TEXTURE_2D);

    glEnable(GL_TEXTURE_CUBE_MAP), glBindTexture(GL_TEXTURE_CUBE_MAP, t[1]);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    for (int f = 0; f < 6; ++f) {
        GLubyte face[4][4];
        for (int k = 0; k < 4; ++k) face[k][0] = (GLubyte)(f * 51), face[k][1] = (GLubyte)(k * 85), face[k][2] = 0x80, face[k][3] = 255;
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)f, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, face);
    }
    glEnable(GL_TEXTURE_GEN_S), glEnable(GL_TEXTURE_GEN_T), glEnable(GL_TEXTURE_GEN_R);
    for (int k = 0; k < 2; ++k) {
        GLint mode = k ? GL_NORMAL_MAP : GL_REFLECTION_MAP;
        glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, mode), glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, mode), glTexGeni(GL_R, GL_TEXTURE_GEN_MODE, mode), grid(-.8f, .3f), show(k ? "normal map" : "reflection map");
    }
    glDisable(GL_TEXTURE_GEN_S), glDisable(GL_TEXTURE_GEN_T), glDisable(GL_TEXTURE_GEN_R);
    for (int f = 0; f < 6; ++f) {
        GLfloat d[3] = {.4f, .3f, .2f};
        char name[32];
        d[f / 2] = f & 1 ? -1 : 1;
        glBegin(GL_QUADS), glTexCoord3fv(d), glVertex2f(-1, -1), glVertex2f(1, -1), glVertex2f(1, 1), glVertex2f(-1, 1), glEnd(), snprintf(name, sizeof(name), "cube face %d", f), show(name);
    }
    glDisable(GL_TEXTURE_CUBE_MAP);

    glEnable(GL_TEXTURE_3D), glBindTexture(GL_TEXTURE_3D, t[2]);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 1, 1, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, ramp), grid(0, 0), show("a volume");
    glDisable(GL_TEXTURE_3D);
}

static void levels(GLuint t)
{
    glEnable(GL_TEXTURE_2D), glBindTexture(GL_TEXTURE_2D, t);
    static GLubyte pixels[64 * 64 * 4];
    for (int l = 0, size = 64; size; ++l, size /= 2) {
        for (int k = 0; k < size * size; ++k) pixels[4 * k] = (GLubyte)(l * 36), pixels[4 * k + 1] = (GLubyte)(255 - l * 36), pixels[4 * k + 2] = 0, pixels[4 * k + 3] = 255;
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
    static const GLint filters[] = {GL_NEAREST, GL_LINEAR, GL_NEAREST_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_NEAREST, GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR_MIPMAP_LINEAR};
    char name[32];
    for (int k = 0; k < COUNT(filters); ++k) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filters[k]), grid(0, 0), snprintf(name, sizeof(name), "filter %x", filters[k]), show(name);
    glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, 1.5f), grid(0, 0), show("a bias of the unit"), glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, 0);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, -1), grid(0, 0), show("a bias of the texture"), glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, 0);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_LOD, 5), grid(0, 0), show("least level 5"), glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_LOD, -1000);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 4), grid(0, 0), show("base level 4"), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1), grid(0, 0), show("greatest level 1"), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
    for (int k = 0; k < 64 * 64; ++k) memset(pixels + 4 * k, k & 1 ? 255 : 0, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, 1), glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels), grid(0, 0), show("made levels");
    glDisable(GL_TEXTURE_2D);
}

static void depths(void)
{
    static const GLenum functions[] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    char name[32];
    for (int k = 0; k < COUNT(functions); ++k) {
        glEnable(GL_DEPTH_TEST), glDepthFunc(GL_ALWAYS), glColor4f(0, 0, 1, 1), grid(0, 0);
        glDepthFunc(functions[k]), glColor4f(1, 1, 0, 1), grid(-.7f, .7f), snprintf(name, sizeof(name), "depth %x", functions[k]), show(name);
        glDisable(GL_DEPTH_TEST), glEnable(GL_ALPHA_TEST), glAlphaFunc(functions[k], .5f), glBegin(GL_QUADS);
        glColor4f(1, 1, 1, 0), glVertex2f(-1, -1), glColor4f(1, 1, 1, 1), glVertex2f(1, -1), glVertex2f(1, 1), glColor4f(1, 1, 1, 0), glVertex2f(-1, 1), glEnd();
        glDisable(GL_ALPHA_TEST), snprintf(name, sizeof(name), "alpha %x", functions[k]), show(name);
    }
    glEnable(GL_DEPTH_TEST), glDepthFunc(GL_LESS), glColor4f(0, 0, 1, 1), grid(0, 0);
    glEnable(GL_POLYGON_OFFSET_FILL), glPolygonOffset(0, -4), glColor4f(1, 1, 0, 1), grid(0, 0), show("polygon offset"), glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthRange(.5, 1), glColor4f(0, 0, 1, 1), grid(-1, 1), glDepthRange(0, .5), glColor4f(0, 1, 0, 1), grid(1, -1), show("depth ranges"), glDepthRange(0, 1);
    glDisable(GL_DEPTH_TEST), glEnable(GL_CLIP_PLANE0), glClipPlane(GL_CLIP_PLANE0, (GLdouble[]){1, 0, 0, .1}), grid(0, 0), show("a clip plane"), glDisable(GL_CLIP_PLANE0);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    GLuint t[4];
    glDisable(GL_DITHER), glGenTextures(4, t), glClearColor(0, 0, 0, 0);
    lights(), fogs(), coordinates(t), levels(t[3]), depths();
    offscreen_close();
    return 0;
}
