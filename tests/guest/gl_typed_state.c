// sdk: 10.6
// Every function that sets a piece of state: the state it leaves, called directly, from a display list and under glPushAttrib.
#include "gl_offscreen.h"

typedef void (*reader)(GLenum, GLenum, GLfloat *);

static void plain(GLenum a, GLenum b, GLfloat *v) { glGetFloatv(a, v); }
static void enabled(GLenum a, GLenum b, GLfloat *v) { v[0] = glIsEnabled(a); }
static void light(GLenum a, GLenum b, GLfloat *v) { glGetLightfv(a, b, v); }
static void material(GLenum a, GLenum b, GLfloat *v) { glGetMaterialfv(a, b, v); }
static void environment(GLenum a, GLenum b, GLfloat *v) { glGetTexEnvfv(a, b, v); }
static void generation(GLenum a, GLenum b, GLfloat *v) { glGetTexGenfv(a, b, v); }
static void texture(GLenum a, GLenum b, GLfloat *v) { glGetTexParameterfv(a, b, v); }
static void map(GLenum a, GLenum b, GLfloat *v) { glGetPixelMapfv(a, v); }
static void clip(GLenum a, GLenum b, GLfloat *v)
{
    GLdouble d[4] = {0};
    glGetClipPlane(a, d);
    for (int k = 0; k < 4; ++k) v[k] = d[k];
}
static void indexed(GLenum a, GLenum b, GLfloat *v)
{
    GLint i[4] = {0};
    glGetIntegerIndexedvEXT(a, b, i);
    for (int k = 0; k < 4; ++k) v[k] = i[k];
}
static void program(GLenum a, GLenum b, GLfloat *v) { glGetProgramLocalParameterfvARB(a, b, v); }
static void surroundings(GLenum a, GLenum b, GLfloat *v) { glGetProgramEnvParameterfvARB(a, b, v); }

static void words(int n, const GLfloat *v)
{
    for (int k = 0; k < n; ++k) printf(" %g", v[k] == 0 ? 0 : v[k]);
}

