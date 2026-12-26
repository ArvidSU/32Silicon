// sdk: 10.6
// A program for one stage only: the fixed function does the other one, with all of its state.
#include "gl_offscreen.h"

enum { SIZE = 32 };

static void pixel(const char *name, int x, int y)
{
    GLubyte p[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s %02x%02x%02x%02x", name, p[0], p[1], p[2], p[3]);
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

static GLuint texture(int unit, GLubyte r, GLubyte g, GLubyte b, GLubyte a)
{
    GLubyte image[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) {
        image[4 * k] = k % 4 < 2 ? r : 255 - r, image[4 * k + 1] = g, image[4 * k + 2] = b, image[4 * k + 3] = a;
    }
    GLuint t;
    glGenTextures(1, &t);
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glActiveTexture(GL_TEXTURE0);
    return t;
}

static GLuint program(const char *vertex, const char *fragment)
{
    GLuint p = glCreateProgram();
    const char *text[2] = {vertex, fragment};
    for (int k = 0; k < 2; ++k) {
        if (!text[k]) continue;
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &text[k], NULL);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint linked;
    glGetProgramiv(p, GL_LINK_STATUS, &linked);
    if (!linked) printf("a program does not link\n");
    return p;
}

static void arb(GLenum target, GLuint name, const char *text)
{
    glBindProgramARB(target, name);
    glProgramStringARB(target, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
    glEnable(target);
}

static void quad(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    for (int k = 0; k < 4; ++k) {
        float x = k == 1 || k == 2, y = k > 1;
        glNormal3f(0, 0, 1);
        glMultiTexCoord2f(GL_TEXTURE0, x, y);
        glMultiTexCoord2f(GL_TEXTURE1, y, x);
        glVertex3f(2 * x - 1, 2 * y - 1, -.5f);
    }
    glEnd();
}

static void light(int on)
{
    static const GLfloat green[] = {0, 1, 0, 1}, red[] = {.5f, 0, 0, 1}, blue[] = {0, 0, 1, 1}, ahead[] = {0, 0, 1, 0};
    if (!on) {
        glDisable(GL_LIGHTING);
        return;
    }
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, green);
    glLightfv(GL_LIGHT0, GL_AMBIENT, red);
    glLightfv(GL_LIGHT0, GL_SPECULAR, blue);
    glLightfv(GL_LIGHT0, GL_POSITION, ahead);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, (GLfloat[]){1, 1, 1, 1});
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, (GLfloat[]){1, 1, 1, 1});
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 1);
}

static void vertices(const char *kind)
{
    char name[80];
    light(1);
    quad();
    snprintf(name, sizeof(name), "%s: lit", kind), pixel(name, 16, 16);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SEPARATE_SPECULAR_COLOR);
    quad();
    snprintf(name, sizeof(name), "%s: lit, separate specular", kind), pixel(name, 16, 16);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SINGLE_COLOR);
    light(0);
    glEnable(GL_CLIP_PLANE0);
    glClipPlane(GL_CLIP_PLANE0, (GLdouble[]){1, 0, 0, 0});
    quad();
    snprintf(name, sizeof(name), "%s: clipped", kind), pixel(name, 8, 16);
    snprintf(name, sizeof(name), "%s: not clipped", kind), pixel(name, 24, 16);
    glDisable(GL_CLIP_PLANE0);
    light(1);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1);
    glMaterialfv(GL_BACK, GL_AMBIENT_AND_DIFFUSE, (GLfloat[]){1, .5f, 0, 1});
    glFrontFace(GL_CW);
    quad();
    snprintf(name, sizeof(name), "%s: the back", kind), pixel(name, 16, 16);
    glFrontFace(GL_CCW);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 0);
    light(0);
    glShadeModel(GL_FLAT);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0), glVertex2f(-1, -1), glColor3f(0, 1, 0), glVertex2f(1, -1), glColor3f(0, 0, 1), glVertex2f(0, 1);
    glEnd();
    snprintf(name, sizeof(name), "%s: flat", kind), pixel(name, 16, 16);
    glShadeModel(GL_SMOOTH);
    glColor4f(1, .5f, .25f, 1);
    glPointSize(8);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_POINTS);
    glVertex2f(0, 0);
    glEnd();
    snprintf(name, sizeof(name), "%s: a point", kind), pixel(name, 13, 13);
    glPointSize(1);
}

static void coordinates(const char *kind)
{
    char name[80];
    quad();
    snprintf(name, sizeof(name), "%s: coordinates", kind), pixel(name, 24, 8);
    glMatrixMode(GL_TEXTURE);
    glScalef(.5f, 1, 1);
    quad();
    snprintf(name, sizeof(name), "%s: a texture matrix", kind), pixel(name, 24, 8);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    glTexGenfv(GL_S, GL_OBJECT_PLANE, (GLfloat[]){0, 0, 0, .25f});
    glEnable(GL_TEXTURE_GEN_S);
    quad();
    snprintf(name, sizeof(name), "%s: made coordinates", kind), pixel(name, 24, 8);
    glDisable(GL_TEXTURE_GEN_S);
}

