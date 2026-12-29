/* What pictures cost the processor when a game lights its scene the way games with stencil shadows did around 2004: vertices in buffers,
   indices in memory, programs in assembly language with their values set before each draw, and copies of the picture into a texture. */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { WIDTH = 640, HEIGHT = 400, SIDE = 12, VERTICES = SIDE * SIDE, INDICES = (SIDE - 1) * (SIDE - 1) * 6, MODELS = 24, SURFACES = 160, LIGHTS = 4 };

struct vertex {
    GLfloat at[3], picture[2], normal[3], tangent[2][3];
    GLubyte color[4];
};

static GLuint models[MODELS], shadows[MODELS], stream[2], pictures[12], screen, programs[6];
static GLuint indices[INDICES];
static struct vertex grid[VERTICES];
static GLfloat values[24][4], matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
static size_t used;
static unsigned frame;

static const char *const texts[6] = {
    "!!ARBvp1.0\n"
    "TEMP R0;\n"
    "SUB R0, vertex.position, program.env[4];\n"
    "SLT R0, R0, 0;\n"
    "MAD R0, R0.w, program.env[4], vertex.position;\n"
    "DP4 result.position.x, R0, state.matrix.mvp.row[0];\n"
    "DP4 result.position.y, R0, state.matrix.mvp.row[1];\n"
    "DP4 result.position.z, R0, state.matrix.mvp.row[2];\n"
    "DP4 result.position.w, R0, state.matrix.mvp.row[3];\n"
    "MOV result.color, program.env[5];\n"
    "END\n",
    "!!ARBfp1.0\nMOV result.color, fragment.color;\nEND\n",
    "!!ARBvp1.0\n"
    "OPTION ARB_position_invariant;\n"
    "TEMP R0, R1;\n"
    "PARAM half = {0.5, 0.5, 0.5, 0.5};\n"
    "SUB R0, program.env[4], vertex.position;\n"
    "DP3 result.texcoord[0].x, vertex.attrib[9], R0;\n"
    "DP3 result.texcoord[0].y, vertex.attrib[10], R0;\n"
    "DP3 result.texcoord[0].z, vertex.attrib[11], R0;\n"
    "MOV result.texcoord[1], half;\n"
    "DP4 result.texcoord[1].x, vertex.attrib[8], program.env[10];\n"
    "DP4 result.texcoord[1].y, vertex.attrib[8], program.env[11];\n"
    "MOV result.texcoord[2], half;\n"
    "DP4 result.texcoord[2].x, vertex.position, program.env[9];\n"
    "DP4 result.texcoord[3].x, vertex.position, program.env[6];\n"
    "DP4 result.texcoord[3].y, vertex.position, program.env[7];\n"
    "DP4 result.texcoord[3].w, vertex.position, program.env[8];\n"
    "DP4 result.texcoord[4].x, vertex.attrib[8], program.env[12];\n"
    "DP4 result.texcoord[4].y, vertex.attrib[8], program.env[13];\n"
    "DP4 result.texcoord[5].x, vertex.attrib[8], program.env[14];\n"
    "DP4 result.texcoord[5].y, vertex.attrib[8], program.env[15];\n"
    "SUB R1, program.env[5], vertex.position;\n"
    "ADD R0, R0, R1;\n"
    "DP3 result.texcoord[6].x, vertex.attrib[9], R0;\n"
    "DP3 result.texcoord[6].y, vertex.attrib[10], R0;\n"
    "DP3 result.texcoord[6].z, vertex.attrib[11], R0;\n"
    "MAD result.color, vertex.color, program.env[16], program.env[17];\n"
    "END\n",
    "!!ARBfp1.0\n"
    "OPTION ARB_precision_hint_fastest;\n"
    "TEMP light, color, bump, R0, R1;\n"
    "PARAM two = {2, 2, 2, 2};\n"
    "PARAM one = {-1, -1, -1, 1};\n"
    "DP3 R0, fragment.texcoord[0], fragment.texcoord[0];\n"
    "RSQ R0, R0.x;\n"
    "MUL R1, fragment.texcoord[0], R0;\n"
    "TEX bump, fragment.texcoord[1], texture[1], 2D;\n"
    "MAD bump.xyz, bump, two, one;\n"
    "DP3 light, R1, bump;\n"
    "TXP R1, fragment.texcoord[3], texture[3], 2D;\n"
    "MUL light, light, R1;\n"
    "TEX R1, fragment.texcoord[2], texture[2], 2D;\n"
    "MUL light, light, R1;\n"
    "TEX color, fragment.texcoord[4], texture[4], 2D;\n"
    "MUL color, color, program.env[0];\n"
    "DP3 R0, fragment.texcoord[6], fragment.texcoord[6];\n"
    "RSQ R0, R0.x;\n"
    "MUL R0, fragment.texcoord[6], R0;\n"
    "DP3_SAT R0, R0, bump;\n"
    "TEX R0, R0, texture[6], 2D;\n"
    "TEX R1, fragment.texcoord[5], texture[5], 2D;\n"
    "ADD R1, R1, R1;\n"
    "MUL R0, R0, program.env[1];\n"
    "MAD color, R1, R0, color;\n"
    "MUL color, light, color;\n"
    "MUL result.color, color, fragment.color;\n"
    "END\n",
    "!!ARBvp1.0\n"
    "OPTION ARB_position_invariant;\n"
    "MOV result.texcoord[0], vertex.texcoord[0];\n"
    "ADD result.texcoord[1], vertex.texcoord[0], program.local[0];\n"
    "END\n",
    "!!ARBfp1.0\n"
    "TEMP R0, R1;\n"
    "TEX R0, fragment.texcoord[1], texture[1], 2D;\n"
    "MUL R0, fragment.position, program.env[0];\n"
    "MUL R0, R0, program.env[1];\n"
    "TEX R1, R0, texture[0], 2D;\n"
    "MOV result.color, R1;\n"
    "END\n",
};