static void show(const char *name, int n, int pushed, GLfloat v[5][16])
{
    printf("%s", name);
    words(n, v[1]);
    if (!memcmp(v[0], v[1], sizeof(v[0]))) printf(" NOTHING CHANGES");
    if (memcmp(v[2], v[0], sizeof(v[0]))) printf(" COMPILING CHANGES IT");
    if (memcmp(v[3], v[1], sizeof(v[0]))) {
        printf(" FROM A LIST");
        words(n, v[3]);
    }
    if (pushed == !memcmp(v[4], v[1], sizeof(v[0]))) printf(pushed ? " NOT PUSHED" : " PUSHED");
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

#define SET(pushed, n, get, a, b, reset, name, ...)                                                                    \
    do {                                                                                                               \
        GLfloat v[5][16] = {{0}};                                                                                      \
        reset;                                                                                                         \
        get(a, b, v[0]);                                                                                               \
        glPushAttrib(GL_ALL_ATTRIB_BITS);                                                                              \
        name(__VA_ARGS__);                                                                                             \
        get(a, b, v[1]);                                                                                               \
        glPopAttrib();                                                                                                 \
        get(a, b, v[4]);                                                                                               \
        reset;                                                                                                         \
        glNewList(1, GL_COMPILE);                                                                                      \
        name(__VA_ARGS__);                                                                                             \
        glEndList();                                                                                                   \
        get(a, b, v[2]);                                                                                               \
        glCallList(1);                                                                                                 \
        get(a, b, v[3]);                                                                                               \
        reset;                                                                                                         \
        show(#name, n, pushed, v);                                                                                     \
    } while (0)

#define STATE(n, what, reset, name, ...) SET(1, n, plain, what, 0, reset, name, __VA_ARGS__)
#define FREE(n, what, reset, name, ...) SET(0, n, plain, what, 0, reset, name, __VA_ARGS__)
#define VECTOR(type, ...) (const type[]){__VA_ARGS__}

static void colors(void)
{
    STATE(4, GL_COLOR_CLEAR_VALUE, glClearColor(0, 0, 0, 0), glClearColor, .25f, .5f, 1, 0);
    STATE(1, GL_DEPTH_CLEAR_VALUE, glClearDepth(1), glClearDepth, .25);
    STATE(1, GL_STENCIL_CLEAR_VALUE, glClearStencil(0), glClearStencil, 5);
    STATE(1, GL_INDEX_CLEAR_VALUE, glClearIndex(0), glClearIndex, 3);
    STATE(4, GL_ACCUM_CLEAR_VALUE, glClearAccum(0, 0, 0, 0), glClearAccum, .25f, -.5f, 1, 0);
    STATE(4, GL_COLOR_WRITEMASK, glColorMask(1, 1, 1, 1), glColorMask, 1, 0, 2, 0);
    SET(1, 4, indexed, GL_COLOR_WRITEMASK, 1, glColorMask(1, 1, 1, 1), glColorMaskIndexedEXT, 1, 1, 0, 2, 0);
    STATE(1, GL_INDEX_WRITEMASK, glIndexMask(~0u), glIndexMask, 5);
    STATE(1, GL_ALPHA_TEST_FUNC, glAlphaFunc(GL_ALWAYS, 0), glAlphaFunc, GL_GREATER, .5f);
    STATE(1, GL_ALPHA_TEST_REF, glAlphaFunc(GL_ALWAYS, 0), glAlphaFunc, GL_GREATER, .5f);
    STATE(1, GL_BLEND_SRC, glBlendFunc(GL_ONE, GL_ZERO), glBlendFunc, GL_SRC_ALPHA, GL_ONE);
    STATE(1, GL_BLEND_DST_RGB, glBlendFunc(GL_ONE, GL_ZERO), glBlendFuncSeparate, GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_SRC_COLOR);
    STATE(1, GL_BLEND_DST_ALPHA, glBlendFunc(GL_ONE, GL_ZERO), glBlendFuncSeparateEXT, GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_SRC_COLOR);
    STATE(1, GL_BLEND_EQUATION, glBlendEquation(GL_FUNC_ADD), glBlendEquation, GL_MAX);
    STATE(1, GL_BLEND_EQUATION, glBlendEquation(GL_FUNC_ADD), glBlendEquationEXT, GL_MIN);
    STATE(1, GL_BLEND_EQUATION_ALPHA, glBlendEquation(GL_FUNC_ADD), glBlendEquationSeparate, GL_MIN, GL_MAX);
    STATE(1, GL_BLEND_EQUATION_ALPHA, glBlendEquation(GL_FUNC_ADD), glBlendEquationSeparateEXT, GL_MIN, GL_FUNC_SUBTRACT);
    STATE(1, GL_BLEND_EQUATION_ALPHA, glBlendEquation(GL_FUNC_ADD), glBlendEquationSeparateATI, GL_MIN, GL_FUNC_SUBTRACT);
    STATE(4, GL_BLEND_COLOR, glBlendColor(0, 0, 0, 0), glBlendColor, .25f, .5f, .75f, 1);
    STATE(4, GL_BLEND_COLOR, glBlendColor(0, 0, 0, 0), glBlendColorEXT, .25f, .5f, .75f, 1);
    STATE(1, GL_LOGIC_OP_MODE, glLogicOp(GL_COPY), glLogicOp, GL_XOR);
    STATE(1, GL_SHADE_MODEL, glShadeModel(GL_SMOOTH), glShadeModel, GL_FLAT);
    STATE(1, GL_DRAW_BUFFER, glDrawBuffer(GL_FRONT), glDrawBuffer, GL_NONE);
    STATE(1, GL_READ_BUFFER, glReadBuffer(GL_FRONT), glReadBuffer, GL_NONE);
    STATE(1, GL_DRAW_BUFFER0, glDrawBuffer(GL_FRONT), glDrawBuffers, 1, VECTOR(GLenum, GL_NONE));
    STATE(1, GL_DRAW_BUFFER0, glDrawBuffer(GL_FRONT), glDrawBuffersARB, 1, VECTOR(GLenum, GL_NONE));
}

static void depths(void)
{
    STATE(1, GL_DEPTH_FUNC, glDepthFunc(GL_LESS), glDepthFunc, GL_GEQUAL);
    STATE(1, GL_DEPTH_WRITEMASK, glDepthMask(1), glDepthMask, 0);
    STATE(2, GL_DEPTH_RANGE, glDepthRange(0, 1), glDepthRange, .25, .75);
    STATE(2, GL_DEPTH_BOUNDS_EXT, glDepthBoundsEXT(0, 1), glDepthBoundsEXT, .25, .75);
    STATE(1, GL_STENCIL_FUNC, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFunc, GL_LESS, 3, 15);
    STATE(1, GL_STENCIL_REF, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFunc, GL_LESS, 3, 15);
    STATE(1, GL_STENCIL_VALUE_MASK, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFunc, GL_LESS, 3, 15);
    STATE(1, GL_STENCIL_BACK_REF, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFuncSeparate, GL_BACK, GL_LESS, 3, 15);
    STATE(1, GL_STENCIL_BACK_FUNC, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFuncSeparate, GL_FRONT_AND_BACK, GL_LESS, 3, 15);
    STATE(1, GL_STENCIL_BACK_FUNC_ATI, glStencilFunc(GL_ALWAYS, 0, ~0u), glStencilFuncSeparateATI, GL_LESS, GL_EQUAL, 3, 15);
    STATE(1, GL_STENCIL_FAIL, glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP), glStencilOp, GL_INCR, GL_DECR, GL_INVERT);
    STATE(1, GL_STENCIL_PASS_DEPTH_PASS, glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP), glStencilOp, GL_INCR, GL_DECR, GL_INVERT);
    STATE(1, GL_STENCIL_BACK_PASS_DEPTH_FAIL, glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP), glStencilOpSeparate, GL_BACK, GL_INCR, GL_DECR, GL_INVERT);
    STATE(1, GL_STENCIL_BACK_PASS_DEPTH_FAIL, glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP), glStencilOpSeparateATI, GL_BACK, GL_INCR, GL_DECR, GL_INVERT);
    STATE(1, GL_STENCIL_WRITEMASK, glStencilMask(~0u), glStencilMask, 7);
    STATE(1, GL_STENCIL_BACK_WRITEMASK, glStencilMask(~0u), glStencilMaskSeparate, GL_BACK, 9);
    STATE(4, GL_SCISSOR_BOX, glScissor(0, 0, 32, 32), glScissor, 1, 2, 3, 4);
    STATE(4, GL_VIEWPORT, glViewport(0, 0, 32, 32), glViewport, 1, 2, 3, 4);
}

