#define GL_DO_NOT_WARN_IF_MULTI_GL_VERSION_HEADERS_INCLUDED
#define GL_SILENCE_DEPRECATION
#include "fixed.h"

#include <OpenGL/CGLContext.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stddef.h>
#include <string.h>

#include "../bridge/bridge.h"
#include "api.h"

/* The host's GLU library calls GL through the function table of the current CGL context. While a GLU function runs,
   the entries it uses lead to src/mgl. */

#define HOOK(field, params, call) static void hook_##field params { (void)ctx; call; }
#define SYNCED(field, params, call) static void hook_##field params { (void)ctx; mgl_imm_sync(); call; }

SYNCED(ortho, (GLIContext ctx, GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f), mgl_glOrtho(l, r, b, t, n, f))
SYNCED(frustum, (GLIContext ctx, GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f), mgl_glFrustum(l, r, b, t, n, f))
SYNCED(scaled, (GLIContext ctx, GLdouble x, GLdouble y, GLdouble z), mgl_glScaled(x, y, z))
SYNCED(scalef, (GLIContext ctx, GLfloat x, GLfloat y, GLfloat z), mgl_glScalef(x, y, z))
SYNCED(translated, (GLIContext ctx, GLdouble x, GLdouble y, GLdouble z), mgl_glTranslated(x, y, z))
SYNCED(translatef, (GLIContext ctx, GLfloat x, GLfloat y, GLfloat z), mgl_glTranslatef(x, y, z))
SYNCED(mult_matrixd, (GLIContext ctx, const GLdouble *m), mgl_glMultMatrixd(m))
SYNCED(mult_matrixf, (GLIContext ctx, const GLfloat *m), mgl_glMultMatrixf(m))
SYNCED(get_integerv, (GLIContext ctx, GLenum pname, GLint *v), mgl_glGetIntegerv(pname, v))
SYNCED(get_floatv, (GLIContext ctx, GLenum pname, GLfloat *v), mgl_glGetFloatv(pname, v))
SYNCED(get_doublev, (GLIContext ctx, GLenum pname, GLdouble *v), mgl_glGetDoublev(pname, v))
SYNCED(get_tex_level_parameteriv, (GLIContext ctx, GLenum target, GLint level, GLenum pname, GLint *v),
       mgl_glGetTexLevelParameteriv(target, level, pname, v))
SYNCED(pixel_storei, (GLIContext ctx, GLenum pname, GLint v), mgl_glPixelStorei(pname, v))
SYNCED(tex_image1D, (GLIContext ctx, GLenum target, GLint level, GLenum internal, GLsizei w, GLint border, GLenum format, GLenum type,
                     const GLvoid *pixels),
       mgl_glTexImage1D(target, level, (GLint)internal, w, border, format, type, pixels))
SYNCED(tex_image2D, (GLIContext ctx, GLenum target, GLint level, GLenum internal, GLsizei w, GLsizei h, GLint border, GLenum format,
                     GLenum type, const GLvoid *pixels),
       mgl_glTexImage2D(target, level, (GLint)internal, w, h, border, format, type, pixels))
SYNCED(tex_image3D, (GLIContext ctx, GLenum target, GLint level, GLenum internal, GLsizei w, GLsizei h, GLsizei d, GLint border,
                     GLenum format, GLenum type, const GLvoid *pixels),
       mgl_glTexImage3D(target, level, (GLint)internal, w, h, d, border, format, type, pixels))
SYNCED(enable, (GLIContext ctx, GLenum cap), mgl_glEnable(cap))
SYNCED(disable, (GLIContext ctx, GLenum cap), mgl_glDisable(cap))
SYNCED(polygon_mode, (GLIContext ctx, GLenum face, GLenum mode), mgl_glPolygonMode(face, mode))
SYNCED(push_attrib, (GLIContext ctx, GLbitfield mask), mgl_glPushAttrib(mask))
SYNCED(pop_attrib, (GLIContext ctx), mgl_glPopAttrib())
SYNCED(map1f, (GLIContext ctx, GLenum target, GLfloat u1, GLfloat u2, GLint stride, GLint order, const GLfloat *points),
       mgl_glMap1f(target, u1, u2, stride, order, points))
SYNCED(map2f, (GLIContext ctx, GLenum target, GLfloat u1, GLfloat u2, GLint ustride, GLint uorder, GLfloat v1, GLfloat v2,
               GLint vstride, GLint vorder, const GLfloat *points),
       mgl_glMap2f(target, u1, u2, ustride, uorder, v1, v2, vstride, vorder, points))
