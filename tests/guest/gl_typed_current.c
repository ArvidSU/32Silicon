// sdk: 10.6
// Every typed variant that sets a current value: what it leaves, called directly and from a display list.
#include "gl_offscreen.h"

static void show(const char *name, int n, const GLfloat *a, const GLfloat *compiled, const GLfloat *listed, const GLfloat *before)
{
    printf("%s", name);
    for (int k = 0; k < n; ++k) printf(" %.3f", a[k] == 0 ? 0 : a[k]);
    if (memcmp(compiled, before, sizeof(GLfloat) * n)) printf(" COMPILING CHANGES IT");
    if (memcmp(a, listed, sizeof(GLfloat) * n)) {
        printf(" FROM A LIST");
        for (int k = 0; k < n; ++k) printf(" %.3f", listed[k]);
    }
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

#define TRY(n, reset, get, name, ...)                                                                                  \
    do {                                                                                                               \
        GLfloat before[4] = {0}, a[4] = {0}, b[4] = {0}, c[4] = {0};                                                   \
        reset;                                                                                                         \
        get(before);                                                                                                   \
        name(__VA_ARGS__);                                                                                             \
        get(a);                                                                                                        \
        reset;                                                                                                         \
        glNewList(1, GL_COMPILE);                                                                                      \
        name(__VA_ARGS__);                                                                                             \
        glEndList();                                                                                                   \
        get(b);                                                                                                        \
        glCallList(1);                                                                                                 \
        get(c);                                                                                                        \
        show(#name, n, a, b, c, before);                                                                               \
    } while (0)

static void color(GLfloat *v) { glGetFloatv(GL_CURRENT_COLOR, v); }
static void secondary(GLfloat *v) { glGetFloatv(GL_CURRENT_SECONDARY_COLOR, v); }
static void normal(GLfloat *v) { glGetFloatv(GL_CURRENT_NORMAL, v); }
static void fog(GLfloat *v) { glGetFloatv(GL_CURRENT_FOG_COORD, v); }
static void index1(GLfloat *v) { glGetFloatv(GL_CURRENT_INDEX, v); }
static void edge(GLfloat *v) { glGetFloatv(GL_EDGE_FLAG, v); }
static void texture(GLfloat *v) { glGetFloatv(GL_CURRENT_TEXTURE_COORDS, v); }
static void texture2(GLfloat *v)
{
    glActiveTexture(GL_TEXTURE2);
    glGetFloatv(GL_CURRENT_TEXTURE_COORDS, v);
    glActiveTexture(GL_TEXTURE0);
}
static void generic(GLfloat *v) { glGetVertexAttribfv(5, GL_CURRENT_VERTEX_ATTRIB, v); }

#define COLOR(n, name, ...) TRY(4, glColor4f(.1f, .2f, .3f, .4f), color, name, __VA_ARGS__)
#define SECONDARY(n, name, ...) TRY(3, glSecondaryColor3f(.1f, .2f, .3f), secondary, name, __VA_ARGS__)
#define NORMAL(n, name, ...) TRY(3, glNormal3f(.1f, .2f, .3f), normal, name, __VA_ARGS__)
#define FOG(n, name, ...) TRY(1, glFogCoordf(.1f), fog, name, __VA_ARGS__)
#define INDEX(n, name, ...) TRY(1, glIndexf(1), index1, name, __VA_ARGS__)
#define EDGE(n, name, ...) TRY(1, glEdgeFlag(GL_TRUE), edge, name, __VA_ARGS__)
#define TEXTURE(n, name, ...) TRY(4, glTexCoord4f(.1f, .2f, .3f, .4f), texture, name, __VA_ARGS__)
#define TEXTURE2(n, name, ...) TRY(4, glMultiTexCoord4f(GL_TEXTURE2, .1f, .2f, .3f, .4f), texture2, name, GL_TEXTURE2, __VA_ARGS__)
#define GENERIC(n, name, ...) TRY(4, glVertexAttrib4f(5, .1f, .2f, .3f, .4f), generic, name, 5, __VA_ARGS__)

int main(void)
{
    printf("context %d\n", offscreen_open(16, 16, 0, 0));

    COLOR(3, glColor3b, -128, 0, 64);
    COLOR(3, glColor3bv, (GLbyte[]){-128, 0, 64});
    COLOR(3, glColor3s, -32768, 16384, 0);
    COLOR(3, glColor3sv, (GLshort[]){-32768, 16384, 0});
    COLOR(3, glColor3i, (-2147483647 - 1), 1073741824, 0);
    COLOR(3, glColor3iv, (GLint[]){(-2147483647 - 1), 1073741824, 0});
    COLOR(3, glColor3f, -0.5f, 0.25f, 1.5f);
    COLOR(3, glColor3fv, (GLfloat[]){-0.5f, 0.25f, 1.5f});
    COLOR(3, glColor3d, -0.5, 0.1, 1.5);
    COLOR(3, glColor3dv, (GLdouble[]){-0.5, 0.1, 1.5});
    COLOR(3, glColor3ub, 0, 128, 255);
    COLOR(3, glColor3ubv, (GLubyte[]){0, 128, 255});
    COLOR(3, glColor3us, 0, 32768, 65535);
    COLOR(3, glColor3usv, (GLushort[]){0, 32768, 65535});
    COLOR(3, glColor3ui, 0u, 2147483648u, 4294967295u);
    COLOR(3, glColor3uiv, (GLuint[]){0u, 2147483648u, 4294967295u});
    COLOR(4, glColor4b, -128, 0, 64, 127);
    COLOR(4, glColor4bv, (GLbyte[]){-128, 0, 64, 127});
    COLOR(4, glColor4s, -32768, 16384, 0, 32767);
    COLOR(4, glColor4sv, (GLshort[]){-32768, 16384, 0, 32767});
    COLOR(4, glColor4i, (-2147483647 - 1), 1073741824, 0, 2147483647);
    COLOR(4, glColor4iv, (GLint[]){(-2147483647 - 1), 1073741824, 0, 2147483647});
    COLOR(4, glColor4f, -0.5f, 0.25f, 1.5f, 0.75f);
    COLOR(4, glColor4fv, (GLfloat[]){-0.5f, 0.25f, 1.5f, 0.75f});
    COLOR(4, glColor4d, -0.5, 0.1, 1.5, 0.75);
    COLOR(4, glColor4dv, (GLdouble[]){-0.5, 0.1, 1.5, 0.75});
    COLOR(4, glColor4ub, 0, 128, 255, 51);
    COLOR(4, glColor4ubv, (GLubyte[]){0, 128, 255, 51});
    COLOR(4, glColor4us, 0, 32768, 65535, 13107);
    COLOR(4, glColor4usv, (GLushort[]){0, 32768, 65535, 13107});
    COLOR(4, glColor4ui, 0u, 2147483648u, 4294967295u, 858993459u);
    COLOR(4, glColor4uiv, (GLuint[]){0u, 2147483648u, 4294967295u, 858993459u});
    SECONDARY(3, glSecondaryColor3b, -128, 0, 64);
    SECONDARY(3, glSecondaryColor3bv, (GLbyte[]){-128, 0, 64});
    SECONDARY(3, glSecondaryColor3s, -32768, 16384, 0);
    SECONDARY(3, glSecondaryColor3sv, (GLshort[]){-32768, 16384, 0});
    SECONDARY(3, glSecondaryColor3i, (-2147483647 - 1), 1073741824, 0);
    SECONDARY(3, glSecondaryColor3iv, (GLint[]){(-2147483647 - 1), 1073741824, 0});
    SECONDARY(3, glSecondaryColor3f, -0.5f, 0.25f, 1.5f);
    SECONDARY(3, glSecondaryColor3fv, (GLfloat[]){-0.5f, 0.25f, 1.5f});
    SECONDARY(3, glSecondaryColor3d, -0.5, 0.1, 1.5);
    SECONDARY(3, glSecondaryColor3dv, (GLdouble[]){-0.5, 0.1, 1.5});
    SECONDARY(3, glSecondaryColor3ub, 0, 128, 255);
    SECONDARY(3, glSecondaryColor3ubv, (GLubyte[]){0, 128, 255});
    SECONDARY(3, glSecondaryColor3us, 0, 32768, 65535);
    SECONDARY(3, glSecondaryColor3usv, (GLushort[]){0, 32768, 65535});
    SECONDARY(3, glSecondaryColor3ui, 0u, 2147483648u, 4294967295u);
    SECONDARY(3, glSecondaryColor3uiv, (GLuint[]){0u, 2147483648u, 4294967295u});
    SECONDARY(3, glSecondaryColor3bEXT, -128, 0, 64);
    SECONDARY(3, glSecondaryColor3bvEXT, (GLbyte[]){-128, 0, 64});
    SECONDARY(3, glSecondaryColor3sEXT, -32768, 16384, 0);
    SECONDARY(3, glSecondaryColor3svEXT, (GLshort[]){-32768, 16384, 0});
    SECONDARY(3, glSecondaryColor3iEXT, (-2147483647 - 1), 1073741824, 0);
    SECONDARY(3, glSecondaryColor3ivEXT, (GLint[]){(-2147483647 - 1), 1073741824, 0});
    SECONDARY(3, glSecondaryColor3fEXT, -0.5f, 0.25f, 1.5f);
    SECONDARY(3, glSecondaryColor3fvEXT, (GLfloat[]){-0.5f, 0.25f, 1.5f});
    SECONDARY(3, glSecondaryColor3dEXT, -0.5, 0.1, 1.5);
    SECONDARY(3, glSecondaryColor3dvEXT, (GLdouble[]){-0.5, 0.1, 1.5});
    SECONDARY(3, glSecondaryColor3ubEXT, 0, 128, 255);
    SECONDARY(3, glSecondaryColor3ubvEXT, (GLubyte[]){0, 128, 255});
    SECONDARY(3, glSecondaryColor3usEXT, 0, 32768, 65535);
    SECONDARY(3, glSecondaryColor3usvEXT, (GLushort[]){0, 32768, 65535});
    SECONDARY(3, glSecondaryColor3uiEXT, 0u, 2147483648u, 4294967295u);
    SECONDARY(3, glSecondaryColor3uivEXT, (GLuint[]){0u, 2147483648u, 4294967295u});
    NORMAL(3, glNormal3b, -128, 0, 64);
    NORMAL(3, glNormal3bv, (GLbyte[]){-128, 0, 64});
    NORMAL(3, glNormal3s, -32768, 16384, 0);
    NORMAL(3, glNormal3sv, (GLshort[]){-32768, 16384, 0});
    NORMAL(3, glNormal3i, (-2147483647 - 1), 1073741824, 0);
    NORMAL(3, glNormal3iv, (GLint[]){(-2147483647 - 1), 1073741824, 0});
    NORMAL(3, glNormal3f, -0.5f, 0.25f, 1.5f);
    NORMAL(3, glNormal3fv, (GLfloat[]){-0.5f, 0.25f, 1.5f});
    NORMAL(3, glNormal3d, -0.5, 0.1, 1.5);
    NORMAL(3, glNormal3dv, (GLdouble[]){-0.5, 0.1, 1.5});
    FOG(1, glFogCoordf, -0.5f);
    FOG(1, glFogCoordfv, (GLfloat[]){-0.5f});
    FOG(1, glFogCoordd, -0.5);
    FOG(1, glFogCoorddv, (GLdouble[]){-0.5});
    FOG(1, glFogCoordfEXT, -0.5f);
    FOG(1, glFogCoordfvEXT, (GLfloat[]){-0.5f});
    FOG(1, glFogCoorddEXT, -0.5);
    FOG(1, glFogCoorddvEXT, (GLdouble[]){-0.5});
    INDEX(1, glIndexs, -300);
    INDEX(1, glIndexsv, (GLshort[]){-300});
    INDEX(1, glIndexi, -70000);
    INDEX(1, glIndexiv, (GLint[]){-70000});
    INDEX(1, glIndexf, -0.5f);
    INDEX(1, glIndexfv, (GLfloat[]){-0.5f});
    INDEX(1, glIndexd, -0.5);
    INDEX(1, glIndexdv, (GLdouble[]){-0.5});
    INDEX(1, glIndexub, 7);
    INDEX(1, glIndexubv, (GLubyte[]){7});
    EDGE(1, glEdgeFlag, GL_FALSE);
    EDGE(1, glEdgeFlagv, (GLboolean[]){GL_FALSE});
    EDGE(1, glEdgeFlag, 2);
    TEXTURE(1, glTexCoord1s, -300);
    TEXTURE(1, glTexCoord1sv, (GLshort[]){-300});
    TEXTURE(1, glTexCoord1i, -70000);
    TEXTURE(1, glTexCoord1iv, (GLint[]){-70000});
    TEXTURE(1, glTexCoord1f, -0.5f);
    TEXTURE(1, glTexCoord1fv, (GLfloat[]){-0.5f});
    TEXTURE(1, glTexCoord1d, -0.5);
    TEXTURE(1, glTexCoord1dv, (GLdouble[]){-0.5});
    TEXTURE(2, glTexCoord2s, -300, 20);
    TEXTURE(2, glTexCoord2sv, (GLshort[]){-300, 20});
    TEXTURE(2, glTexCoord2i, -70000, 20);
    TEXTURE(2, glTexCoord2iv, (GLint[]){-70000, 20});
    TEXTURE(2, glTexCoord2f, -0.5f, 20.25f);
    TEXTURE(2, glTexCoord2fv, (GLfloat[]){-0.5f, 20.25f});
    TEXTURE(2, glTexCoord2d, -0.5, 20.1);
    TEXTURE(2, glTexCoord2dv, (GLdouble[]){-0.5, 20.1});
    TEXTURE(3, glTexCoord3s, -300, 20, 1000);
    TEXTURE(3, glTexCoord3sv, (GLshort[]){-300, 20, 1000});
    TEXTURE(3, glTexCoord3i, -70000, 20, 100000);
    TEXTURE(3, glTexCoord3iv, (GLint[]){-70000, 20, 100000});
    TEXTURE(3, glTexCoord3f, -0.5f, 20.25f, 1.5f);
    TEXTURE(3, glTexCoord3fv, (GLfloat[]){-0.5f, 20.25f, 1.5f});
    TEXTURE(3, glTexCoord3d, -0.5, 20.1, 1.5);
    TEXTURE(3, glTexCoord3dv, (GLdouble[]){-0.5, 20.1, 1.5});
    TEXTURE(4, glTexCoord4s, -300, 20, 1000, 2);
    TEXTURE(4, glTexCoord4sv, (GLshort[]){-300, 20, 1000, 2});
    TEXTURE(4, glTexCoord4i, -70000, 20, 100000, 2);
    TEXTURE(4, glTexCoord4iv, (GLint[]){-70000, 20, 100000, 2});
    TEXTURE(4, glTexCoord4f, -0.5f, 20.25f, 1.5f, 2.5f);
    TEXTURE(4, glTexCoord4fv, (GLfloat[]){-0.5f, 20.25f, 1.5f, 2.5f});
    TEXTURE(4, glTexCoord4d, -0.5, 20.1, 1.5, 2.5);
    TEXTURE(4, glTexCoord4dv, (GLdouble[]){-0.5, 20.1, 1.5, 2.5});
    TEXTURE2(1, glMultiTexCoord1s, -300);
    TEXTURE2(1, glMultiTexCoord1sv, (GLshort[]){-300});
    TEXTURE2(1, glMultiTexCoord1i, -70000);
    TEXTURE2(1, glMultiTexCoord1iv, (GLint[]){-70000});
    TEXTURE2(1, glMultiTexCoord1f, -0.5f);
    TEXTURE2(1, glMultiTexCoord1fv, (GLfloat[]){-0.5f});
    TEXTURE2(1, glMultiTexCoord1d, -0.5);
    TEXTURE2(1, glMultiTexCoord1dv, (GLdouble[]){-0.5});
    TEXTURE2(2, glMultiTexCoord2s, -300, 20);
    TEXTURE2(2, glMultiTexCoord2sv, (GLshort[]){-300, 20});
    TEXTURE2(2, glMultiTexCoord2i, -70000, 20);
    TEXTURE2(2, glMultiTexCoord2iv, (GLint[]){-70000, 20});
    TEXTURE2(2, glMultiTexCoord2f, -0.5f, 20.25f);
    TEXTURE2(2, glMultiTexCoord2fv, (GLfloat[]){-0.5f, 20.25f});
    TEXTURE2(2, glMultiTexCoord2d, -0.5, 20.1);
    TEXTURE2(2, glMultiTexCoord2dv, (GLdouble[]){-0.5, 20.1});
    TEXTURE2(3, glMultiTexCoord3s, -300, 20, 1000);
    TEXTURE2(3, glMultiTexCoord3sv, (GLshort[]){-300, 20, 1000});
    TEXTURE2(3, glMultiTexCoord3i, -70000, 20, 100000);
    TEXTURE2(3, glMultiTexCoord3iv, (GLint[]){-70000, 20, 100000});
    TEXTURE2(3, glMultiTexCoord3f, -0.5f, 20.25f, 1.5f);
    TEXTURE2(3, glMultiTexCoord3fv, (GLfloat[]){-0.5f, 20.25f, 1.5f});
    TEXTURE2(3, glMultiTexCoord3d, -0.5, 20.1, 1.5);
    TEXTURE2(3, glMultiTexCoord3dv, (GLdouble[]){-0.5, 20.1, 1.5});
    TEXTURE2(4, glMultiTexCoord4s, -300, 20, 1000, 2);
    TEXTURE2(4, glMultiTexCoord4sv, (GLshort[]){-300, 20, 1000, 2});
    TEXTURE2(4, glMultiTexCoord4i, -70000, 20, 100000, 2);
    TEXTURE2(4, glMultiTexCoord4iv, (GLint[]){-70000, 20, 100000, 2});
    TEXTURE2(4, glMultiTexCoord4f, -0.5f, 20.25f, 1.5f, 2.5f);
    TEXTURE2(4, glMultiTexCoord4fv, (GLfloat[]){-0.5f, 20.25f, 1.5f, 2.5f});
    TEXTURE2(4, glMultiTexCoord4d, -0.5, 20.1, 1.5, 2.5);
    TEXTURE2(4, glMultiTexCoord4dv, (GLdouble[]){-0.5, 20.1, 1.5, 2.5});
    TEXTURE2(1, glMultiTexCoord1sARB, -300);
    TEXTURE2(1, glMultiTexCoord1svARB, (GLshort[]){-300});
    TEXTURE2(1, glMultiTexCoord1iARB, -70000);
    TEXTURE2(1, glMultiTexCoord1ivARB, (GLint[]){-70000});
    TEXTURE2(1, glMultiTexCoord1fARB, -0.5f);
    TEXTURE2(1, glMultiTexCoord1fvARB, (GLfloat[]){-0.5f});
    TEXTURE2(1, glMultiTexCoord1dARB, -0.5);
    TEXTURE2(1, glMultiTexCoord1dvARB, (GLdouble[]){-0.5});
    TEXTURE2(2, glMultiTexCoord2sARB, -300, 20);
    TEXTURE2(2, glMultiTexCoord2svARB, (GLshort[]){-300, 20});
    TEXTURE2(2, glMultiTexCoord2iARB, -70000, 20);
    TEXTURE2(2, glMultiTexCoord2ivARB, (GLint[]){-70000, 20});
    TEXTURE2(2, glMultiTexCoord2fARB, -0.5f, 20.25f);
    TEXTURE2(2, glMultiTexCoord2fvARB, (GLfloat[]){-0.5f, 20.25f});
    TEXTURE2(2, glMultiTexCoord2dARB, -0.5, 20.1);
    TEXTURE2(2, glMultiTexCoord2dvARB, (GLdouble[]){-0.5, 20.1});
    TEXTURE2(3, glMultiTexCoord3sARB, -300, 20, 1000);
    TEXTURE2(3, glMultiTexCoord3svARB, (GLshort[]){-300, 20, 1000});
    TEXTURE2(3, glMultiTexCoord3iARB, -70000, 20, 100000);
    TEXTURE2(3, glMultiTexCoord3ivARB, (GLint[]){-70000, 20, 100000});
    TEXTURE2(3, glMultiTexCoord3fARB, -0.5f, 20.25f, 1.5f);
    TEXTURE2(3, glMultiTexCoord3fvARB, (GLfloat[]){-0.5f, 20.25f, 1.5f});
    TEXTURE2(3, glMultiTexCoord3dARB, -0.5, 20.1, 1.5);
    TEXTURE2(3, glMultiTexCoord3dvARB, (GLdouble[]){-0.5, 20.1, 1.5});
    TEXTURE2(4, glMultiTexCoord4sARB, -300, 20, 1000, 2);
    TEXTURE2(4, glMultiTexCoord4svARB, (GLshort[]){-300, 20, 1000, 2});
    TEXTURE2(4, glMultiTexCoord4iARB, -70000, 20, 100000, 2);
    TEXTURE2(4, glMultiTexCoord4ivARB, (GLint[]){-70000, 20, 100000, 2});
    TEXTURE2(4, glMultiTexCoord4fARB, -0.5f, 20.25f, 1.5f, 2.5f);
    TEXTURE2(4, glMultiTexCoord4fvARB, (GLfloat[]){-0.5f, 20.25f, 1.5f, 2.5f});
    TEXTURE2(4, glMultiTexCoord4dARB, -0.5, 20.1, 1.5, 2.5);
    TEXTURE2(4, glMultiTexCoord4dvARB, (GLdouble[]){-0.5, 20.1, 1.5, 2.5});
    GENERIC(1, glVertexAttrib1s, -300);
    GENERIC(1, glVertexAttrib1sv, (GLshort[]){-300});
    GENERIC(1, glVertexAttrib1f, -0.5f);
    GENERIC(1, glVertexAttrib1fv, (GLfloat[]){-0.5f});
    GENERIC(1, glVertexAttrib1d, -0.5);
    GENERIC(1, glVertexAttrib1dv, (GLdouble[]){-0.5});
    GENERIC(2, glVertexAttrib2s, -300, 20);
    GENERIC(2, glVertexAttrib2sv, (GLshort[]){-300, 20});
    GENERIC(2, glVertexAttrib2f, -0.5f, 20.25f);
    GENERIC(2, glVertexAttrib2fv, (GLfloat[]){-0.5f, 20.25f});
    GENERIC(2, glVertexAttrib2d, -0.5, 20.1);
    GENERIC(2, glVertexAttrib2dv, (GLdouble[]){-0.5, 20.1});
    GENERIC(3, glVertexAttrib3s, -300, 20, 1000);
    GENERIC(3, glVertexAttrib3sv, (GLshort[]){-300, 20, 1000});
    GENERIC(3, glVertexAttrib3f, -0.5f, 20.25f, 1.5f);
    GENERIC(3, glVertexAttrib3fv, (GLfloat[]){-0.5f, 20.25f, 1.5f});
    GENERIC(3, glVertexAttrib3d, -0.5, 20.1, 1.5);
    GENERIC(3, glVertexAttrib3dv, (GLdouble[]){-0.5, 20.1, 1.5});
    GENERIC(4, glVertexAttrib4s, -300, 20, 1000, 2);
    GENERIC(4, glVertexAttrib4sv, (GLshort[]){-300, 20, 1000, 2});
    GENERIC(4, glVertexAttrib4f, -0.5f, 20.25f, 1.5f, 2.5f);
    GENERIC(4, glVertexAttrib4fv, (GLfloat[]){-0.5f, 20.25f, 1.5f, 2.5f});
    GENERIC(4, glVertexAttrib4d, -0.5, 20.1, 1.5, 2.5);
    GENERIC(4, glVertexAttrib4dv, (GLdouble[]){-0.5, 20.1, 1.5, 2.5});
    GENERIC(1, glVertexAttrib1sARB, -300);
    GENERIC(1, glVertexAttrib1svARB, (GLshort[]){-300});
    GENERIC(1, glVertexAttrib1fARB, -0.5f);
    GENERIC(1, glVertexAttrib1fvARB, (GLfloat[]){-0.5f});
    GENERIC(1, glVertexAttrib1dARB, -0.5);
    GENERIC(1, glVertexAttrib1dvARB, (GLdouble[]){-0.5});
    GENERIC(2, glVertexAttrib2sARB, -300, 20);
    GENERIC(2, glVertexAttrib2svARB, (GLshort[]){-300, 20});
    GENERIC(2, glVertexAttrib2fARB, -0.5f, 20.25f);
    GENERIC(2, glVertexAttrib2fvARB, (GLfloat[]){-0.5f, 20.25f});
    GENERIC(2, glVertexAttrib2dARB, -0.5, 20.1);
    GENERIC(2, glVertexAttrib2dvARB, (GLdouble[]){-0.5, 20.1});
    GENERIC(3, glVertexAttrib3sARB, -300, 20, 1000);
    GENERIC(3, glVertexAttrib3svARB, (GLshort[]){-300, 20, 1000});
    GENERIC(3, glVertexAttrib3fARB, -0.5f, 20.25f, 1.5f);
    GENERIC(3, glVertexAttrib3fvARB, (GLfloat[]){-0.5f, 20.25f, 1.5f});
    GENERIC(3, glVertexAttrib3dARB, -0.5, 20.1, 1.5);
    GENERIC(3, glVertexAttrib3dvARB, (GLdouble[]){-0.5, 20.1, 1.5});
    GENERIC(4, glVertexAttrib4sARB, -300, 20, 1000, 2);
    GENERIC(4, glVertexAttrib4svARB, (GLshort[]){-300, 20, 1000, 2});
    GENERIC(4, glVertexAttrib4fARB, -0.5f, 20.25f, 1.5f, 2.5f);
    GENERIC(4, glVertexAttrib4fvARB, (GLfloat[]){-0.5f, 20.25f, 1.5f, 2.5f});
    GENERIC(4, glVertexAttrib4dARB, -0.5, 20.1, 1.5, 2.5);
    GENERIC(4, glVertexAttrib4dvARB, (GLdouble[]){-0.5, 20.1, 1.5, 2.5});
    GENERIC(4, glVertexAttrib4bv, (GLbyte[]){-7, 20, 127, 3});
    GENERIC(4, glVertexAttrib4iv, (GLint[]){-70000, 20, 100000, 2});
    GENERIC(4, glVertexAttrib4ubv, (GLubyte[]){7, 200, 255, 3});
    GENERIC(4, glVertexAttrib4usv, (GLushort[]){7, 300, 65535, 2});
    GENERIC(4, glVertexAttrib4uiv, (GLuint[]){7u, 300u, 70000u, 2u});
    GENERIC(4, glVertexAttrib4Nbv, (GLbyte[]){-128, 0, 64, 127});
    GENERIC(4, glVertexAttrib4Nsv, (GLshort[]){-32768, 16384, 0, 32767});
    GENERIC(4, glVertexAttrib4Niv, (GLint[]){(-2147483647 - 1), 1073741824, 0, 2147483647});
    GENERIC(4, glVertexAttrib4Nubv, (GLubyte[]){0, 128, 255, 51});
    GENERIC(4, glVertexAttrib4Nusv, (GLushort[]){0, 32768, 65535, 13107});
    GENERIC(4, glVertexAttrib4Nuiv, (GLuint[]){0u, 2147483648u, 4294967295u, 858993459u});
    GENERIC(4, glVertexAttrib4Nub, 0, 128, 255, 51);
    GENERIC(4, glVertexAttrib4bvARB, (GLbyte[]){-7, 20, 127, 3});
    GENERIC(4, glVertexAttrib4ivARB, (GLint[]){-70000, 20, 100000, 2});
    GENERIC(4, glVertexAttrib4ubvARB, (GLubyte[]){7, 200, 255, 3});
    GENERIC(4, glVertexAttrib4usvARB, (GLushort[]){7, 300, 65535, 2});
    GENERIC(4, glVertexAttrib4uivARB, (GLuint[]){7u, 300u, 70000u, 2u});
    GENERIC(4, glVertexAttrib4NbvARB, (GLbyte[]){-128, 0, 64, 127});
    GENERIC(4, glVertexAttrib4NsvARB, (GLshort[]){-32768, 16384, 0, 32767});
    GENERIC(4, glVertexAttrib4NivARB, (GLint[]){(-2147483647 - 1), 1073741824, 0, 2147483647});
    GENERIC(4, glVertexAttrib4NubvARB, (GLubyte[]){0, 128, 255, 51});
    GENERIC(4, glVertexAttrib4NusvARB, (GLushort[]){0, 32768, 65535, 13107});
    GENERIC(4, glVertexAttrib4NuivARB, (GLuint[]){0u, 2147483648u, 4294967295u, 858993459u});
    GENERIC(4, glVertexAttrib4NubARB, 0, 128, 255, 51);
    offscreen_close();
    return 0;
}