static void shapes(void)
{
    STATE(1, GL_CULL_FACE_MODE, glCullFace(GL_BACK), glCullFace, GL_FRONT);
    STATE(1, GL_FRONT_FACE, glFrontFace(GL_CCW), glFrontFace, GL_CW);
    STATE(2, GL_POLYGON_MODE, glPolygonMode(GL_FRONT_AND_BACK, GL_FILL), glPolygonMode, GL_BACK, GL_LINE);
    STATE(2, GL_POLYGON_MODE, glPolygonMode(GL_FRONT_AND_BACK, GL_FILL), glPolygonMode, GL_FRONT_AND_BACK, GL_POINT);
    STATE(1, GL_POLYGON_OFFSET_FACTOR, glPolygonOffset(0, 0), glPolygonOffset, 1.5f, 2.5f);
    STATE(1, GL_POLYGON_OFFSET_UNITS, glPolygonOffset(0, 0), glPolygonOffset, 1.5f, 2.5f);
    STATE(1, GL_LINE_WIDTH, glLineWidth(1), glLineWidth, 2.5f);
    STATE(1, GL_LINE_STIPPLE_PATTERN, glLineStipple(1, 65535), glLineStipple, 3, 0xaaaa);
    STATE(1, GL_LINE_STIPPLE_REPEAT, glLineStipple(1, 65535), glLineStipple, 3, 0xaaaa);
    STATE(1, GL_LINE_STIPPLE_REPEAT, glLineStipple(1, 65535), glLineStipple, 200, 0xaaaa);
    STATE(1, GL_POINT_SIZE, glPointSize(1), glPointSize, 4.5f);
    STATE(1, GL_POINT_SIZE_MIN, glPointParameterf(GL_POINT_SIZE_MIN, 1), glPointParameterf, GL_POINT_SIZE_MIN, 2);
    STATE(1, GL_POINT_SIZE_MIN, glPointParameterf(GL_POINT_SIZE_MIN, 1), glPointParameterfARB, GL_POINT_SIZE_MIN, 3);
    STATE(1, GL_POINT_SPRITE_COORD_ORIGIN, glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, GL_UPPER_LEFT), glPointParameteri, GL_POINT_SPRITE_COORD_ORIGIN, GL_LOWER_LEFT);
    STATE(1, GL_POINT_FADE_THRESHOLD_SIZE, glPointParameterf(GL_POINT_FADE_THRESHOLD_SIZE, 1), glPointParameteriNV, GL_POINT_FADE_THRESHOLD_SIZE, 3);
    STATE(3, GL_POINT_DISTANCE_ATTENUATION, glPointParameterfv(GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, 0, 0)), glPointParameterfv, GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, .5, .25));
    STATE(3, GL_POINT_DISTANCE_ATTENUATION, glPointParameterfv(GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, 0, 0)), glPointParameterfvARB, GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, .5, .75));
    STATE(3, GL_POINT_DISTANCE_ATTENUATION, glPointParameterfv(GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, 0, 0)), glPointParameteriv, GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLint, 1, 2, 3));
    STATE(3, GL_POINT_DISTANCE_ATTENUATION, glPointParameterfv(GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLfloat, 1, 0, 0)), glPointParameterivNV, GL_POINT_DISTANCE_ATTENUATION, VECTOR(GLint, 3, 2, 1));
    STATE(1, GL_SAMPLE_COVERAGE_VALUE, glSampleCoverage(1, 0), glSampleCoverage, .5f, 1);
    STATE(1, GL_SAMPLE_COVERAGE_INVERT, glSampleCoverage(1, 0), glSampleCoverageARB, .5f, 1);
    STATE(2, GL_MAP1_GRID_DOMAIN, glMapGrid1f(1, 0, 1), glMapGrid1f, 5, .25f, .75f);
    STATE(1, GL_MAP1_GRID_SEGMENTS, glMapGrid1f(1, 0, 1), glMapGrid1d, 5, .25, .75);
    STATE(4, GL_MAP2_GRID_DOMAIN, glMapGrid2f(1, 0, 1, 1, 0, 1), glMapGrid2f, 5, .25f, .75f, 6, 2, 3);
    STATE(2, GL_MAP2_GRID_SEGMENTS, glMapGrid2f(1, 0, 1, 1, 0, 1), glMapGrid2d, 5, .25, .75, 6, 2, 3);
    SET(1, 4, clip, GL_CLIP_PLANE1, 0, glClipPlane(GL_CLIP_PLANE1, VECTOR(GLdouble, 0, 0, 0, 0)), glClipPlane, GL_CLIP_PLANE1, VECTOR(GLdouble, 1, -2, 3, .5));
}

