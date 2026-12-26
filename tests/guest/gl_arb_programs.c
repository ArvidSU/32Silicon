#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char vertex_program[] =
    "!!ARBvp1.0\n"
    "ATTRIB pos = vertex.attrib[0];\n"
    "PARAM mvp[4] = { state.matrix.mvp };\n"
    "PARAM env = program.env[3];\n"
    "PARAM loc[3] = { program.local[0..2] };\n"
    "TEMP r, lit;\n"
    "ADDRESS A0;\n"
    "DP4 result.position.x, mvp[0], pos;\n"
    "DP4 result.position.y, mvp[1], pos;\n"
    "DP4 result.position.z, mvp[2], pos;\n"
    "DP4 result.position.w, mvp[3], pos;\n"
    "ARL A0.x, env.w;\n"
    "MOV r, loc[A0.x + 0];\n"
    "MOV result.color, r;\n"
    "SWZ result.texcoord[0], env, 1, -x, 0, y;\n"
    "LIT lit, {0.6, 0.3, 0, 2};\n"
    "MOV result.texcoord[1], lit;\n"
    "MOV result.color.secondary, {0.2, 0.4, 0.6, 0.8};\n"
    "END\n";

static const char color_program[] =
    "!!ARBfp1.0\n"
    "TEMP t;\n"
    "MUL t, fragment.color, program.local[0];\n"
    "ADD t.y, fragment.texcoord[0].w, fragment.texcoord[1].z;\n"
    "MAD_SAT t.z, fragment.texcoord[0].y, -1, fragment.color.secondary.x;\n"
    "MOV result.color, t;\n"
    "END\n";

static const char math_program[] =
    "!!ARBfp1.0\n"
    "PARAM a = {0.25, 0.75, -0.3, 2};\n"
    "PARAM b = {0.4, 0.2, 0.6, 0.1};\n"
    "TEMP r, s;\n"
    "CMP r.x, a.z, b.x, b.y;\n"
    "LRP r.y, a.x, b.z, b.w;\n"
    "POW r.z, a.x, a.y;\n"
    "DPH s.x, a, b;\n"
    "MUL r.w, s.x, 0.5;\n"
    "MOV_SAT result.color, r;\n"
    "END\n";

static const char more_math_program[] =
    "!!ARBfp1.0\n"
    "PARAM a = {1.35, -0.7, 0.6, 3.2};\n"
    "TEMP r, s;\n"
    "FRC r.x, a.x;\n"
    "FLR s, a;\n"
    "SGE r.y, a.z, 0.6;\n"
    "MUL r.y, r.y, 0.4;\n"
    "EX2 s.z, -a.z;\n"
    "LG2 s.w, a.w;\n"
    "MUL r.z, s.z, s.w;\n"
    "XPD s.xyz, {1, 0, 0, 0}, {0, 1, 0, 0};\n"
    "DST r.w, {0, 0.5, 0, 0}, {0, 0.6, 0, 0};\n"
    "ADD r.w, r.w, s.z;\n"
    "MOV_SAT result.color, r;\n"
    "END\n";

static const char texture_program[] =
    "!!ARBfp1.0\n"
    "PARAM scale = {0.125, 0.125, 0, 0};\n"
    "TEMP at, t, p, k;\n"
    "MUL at, fragment.position, scale;\n"
    "SUB k.x, fragment.position.x, 2;\n"
    "KIL k.x;\n"
    "TEX t, at, texture[0], 2D;\n"
    "MUL at.xy, at, 2;\n"
    "MOV at.w, 2;\n"
    "TXP p, at, texture[0], 2D;\n"
    "MOV at.w, 0;\n"
    "TXB at, at, texture[0], 2D;\n"
    "MOV result.color, t;\n"
    "MOV result.color.y, p.x;\n"
    "MOV result.color.w, at.z;\n"
    "END\n";

static const char rect_program[] =
    "!!ARBfp1.0\n"
    "PARAM scale = {0.25, 0.25, 0, 0};\n"
    "TEMP at, t;\n"
    "MUL at, fragment.position, scale;\n"
    "TEX t, at, texture[2], RECT;\n"
    "MOV result.color, t;\n"
    "END\n";

static const char nv_program[] =
    "!!ARBfp1.0\n"
    "OPTION NV_fragment_program2;\n"
    "PARAM c = {0.2, 3, 0.1, 0};\n"
    "TEMP r, k;\n"
    "MOV r, {0, 0, 0, 1};\n"
    "REP c.y;\n"
    "ADDH r.x, r.x, c.x;\n"
    "ENDREP;\n"
    "SUBC k, fragment.position.x, 4;\n"
    "IF LT.x;\n"
    "MOV r.y, 0.8;\n"
    "ELSE;\n"
    "MOV r.y, 0.4;\n"
    "ENDIF;\n"
    "MOV r.z, -|k.x|;\n"
    "ADD r.z, r.z, 1;\n"
    "MOV result.color, r;\n"
    "END\n";

static const char edge_program[] =
    "!!ARBfp1.0\n"
    "OPTION NV_fragment_program2;\n"
    "PARAM z = {0, -0.25, -16, 0.25};\n"
    "TEMP r;\n"
    "POW r.x, z.x, z.y;\n"
    "RCPH r.y, z.x;\n"
    "RSQH r.z, z.z;\n"
    "LG2 r.w, z.w;\n"
    "ADD r.w, r.w, 2.6;\n"
    "MOV result.color, r;\n"
    "END\n";