SYNCED(map_grid1f, (GLIContext ctx, GLint n, GLfloat u1, GLfloat u2), mgl_glMapGrid1f(n, u1, u2))
SYNCED(map_grid2f, (GLIContext ctx, GLint un, GLfloat u1, GLfloat u2, GLint vn, GLfloat v1, GLfloat v2),
       mgl_glMapGrid2f(un, u1, u2, vn, v1, v2))
SYNCED(eval_mesh1, (GLIContext ctx, GLenum mode, GLint i1, GLint i2), mgl_glEvalMesh1(mode, i1, i2))
SYNCED(eval_mesh2, (GLIContext ctx, GLenum mode, GLint i1, GLint i2, GLint j1, GLint j2), mgl_glEvalMesh2(mode, i1, i2, j1, j2))
HOOK(eval_coord1f, (GLIContext ctx, GLfloat u), mgl_glEvalCoord1f(u))
HOOK(eval_coord2f, (GLIContext ctx, GLfloat u, GLfloat v), mgl_glEvalCoord2f(u, v))
HOOK(eval_point1, (GLIContext ctx, GLint i), mgl_glEvalPoint1(i))
HOOK(eval_point2, (GLIContext ctx, GLint i, GLint j), mgl_glEvalPoint2(i, j))
HOOK(begin, (GLIContext ctx, GLenum mode), mgl_glBegin(mode))
HOOK(end, (GLIContext ctx), mgl_glEnd())
HOOK(normal3f, (GLIContext ctx, GLfloat x, GLfloat y, GLfloat z), mgl_glNormal3f(x, y, z))
HOOK(normal3fv, (GLIContext ctx, const GLfloat *v), mgl_glNormal3fv(v))
HOOK(tex_coord2f, (GLIContext ctx, GLfloat s, GLfloat t), mgl_glTexCoord2f(s, t))
HOOK(vertex2f, (GLIContext ctx, GLfloat x, GLfloat y), mgl_glVertex2f(x, y))
HOOK(vertex3f, (GLIContext ctx, GLfloat x, GLfloat y, GLfloat z), mgl_glVertex3f(x, y, z))
HOOK(vertex3fv, (GLIContext ctx, const GLfloat *v), mgl_glVertex3fv(v))

#define ENTRY(field) {offsetof(GLIFunctionDispatch, field) / sizeof(void *), (void *)hook_##field}

static const struct {
    size_t slot;
    void *hook;
} hooks[] = {
    ENTRY(ortho), ENTRY(frustum), ENTRY(scaled), ENTRY(scalef), ENTRY(translated), ENTRY(translatef), ENTRY(mult_matrixd),
    ENTRY(mult_matrixf), ENTRY(get_integerv), ENTRY(get_floatv), ENTRY(get_doublev), ENTRY(get_tex_level_parameteriv),
    ENTRY(pixel_storei), ENTRY(tex_image1D), ENTRY(tex_image2D), ENTRY(tex_image3D), ENTRY(enable), ENTRY(disable),
    ENTRY(polygon_mode), ENTRY(push_attrib), ENTRY(pop_attrib), ENTRY(map1f), ENTRY(map2f), ENTRY(map_grid1f),
    ENTRY(map_grid2f), ENTRY(eval_mesh1), ENTRY(eval_mesh2), ENTRY(eval_coord1f), ENTRY(eval_coord2f), ENTRY(eval_point1),
    ENTRY(eval_point2), ENTRY(begin), ENTRY(end), ENTRY(normal3f), ENTRY(normal3fv), ENTRY(tex_coord2f), ENTRY(vertex2f),
    ENTRY(vertex3f), ENTRY(vertex3fv),
};

enum { HOOKS = sizeof(hooks) / sizeof(hooks[0]) };

void s32_mgl_glu(struct gcall *c, bridge_fn fn)
{
    static __thread CGLContextObj inside;
    CGLContextObj host = CGLGetCurrentContext(), outer = inside;
    if (inside == host || !host) {
        fn(c);
        return;
    }
    void **table = (void **)&host->disp, *before[HOOKS];
    for (int k = 0; k < HOOKS; ++k) {
        before[k] = table[hooks[k].slot];
        table[hooks[k].slot] = hooks[k].hook;
    }
    inside = host;
    fn(c);
    inside = outer;
    for (int k = 0; k < HOOKS; ++k) table[hooks[k].slot] = before[k];
}