static void hints(void)
{
    static const GLenum all[] = {GL_FOG_HINT, GL_LINE_SMOOTH_HINT, GL_PERSPECTIVE_CORRECTION_HINT, GL_POINT_SMOOTH_HINT, GL_POLYGON_SMOOTH_HINT,
                                 GL_GENERATE_MIPMAP_HINT, GL_TEXTURE_COMPRESSION_HINT, GL_FRAGMENT_SHADER_DERIVATIVE_HINT, GL_TRANSFORM_HINT_APPLE};
    for (unsigned k = 0; k < sizeof(all) / sizeof(all[0]); ++k) STATE(1, all[k], glHint(all[k], GL_DONT_CARE), glHint, all[k], GL_NICEST);
}

static void toggles(void)
{
    static const GLenum all[] = {GL_ALPHA_TEST, GL_AUTO_NORMAL, GL_BLEND, GL_CLIP_PLANE0, GL_CLIP_PLANE5, GL_COLOR_LOGIC_OP, GL_COLOR_MATERIAL, GL_COLOR_SUM,
                                 GL_COLOR_TABLE, GL_CONVOLUTION_1D, GL_CONVOLUTION_2D, GL_CULL_FACE, GL_DEPTH_TEST, GL_DEPTH_CLAMP_NV, GL_DEPTH_BOUNDS_TEST_EXT,
                                 GL_DITHER, GL_FOG, GL_FRAGMENT_PROGRAM_ARB, GL_HISTOGRAM, GL_INDEX_LOGIC_OP, GL_LIGHT0, GL_LIGHT7, GL_LIGHTING, GL_LINE_SMOOTH,
                                 GL_LINE_STIPPLE, GL_MAP1_COLOR_4, GL_MAP1_INDEX, GL_MAP1_NORMAL, GL_MAP1_TEXTURE_COORD_1, GL_MAP1_TEXTURE_COORD_4, GL_MAP1_VERTEX_3,
                                 GL_MAP1_VERTEX_4, GL_MAP2_COLOR_4, GL_MAP2_NORMAL, GL_MAP2_TEXTURE_COORD_3, GL_MAP2_VERTEX_3, GL_MAP2_VERTEX_4, GL_MINMAX,
                                 GL_MULTISAMPLE, GL_NORMALIZE, GL_POINT_SMOOTH, GL_POINT_SPRITE, GL_POLYGON_OFFSET_FILL, GL_POLYGON_OFFSET_LINE,
                                 GL_POLYGON_OFFSET_POINT, GL_POLYGON_SMOOTH, GL_POLYGON_STIPPLE, GL_POST_COLOR_MATRIX_COLOR_TABLE, GL_POST_CONVOLUTION_COLOR_TABLE,
                                 GL_RESCALE_NORMAL, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_ALPHA_TO_ONE, GL_SAMPLE_COVERAGE, GL_SCISSOR_TEST, GL_SEPARABLE_2D,
                                 GL_STENCIL_TEST, GL_STENCIL_TEST_TWO_SIDE_EXT, GL_TEXTURE_1D, GL_TEXTURE_2D, GL_TEXTURE_3D, GL_TEXTURE_CUBE_MAP,
                                 GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_GEN_S, GL_TEXTURE_GEN_T, GL_TEXTURE_GEN_R, GL_TEXTURE_GEN_Q, GL_VERTEX_PROGRAM_ARB,
                                 GL_VERTEX_PROGRAM_POINT_SIZE_ARB, GL_VERTEX_PROGRAM_TWO_SIDE_ARB, GL_FRAMEBUFFER_SRGB_EXT, GL_RASTER_POSITION_UNCLIPPED_IBM};
    for (unsigned k = 0; k < sizeof(all) / sizeof(all[0]); ++k) {
        printf("%x ", all[k]);
        if (all[k] == GL_DITHER || all[k] == GL_MULTISAMPLE) SET(1, 1, enabled, all[k], 0, glEnable(all[k]), glDisable, all[k]);
        else SET(1, 1, enabled, all[k], 0, glDisable(all[k]), glEnable, all[k]);
    }
    SET(1, 1, enabled, GL_BLEND, 0, glDisable(GL_BLEND), glEnableIndexedEXT, GL_BLEND, 0);
    SET(1, 1, enabled, GL_BLEND, 0, glEnable(GL_BLEND), glDisableIndexedEXT, GL_BLEND, 0);
    glDisable(GL_BLEND);
}