static void setup(void)
{
    for (int y = 0; y < SIDE; ++y)
        for (int x = 0; x < SIDE; ++x) {
            struct vertex *v = &grid[y * SIDE + x];
            *v = (struct vertex){{x / (SIDE - 1.0f), y / (SIDE - 1.0f), 0}, {x / 4.0f, y / 4.0f}, {0, 0, 1}, {{1, 0, 0}, {0, 1, 0}}, {255, 255, 255, 255}};
        }
    for (int y = 0, k = 0; y < SIDE - 1; ++y)
        for (int x = 0; x < SIDE - 1; ++x) {
            const int corner[6] = {0, 1, SIDE, SIDE, 1, SIDE + 1};
            for (int c = 0; c < 6; ++c) indices[k++] = (GLuint)(y * SIDE + x + corner[c]);
        }
    glGenBuffersARB(MODELS, models);
    glGenBuffersARB(MODELS, shadows);
    glGenBuffersARB(2, stream);
    for (int m = 0; m < MODELS; ++m) {
        GLfloat edge[VERTICES][4];
        for (int k = 0; k < VERTICES; ++k) memcpy(edge[k], (GLfloat[]){grid[k].at[0], grid[k].at[1], 0, (GLfloat)(k & 1)}, 16);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, models[m]);
        glBufferDataARB(GL_ARRAY_BUFFER_ARB, sizeof(grid), grid, GL_STATIC_DRAW_ARB);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, shadows[m]);
        glBufferDataARB(GL_ARRAY_BUFFER_ARB, sizeof(edge), edge, GL_STATIC_DRAW_ARB);
    }
    for (int k = 0; k < 2; ++k) {
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, stream[k]);
        glBufferDataARB(GL_ARRAY_BUFFER_ARB, 1 << 20, NULL, GL_STREAM_DRAW_ARB);
    }
    static GLubyte dots[64 * 64 * 4];
    memset(dots, 160, sizeof(dots));
    glGenTextures(12, pictures);
    for (int k = 0; k < 12; ++k) {
        glBindTexture(GL_TEXTURE_2D, pictures[k]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, dots);
    }
    glGenTextures(1, &screen);
    glBindTexture(GL_TEXTURE_2D, screen);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, WIDTH, HEIGHT, 0);
    glGenProgramsARB(6, programs);
    for (int k = 0; k < 6; ++k) {
        GLenum kind = k & 1 ? GL_FRAGMENT_PROGRAM_ARB : GL_VERTEX_PROGRAM_ARB;
        GLint wrong;
        glBindProgramARB(kind, programs[k]);
        glProgramStringARB(kind, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(texts[k]), texts[k]);
        glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &wrong);
        if (wrong >= 0) printf("program %d: %s\n", k, glGetString(GL_PROGRAM_ERROR_STRING_ARB));
    }
    for (int k = 0; k < 24; ++k)
        for (int c = 0; c < 4; ++c) values[k][c] = (GLfloat)((k * 7 + c * 3) % 5) / 4;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 16, 10, 0, -2, 2);
    glMatrixMode(GL_MODELVIEW);
    glEnableClientState(GL_VERTEX_ARRAY);
}

