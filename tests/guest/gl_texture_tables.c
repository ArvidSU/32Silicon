// sdk: 10.6
// What a texel of each format, wrap mode, environment, blend and stencil operation comes to on screen.
#include "gl_offscreen.h"

enum { SIZE = 8 };
#define COUNT(a) ((int)(sizeof(a) / sizeof(*(a))))

static void quad(float s0, float s1)
{
    glBegin(GL_QUADS);
    glTexCoord2f(s0, 0), glVertex2f(-1, -1), glTexCoord2f(s1, 0), glVertex2f(1, -1), glTexCoord2f(s1, 1), glVertex2f(1, 1), glTexCoord2f(s0, 1), glVertex2f(-1, 1);
    glEnd();
}

static void row(const char *name, int step)
{
    GLubyte p[SIZE][4];
    glReadPixels(0, 4, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s:", name);
    for (int k = step / 2; k < SIZE; k += step) printf(" %x%x%x%x", (p[k][0] + 8) / 17, (p[k][1] + 8) / 17, (p[k][2] + 8) / 17, (p[k][3] + 8) / 17);
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

static void formats(void)
{
    static const struct { const char *name; GLint internal; GLenum format, type; } f[] = {
        {"rgba8 bgra 8888rev", GL_RGBA8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV}, {"rgba8 bgra 8888", GL_RGBA8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8},
        {"rgba8 rgba 8888rev", GL_RGBA8, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8_REV}, {"rgba8 abgr", GL_RGBA8, GL_ABGR_EXT, GL_UNSIGNED_BYTE},
        {"rgb5a1 bgra 1555rev", GL_RGB5_A1, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV}, {"rgb5a1 rgba 5551", GL_RGB5_A1, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1},
        {"rgb5 bgra 1555rev", GL_RGB5, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV}, {"rgb rgb 565", GL_RGB, GL_RGB, GL_UNSIGNED_SHORT_5_6_5},
        {"rgb bgr 565rev", GL_RGB, GL_BGR, GL_UNSIGNED_BYTE}, {"rgb rgb 565rev", GL_RGB, GL_RGB, GL_UNSIGNED_SHORT_5_6_5_REV},
        {"rgba4 rgba 4444", GL_RGBA4, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4}, {"rgba4 bgra 4444rev", GL_RGBA4, GL_BGRA, GL_UNSIGNED_SHORT_4_4_4_4_REV},
        {"rgb10a2 rgba 2101010rev", GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV}, {"r3g3b2 rgb 332", GL_R3_G3_B2, GL_RGB, GL_UNSIGNED_BYTE_3_3_2},
        {"rgba2", GL_RGBA2, GL_RGBA, GL_UNSIGNED_BYTE}, {"rgb16 shorts", GL_RGB16, GL_RGB, GL_UNSIGNED_SHORT}, {"rgba16 shorts", GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT},
        {"alpha8", GL_ALPHA8, GL_ALPHA, GL_UNSIGNED_BYTE}, {"alpha16", GL_ALPHA16, GL_ALPHA, GL_UNSIGNED_SHORT}, {"alpha from rgba", GL_ALPHA, GL_RGBA, GL_UNSIGNED_BYTE},
        {"luminance8", GL_LUMINANCE8, GL_LUMINANCE, GL_UNSIGNED_BYTE}, {"luminance from rgba", GL_LUMINANCE, GL_RGBA, GL_UNSIGNED_BYTE},
        {"luminance16", GL_LUMINANCE16, GL_LUMINANCE, GL_UNSIGNED_SHORT}, {"luminance alpha", GL_LUMINANCE8_ALPHA8, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE},
        {"luminance4 alpha4", GL_LUMINANCE4_ALPHA4, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE}, {"intensity8", GL_INTENSITY8, GL_LUMINANCE, GL_UNSIGNED_BYTE},
        {"intensity from alpha", GL_INTENSITY, GL_ALPHA, GL_UNSIGNED_BYTE}, {"rgba from red", GL_RGBA, GL_RED, GL_UNSIGNED_BYTE}, {"rgb from green", GL_RGB, GL_GREEN, GL_UNSIGNED_BYTE},
        {"rgba from luminance alpha", GL_RGBA, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE}, {"rgb from rgba", GL_RGB, GL_RGBA, GL_UNSIGNED_BYTE}, {"rgba from signed bytes", GL_RGBA, GL_RGBA, GL_BYTE},
        {"4 components", 4, GL_RGBA, GL_UNSIGNED_BYTE}, {"3 components", 3, GL_RGB, GL_UNSIGNED_BYTE}, {"2 components", 2, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE}, {"1 component", 1, GL_LUMINANCE, GL_UNSIGNED_BYTE},
        {"srgb8 alpha8", GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE}, {"sluminance8", GL_SLUMINANCE8, GL_LUMINANCE, GL_UNSIGNED_BYTE},
        {"rgba16f halves", GL_RGBA16F_ARB, GL_RGBA, GL_HALF_FLOAT_ARB}, {"luminance32f", GL_LUMINANCE32F_ARB, GL_LUMINANCE, GL_FLOAT}, {"alpha16f", GL_ALPHA16F_ARB, GL_ALPHA, GL_FLOAT},
    };
    static const GLubyte bytes[64] = {0x91, 0x3a, 0xe4, 0x5c, 0x27, 0xb8, 0x6d, 0xc3, 0x48, 0x9f, 0x13, 0xd6, 0x72, 0x05, 0xfb, 0x84};
    static const GLfloat floats[16] = {.25f, .5f, .75f, 1};
    static const GLushort halves[16] = {0x3400, 0x3800, 0x3a00, 0x3c00, 0x3c00, 0x3a00, 0x3800, 0x3400};
    for (int k = 0; k < COUNT(f); ++k) {
        const void *data = f[k].type == GL_FLOAT ? (const void *)floats : f[k].type == GL_HALF_FLOAT_ARB ? (const void *)halves : bytes;
        glTexImage2D(GL_TEXTURE_2D, 0, f[k].internal, 2, 1, 0, f[k].format, f[k].type, data);
        glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row(f[k].name, 4);
    }
}

static void video(void)
{
    static const GLubyte line[16] = {0x91, 0x3a, 0xe4, 0x5c, 0x27, 0xb8, 0x6d, 0xc3, 0x48, 0x9f, 0x13, 0xd6, 0x72, 0x15, 0xfb, 0x84};
    static const GLenum types[] = {GL_UNSIGNED_SHORT_8_8_APPLE, GL_UNSIGNED_SHORT_8_8_REV_APPLE};
    GLubyte image[8 * 16];
    for (int k = 0; k < 8; ++k) memcpy(image + 16 * k, line, 16);
    for (int k = 0; k < 2; ++k) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 8, 8, 0, GL_YCBCR_422_APPLE, types[k], image);
        glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row(k ? "ycbcr rev" : "ycbcr", 1);
        memset(image, 0x80, 64), glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 4, 8, 4, GL_YCBCR_422_APPLE, types[k], image);
        glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row("a part of it", 1), memcpy(image, image + 64, 64);
    }
}