static void lighting(void)
{
    static const GLfloat none[4] = {0};
#define LIGHT(n, what, name, ...) SET(1, n, light, GL_LIGHT2, what, glLightfv(GL_LIGHT2, what, reset), name, GL_LIGHT2, what, __VA_ARGS__)
    const GLfloat *reset = none;
    LIGHT(4, GL_AMBIENT, glLightfv, VECTOR(GLfloat, .5, -2, 3, 1));
    LIGHT(4, GL_DIFFUSE, glLightiv, VECTOR(GLint, 0x7fffffff, -0x7fffffff, 0x3fffffff, 0));
    LIGHT(4, GL_SPECULAR, glLightiv, VECTOR(GLint, 0x7fffffff, 0, 0, 0x7fffffff));
    LIGHT(4, GL_POSITION, glLightiv, VECTOR(GLint, 1, 2, 3, 0));
    LIGHT(3, GL_SPOT_DIRECTION, glLightiv, VECTOR(GLint, 1, 2, 3));
    LIGHT(1, GL_SPOT_EXPONENT, glLighti, 7);
    LIGHT(1, GL_SPOT_CUTOFF, glLightf, 45.5f);
    LIGHT(1, GL_CONSTANT_ATTENUATION, glLightf, .5f);
    LIGHT(1, GL_LINEAR_ATTENUATION, glLighti, 2);
    LIGHT(1, GL_QUADRATIC_ATTENUATION, glLightiv, VECTOR(GLint, 3));
    STATE(4, GL_LIGHT_MODEL_AMBIENT, glLightModelfv(GL_LIGHT_MODEL_AMBIENT, none), glLightModelfv, GL_LIGHT_MODEL_AMBIENT, VECTOR(GLfloat, 1, 2, .5, 0));
    STATE(4, GL_LIGHT_MODEL_AMBIENT, glLightModelfv(GL_LIGHT_MODEL_AMBIENT, none), glLightModeliv, GL_LIGHT_MODEL_AMBIENT, VECTOR(GLint, 0x7fffffff, 0, 0x3fffffff, 0));
    STATE(1, GL_LIGHT_MODEL_LOCAL_VIEWER, glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, 0), glLightModelf, GL_LIGHT_MODEL_LOCAL_VIEWER, .5f);
    STATE(1, GL_LIGHT_MODEL_TWO_SIDE, glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 0), glLightModeli, GL_LIGHT_MODEL_TWO_SIDE, 5);
    STATE(1, GL_LIGHT_MODEL_COLOR_CONTROL, glLightModeli(GL_LIGHT_MODEL_COLOR_CONTROL, GL_SINGLE_COLOR), glLightModeli, GL_LIGHT_MODEL_COLOR_CONTROL, GL_SEPARATE_SPECULAR_COLOR);
    STATE(1, GL_COLOR_MATERIAL_PARAMETER, glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE), glColorMaterial, GL_FRONT, GL_EMISSION);
    STATE(1, GL_COLOR_MATERIAL_FACE, glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE), glColorMaterial, GL_FRONT, GL_EMISSION);
#define MATERIAL(n, face, what, name, side, ...) SET(1, n, material, face, what, glMaterialfv(GL_FRONT_AND_BACK, what, reset), name, side, what, __VA_ARGS__)
    MATERIAL(4, GL_FRONT, GL_AMBIENT, glMaterialfv, GL_FRONT, VECTOR(GLfloat, .5, -2, 3, 1));
    MATERIAL(4, GL_BACK, GL_DIFFUSE, glMaterialfv, GL_FRONT_AND_BACK, VECTOR(GLfloat, .5, -2, 3, 1));
    MATERIAL(4, GL_FRONT, GL_SPECULAR, glMaterialiv, GL_FRONT, VECTOR(GLint, 0x7fffffff, 0, -0x7fffffff, 0));
    MATERIAL(4, GL_BACK, GL_EMISSION, glMaterialiv, GL_BACK, VECTOR(GLint, 0x7fffffff, 0, -0x7fffffff, 0));
    MATERIAL(1, GL_FRONT, GL_SHININESS, glMaterialf, GL_FRONT, 12.5f);
    MATERIAL(1, GL_BACK, GL_SHININESS, glMateriali, GL_BACK, 12);
    MATERIAL(1, GL_BACK, GL_SHININESS, glMaterialiv, GL_BACK, VECTOR(GLint, 99));
    MATERIAL(3, GL_FRONT, GL_COLOR_INDEXES, glMaterialfv, GL_FRONT, VECTOR(GLfloat, 3, 4, 5));
    MATERIAL(3, GL_FRONT, GL_COLOR_INDEXES, glMaterialiv, GL_FRONT, VECTOR(GLint, 3, 4, 5));
#define FOG(n, what, name, ...) STATE(n, what, glFogfv(what, reset), name, what, __VA_ARGS__)
    GLfloat exp[] = {GL_EXP};
    FOG(1, GL_FOG_DENSITY, glFogf, .25f);
    FOG(1, GL_FOG_START, glFogi, 3);
    FOG(1, GL_FOG_END, glFogiv, VECTOR(GLint, 7));
    FOG(4, GL_FOG_COLOR, glFogfv, VECTOR(GLfloat, .5, 1, 0, 1));
    FOG(4, GL_FOG_COLOR, glFogiv, VECTOR(GLint, 0x7fffffff, 0, 0x3fffffff, 0));
    FOG(1, GL_FOG_INDEX, glFogi, 5);
    reset = exp;
    FOG(1, GL_FOG_MODE, glFogi, GL_LINEAR);
    FOG(1, GL_FOG_MODE, glFogf, GL_EXP2);
    STATE(1, GL_FOG_COORD_SRC, glFogi(GL_FOG_COORD_SRC, GL_FRAGMENT_DEPTH), glFogi, GL_FOG_COORD_SRC, GL_FOG_COORD);
}

