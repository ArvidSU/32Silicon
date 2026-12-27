// sdk: 10.6
// Corners, colours and texture positions between glBegin and glEnd: called by name and through pointers, from two threads
// with a context each, across a change of context, and with texture modes set again and changed between the shapes.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

enum { SIZE = 32 };

struct calls {
    void (*vertex2f)(GLfloat, GLfloat);
    void (*vertex2fv)(const GLfloat *);
    void (*vertex3f)(GLfloat, GLfloat, GLfloat);
    void (*vertex3fv)(const GLfloat *);
    void (*color3f)(GLfloat, GLfloat, GLfloat);
    void (*color3fv)(const GLfloat *);
    void (*color4f)(GLfloat, GLfloat, GLfloat, GLfloat);
    void (*color4fv)(const GLfloat *);
    void (*color3ub)(GLubyte, GLubyte, GLubyte);
    void (*color3ubv)(const GLubyte *);
    void (*color4ub)(GLubyte, GLubyte, GLubyte, GLubyte);
    void (*color4ubv)(const GLubyte *);
    void (*texcoord2f)(GLfloat, GLfloat);
    void (*texcoord2fv)(const GLfloat *);
    void (*multi2f)(GLenum, GLfloat, GLfloat);
    void (*multi2fv)(GLenum, const GLfloat *);
};

static const struct calls direct = {glVertex2f, glVertex2fv, glVertex3f, glVertex3fv, glColor3f, glColor3fv, glColor4f, glColor4fv,
                                    glColor3ub, glColor3ubv, glColor4ub, glColor4ubv, glTexCoord2f, glTexCoord2fv,
                                    glMultiTexCoord2f, glMultiTexCoord2fv};
static struct calls looked_up;

static void look_up(void)
{
    static const char *const names[] = {"glVertex2f", "glVertex2fv", "glVertex3f", "glVertex3fv", "glColor3f", "glColor3fv",
                                        "glColor4f", "glColor4fv", "glColor3ub", "glColor3ubv", "glColor4ub", "glColor4ubv",
                                        "glTexCoord2f", "glTexCoord2fv", "glMultiTexCoord2fARB", "glMultiTexCoord2fvARB"};
    void **to = (void **)&looked_up;
    for (unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k) to[k] = dlsym(RTLD_DEFAULT, names[k]);
}

/* cell n of four by four, its corners given in one of four ways */
static void square(const struct calls *gl, int n, int way)
{
    float x = (float)(n % 4) * 8, y = (float)(n / 4) * 8;
    for (int k = 0; k < 4; ++k) {
        GLfloat at[3] = {x + (k == 1 || k == 2 ? 7 : 1), y + (k > 1 ? 7 : 1), 0};
        if (way == 0) gl->vertex2f(at[0], at[1]);
        else if (way == 1) gl->vertex2fv(at);
        else if (way == 2) gl->vertex3f(at[0], at[1], at[2]);
        else gl->vertex3fv(at);
    }
}

static void colors(const struct calls *gl)
{
    static const GLfloat f[] = {0, 1, 1, 1};
    static const GLubyte b[] = {255, 0, 255, 255};
    glBegin(GL_QUADS);
    gl->color3f(1, 0, 0);
    square(gl, 0, 0);
    gl->color3fv(f);
    square(gl, 1, 1);
    gl->color4f(0, 1, 0, 1);
    square(gl, 2, 2);
    gl->color4fv(f + 1);
    square(gl, 3, 3);
    gl->color3ub(0, 0, 255);
    square(gl, 4, 0);
    gl->color3ubv(b);
    square(gl, 5, 1);
    gl->color4ub(255, 255, 0, 255);
    square(gl, 6, 2);
    gl->color4ubv(b);
    square(gl, 7, 3);
    glEnd();
    gl->color3f(0, 1, 1); /* outside, for the next shape */
    glBegin(GL_QUADS);
    square(gl, 8, 0);
    glEnd();
}

