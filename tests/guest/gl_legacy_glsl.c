#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static GLuint quad;

static GLuint shader(GLenum type, const char *source)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        printf("compile failed: %s\n", log);
    }
    return s;
}

static GLuint program(const char *vs, const char *fs)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, 0, "position");
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        printf("link failed: %s\n", log);
    }
    glUseProgram(p);
    return p;
}

static void draw(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void pixel(const char *label, int x, int y)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s %02x%02x%02x%02x\n", label, p[0], p[1], p[2], p[3]);
}

static const char *plain_vs = "attribute vec2 position;\n"
                              "void main() { gl_Position = vec4(position, 0.0, 1.0); }\n";

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);

    GLuint fbo, color[2];
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(2, color);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    for (int k = 0; k < 2; ++k) {
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color[k]);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 8, 8);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT + k, GL_RENDERBUFFER_EXT, color[k]);
    }
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 0, 0);
    static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &quad);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);

    GLuint first = program("void main()\n{\n"
            "    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
            "    gl_FrontColor = vec4(2.0, 0.4, -1.0, 0.6);\n"
            "    gl_TexCoord[1] = vec4(0.2, 0.4, 0.6, 0.8);\n"
            "    gl_FogFragCoord = 0.6;\n"
            "}\n",
            "void main()\n{\n"
            "    gl_FragColor = vec4(gl_Color.r * 0.8, gl_TexCoord[1].y, gl_FogFragCoord, gl_Color.a + gl_Color.b);\n"
            "}\n");
    draw();
    pixel("varyings", 3, 3);
    GLint actives[2] = {0, 0};
    glGetProgramiv(first, GL_ACTIVE_UNIFORMS, &actives[0]);
    glGetProgramiv(first, GL_ACTIVE_ATTRIBUTES, &actives[1]);
    printf("built-in program: uniforms %d attributes %d vertex at %d\n", actives[0], actives[1],
           glGetAttribLocation(first, "gl_Vertex"));
    for (int k = 0; k < actives[0]; ++k) {
        char uname[64] = "";
        GLint usize = 0;
        GLenum ukind = 0;
        glGetActiveUniform(first, (GLuint)k, sizeof(uname), NULL, &usize, &ukind, uname);
        printf("  uniform %s %x at %d\n", uname, ukind, glGetUniformLocation(first, uname));
    }
    for (int k = 0; k < actives[1]; ++k) {
        char aname[64] = "";
        GLint asize = 0;
        GLenum akind = 0;
        glGetActiveAttrib(first, (GLuint)k, sizeof(aname), NULL, &asize, &akind, aname);
        printf("  attribute %s %x\n", aname, akind);
    }

    program("#version 110\nvoid main() { gl_Position = ftransform(); }\n",
            "void main()\n{\n"
            "    gl_FragColor = vec4(gl_LightModel.ambient.r, gl_FrontMaterial.diffuse.g, gl_DepthRange.diff * 0.6,\n"
            "                        gl_FrontMaterial.ambient.a * 0.4);\n"
            "}\n");
    draw();
    pixel("state", 3, 3);

    GLuint p = program(plain_vs,
                       "#version 120\n"
                       "uniform sampler2D texture;\n"
                       "uniform vec4 scale;\n"
                       "float round(float x) { return x * 0.5; }\n"
                       "void main()\n{\n"
                       "    vec2 at = gl_FragCoord.xy / 8.0;\n"
                       "    vec4 t = texture2D(texture, at);\n"
                       "    vec4 q = texture2DProj(texture, vec3(at * 2.0, 2));\n"
                       "    float f = 1;\n"
                       "    gl_FragColor = vec4(t.r, q.g, round(t.b) * f, scale.w * 2);\n"
                       "}\n");
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    static const unsigned char texels[16] = {0x33, 0x66, 0x99, 0xff, 0xcc, 0x99, 0x66, 0xff,
                                             0x11, 0x22, 0x44, 0xff, 0x88, 0xaa, 0xee, 0xff};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glUniform1i(glGetUniformLocation(p, "texture"), 0);
    glUniform4f(glGetUniformLocation(p, "scale"), 0, 0, 0, 0.2f);
    draw();
    pixel("texture low", 1, 1);
    pixel("texture right", 6, 1);
    pixel("texture top", 1, 6);
    GLint count = 0;
    glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &count);
    printf("active uniforms %d\n", count);

    p = program(plain_vs, "uniform sampler2DShadow depth;\n"
                          "uniform float reference;\n"
                          "void main() { gl_FragColor = shadow2D(depth, vec3(0.5, 0.5, reference)); }\n");
    GLuint dtex;
    glGenTextures(1, &dtex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, dtex);
    static const float half = 0.5f;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &half);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(p, "depth"), 1);
    glUniform1f(glGetUniformLocation(p, "reference"), 0.25f);
    draw();
    pixel("shadow pass", 3, 3);
    glUniform1f(glGetUniformLocation(p, "reference"), 0.75f);
    draw();
    pixel("shadow fail", 3, 3);

    p = program(plain_vs, "#extension GL_ARB_texture_rectangle : enable\n"
                          "uniform sampler2DRect rect;\n"
                          "void main() { gl_FragColor = texture2DRect(rect, gl_FragCoord.xy * 0.25) +\n"
                          "                             texture2DRectProj(rect, vec3(1.5, 0.5, 1.0)) * 0.5; }\n");
    GLuint rtex;
    glGenTextures(1, &rtex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, rtex);
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(p, "rect"), 2);
    draw();
    pixel("rect low", 1, 1);
    pixel("rect high", 6, 6);

    GLenum buffers[2] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT};
    glDrawBuffers(2, buffers);
    program(plain_vs, "void main()\n{\n"
                      "    gl_FragData[0] = vec4(0.2, 0.4, 0.6, 0.8);\n"
                      "    gl_FragData[1] = vec4(0.8, 0.6, 0.4, 0.2);\n"
                      "}\n");
    draw();
    pixel("data 0", 3, 3);
    glReadBuffer(GL_COLOR_ATTACHMENT1_EXT);
    pixel("data 1", 3, 3);
    glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);

    GLhandleARB vs = glCreateShaderObjectARB(GL_VERTEX_SHADER_ARB);
    const GLcharARB *vtext = plain_vs;
    glShaderSourceARB(vs, 1, &vtext, NULL);
    glCompileShaderARB(vs);
    GLhandleARB fs = glCreateShaderObjectARB(GL_FRAGMENT_SHADER_ARB);
    const GLcharARB *ftext = "uniform vec4 tint;\nvoid main() { gl_FragColor = tint; }\n";
    glShaderSourceARB(fs, 1, &ftext, NULL);
    glCompileShaderARB(fs);
    GLint value = 0, type = 0, subtype = 0;
    glGetObjectParameterivARB(fs, GL_OBJECT_COMPILE_STATUS_ARB, &value);
    glGetObjectParameterivARB(fs, GL_OBJECT_TYPE_ARB, &type);
    glGetObjectParameterivARB(fs, GL_OBJECT_SUBTYPE_ARB, &subtype);
    printf("arb shader compiled %d type %x subtype %x\n", value, type, subtype);
    GLhandleARB po = glCreateProgramObjectARB();
    glAttachObjectARB(po, vs);
    glAttachObjectARB(po, fs);
    glBindAttribLocationARB(po, 0, "position");
    glLinkProgramARB(po);
    glGetObjectParameterivARB(po, GL_OBJECT_LINK_STATUS_ARB, &value);
    glGetObjectParameterivARB(po, GL_OBJECT_TYPE_ARB, &type);
    printf("arb program linked %d type %x\n", value, type);
    GLhandleARB attached[4];
    GLsizei n = 0;
    glGetAttachedObjectsARB(po, 4, &n, attached);
    printf("attached %d first is vs %d\n", n, n > 0 && attached[0] == vs);
    glUseProgramObjectARB(po);
    printf("handle matches %d\n", glGetHandleARB(GL_PROGRAM_OBJECT_ARB) == po);
    GLint tint = glGetUniformLocationARB(po, "tint");
    glUniform4fARB(tint, 0.4f, 0.2f, 0.8f, 0.6f);
    GLfloat back[4] = {0, 0, 0, 0};
    glGetUniformfvARB(po, tint, back);
    printf("uniform %.2f %.2f %.2f %.2f\n", back[0], back[1], back[2], back[3]);
    char name[64] = "";
    GLint size = 0;
    GLenum utype = 0;
    glGetActiveUniformARB(po, 0, sizeof(name), NULL, &size, &utype, name);
    printf("active %s size %d type %x\n", name, size, utype);
    draw();
    pixel("arb objects", 3, 3);
    glDeleteObjectARB(fs);
    glGetObjectParameterivARB(fs, GL_OBJECT_DELETE_STATUS_ARB, &value);
    printf("delete status %d\n", value);
    glUseProgramObjectARB(0);
    printf("error %x\n", glGetError());
    return 0;
}