static void bind(int unit, GLuint picture)
{
    glActiveTextureARB(GL_TEXTURE0_ARB + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, picture);
}

static void use(int pair)
{
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, programs[pair * 2]);
    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[pair * 2 + 1]);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
}

static void place(int surface)
{
    matrix[12] = (GLfloat)(surface % 16);
    matrix[13] = (GLfloat)(surface / 16 % 10);
    glLoadMatrixf(matrix);
}

static void draw(int count) { glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, indices); }

#define FIELD(name) ((char *)start + offsetof(struct vertex, name))

/* the new vertices of a picture go one after the other into the buffer of this picture */
static size_t streamed(int vertices)
{
    size_t size = (size_t)vertices * sizeof(struct vertex), at = used;
    glBindBufferARB(GL_ARRAY_BUFFER_ARB, stream[frame & 1]);
    glBufferSubDataARB(GL_ARRAY_BUFFER_ARB, (GLintptrARB)at, (GLsizeiptrARB)size, grid);
    used += size;
    return at;
}

static void depth(void)
{
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glStencilMask(255);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    bind(0, pictures[0]);
    glEnable(GL_TEXTURE_2D);
    glColor3f(0, 0, 0);
    for (int s = 0; s < SURFACES; ++s) {
        char *start = NULL;
        place(s);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, models[s % MODELS]);
        glVertexPointer(3, GL_FLOAT, sizeof(struct vertex), FIELD(at));
        glTexCoordPointer(2, GL_FLOAT, sizeof(struct vertex), FIELD(picture));
        draw(INDICES);
    }
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDepthMask(GL_FALSE);
}

static void shadow(int light)
{
    glEnable(GL_SCISSOR_TEST);
    glScissor(light * 40, light * 20, WIDTH - light * 60, HEIGHT - light * 30);
    glClearStencil(128);
    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 255);
    glColorMask(0, 0, 0, 0);
    glDepthFunc(GL_LESS);
    use(0);
    for (int s = light; s < SURFACES; s += LIGHTS) {
        place(s);
        values[4][0] = (GLfloat)light;
        glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, 4, values[4]);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, shadows[s % MODELS]);
        glVertexPointer(4, GL_FLOAT, 16, NULL);
        glCullFace(GL_FRONT);
        glEnable(GL_CULL_FACE);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR_WRAP_EXT);
        draw(INDICES / 2);
        glCullFace(GL_BACK);
        glStencilOp(GL_KEEP, GL_KEEP, GL_DECR_WRAP_EXT);
        draw(INDICES / 2);
        glDisable(GL_CULL_FACE);
    }
    glColorMask(1, 1, 1, 1);
}

static void lit(int light)
{
    use(1);
    glStencilFunc(GL_GEQUAL, 128, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glDepthFunc(GL_EQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (GLuint a = 8; a < 12; ++a) glEnableVertexAttribArrayARB(a);
    glEnableClientState(GL_COLOR_ARRAY);
    bind(6, pictures[6]);
    for (int s = 0; s < SURFACES; s += 2) {
        char *start = NULL;
        place(s);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, models[s % MODELS]);
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(struct vertex), FIELD(color));
        glVertexAttribPointerARB(11, 3, GL_FLOAT, 0, sizeof(struct vertex), FIELD(normal));
        glVertexAttribPointerARB(10, 3, GL_FLOAT, 0, sizeof(struct vertex), FIELD(tangent[1]));
        glVertexAttribPointerARB(9, 3, GL_FLOAT, 0, sizeof(struct vertex), FIELD(tangent[0]));
        glVertexAttribPointerARB(8, 2, GL_FLOAT, 0, sizeof(struct vertex), FIELD(picture));
        glVertexPointer(3, GL_FLOAT, sizeof(struct vertex), FIELD(at));
        values[5][0] = (GLfloat)s;
        values[6][0] = (GLfloat)light;
        for (GLuint k = 4; k < 18; ++k) glProgramEnvParameter4fvARB(GL_VERTEX_PROGRAM_ARB, k, values[k]);
        glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 0, values[s % 4]);
        glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, values[1 + s % 4]);
        for (int unit = 1; unit < 6; ++unit) bind(unit, pictures[(s + unit) % 12]);
        draw(INDICES);
    }
    glDisableClientState(GL_COLOR_ARRAY);
    for (GLuint a = 8; a < 12; ++a) glDisableVertexAttribArrayARB(a);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
}

