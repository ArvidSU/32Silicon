// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the first thing drawn with a new texture has to show */
static void look(const char *name)
{
    unsigned char p[4] = {0};
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s: %d %d %d error %x\n", name, p[0] > 100, p[1] > 100, p[2] > 100, glGetError());
}

static void quad(void)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(-1, -1);
    glTexCoord2f(1, 0);
    glVertex2f(1, -1);
    glTexCoord2f(1, 1);
    glVertex2f(1, 1);
    glTexCoord2f(0, 1);
    glVertex2f(-1, 1);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

int main(int argc, char **argv)
{
    static unsigned char pixels[64 * 64 * 4];
    static const int formats[] = {GL_RGB, GL_RGB8, GL_RGBA, GL_LUMINANCE, GL_LUMINANCE_ALPHA, GL_INTENSITY, GL_ALPHA};
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_DEPTH);
    glutInitWindowSize(64, 64);
    glutCreateWindow("first");
    glViewport(0, 0, 64, 64);
    memset(pixels, 200, sizeof(pixels));
    glColor4f(1, 1, 1, 1);
    for (int k = 0; k < 7; ++k) {
        GLuint name;
        char text[40];
        glGenTextures(1, &name);
        glBindTexture(GL_TEXTURE_2D, name);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, formats[k], 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        quad();
        snprintf(text, sizeof(text), "format %x", formats[k]);
        look(text);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        for (int level = 1, size = 32; size; ++level, size /= 2)
            glTexImage2D(GL_TEXTURE_2D, level, formats[k], size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        quad();
        look("  with its smaller levels");
    }
    static const struct {
        GLenum target;
        const char *name;
        int w, h, d, level, format;
    } asked[] = {{GL_PROXY_TEXTURE_2D, "2d", 256, 128, 1, 0, GL_RGBA}, {GL_PROXY_TEXTURE_2D, "2d, far too large", 1 << 20, 16, 1, 0, GL_RGBA},
                 {GL_PROXY_TEXTURE_2D, "2d, level 1", 64, 32, 1, 1, GL_RGB}, {GL_PROXY_TEXTURE_1D, "1d", 64, 1, 1, 0, GL_RGBA},
                 {GL_PROXY_TEXTURE_3D, "3d", 32, 16, 8, 0, GL_RGBA}, {GL_PROXY_TEXTURE_3D, "3d, far too large", 1 << 15, 1 << 15, 1 << 15, 0, GL_RGBA},
                 {GL_PROXY_TEXTURE_CUBE_MAP, "cube", 64, 64, 1, 0, GL_RGBA}, {GL_PROXY_TEXTURE_RECTANGLE_ARB, "rectangle", 100, 50, 1, 0, GL_RGBA}};
    for (int k = 0; k < 8; ++k) {
        GLint w = -1, h = -1, d = -1;
        if (asked[k].target == GL_PROXY_TEXTURE_3D)
            glTexImage3D(asked[k].target, asked[k].level, asked[k].format, asked[k].w, asked[k].h, asked[k].d, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        else if (asked[k].target == GL_PROXY_TEXTURE_1D)
            glTexImage1D(asked[k].target, asked[k].level, asked[k].format, asked[k].w, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        else
            glTexImage2D(asked[k].target, asked[k].level, asked[k].format, asked[k].w, asked[k].h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glGetTexLevelParameteriv(asked[k].target, asked[k].level, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(asked[k].target, asked[k].level, GL_TEXTURE_HEIGHT, &h);
        glGetTexLevelParameteriv(asked[k].target, asked[k].level, GL_TEXTURE_DEPTH, &d);
        printf("proxy %s: %d %d %d error %x\n", asked[k].name, (int)w, (int)h, (int)d, glGetError());
    }
    for (int size = 64; size >= 45; size -= 19) {
        GLuint name;
        char text[60];
        glGenTextures(1, &name);
        glBindTexture(GL_TEXTURE_2D, name);
        for (int level = 5; level >= 0; --level) {
            int s = size >> level;
            memset(pixels, level ? 0 : 200, sizeof(pixels));
            for (int k = 0; k < s * s; ++k) pixels[4 * k + level % 3] = 200, pixels[4 * k + 3] = 200;
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, s, s, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, level);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);
            quad();
            snprintf(text, sizeof(text), "smallest level first, %d, level %d", size, level);
            look(text);
        }
        for (int level = 0; level < 6; ++level) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, level);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level);
            quad();
            look("  is still there");
        }
    }
    memset(pixels, 200, sizeof(pixels));
    for (int size = 64, level = 0; size; size /= 2, ++level)
        glTexImage1D(GL_TEXTURE_1D, level, GL_RGBA, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glEnable(GL_TEXTURE_1D);
    glBegin(GL_QUADS);
    glTexCoord1f(0);
    glVertex2f(-1, -1);
    glVertex2f(1, -1);
    glTexCoord1f(1);
    glVertex2f(1, 1);
    glVertex2f(-1, 1);
    glEnd();
    glDisable(GL_TEXTURE_1D);
    look("1d with its smaller levels");
    GLuint name;
    GLint bound = -1, width = -1;
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    printf("texture 0 before it has an image: width %d\n", (int)width);
    quad();
    look("untextured");
    for (int k = 0; k < (int)sizeof(pixels); ++k) pixels[k] = k % 4 == 1 ? 0 : 200;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    quad();
    look("texture 0");
    glBindTexture(GL_TEXTURE_2D, name);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    glPushAttrib(GL_TEXTURE_BIT);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPopAttrib();
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    printf("bound after pop %d\n", bound == (GLint)name);
    glDeleteTextures(1, &name);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    quad();
    look(bound ? "?" : "texture 0 again, after the bound one was deleted");
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, 64, 64, 0);
    quad();
    look("copied from the screen");
    return 0;
}
