// Guest program that replays dumped fragment shaders with a generated vertex shader, fixed uniforms and
// textures, printing two pixels per shader, so S32_MGL=2 can be compared with Apple's GL.
// build: clang -target i386-apple-macos10.6 -O1 -c tools/mgl_replay.c -o /tmp/mgl_replay.o &&
//        python3 tools/i386ld.py --format classic /tmp/mgl_replay.o -o build/guest/mgl_replay
// usage: 32silicon build/guest/mgl_replay LIST   (LIST holds one -fs- dump path per line)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = malloc((size_t)n + 1);
    fread(s, 1, (size_t)n, f);
    s[n] = 0;
    fclose(f);
    return s;
}

static GLuint shader(GLenum type, const char *src, int *ok)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, ok);
    return s;
}

static GLuint tex2d, texcube, tex3d, texdepth, quad;

static void make_textures(void)
{
    unsigned char t[4 * 4 * 4 * 4];
    for (int k = 0; k < (int)sizeof(t); ++k) t[k] = (unsigned char)((k * 53 + 17) & 255);
    glGenTextures(1, &tex2d);
    glBindTexture(GL_TEXTURE_2D, tex2d);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenTextures(1, &texcube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, texcube);
    for (int f = 0; f < 6; ++f)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, t + f * 8);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenTextures(1, &tex3d);
    glBindTexture(GL_TEXTURE_3D, tex3d);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 4, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, t);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    float d[16];
    for (int k = 0; k < 16; ++k) d[k] = (float)k / 16.0f;
    glGenTextures(1, &texdepth);
    glBindTexture(GL_TEXTURE_2D, texdepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 4, 4, 0, GL_DEPTH_COMPONENT, GL_FLOAT, d);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
}

static void replay(const char *path)
{
    char *fs = slurp(path);
    if (!fs) return;
    char vs[16384];
    int at = snprintf(vs, sizeof(vs), "#version 120\nattribute vec2 pos;\n");
    char body[16384];
    int bt = 0;
    int index = 0;
    for (char *line = fs; line && *line;) {
        char *end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        char buf[256];
        if (len < sizeof(buf)) {
            memcpy(buf, line, len);
            buf[len] = 0;
            char type[32], name[64];
            const char *v = strstr(buf, "varying ");
            if (v && (v == buf || !strncmp(buf, "centroid varying", 16)) && sscanf(v + 8, "%31s %63[A-Za-z0-9_]", type, name) == 2) {
                at += snprintf(vs + at, sizeof(vs) - (size_t)at, "%s\n", buf);
                ++index;
                const char *cast = !strcmp(type, "vec4") ? "" : !strcmp(type, "vec3") ? ".xyz" : !strcmp(type, "vec2") ? ".xy" : ".x";
                bt += snprintf(body + bt, sizeof(body) - (size_t)bt,
                               "    %s = (vec4(%.3f, %.3f, %.3f, %.3f) + pos.xyxy * vec4(0.21, 0.17, -0.13, 0.11))%s;\n", name,
                               0.1 + 0.07 * index, 0.6 - 0.05 * index, 0.3 + 0.031 * index, 0.9 - 0.04 * index, cast);
            }
        }
        line = end ? end + 1 : NULL;
    }
    at += snprintf(vs + at, sizeof(vs) - (size_t)at,
                   "void main()\n{\n    gl_Position = vec4(pos, 0.0, 1.0);\n%s"
                   "    gl_FrontColor = vec4(0.3, 0.5, 0.7, 0.9) + pos.xyxy * 0.05;\n"
                   "    gl_FrontSecondaryColor = vec4(0.6, 0.4, 0.2, 0.8) - pos.xyxy * 0.05;\n"
                   "    gl_FogFragCoord = 0.4 + pos.x * 0.1;\n}\n",
                   body);
    int okv = 0, okf = 0, linked = 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs, &okv));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs, &okf));
    glBindAttribLocation(p, 0, "pos");
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &linked);
    const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    if (!okv || !okf || !linked) {
        printf("%s fail %d %d %d\n", name, okv, okf, linked);
        free(fs);
        return;
    }
    glUseProgram(p);
    GLint loc = glGetUniformLocation(p, "pc");
    if (loc >= 0) {
        float values[4 * 256];
        for (int k = 0; k < 4 * 256; ++k) values[k] = (float)(((k * 37) % 23) - 7) / 16.0f;
        const char *decl = strstr(fs, "uniform vec4 pc[");
        int count = decl ? atoi(decl + 16) : 1;
        glUniform4fv(loc, count, values);
    }
    for (int unit = 0; unit < 16; ++unit) {
        char sname[32];
        snprintf(sname, sizeof(sname), "sampler%d", unit);
        GLint s = glGetUniformLocation(p, sname);
        if (s < 0) continue;
        glUniform1i(s, unit);
        glActiveTexture(GL_TEXTURE0 + unit);
        char pattern[64];
        snprintf(pattern, sizeof(pattern), " %s;", sname);
        const char *d = strstr(fs, pattern);
        const char *line = d;
        while (line && line > fs && line[-1] != '\n') --line;
        if (line && strstr(line, "samplerCube") && strstr(line, "samplerCube") < d) glBindTexture(GL_TEXTURE_CUBE_MAP, texcube);
        else if (line && strstr(line, "sampler3D") && strstr(line, "sampler3D") < d) glBindTexture(GL_TEXTURE_3D, tex3d);
        else if (line && strstr(line, "sampler2DShadow") && strstr(line, "sampler2DShadow") < d) glBindTexture(GL_TEXTURE_2D, texdepth);
        else glBindTexture(GL_TEXTURE_2D, tex2d);
    }
    glActiveTexture(GL_TEXTURE0);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    float px[2][4];
    glReadPixels(1, 2, 1, 1, GL_RGBA, GL_FLOAT, px[0]);
    glReadPixels(6, 5, 1, 1, GL_RGBA, GL_FLOAT, px[1]);
    printf("%s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", name, px[0][0], px[0][1], px[0][2], px[0][3], px[1][0], px[1][1],
           px[1][2], px[1][3]);
    glUseProgram(0);
    glDeleteProgram(p);
    free(fs);
}

int main(int argc, char **argv)
{
    CGLPixelFormatAttribute a[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj f;
    GLint n;
    CGLChoosePixelFormat(a, &f, &n);
    CGLContextObj c;
    CGLCreateContext(f, NULL, &c);
    CGLSetCurrentContext(c);
    GLuint fbo, color;
    glGenFramebuffersEXT(1, &fbo);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F_ARB, 8, 8, 0, GL_RGBA, GL_FLOAT, NULL);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, color, 0);
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 0, 0);
    static const float q[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &quad);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STATIC_DRAW);
    make_textures();
    FILE *list = fopen(argv[1], "r");
    char path[1024];
    while (list && fgets(path, sizeof(path), list)) {
        path[strcspn(path, "\n")] = 0;
        if (*path) replay(path);
    }
    return 0;
}
