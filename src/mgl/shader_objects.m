#include "mgl.h"
#include "api.h"

#include <OpenGL/gltypes.h>
#include <stdlib.h>
#include <string.h>

#define CTX                                                                                                            \
    struct mgl_ctx *ctx = mgl_current;                                                                                 \
    if (!ctx) return
#define CTXV(v)                                                                                                        \
    struct mgl_ctx *ctx = mgl_current;                                                                                 \
    if (!ctx) return v

enum {
    PROGRAM_OBJECT = 0x8B40,
    SHADER_OBJECT = 0x8B48,
    OBJECT_TYPE = 0x8B4E,
    OBJECT_SUBTYPE = 0x8B4F,
};

static GLuint name_of(GLhandleARB h) { return (GLuint)(uintptr_t)h; }

GLhandleARB mgl_glCreateShaderObjectARB(GLenum type) { return (GLhandleARB)(uintptr_t)mgl_glCreateShader(type); }
GLhandleARB mgl_glCreateProgramObjectARB(void) { return (GLhandleARB)(uintptr_t)mgl_glCreateProgram(); }
void mgl_glCompileShaderARB(GLhandleARB shader) { mgl_glCompileShader(name_of(shader)); }
void mgl_glAttachObjectARB(GLhandleARB program, GLhandleARB shader) { mgl_glAttachShader(name_of(program), name_of(shader)); }
void mgl_glDetachObjectARB(GLhandleARB program, GLhandleARB shader) { mgl_glDetachShader(name_of(program), name_of(shader)); }
void mgl_glLinkProgramARB(GLhandleARB program) { mgl_glLinkProgram(name_of(program)); }
void mgl_glUseProgramObjectARB(GLhandleARB program) { mgl_glUseProgram(name_of(program)); }
void mgl_glValidateProgramARB(GLhandleARB program) { mgl_glValidateProgram(name_of(program)); }

void mgl_glDeleteObjectARB(GLhandleARB object)
{
    GLuint name = name_of(object);
    if (!name) return;
    if (mgl_glIsShader(name)) mgl_glDeleteShader(name);
    else if (mgl_glIsProgram(name)) mgl_glDeleteProgram(name);
    else if (mgl_current) mgl_error(mgl_current, GL_INVALID_VALUE);
}

GLhandleARB mgl_glGetHandleARB(GLenum pname)
{
    CTXV(NULL);
    if (pname != PROGRAM_OBJECT) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return NULL;
    }
    return (GLhandleARB)(uintptr_t)(ctx->program ? ctx->program->name : 0);
}