/* surfaces without light and the menus: fixed functions, half of the vertices new in each picture, written before the first draw as
   id Tech 4 does or each before its draw */
static size_t written[SURFACES];

static void write_all(void)
{
    for (int s = 1; s < SURFACES; s += 2) written[s] = streamed(2 * SIDE);
}

static void plain(int between)
{
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glEnable(GL_TEXTURE_2D);
    for (int s = 0; s < SURFACES; ++s) {
        char *start = NULL;
        int few = s & 1;
        place(s);
        if (few && between) written[s] = streamed(2 * SIDE);
        if (few) start = (char *)written[s];
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, few ? stream[frame & 1] : models[s % MODELS]);
        glVertexPointer(3, GL_FLOAT, sizeof(struct vertex), FIELD(at));
        glTexCoordPointer(2, GL_FLOAT, sizeof(struct vertex), FIELD(picture));
        glBindTexture(GL_TEXTURE_2D, pictures[s % 12]);
        glColor4fv(values[s % 24]);
        draw(few ? (SIDE - 1) * 6 : INDICES);
    }
    glDisable(GL_TEXTURE_2D);
}

static void copies(int count)
{
    char *start = NULL;
    use(2);
    glDisable(GL_BLEND);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (int k = 0; k < count; ++k) {
        bind(0, screen);
        if (k & 1) glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, WIDTH, HEIGHT);
        else glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, WIDTH, HEIGHT, 0);
        bind(1, pictures[k % 12]);
        glProgramLocalParameter4fvARB(GL_VERTEX_PROGRAM_ARB, 0, values[k % 24]);
        glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 0, values[2]);
        glProgramEnvParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, values[3]);
        place(k * 3);
        glBindBufferARB(GL_ARRAY_BUFFER_ARB, models[0]);
        glVertexPointer(3, GL_FLOAT, sizeof(struct vertex), FIELD(at));
        glTexCoordPointer(2, GL_FLOAT, sizeof(struct vertex), FIELD(picture));
        draw(INDICES);
    }
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
}

static void picture(int parts)
{
    if (parts & 8) write_all();
    if (parts & 1) depth();
    for (int light = 0; light < LIGHTS; ++light) {
        if (parts & 2) shadow(light);
        if (parts & 4) lit(light);
    }
    if (parts & 72) plain(parts & 64);
    if (parts & 16) copies(2);
    if (parts & 32) copies(8);
    glFlush();
    ++frame;
    used = 0;
}

int main(int argc, char **argv)
{
    static const struct { const char *name; int parts; } cases[] = {
        {"whole picture", 31}, {"depth", 1}, {"shadow volumes", 3}, {"lit surfaces", 5}, {"surfaces without light", 9}, {"copies of the picture", 33},
        {"vertices written between draws", 65},
    };
    unsigned frames = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    int only = argc > 2 ? atoi(argv[2]) : -1;
    frames *= 60;
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, 0};
    CGLPixelFormatObj format;
    CGLContextObj ctx;
    GLint screens;
    GLuint fbo, target[2];
    if (CGLChoosePixelFormat(attributes, &format, &screens) || CGLCreateContext(format, NULL, &ctx)) return 1;
    CGLSetCurrentContext(ctx);
    glGenFramebuffersEXT(1, &fbo);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glGenRenderbuffersEXT(2, target);
    for (int k = 0; k < 2; ++k) {
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, target[k]);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, k ? GL_DEPTH24_STENCIL8_EXT : GL_RGBA8, WIDTH, HEIGHT);
    }
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, target[0]);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, target[1]);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, target[1]);
    glViewport(0, 0, WIDTH, HEIGHT);
    setup();
    for (int k = 0; k < (int)(sizeof(cases) / sizeof(cases[0])); ++k) {
        if (only >= 0 && only != k) continue;
        for (int warm = 0; warm < 20; ++warm) picture(cases[k].parts);
        glFinish();
        clock_t start = clock();
        for (unsigned f = 0; f < frames; ++f) picture(cases[k].parts);
        glFinish();
        printf("%s: %.1f ns/call\n", cases[k].name, (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / frames);
    }
    if (glGetError()) printf("an error\n");
    unsigned long sum = 0;
    static GLubyte seen[WIDTH * HEIGHT * 4];
    glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, seen);
    for (size_t k = 0; k < sizeof(seen); ++k) sum += seen[k];
    printf("sum of the last picture %lu\n", sum);
    return 0;
}