static const char broken_program[] =
    "!!ARBfp1.0\n"
    "TEMP t;\n"
    "MOV t, fragment.color;\n"
    "FOO result.color, t;\n"
    "END\n";

static GLuint quad;

static int load(GLenum target, GLuint name, const char *source)
{
    glBindProgramARB(target, name);
    glProgramStringARB(target, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(source), source);
    GLint position = 0;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
    GLint native = 0, instructions = 0, length = 0;
    glGetProgramivARB(target, GL_PROGRAM_UNDER_NATIVE_LIMITS_ARB, &native);
    glGetProgramivARB(target, GL_PROGRAM_INSTRUCTIONS_ARB, &instructions);
    glGetProgramivARB(target, GL_PROGRAM_LENGTH_ARB, &length);
    printf("program %u loaded %d native %d instructions %d length %d\n", name, position == -1, native, instructions,
           length == (GLint)strlen(source));
    return position == -1;
}

static void draw(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glEnableVertexAttribArrayARB(0);
    glVertexAttribPointerARB(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void pixel(const char *label, int x, int y)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s %02x%02x%02x%02x\n", label, p[0], p[1], p[2], p[3]);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    GLuint fbo, color;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 8, 8);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 0, 0);
    static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &quad);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);

    GLint limits[4] = {0, 0, 0, 0};
    glGetProgramivARB(GL_VERTEX_PROGRAM_ARB, GL_MAX_PROGRAM_ENV_PARAMETERS_ARB, &limits[0]);
    glGetProgramivARB(GL_VERTEX_PROGRAM_ARB, GL_MAX_PROGRAM_LOCAL_PARAMETERS_ARB, &limits[1]);
    glGetProgramivARB(GL_FRAGMENT_PROGRAM_ARB, GL_MAX_PROGRAM_ENV_PARAMETERS_ARB, &limits[2]);
    glGetProgramivARB(GL_FRAGMENT_PROGRAM_ARB, GL_MAX_PROGRAM_LOCAL_PARAMETERS_ARB, &limits[3]);
    printf("parameter limits %d %d %d %d\n", limits[0], limits[1], limits[2], limits[3]);

    GLuint programs[9];
    glGenProgramsARB(9, programs);
    printf("is program before bind %d\n", glIsProgramARB(programs[0]));
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    load(GL_VERTEX_PROGRAM_ARB, programs[0], vertex_program);
    printf("is program after bind %d\n", glIsProgramARB(programs[0]));
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 3, 0.2f, 0.4f, 0, 2);
    glProgramLocalParameter4fARB(GL_VERTEX_PROGRAM_ARB, 0, 1, 0, 0, 1);
    GLfloat locals[8] = {0, 1, 0, 1, 0.6f, 0.8f, 0.4f, 0.2f};
    glProgramLocalParameters4fvEXT(GL_VERTEX_PROGRAM_ARB, 1, 2, locals);
    GLfloat back[4] = {0, 0, 0, 0};
    glGetProgramLocalParameterfvARB(GL_VERTEX_PROGRAM_ARB, 2, back);
    printf("local back %.2f %.2f %.2f %.2f\n", back[0], back[1], back[2], back[3]);

    load(GL_FRAGMENT_PROGRAM_ARB, programs[1], color_program);
    glProgramLocalParameter4fARB(GL_FRAGMENT_PROGRAM_ARB, 0, 1, 1, 1, 1);
    draw();
    pixel("vertex outputs", 3, 3);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 3, 0.2f, 0.4f, 0, 1);
    draw();
    pixel("relative index 1", 3, 3);

    load(GL_FRAGMENT_PROGRAM_ARB, programs[2], math_program);
    draw();
    pixel("math", 3, 3);
    load(GL_FRAGMENT_PROGRAM_ARB, programs[3], more_math_program);
    draw();
    pixel("more math", 3, 3);

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    static const unsigned char texels[16] = {0x33, 0x66, 0x99, 0xff, 0xcc, 0x99, 0x66, 0xff,
                                             0x11, 0x22, 0x44, 0xff, 0x88, 0xaa, 0xee, 0xff};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    load(GL_FRAGMENT_PROGRAM_ARB, programs[4], texture_program);
    draw();
    pixel("killed", 1, 1);
    pixel("texture right", 6, 1);
    pixel("texture top", 3, 6);

    GLuint rtex;
    glGenTextures(1, &rtex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, rtex);
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glActiveTexture(GL_TEXTURE0);
    load(GL_FRAGMENT_PROGRAM_ARB, programs[7], rect_program);
    draw();
    pixel("rect low", 1, 1);
    pixel("rect high", 6, 6);

    const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
    if (extensions && strstr(extensions, "GL_NV_fragment_program2")) {
        load(GL_FRAGMENT_PROGRAM_ARB, programs[5], nv_program);
        draw();
        pixel("nv left", 1, 3);
        pixel("nv right", 6, 3);
        load(GL_FRAGMENT_PROGRAM_ARB, programs[8], edge_program);
        draw();
        pixel("edges", 3, 3);
    } else {
        printf("no nv option\n");
    }

    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[6]);
    glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(broken_program),
                       broken_program);
    GLint position = -1;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
    const char *message = (const char *)glGetString(GL_PROGRAM_ERROR_STRING_ARB);
    printf("broken: error %x position set %d message %d\n", glGetError(), position >= 0, message && *message);
    draw();
    printf("draw with a broken program: error %x\n", glGetError());

    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    glDeleteProgramsARB(9, programs);
    printf("is program after delete %d\n", glIsProgramARB(programs[0]));
    printf("error %x\n", glGetError());
    return 0;
}