static void textures(const struct calls *gl)
{
    static const GLubyte halves[] = {255, 0, 0, 255, 0, 255, 0, 255}, blue[] = {0, 0, 255, 255, 0, 0, 255, 255};
    GLuint name[2];
    glGenTextures(2, name);
    for (int unit = 0; unit < 2; ++unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, name[unit]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, unit ? blue : halves);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, unit ? GL_ADD : GL_REPLACE);
    }
    static const GLfloat left[] = {0.25f, 0.5f}, right[] = {0.75f, 0.5f};
    glBegin(GL_QUADS);
    gl->multi2f(GL_TEXTURE1, 0.5f, 0.5f);
    gl->texcoord2f(left[0], left[1]);
    square(gl, 9, 0);
    gl->texcoord2fv(right);
    square(gl, 10, 1);
    gl->multi2fv(GL_TEXTURE0, left);
    square(gl, 11, 2);
    glEnd();
    /* the same mode again, then another one for the second unit only */
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    glActiveTexture(GL_TEXTURE0);
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS);
    gl->texcoord2fv(right);
    square(gl, 12, 0);
    glEnd();
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS);
    square(gl, 13, 0);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    square(gl, 14, 0);
    glEnd();
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(2, name);
}

static void setup(void)
{
    glViewport(0, 0, SIZE, SIZE);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, SIZE, 0, SIZE, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void read_cells(char *out)
{
    GLubyte pixels[SIZE * SIZE * 4];
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int n = 0; n < 16; ++n) {
        const GLubyte *p = pixels + 4 * ((n / 4 * 8 + 4) * SIZE + n % 4 * 8 + 4);
        out[n] = (char)('0' + (p[0] > 127) + 2 * (p[1] > 127) + 4 * (p[2] > 127));
    }
    out[16] = 0;
}

static CGLContextObj make_context(void)
{
    CGLPixelFormatAttribute wanted[] = {kCGLPFAColorSize, 24, kCGLPFAAccelerated, 0};
    CGLPixelFormatObj format = NULL;
    CGLContextObj context = NULL;
    GLint count = 0;
    CGLChoosePixelFormat(wanted, &format, &count);
    CGLCreateContext(format, NULL, &context);
    CGLDestroyPixelFormat(format);
    return context;
}

static void make_target(void)
{
    GLuint buffer, target;
    glGenFramebuffersEXT(1, &buffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, buffer);
    glGenRenderbuffersEXT(1, &target);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, target);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, SIZE, SIZE);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, target);
}

struct job {
    const struct calls *gl;
    GLfloat color[3];
    int wrong;
};

static void *worker(void *opaque)
{
    struct job *job = opaque;
    CGLContextObj context = make_context();
    CGLSetCurrentContext(context);
    make_target();
    char want[17], got[17];
    memset(want, '0' + (job->color[0] > 0) + 2 * (job->color[1] > 0) + 4 * (job->color[2] > 0), 16);
    want[16] = 0;
    for (int round = 0; round < 60; ++round) {
        setup();
        for (int n = 0; n < 16; ++n) {
            glBegin(GL_QUADS);
            job->gl->color3fv(job->color);
            square(job->gl, n, n % 4);
            glEnd();
        }
        read_cells(got);
        if (strcmp(got, want)) ++job->wrong;
    }
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return NULL;
}

int main(void)
{
    char cells[17];
    look_up();
    const struct calls *const all[] = {&direct, &looked_up};
    CGLContextObj first = make_context(), second = make_context();
    CGLSetCurrentContext(first);
    make_target();
    for (int k = 0; k < 2; ++k) {
        setup();
        colors(all[k]);
        textures(all[k]);
        read_cells(cells);
        printf("%s: %s error %x\n", k ? "through pointers" : "by name", cells, glGetError());
    }

    setup();
    glBegin(GL_QUADS);
    looked_up.color3f(1, 0, 0);
    square(&looked_up, 0, 0);
    glEnd();
    CGLSetCurrentContext(second);
    make_target();
    setup();
    looked_up.color3f(0, 1, 0);
    glBegin(GL_QUADS);
    square(&looked_up, 1, 0);
    glEnd();
    read_cells(cells);
    printf("second context: %s\n", cells);
    CGLSetCurrentContext(first);
    glBegin(GL_QUADS);
    square(&looked_up, 2, 0);
    glEnd();
    read_cells(cells);
    printf("first context: %s\n", cells);
    CGLSetCurrentContext(NULL);
    looked_up.color3f(0, 0, 1);
    looked_up.vertex2f(1, 1);
    printf("no context: fine\n");

    struct job jobs[] = {{&direct, {1, 0, 0}, 0}, {&looked_up, {0, 1, 1}, 0}};
    pthread_t threads[2];
    for (int k = 0; k < 2; ++k) pthread_create(&threads[k], NULL, worker, &jobs[k]);
    for (int k = 0; k < 2; ++k) pthread_join(threads[k], NULL);
    printf("two threads: %d and %d wrong pictures\n", jobs[0].wrong, jobs[1].wrong);
    CGLDestroyContext(first);
    CGLDestroyContext(second);
    return 0;
}
