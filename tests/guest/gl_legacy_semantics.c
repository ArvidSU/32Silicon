#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char sample_fp[] =
    "!!ARBfp1.0\n"
    "TEX result.color, fragment.texcoord[0], texture[0], 2D;\n"
    "END\n";

static const char color_vp[] =
    "!!ARBvp1.0\n"
    "MOV result.position, vertex.position;\n"
    "MOV result.color, {1.5, -0.5, 0.25, 1};\n"
    "MOV result.texcoord[0], {0.5, 0.5, 0, 1};\n"
    "END\n";

static const char color_fp[] =
    "!!ARBfp1.0\n"
    "MAD result.color, fragment.color, 0.25, {0.25, 0.25, 0.25, 0};\n"
    "END\n";

static const char glsl_vs[] =
    "void main()\n"
    "{\n"
    "    gl_Position = gl_Vertex;\n"
    "    gl_FrontColor = vec4(0.1, 0.2, 0.3, 1.0);\n"
    "    gl_TexCoord[0] = vec4(0.5, 0.5, 0.0, 1.0);\n"
    "}\n";

static const char broadcast_fs[] =
    "void main()\n"
    "{\n"
    "    gl_FragColor = vec4(0.25, 0.5, 0.75, 1.0);\n"
    "}\n";

static GLuint fbo;

static void quad(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0, 0);
    glVertex2f(-1, -1);
    glTexCoord2f(1, 0);
    glVertex2f(1, -1);
    glTexCoord2f(0, 1);
    glVertex2f(-1, 1);
    glTexCoord2f(1, 1);
    glVertex2f(1, 1);
    glEnd();
}

static void pixel(const char *label, GLenum buffer)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadBuffer(buffer);
    glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s %02x%02x%02x%02x\n", label, p[0], p[1], p[2], p[3]);
}

static GLuint program(GLenum target, const char *text)
{
    GLuint name;
    glGenProgramsARB(1, &name);
    glBindProgramARB(target, name);
    glProgramStringARB(target, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
    return name;
}

static GLuint shader_program(const char *vs, const char *fs)
{
    GLuint p = glCreateProgram();
    const char *sources[2] = {vs, fs};
    GLenum types[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
    for (int k = 0; k < 2; ++k) {
        if (!sources[k]) continue;
        GLuint s = glCreateShader(types[k]);
        glShaderSource(s, 1, &sources[k], NULL);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    printf("linked %d\n", ok);
    return p;
}

static void dxt5(unsigned char *out)
{
    unsigned short gray = (unsigned short)((16 << 11) | (32 << 5) | 16);
    for (int k = 0; k < 4; ++k) {
        unsigned char *b = out + k * 16;
        memset(b, 0, 16);
        b[0] = b[1] = 0xff;
        b[8] = b[10] = (unsigned char)(gray & 0xff);
        b[9] = b[11] = (unsigned char)(gray >> 8);
    }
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
    GLuint colors[2];
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(2, colors);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    for (int k = 0; k < 2; ++k) {
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, colors[k]);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 4, 4);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT + (GLenum)k, GL_RENDERBUFFER_EXT, colors[k]);
    }
    glViewport(0, 0, 4, 4);
    glClearColor(0, 0, 0, 0);
    GLuint sample = program(GL_FRAGMENT_PROGRAM_ARB, sample_fp);

    unsigned char blocks[64];
    dxt5(blocks);
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT, 8, 8, 0, 64, blocks);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    quad();
    pixel("srgb dxt5", GL_COLOR_ATTACHMENT0_EXT);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_SRGB_DECODE_EXT, (GLfloat)GL_SKIP_DECODE_EXT);
    quad();
    pixel("srgb dxt5 skip", GL_COLOR_ATTACHMENT0_EXT);

    unsigned char texels[8 * 8 * 4], small[4 * 4 * 4];
    for (int k = 0; k < 8 * 8 * 4; ++k) texels[k] = (unsigned char)((k % 4) == 3 ? 0xff : 0x80);
    for (int k = 0; k < 4 * 4 * 4; ++k) small[k] = (unsigned char)((k % 4) == 3 ? 0xff : 0x40);
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8_EXT, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexImage2D(GL_TEXTURE_2D, 1, GL_SRGB8_ALPHA8_EXT, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, small);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
    quad();
    pixel("srgb level 1", GL_COLOR_ATTACHMENT0_EXT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SRGB_DECODE_EXT, GL_SKIP_DECODE_EXT);
    quad();
    pixel("srgb level 1 skip", GL_COLOR_ATTACHMENT0_EXT);

    glBindTexture(GL_TEXTURE_2D, 0);
    quad();
    pixel("unbound unit", GL_COLOR_ATTACHMENT0_EXT);

    GLuint vp = program(GL_VERTEX_PROGRAM_ARB, color_vp);
    program(GL_FRAGMENT_PROGRAM_ARB, color_fp);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    quad();
    pixel("vertex color clamped", GL_COLOR_ATTACHMENT0_EXT);
    glClampColorARB(GL_CLAMP_VERTEX_COLOR_ARB, GL_FALSE);
    quad();
    pixel("vertex color unclamped", GL_COLOR_ATTACHMENT0_EXT);
    glClampColorARB(GL_CLAMP_VERTEX_COLOR_ARB, GL_TRUE);
    glDisable(GL_VERTEX_PROGRAM_ARB);
    (void)vp;

    unsigned char white[4 * 4 * 4];
    memset(white, 0x60, sizeof(white));
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, sample);
    GLuint vertex_only = shader_program(glsl_vs, NULL);
    glUseProgram(vertex_only);
    quad();
    pixel("glsl vertex arb fragment", GL_COLOR_ATTACHMENT0_EXT);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    quad();
    pixel("glsl vertex fixed fragment", GL_COLOR_ATTACHMENT0_EXT);
    glUseProgram(0);

    GLuint broadcast = shader_program(glsl_vs, broadcast_fs);
    GLenum both[2] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT};
    glDrawBuffersARB(2, both);
    glUseProgram(broadcast);
    quad();
    pixel("frag color buffer 0", GL_COLOR_ATTACHMENT0_EXT);
    pixel("frag color buffer 1", GL_COLOR_ATTACHMENT1_EXT);
    glUseProgram(0);
    printf("error %04x\n", glGetError());
    return 0;
}