void mgl_glGetObjectParameterivARB(GLhandleARB object, GLenum pname, GLint *out)
{
    CTX;
    GLuint name = name_of(object);
    int shader = mgl_glIsShader(name), program = !shader && mgl_glIsProgram(name);
    if (!shader && !program) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    if (pname == OBJECT_TYPE) {
        *out = shader ? SHADER_OBJECT : PROGRAM_OBJECT;
        return;
    }
    if (pname == OBJECT_SUBTYPE) {
        if (shader) mgl_glGetShaderiv(name, GL_SHADER_TYPE, out);
        else mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    if (pname == GL_ATTACHED_SHADERS && shader) {
        mgl_error(ctx, GL_INVALID_OPERATION);
        return;
    }
    if (shader) mgl_glGetShaderiv(name, pname, out);
    else mgl_glGetProgramiv(name, pname, out);
}

void mgl_glGetObjectParameterfvARB(GLhandleARB object, GLenum pname, GLfloat *out)
{
    GLint v = 0;
    mgl_glGetObjectParameterivARB(object, pname, &v);
    *out = (GLfloat)v;
}

void mgl_glGetInfoLogARB(GLhandleARB object, GLsizei size, GLsizei *length, GLcharARB *out)
{
    GLuint name = name_of(object);
    if (mgl_glIsShader(name)) mgl_glGetShaderInfoLog(name, size, length, out);
    else if (mgl_glIsProgram(name)) mgl_glGetProgramInfoLog(name, size, length, out);
    else if (mgl_current) mgl_error(mgl_current, GL_INVALID_VALUE);
}

void mgl_glGetShaderSourceARB(GLhandleARB shader, GLsizei size, GLsizei *length, GLcharARB *out)
{
    mgl_glGetShaderSource(name_of(shader), size, length, out);
}

void mgl_glBindAttribLocationARB(GLhandleARB program, GLuint index, const GLcharARB *name)
{
    mgl_glBindAttribLocation(name_of(program), index, name);
}

GLint mgl_glGetAttribLocationARB(GLhandleARB program, const GLcharARB *name)
{
    return mgl_glGetAttribLocation(name_of(program), name);
}

void mgl_glGetActiveAttribARB(GLhandleARB program, GLuint index, GLsizei size, GLsizei *length, GLint *count, GLenum *type,
                              GLcharARB *out)
{
    mgl_glGetActiveAttrib(name_of(program), index, size, length, count, type, out);
}

GLint mgl_glGetUniformLocationARB(GLhandleARB program, const GLcharARB *name)
{
    return mgl_glGetUniformLocation(name_of(program), name);
}

void mgl_glGetActiveUniformARB(GLhandleARB program, GLuint index, GLsizei size, GLsizei *length, GLint *count, GLenum *type,
                               GLcharARB *out)
{
    mgl_glGetActiveUniform(name_of(program), index, size, length, count, type, out);
}

void mgl_glGetUniformfvARB(GLhandleARB program, GLint location, GLfloat *out) { mgl_glGetUniformfv(name_of(program), location, out); }
void mgl_glGetUniformivARB(GLhandleARB program, GLint location, GLint *out) { mgl_glGetUniformiv(name_of(program), location, out); }

void mgl_glUniform1fARB(GLint l, GLfloat x) { mgl_glUniform1f(l, x); }
void mgl_glUniform2fARB(GLint l, GLfloat x, GLfloat y) { mgl_glUniform2f(l, x, y); }
void mgl_glUniform3fARB(GLint l, GLfloat x, GLfloat y, GLfloat z) { mgl_glUniform3f(l, x, y, z); }
void mgl_glUniform4fARB(GLint l, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { mgl_glUniform4f(l, x, y, z, w); }
void mgl_glUniform1iARB(GLint l, GLint x) { mgl_glUniform1i(l, x); }
void mgl_glUniform2iARB(GLint l, GLint x, GLint y) { mgl_glUniform2i(l, x, y); }
void mgl_glUniform3iARB(GLint l, GLint x, GLint y, GLint z) { mgl_glUniform3i(l, x, y, z); }
void mgl_glUniform4iARB(GLint l, GLint x, GLint y, GLint z, GLint w) { mgl_glUniform4i(l, x, y, z, w); }
void mgl_glUniform1fvARB(GLint l, GLsizei n, const GLfloat *v) { mgl_glUniform1fv(l, n, v); }
void mgl_glUniform2fvARB(GLint l, GLsizei n, const GLfloat *v) { mgl_glUniform2fv(l, n, v); }
void mgl_glUniform3fvARB(GLint l, GLsizei n, const GLfloat *v) { mgl_glUniform3fv(l, n, v); }
void mgl_glUniform4fvARB(GLint l, GLsizei n, const GLfloat *v) { mgl_glUniform4fv(l, n, v); }
void mgl_glUniform1ivARB(GLint l, GLsizei n, const GLint *v) { mgl_glUniform1iv(l, n, v); }
void mgl_glUniform2ivARB(GLint l, GLsizei n, const GLint *v) { mgl_glUniform2iv(l, n, v); }
void mgl_glUniform3ivARB(GLint l, GLsizei n, const GLint *v) { mgl_glUniform3iv(l, n, v); }
void mgl_glUniform4ivARB(GLint l, GLsizei n, const GLint *v) { mgl_glUniform4iv(l, n, v); }
void mgl_glUniformMatrix2fvARB(GLint l, GLsizei n, GLboolean t, const GLfloat *v) { mgl_glUniformMatrix2fv(l, n, t, v); }
void mgl_glUniformMatrix3fvARB(GLint l, GLsizei n, GLboolean t, const GLfloat *v) { mgl_glUniformMatrix3fv(l, n, t, v); }
void mgl_glUniformMatrix4fvARB(GLint l, GLsizei n, GLboolean t, const GLfloat *v) { mgl_glUniformMatrix4fv(l, n, t, v); }

void mgl_glVertexAttrib1fARB(GLuint i, GLfloat x) { mgl_glVertexAttrib4f(i, x, 0, 0, 1); }
void mgl_glVertexAttrib2fARB(GLuint i, GLfloat x, GLfloat y) { mgl_glVertexAttrib4f(i, x, y, 0, 1); }
void mgl_glVertexAttrib3fARB(GLuint i, GLfloat x, GLfloat y, GLfloat z) { mgl_glVertexAttrib4f(i, x, y, z, 1); }
void mgl_glVertexAttrib4fARB(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { mgl_glVertexAttrib4f(i, x, y, z, w); }
void mgl_glVertexAttrib1fvARB(GLuint i, const GLfloat *v) { mgl_glVertexAttrib4f(i, v[0], 0, 0, 1); }
void mgl_glVertexAttrib2fvARB(GLuint i, const GLfloat *v) { mgl_glVertexAttrib4f(i, v[0], v[1], 0, 1); }
void mgl_glVertexAttrib3fvARB(GLuint i, const GLfloat *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], 1); }
void mgl_glVertexAttrib4fvARB(GLuint i, const GLfloat *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib1dARB(GLuint i, GLdouble x) { mgl_glVertexAttrib4f(i, (GLfloat)x, 0, 0, 1); }
void mgl_glVertexAttrib2dARB(GLuint i, GLdouble x, GLdouble y) { mgl_glVertexAttrib4f(i, (GLfloat)x, (GLfloat)y, 0, 1); }
void mgl_glVertexAttrib3dARB(GLuint i, GLdouble x, GLdouble y, GLdouble z)
{
    mgl_glVertexAttrib4f(i, (GLfloat)x, (GLfloat)y, (GLfloat)z, 1);
}
void mgl_glVertexAttrib4dARB(GLuint i, GLdouble x, GLdouble y, GLdouble z, GLdouble w)
{
    mgl_glVertexAttrib4f(i, (GLfloat)x, (GLfloat)y, (GLfloat)z, (GLfloat)w);
}
void mgl_glVertexAttrib1dvARB(GLuint i, const GLdouble *v) { mgl_glVertexAttrib4f(i, (GLfloat)v[0], 0, 0, 1); }
void mgl_glVertexAttrib2dvARB(GLuint i, const GLdouble *v) { mgl_glVertexAttrib4f(i, (GLfloat)v[0], (GLfloat)v[1], 0, 1); }
void mgl_glVertexAttrib3dvARB(GLuint i, const GLdouble *v)
{
    mgl_glVertexAttrib4f(i, (GLfloat)v[0], (GLfloat)v[1], (GLfloat)v[2], 1);
}
void mgl_glVertexAttrib4dvARB(GLuint i, const GLdouble *v)
{
    mgl_glVertexAttrib4f(i, (GLfloat)v[0], (GLfloat)v[1], (GLfloat)v[2], (GLfloat)v[3]);
}
void mgl_glVertexAttrib1sARB(GLuint i, GLshort x) { mgl_glVertexAttrib4f(i, x, 0, 0, 1); }
void mgl_glVertexAttrib2sARB(GLuint i, GLshort x, GLshort y) { mgl_glVertexAttrib4f(i, x, y, 0, 1); }
void mgl_glVertexAttrib3sARB(GLuint i, GLshort x, GLshort y, GLshort z) { mgl_glVertexAttrib4f(i, x, y, z, 1); }
void mgl_glVertexAttrib4sARB(GLuint i, GLshort x, GLshort y, GLshort z, GLshort w) { mgl_glVertexAttrib4f(i, x, y, z, w); }
void mgl_glVertexAttrib1svARB(GLuint i, const GLshort *v) { mgl_glVertexAttrib4f(i, v[0], 0, 0, 1); }
void mgl_glVertexAttrib2svARB(GLuint i, const GLshort *v) { mgl_glVertexAttrib4f(i, v[0], v[1], 0, 1); }
void mgl_glVertexAttrib3svARB(GLuint i, const GLshort *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], 1); }
void mgl_glVertexAttrib4svARB(GLuint i, const GLshort *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib4bvARB(GLuint i, const GLbyte *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib4ivARB(GLuint i, const GLint *v) { mgl_glVertexAttrib4f(i, (GLfloat)v[0], (GLfloat)v[1], (GLfloat)v[2], (GLfloat)v[3]); }
void mgl_glVertexAttrib4ubvARB(GLuint i, const GLubyte *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib4usvARB(GLuint i, const GLushort *v) { mgl_glVertexAttrib4f(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib4uivARB(GLuint i, const GLuint *v)
{
    mgl_glVertexAttrib4f(i, (GLfloat)v[0], (GLfloat)v[1], (GLfloat)v[2], (GLfloat)v[3]);
}
void mgl_glVertexAttrib4NubARB(GLuint i, GLubyte x, GLubyte y, GLubyte z, GLubyte w)
{
    mgl_glVertexAttrib4f(i, x / 255.0f, y / 255.0f, z / 255.0f, w / 255.0f);
}
void mgl_glVertexAttrib4NubvARB(GLuint i, const GLubyte *v) { mgl_glVertexAttrib4NubARB(i, v[0], v[1], v[2], v[3]); }
void mgl_glVertexAttrib4NusvARB(GLuint i, const GLushort *v)
{
    mgl_glVertexAttrib4f(i, v[0] / 65535.0f, v[1] / 65535.0f, v[2] / 65535.0f, v[3] / 65535.0f);
}
void mgl_glVertexAttrib4NuivARB(GLuint i, const GLuint *v)
{
    mgl_glVertexAttrib4f(i, (GLfloat)(v[0] / 4294967295.0), (GLfloat)(v[1] / 4294967295.0), (GLfloat)(v[2] / 4294967295.0),
                         (GLfloat)(v[3] / 4294967295.0));
}
static GLfloat snorm(double v, double max)
{
    double f = v / max;
    return (GLfloat)(f < -1 ? -1 : f);
}
void mgl_glVertexAttrib4NbvARB(GLuint i, const GLbyte *v)
{
    mgl_glVertexAttrib4f(i, snorm(v[0], 127), snorm(v[1], 127), snorm(v[2], 127), snorm(v[3], 127));
}
void mgl_glVertexAttrib4NsvARB(GLuint i, const GLshort *v)
{
    mgl_glVertexAttrib4f(i, snorm(v[0], 32767), snorm(v[1], 32767), snorm(v[2], 32767), snorm(v[3], 32767));
}
void mgl_glVertexAttrib4NivARB(GLuint i, const GLint *v)
{
    mgl_glVertexAttrib4f(i, snorm(v[0], 2147483647.0), snorm(v[1], 2147483647.0), snorm(v[2], 2147483647.0),
                         snorm(v[3], 2147483647.0));
}
void mgl_glGetVertexAttribivARB(GLuint i, GLenum pname, GLint *out) { mgl_glGetVertexAttribiv(i, pname, out); }
void mgl_glGetVertexAttribfvARB(GLuint i, GLenum pname, GLfloat *out) { mgl_glGetVertexAttribfv(i, pname, out); }
void mgl_glGetVertexAttribdvARB(GLuint i, GLenum pname, GLdouble *out)
{
    GLfloat v[4] = {0, 0, 0, 0};
    mgl_glGetVertexAttribfv(i, pname, v);
    int n = pname == GL_CURRENT_VERTEX_ATTRIB ? 4 : 1;
    for (int k = 0; k < n; ++k) out[k] = v[k];
}