static void texturing(void)
{
    static const GLfloat zero[4] = {0};
#define ENV(n, target, what, start, name, ...) SET(1, n, environment, target, what, glTexEnvf(target, what, start), name, target, what, __VA_ARGS__)
    ENV(1, GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE, glTexEnvi, GL_DECAL);
    ENV(1, GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE, glTexEnvf, GL_REPLACE);
    ENV(1, GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE, glTexEnviv, VECTOR(GLint, GL_COMBINE));
    ENV(1, GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE, glTexEnvi, GL_INTERPOLATE);
    ENV(1, GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE, glTexEnvfv, VECTOR(GLfloat, GL_ADD_SIGNED));
    ENV(1, GL_TEXTURE_ENV, GL_SRC0_RGB, GL_TEXTURE, glTexEnvi, GL_PREVIOUS);
    ENV(1, GL_TEXTURE_ENV, GL_SRC1_RGB, GL_PREVIOUS, glTexEnvi, GL_TEXTURE1);
    ENV(1, GL_TEXTURE_ENV, GL_SRC2_ALPHA, GL_CONSTANT, glTexEnvi, GL_TEXTURE);
    ENV(1, GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR, glTexEnvi, GL_ONE_MINUS_SRC_ALPHA);
    ENV(1, GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA, glTexEnvi, GL_ONE_MINUS_SRC_ALPHA);
    ENV(1, GL_TEXTURE_ENV, GL_RGB_SCALE, 1, glTexEnvi, 2);
    ENV(1, GL_TEXTURE_ENV, GL_ALPHA_SCALE, 1, glTexEnvf, 4);
    ENV(1, GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, 0, glTexEnvf, .5f);
    ENV(1, GL_POINT_SPRITE, GL_COORD_REPLACE, 0, glTexEnvi, 1);
    SET(1, 4, environment, GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, zero), glTexEnvfv, GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, VECTOR(GLfloat, .5, 1, 0, .25));
    SET(1, 4, environment, GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, zero), glTexEnviv, GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, VECTOR(GLint, 0x7fffffff, 0, 0x3fffffff, 0));
#define GEN(n, coord, what, start, name, ...) SET(1, n, generation, coord, what, glTexGenfv(coord, what, start), name, coord, what, __VA_ARGS__)
    static const GLfloat linear[4] = {GL_EYE_LINEAR};
    GEN(1, GL_S, GL_TEXTURE_GEN_MODE, linear, glTexGeni, GL_SPHERE_MAP);
    GEN(1, GL_T, GL_TEXTURE_GEN_MODE, linear, glTexGenf, GL_OBJECT_LINEAR);
    GEN(1, GL_R, GL_TEXTURE_GEN_MODE, linear, glTexGend, GL_REFLECTION_MAP);
    GEN(4, GL_S, GL_OBJECT_PLANE, zero, glTexGenfv, VECTOR(GLfloat, 1, 2, 3, .5));
    GEN(4, GL_T, GL_OBJECT_PLANE, zero, glTexGeniv, VECTOR(GLint, 1, 2, 3, 4));
    GEN(4, GL_Q, GL_EYE_PLANE, zero, glTexGendv, VECTOR(GLdouble, 1, 2, 3, .5));
    glBindTexture(GL_TEXTURE_2D, 5);
#define TEX(n, what, start, name, ...) SET(1, n, texture, GL_TEXTURE_2D, what, glTexParameterf(GL_TEXTURE_2D, what, start), name, GL_TEXTURE_2D, what, __VA_ARGS__)
    TEX(1, GL_TEXTURE_MIN_FILTER, GL_LINEAR, glTexParameteri, GL_NEAREST);
    TEX(1, GL_TEXTURE_MAG_FILTER, GL_LINEAR, glTexParameterf, GL_NEAREST);
    TEX(1, GL_TEXTURE_WRAP_S, GL_REPEAT, glTexParameteriv, VECTOR(GLint, GL_CLAMP));
    TEX(1, GL_TEXTURE_WRAP_T, GL_REPEAT, glTexParameterfv, VECTOR(GLfloat, GL_CLAMP_TO_EDGE));
    TEX(1, GL_TEXTURE_WRAP_R, GL_REPEAT, glTexParameteri, GL_MIRRORED_REPEAT);
    TEX(1, GL_TEXTURE_MIN_LOD, -1000, glTexParameterf, .5f);
    TEX(1, GL_TEXTURE_MAX_LOD, 1000, glTexParameteri, 5);
    TEX(1, GL_TEXTURE_BASE_LEVEL, 0, glTexParameteri, 1);
    TEX(1, GL_TEXTURE_MAX_LEVEL, 1000, glTexParameteri, 3);
    TEX(1, GL_TEXTURE_LOD_BIAS, 0, glTexParameterf, .5f);
    TEX(1, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1, glTexParameterf, 4);
    TEX(1, GL_TEXTURE_COMPARE_MODE, GL_NONE, glTexParameteri, GL_COMPARE_R_TO_TEXTURE);
    TEX(1, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL, glTexParameteri, GL_GREATER);
    TEX(1, GL_DEPTH_TEXTURE_MODE, GL_LUMINANCE, glTexParameteri, GL_ALPHA);
    TEX(1, GL_GENERATE_MIPMAP, 0, glTexParameteri, 1);
    TEX(1, GL_TEXTURE_PRIORITY, 1, glTexParameterf, .5f);
    TEX(1, GL_TEXTURE_PRIORITY, 1, glTexParameterfv, VECTOR(GLfloat, .25f));
    SET(1, 1, texture, GL_TEXTURE_2D, GL_TEXTURE_PRIORITY, glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_PRIORITY, 1), glPrioritizeTextures, 1, VECTOR(GLuint, 5), VECTOR(GLfloat, .75f));
