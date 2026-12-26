// sdk: 10.6
// Depth textures: what each GL_DEPTH_TEXTURE_MODE gives the fixed function and shaders, with and without comparison.
#include "gl_offscreen.h"

enum { SIZE = 8 };

static void pixel(const char *name, const char *mode)
{
    GLubyte p[4];
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s, %s: %02x%02x%02x%02x", mode, name, p[0], p[1], p[2], p[3]);
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

static GLuint program(const char *fragment)
{
    GLuint p = glCreateProgram(), s = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(s, 1, &fragment, NULL);
    glCompileShader(s);
    glAttachShader(p, s);
    glLinkProgram(p);
    return p;
}

static void draw(float r)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    glTexCoord3f(0, 0, r), glVertex2f(-1, -1), glTexCoord3f(1, 0, r), glVertex2f(1, -1), glTexCoord3f(1, 1, r), glVertex2f(1, 1), glTexCoord3f(0, 1, r), glVertex2f(-1, 1);
    glEnd();
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    static const GLenum modes[] = {GL_LUMINANCE, GL_INTENSITY, GL_ALPHA};
    static const char *const names[] = {"luminance", "intensity", "alpha"};
    GLfloat depth[16];
    for (int k = 0; k < 16; ++k) depth[k] = .4f;
    GLuint t, plain = program("uniform sampler2D t; void main() { gl_FragColor = texture2D(t, gl_TexCoord[0].st); }"),
              shadow = program("uniform sampler2DShadow t; void main() { gl_FragColor = shadow2D(t, gl_TexCoord[0].stp); }");
    glGenTextures(1, &t), glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 4, 4, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depth);
    glColor4f(1, .8f, .6f, .8f);
    glClearColor(0, 0, 0, 0);
    for (int m = 0; m < 3; ++m) {
        glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_TEXTURE_MODE, (GLint)modes[m]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE), draw(0), pixel("fixed, modulate", names[m]);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE), draw(0), pixel("fixed, replace", names[m]);
        glUseProgram(plain), draw(0), pixel("texture2D", names[m]), glUseProgram(0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        draw(.3f), pixel("fixed, compared, nearer", names[m]);
        draw(.5f), pixel("fixed, compared, farther", names[m]);
        glUseProgram(shadow), draw(.3f), pixel("shadow2D, nearer", names[m]);
        draw(.5f), pixel("shadow2D, farther", names[m]), glUseProgram(0);
        glDisable(GL_TEXTURE_2D);
    }
    static const GLenum formats[] = {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT32, 0x8CAC /* GL_DEPTH_COMPONENT32F */};
    static const char *const bits[] = {"16 bits", "24 bits", "32 bits", "a float"};
    for (int k = 0; k < 16; ++k) depth[k] = 1;
    glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_TEXTURE_MODE, GL_LUMINANCE);
    for (int m = 0; m < 4; ++m) {
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)formats[m], 4, 4, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depth);
        glEnable(GL_TEXTURE_2D), draw(1.5f), pixel("fixed, past the far end", bits[m]), glDisable(GL_TEXTURE_2D);
        glUseProgram(shadow), draw(1.5f), pixel("shadow2D, past the far end", bits[m]), glUseProgram(0);
    }
    offscreen_close();
    return 0;
}