static void wraps(void)
{
    static const struct { const char *name; GLint mode; } w[] = {{"repeat", GL_REPEAT}, {"clamp", GL_CLAMP}, {"clamp to edge", GL_CLAMP_TO_EDGE},
        {"clamp to border", GL_CLAMP_TO_BORDER}, {"mirrored", GL_MIRRORED_REPEAT}, {"mirror clamp", GL_MIRROR_CLAMP_EXT}, {"mirror clamp to edge", GL_MIRROR_CLAMP_TO_EDGE_EXT}};
    static const GLubyte texels[8] = {255, 0, 0, 255, 0, 0, 255, 255};
    static const GLfloat borders[][4] = {{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 1}, {0, 1, 0, .5f}};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    for (int filter = 0; filter < 2; ++filter)
        for (int k = 0; k < COUNT(w); ++k)
            for (int b = 0; b < (strstr(w[k].name, "border") || (filter && w[k].mode == GL_CLAMP) ? 4 : 1); ++b) {
                char name[64];
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter ? GL_LINEAR : GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter ? GL_LINEAR : GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, w[k].mode), glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borders[b]);
                snprintf(name, sizeof(name), "%s, %s, border %d", filter ? "linear" : "nearest", w[k].name, b);
                glClear(GL_COLOR_BUFFER_BIT), quad(-1.5f, 2.5f), row(name, 1);
            }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
}

