#pragma once

#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdint.h>

/* OpenGL as the program itself would call it */
uint32_t glut_gl(const char *name, uint32_t *id, uint32_t *words);
uint32_t glut_word(double value);

#define GUEST_GL(name, ...) do { \
        static uint32_t id_; \
        uint32_t words_[] = {__VA_ARGS__, 0}; \
        glut_gl("_" #name, &id_, words_); \
    } while (0)

static inline void gg_begin(GLenum mode) { GUEST_GL(glBegin, mode); }
static inline void gg_end(void) { GUEST_GL(glEnd, 0); }
static inline void gg_normal(const double *n) { GUEST_GL(glNormal3f, glut_word(n[0]), glut_word(n[1]), glut_word(n[2])); }
static inline void gg_vertex(const double *v) { GUEST_GL(glVertex3f, glut_word(v[0]), glut_word(v[1]), glut_word(v[2])); }
static inline void gg_texcoord(double s, double t) { GUEST_GL(glTexCoord2f, glut_word(s), glut_word(t)); }
static inline void gg_enable(GLenum what, int on)
{
    if (on) GUEST_GL(glEnable, what);
    else GUEST_GL(glDisable, what);
}