#define BORDER(name, ...) SET(1, 4, texture, GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, zero), name, GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, __VA_ARGS__)
    BORDER(glTexParameterfv, VECTOR(GLfloat, .5, .25, .75, 1));
    BORDER(glTexParameteriv, VECTOR(GLint, 0x7fffffff, 0, 0x3fffffff, 0));
    glBindTexture(GL_TEXTURE_2D, 0);
    STATE(1, GL_TEXTURE_BINDING_2D, glBindTexture(GL_TEXTURE_2D, 0), glBindTexture, GL_TEXTURE_2D, 5);
    STATE(1, GL_TEXTURE_BINDING_3D, glBindTexture(GL_TEXTURE_3D, 0), glBindTexture, GL_TEXTURE_3D, 6);
    STATE(1, GL_ACTIVE_TEXTURE, glActiveTexture(GL_TEXTURE0), glActiveTexture, GL_TEXTURE3);
    STATE(1, GL_ACTIVE_TEXTURE, glActiveTexture(GL_TEXTURE0), glActiveTextureARB, GL_TEXTURE2);
    STATE(1, GL_ACTIVE_STENCIL_FACE_EXT, glActiveStencilFaceEXT(GL_FRONT), glActiveStencilFaceEXT, GL_BACK);
    STATE(1, GL_LIST_BASE, glListBase(0), glListBase, 12);
    STATE(1, GL_MATRIX_MODE, glMatrixMode(GL_MODELVIEW), glMatrixMode, GL_TEXTURE);
}

static void pixels(void)
{
    STATE(1, GL_ZOOM_X, glPixelZoom(1, 1), glPixelZoom, 2, -3);
    STATE(1, GL_ZOOM_Y, glPixelZoom(1, 1), glPixelZoom, 2, -3);
    STATE(1, GL_RED_SCALE, glPixelTransferf(GL_RED_SCALE, 1), glPixelTransferf, GL_RED_SCALE, .5f);
    STATE(1, GL_ALPHA_BIAS, glPixelTransferf(GL_ALPHA_BIAS, 0), glPixelTransferi, GL_ALPHA_BIAS, 2);
    STATE(1, GL_MAP_COLOR, glPixelTransferi(GL_MAP_COLOR, 0), glPixelTransferi, GL_MAP_COLOR, 7);
    STATE(1, GL_INDEX_SHIFT, glPixelTransferi(GL_INDEX_SHIFT, 0), glPixelTransferf, GL_INDEX_SHIFT, 3);
    STATE(1, GL_DEPTH_SCALE, glPixelTransferf(GL_DEPTH_SCALE, 1), glPixelTransferf, GL_DEPTH_SCALE, .5f);
    STATE(1, GL_POST_COLOR_MATRIX_RED_SCALE, glPixelTransferf(GL_POST_COLOR_MATRIX_RED_SCALE, 1), glPixelTransferf, GL_POST_COLOR_MATRIX_RED_SCALE, .5f);
    SET(0, 2, map, GL_PIXEL_MAP_R_TO_R, 0, glPixelMapfv(GL_PIXEL_MAP_R_TO_R, 2, VECTOR(GLfloat, 0, 0)), glPixelMapfv, GL_PIXEL_MAP_R_TO_R, 2, VECTOR(GLfloat, .25, .5));
    SET(0, 2, map, GL_PIXEL_MAP_R_TO_R, 0, glPixelMapfv(GL_PIXEL_MAP_R_TO_R, 2, VECTOR(GLfloat, 0, 0)), glPixelMapusv, GL_PIXEL_MAP_R_TO_R, 2, VECTOR(GLushort, 65535, 13107));
    SET(0, 2, map, GL_PIXEL_MAP_A_TO_A, 0, glPixelMapfv(GL_PIXEL_MAP_A_TO_A, 2, VECTOR(GLfloat, 0, 0)), glPixelMapuiv, GL_PIXEL_MAP_A_TO_A, 2, VECTOR(GLuint, ~0u, 0));
    SET(0, 2, map, GL_PIXEL_MAP_I_TO_I, 0, glPixelMapfv(GL_PIXEL_MAP_I_TO_I, 2, VECTOR(GLfloat, 0, 0)), glPixelMapuiv, GL_PIXEL_MAP_I_TO_I, 2, VECTOR(GLuint, 5, 6));
    SET(0, 2, map, GL_PIXEL_MAP_S_TO_S, 0, glPixelMapfv(GL_PIXEL_MAP_S_TO_S, 2, VECTOR(GLfloat, 0, 0)), glPixelMapusv, GL_PIXEL_MAP_S_TO_S, 2, VECTOR(GLushort, 5, 6));
}