static void environments(void)
{
    static const struct { const char *name; GLint mode; } modes[] = {{"replace", GL_REPLACE}, {"modulate", GL_MODULATE}, {"decal", GL_DECAL}, {"blend", GL_BLEND}, {"add", GL_ADD}};
    static const struct { const char *name; GLint mode; } combine[] = {{"replace", GL_REPLACE}, {"modulate", GL_MODULATE}, {"add", GL_ADD}, {"add signed", GL_ADD_SIGNED},
        {"interpolate", GL_INTERPOLATE}, {"subtract", GL_SUBTRACT}, {"dot3 rgb", GL_DOT3_RGB}, {"dot3 rgba", GL_DOT3_RGBA}};
    static const struct { const char *name; GLint internal; } bases[] = {{"rgba", GL_RGBA8}, {"rgb", GL_RGB8}, {"alpha", GL_ALPHA8}, {"luminance", GL_LUMINANCE8}, {"intensity", GL_INTENSITY8}, {"la", GL_LUMINANCE8_ALPHA8}};
    static const GLubyte texel[8] = {200, 100, 50, 150, 200, 100, 50, 150};
    static const GLfloat constant[4] = {.9f, .1f, .5f, .3f};
    char name[64];
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, constant);
    glColor4f(.8f, .6f, .4f, .7f);
    for (int b = 0; b < COUNT(bases); ++b) {
        glTexImage2D(GL_TEXTURE_2D, 0, bases[b].internal, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
        for (int m = 0; m < COUNT(modes); ++m) {
            if (modes[m].mode == GL_DECAL && b > 1) continue;
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, modes[m].mode), snprintf(name, sizeof(name), "%s %s", bases[b].name, modes[m].name);
            glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row(name, 8);
        }
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR), glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE2_RGB, GL_CONSTANT), glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND2_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR), glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int scale = 1; scale <= 4; scale *= 2)
        for (int m = 0; m < COUNT(combine); ++m) {
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, combine[m].mode), glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, m < 6 ? combine[m].mode : GL_REPLACE);
            glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, scale), glTexEnvi(GL_TEXTURE_ENV, GL_ALPHA_SCALE, scale);
            snprintf(name, sizeof(name), "combine %s times %d", combine[m].name, scale), glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row(name, 8);
        }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
}

static void blends(void)
{
    static const GLenum factors[] = {GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA,
        GL_ONE_MINUS_DST_ALPHA, GL_CONSTANT_COLOR, GL_ONE_MINUS_CONSTANT_COLOR, GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA, GL_SRC_ALPHA_SATURATE};
    static const GLenum equations[] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX};
    char name[64];
    glDisable(GL_TEXTURE_2D), glEnable(GL_BLEND);
    glBlendColor(.2f, .4f, .9f, .6f), glClearColor(.3f, .5f, .7f, .4f), glColor4f(.9f, .6f, .2f, .8f);
    for (int k = 0; k < COUNT(factors); ++k) {
        glBlendFunc(factors[k], GL_ZERO), glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), snprintf(name, sizeof(name), "source times %x", factors[k]), row(name, 8);
        if (factors[k] == GL_SRC_ALPHA_SATURATE) continue;
        glBlendFunc(GL_ZERO, factors[k]), glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), snprintf(name, sizeof(name), "destination times %x", factors[k]), row(name, 8);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (int k = 0; k < COUNT(equations); ++k)
        glBlendEquation(equations[k]), glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), snprintf(name, sizeof(name), "equation %x", equations[k]), row(name, 8);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE), glBlendEquationSeparate(GL_FUNC_SUBTRACT, GL_FUNC_ADD), glClear(GL_COLOR_BUFFER_BIT), quad(0, 1), row("separate", 8);
    glBlendEquation(GL_FUNC_ADD), glDisable(GL_BLEND), glClearColor(0, 0, 0, 0);
}

static void stencils(void)
{
    static const struct { const char *name; GLenum op; } ops[] = {{"keep", GL_KEEP}, {"zero", GL_ZERO}, {"replace", GL_REPLACE}, {"incr", GL_INCR}, {"decr", GL_DECR}, {"invert", GL_INVERT},
        {"incr wrap", GL_INCR_WRAP}, {"decr wrap", GL_DECR_WRAP}};
    static const GLint starts[] = {0, 5, 255};
    glEnable(GL_STENCIL_TEST);
    for (int k = 0; k < COUNT(ops); ++k) {
        printf("stencil %s:", ops[k].name);
        for (int s = 0; s < COUNT(starts); ++s) {
            GLubyte v = 0;
            glClearStencil(starts[s]), glClear(GL_STENCIL_BUFFER_BIT), glStencilFunc(GL_ALWAYS, 0x43, 0xff), glStencilOp(GL_KEEP, GL_KEEP, ops[k].op), quad(0, 1);
            glReadPixels(4, 4, 1, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, &v), printf(" %d", v);
        }
        printf("\n");
    }
    glDisable(GL_STENCIL_TEST);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 24, 8)) return 1;
    GLuint t;
    glDisable(GL_DITHER), glDisable(GL_DEPTH_TEST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(1, &t), glBindTexture(GL_TEXTURE_2D, t), glEnable(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glClearColor(0, 0, 0, 0), glColor4f(.2f, .4f, .6f, .8f);
    formats(), video(), wraps(), environments(), blends(), stencils();
    offscreen_close();
    return 0;
}
