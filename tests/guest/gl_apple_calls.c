// sdk: 10.6
// Small extensions of Apple's: point sizes for each vertex, texture ranges, flush_render, and glIsEnabledIndexedEXT.
#include "gl_offscreen.h"

extern void glPointSizePointerAPPLE(GLenum type, GLsizei stride, const GLvoid *pointer);
extern void glVertexPointSizefAPPLE(GLfloat size);

enum { VERTEX_POINT_SIZE = 0x8A26, CURRENT_POINT_SIZE = 0x8A27, POINT_SIZE_ARRAY = 0x8B9C, ARRAY_TYPE = 0x898A, ARRAY_STRIDE = 0x898B, ARRAY_POINTER = 0x898C };

static void lit(const char *label)
{
    static unsigned char out[32 * 32 * 4];
    int n = 0;
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    for (int k = 0; k < 32 * 32; ++k) n += out[k * 4] != 0;
    printf("%s: %d error %x\n", label, n, glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

static GLint number(GLenum name)
{
    GLint v = -1;
    glGetIntegerv(name, &v);
    return v;
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    printf("point size %d enabled %d array %d error %x\n", number(CURRENT_POINT_SIZE), glIsEnabled(VERTEX_POINT_SIZE), glIsEnabled(POINT_SIZE_ARRAY),
           glGetError());
    glPointSize(2);
    glVertexPointSizefAPPLE(8);
    glBegin(GL_POINTS);
    glVertex2f(0, 0);
    glEnd();
    lit("not enabled");
    glEnable(VERTEX_POINT_SIZE);
    glBegin(GL_POINTS);
    glVertex2f(0, 0);
    glEnd();
    lit("enabled");
    glBegin(GL_POINTS);
    glVertexPointSizefAPPLE(4);
    glVertex2f(-0.5f, 0);
    glVertexPointSizefAPPLE(6);
    glVertex2f(0.5f, 0);
    glEnd();
    lit("two sizes");
    static const GLfloat corners[] = {-0.5f, 0, 0.5f, 0}, sizes[] = {4, 10};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glPointSizePointerAPPLE(GL_FLOAT, 0, sizes);
    glEnableClientState(POINT_SIZE_ARRAY);
    glDrawArrays(GL_POINTS, 0, 2);
    lit("an array of sizes");
    GLvoid *pointer = NULL;
    glGetPointerv(ARRAY_POINTER, &pointer);
    printf("type %x stride %d pointer %d array %d size %d error %x\n", number(ARRAY_TYPE), number(ARRAY_STRIDE), pointer == sizes,
           glIsEnabled(POINT_SIZE_ARRAY), number(CURRENT_POINT_SIZE), glGetError());
    glDisableClientState(POINT_SIZE_ARRAY);
    glDisable(VERTEX_POINT_SIZE);
    glDrawArrays(GL_POINTS, 0, 2);
    lit("disabled again");

    static char range[4096];
    GLint length = -1, hint = -1;
    glGetTexParameterPointervAPPLE(GL_TEXTURE_2D, GL_TEXTURE_RANGE_POINTER_APPLE, &pointer);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_RANGE_LENGTH_APPLE, &length);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_STORAGE_HINT_APPLE, &hint);
    printf("range %p %d hint %x error %x\n", pointer, length, hint, glGetError());
    glTextureRangeAPPLE(GL_TEXTURE_2D, 4096, range);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_STORAGE_HINT_APPLE, GL_STORAGE_SHARED_APPLE);
    glGetTexParameterPointervAPPLE(GL_TEXTURE_2D, GL_TEXTURE_RANGE_POINTER_APPLE, &pointer);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_RANGE_LENGTH_APPLE, &length);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_STORAGE_HINT_APPLE, &hint);
    printf("range %d %d hint %x error %x\n", pointer == range, length, hint, glGetError());
    glTextureRangeAPPLE(0x1234, 4096, range);
    printf("no such target error %x", glGetError());
    glTextureRangeAPPLE(GL_TEXTURE_2D, -1, range);
    printf(" negative length error %x", glGetError());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_STORAGE_HINT_APPLE, 7);
    printf(" no such hint error %x", glGetError());
    glGetTexParameterPointervAPPLE(GL_TEXTURE_2D, GL_TEXTURE_RANGE_LENGTH_APPLE, &pointer);
    printf(" no such pointer error %x", glGetError());
    glTextureRangeAPPLE(GL_TEXTURE_RECTANGLE_EXT, 0, NULL);
    printf(" none error %x\n", glGetError());

    glRectf(-1, -1, 1, 1);
    glFlushRenderAPPLE();
    glFinishRenderAPPLE();
    lit("flushed");

    glEnableIndexedEXT(GL_BLEND, 1);
    printf("blending %d %d %d and %d error %x\n", glIsEnabledIndexedEXT(GL_BLEND, 0), glIsEnabledIndexedEXT(GL_BLEND, 1),
           glIsEnabledIndexedEXT(GL_BLEND, 2), glIsEnabled(GL_BLEND), glGetError());
    glIsEnabledIndexedEXT(GL_BLEND, 99);
    printf("buffer 99 error %x", glGetError());
    glIsEnabledIndexedEXT(GL_DEPTH_TEST, 0);
    printf(" not blending error %x\n", glGetError());
    offscreen_close();
    return 0;
}