static void matrices(void)
{
    GLfloat f[16];
    GLdouble d[16];
    for (int k = 0; k < 16; ++k) f[k] = d[k] = k + .5f;
#define MATRIX(name, ...) FREE(16, GL_MODELVIEW_MATRIX, glLoadMatrixf(VECTOR(GLfloat, 1, 0, 0, 0, 0, 2, 0, 0, 0, 0, 3, 0, 1, 2, 3, 1)), name, __VA_ARGS__)
    MATRIX(glLoadMatrixf, f);
    MATRIX(glLoadMatrixd, d);
    MATRIX(glMultMatrixf, f);
    MATRIX(glMultMatrixd, d);
    MATRIX(glLoadTransposeMatrixf, f);
    MATRIX(glLoadTransposeMatrixd, d);
    MATRIX(glMultTransposeMatrixf, f);
    MATRIX(glMultTransposeMatrixd, d);
    MATRIX(glLoadTransposeMatrixfARB, f);
    MATRIX(glLoadTransposeMatrixdARB, d);
    MATRIX(glMultTransposeMatrixfARB, f);
    MATRIX(glMultTransposeMatrixdARB, d);
    MATRIX(glTranslatef, 1, 2, 3);
    MATRIX(glTranslated, 1, 2, 3);
    MATRIX(glScalef, 1, 2, 3);
    MATRIX(glScaled, 1, 2, 3);
    MATRIX(glRotatef, 180, 1, 0, 0);
    MATRIX(glRotated, 180, 0, 0, 5);
    MATRIX(glOrtho, -2, 2, -4, 4, -8, 8);
    MATRIX(glFrustum, -1, 1, -1, 1, 1, 3);
    glLoadIdentity();
}

static void binding(GLenum a, GLenum b, GLfloat *v)
{
    GLint i = 0;
    glGetProgramivARB(a, b, &i);
    v[0] = i;
}

static void programs(void)
{
    static const char text[] = "!!ARBvp1.0\nPARAM p = program.local[3];\nMOV result.position, p;\nEND\n";
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 1);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, strlen(text), text);
#define PARAMETER(get, reset, name, ...) SET(0, 4, get, GL_VERTEX_PROGRAM_ARB, 3, reset(GL_VERTEX_PROGRAM_ARB, 3, 0, 0, 0, 0), name, GL_VERTEX_PROGRAM_ARB, 3, __VA_ARGS__)
    PARAMETER(program, glProgramLocalParameter4fARB, glProgramLocalParameter4fARB, 1, 2, 3, .5f);
    PARAMETER(program, glProgramLocalParameter4fARB, glProgramLocalParameter4dARB, 1, 2, 3, .5);
    PARAMETER(program, glProgramLocalParameter4fARB, glProgramLocalParameter4fvARB, VECTOR(GLfloat, 1, 2, 3, .5));
    PARAMETER(program, glProgramLocalParameter4fARB, glProgramLocalParameter4dvARB, VECTOR(GLdouble, 1, 2, 3, .5));
    PARAMETER(program, glProgramLocalParameter4fARB, glProgramLocalParameters4fvEXT, 1, VECTOR(GLfloat, 1, 2, 3, .5));
    PARAMETER(surroundings, glProgramEnvParameter4fARB, glProgramEnvParameter4fARB, 1, 2, 3, .5f);
    PARAMETER(surroundings, glProgramEnvParameter4fARB, glProgramEnvParameter4dARB, 1, 2, 3, .5);
    PARAMETER(surroundings, glProgramEnvParameter4fARB, glProgramEnvParameter4fvARB, VECTOR(GLfloat, 1, 2, 3, .5));
    PARAMETER(surroundings, glProgramEnvParameter4fARB, glProgramEnvParameter4dvARB, VECTOR(GLdouble, 1, 2, 3, .5));
    PARAMETER(surroundings, glProgramEnvParameter4fARB, glProgramEnvParameters4fvEXT, 1, VECTOR(GLfloat, 1, 2, 3, .5));
    GLdouble d[4] = {0};
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 3, 1, 2, 3, .5f);
    glGetProgramEnvParameterdvARB(GL_VERTEX_PROGRAM_ARB, 3, d);
    printf("glGetProgramEnvParameterdvARB %g %g %g %g\n", d[0], d[1], d[2], d[3]);
    glProgramLocalParameter4fARB(GL_VERTEX_PROGRAM_ARB, 3, 5, 6, 7, 8);
    glGetProgramLocalParameterdvARB(GL_VERTEX_PROGRAM_ARB, 3, d);
    printf("glGetProgramLocalParameterdvARB %g %g %g %g\n", d[0], d[1], d[2], d[3]);
    SET(1, 1, binding, GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_BINDING_ARB, glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 1), glBindProgramARB, GL_VERTEX_PROGRAM_ARB, 2);
}

int main(void)
{
    if (!offscreen_open(32, 32, 1, 0)) return 1;
    colors();
    depths();
    shapes();
    hints();
    toggles();
    lighting();
    texturing();
    pixels();
    matrices();
    programs();
    offscreen_close();
    return 0;
}