static void fragments(const char *kind)
{
    char name[80];
    texture(0, 255, 128, 64, 128);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    quad();
    snprintf(name, sizeof(name), "%s: modulated", kind), pixel(name, 8, 8);
    snprintf(name, sizeof(name), "%s: modulated, right", kind), pixel(name, 24, 8);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    quad();
    snprintf(name, sizeof(name), "%s: replaced", kind), pixel(name, 8, 8);
    texture(1, 0, 255, 0, 255);
    glActiveTexture(GL_TEXTURE1);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    quad();
    snprintf(name, sizeof(name), "%s: two textures", kind), pixel(name, 8, 8);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 0);
    glFogf(GL_FOG_END, 1);
    glFogfv(GL_FOG_COLOR, (GLfloat[]){1, 1, 1, 1});
    quad();
    snprintf(name, sizeof(name), "%s: in fog", kind), pixel(name, 8, 8);
    glDisable(GL_FOG);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, .75f);
    quad();
    snprintf(name, sizeof(name), "%s: fails the alpha test", kind), pixel(name, 8, 8);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_COLOR_SUM);
    quad();
    snprintf(name, sizeof(name), "%s: colour sum", kind), pixel(name, 8, 8);
    glDisable(GL_COLOR_SUM);
    quad();
    snprintf(name, sizeof(name), "%s: a plain colour", kind), pixel(name, 8, 8);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);

    glColor4f(1, .5f, .25f, 1);
    glUseProgram(program(NULL, "void main() { gl_FragColor = gl_Color + vec4(0.0, 0.0, 0.0, 0.0); }"));
    vertices("a fragment shader");
    glUseProgram(program(NULL, "void main() { gl_FragColor = vec4(gl_SecondaryColor.rgb, 1.0); }"));
    light(1);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SEPARATE_SPECULAR_COLOR);
    quad();
    pixel("a fragment shader: the specular part", 16, 16);
    glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SINGLE_COLOR);
    light(0);
    glUseProgram(program(NULL, "void main() { gl_FragColor = vec4(gl_TexCoord[0].st, gl_TexCoord[1].s, 1.0); }"));
    coordinates("a fragment shader");
    glUseProgram(program(NULL, "uniform sampler2D t; void main() { gl_FragColor = texture2D(t, gl_TexCoord[0].st); }"));
    texture(0, 255, 128, 64, 128);
    coordinates("a fragment shader that samples");
    glEnable(GL_FOG);
    glUseProgram(program(NULL, "void main() { gl_FragColor = vec4(gl_FogFragCoord); }"));
    quad();
    pixel("a fragment shader: the fog coordinate", 16, 16);
    glFogi(GL_FOG_COORD_SRC, GL_FOG_COORD);
    glFogCoordf(.25f);
    quad();
    pixel("a fragment shader: a given fog coordinate", 16, 16);
    glFogi(GL_FOG_COORD_SRC, GL_FRAGMENT_DEPTH);
    glDisable(GL_FOG);
    glUseProgram(0);

    arb(GL_FRAGMENT_PROGRAM_ARB, 1, "!!ARBfp1.0\nMOV result.color, fragment.color;\nEND\n");
    vertices("an ARB fragment program");
    arb(GL_FRAGMENT_PROGRAM_ARB, 2, "!!ARBfp1.0\nMOV result.color, fragment.texcoord[0];\nMOV result.color.b, fragment.texcoord[1].x;\nEND\n");
    coordinates("an ARB fragment program");
    glDisable(GL_FRAGMENT_PROGRAM_ARB);

    const char *given = "void main() { gl_Position = ftransform(); gl_FrontColor = vec4(0.5, 1.0, 0.5, 1.0); gl_FrontSecondaryColor = vec4(0.25);"
                        " gl_TexCoord[0] = gl_MultiTexCoord0; gl_TexCoord[1] = gl_MultiTexCoord1; gl_FogFragCoord = 0.5; }";
    glUseProgram(program(given, NULL));
    fragments("a vertex shader");
    glShadeModel(GL_FLAT);
    glUseProgram(program("void main() { gl_Position = ftransform(); gl_FrontColor = gl_Color; }", "void main() { gl_FragColor = gl_Color; }"));
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0), glVertex2f(-1, -1), glColor3f(0, 1, 0), glVertex2f(1, -1), glColor3f(0, 0, 1), glVertex2f(0, 1);
    glEnd();
    pixel("two shaders: flat", 16, 16);
    glShadeModel(GL_SMOOTH);
    glUseProgram(0);
    arb(GL_VERTEX_PROGRAM_ARB, 3, "!!ARBvp1.0\nPARAM m[4] = { state.matrix.mvp };\nDP4 result.position.x, m[0], vertex.position;\n"
                                  "DP4 result.position.y, m[1], vertex.position;\nDP4 result.position.z, m[2], vertex.position;\n"
                                  "DP4 result.position.w, m[3], vertex.position;\nMOV result.color, {0.5, 1, 0.5, 1};\nMOV result.color.secondary, {.25, .25, .25, 0};\n"
                                  "MOV result.texcoord[0], vertex.texcoord[0];\nMOV result.texcoord[1], vertex.texcoord[1];\nMOV result.fogcoord, {.5, 0, 0, 0};\nEND\n");
    fragments("an ARB vertex program");
    glDisable(GL_VERTEX_PROGRAM_ARB);
    offscreen_close();
    return 0;
}
