// Tessellation shaders written like Feral's Direct3D 11 translations (Grid 2): a hull shader
// with an empty control point phase passes the vertex shader's outputs through, and a domain
// shader reads them as vControlPoint[vertex][register]. Apple's Metal-backed OpenGL rejects a
// pipeline whose evaluation shader reads control points nobody writes and falls back to
// software vertex processing, so these must arrive through the rewritten interfaces.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <string.h>

static const char *vertex_source =
    "#version 410 core\n// vs_5_0\n\n"
    "layout(location = 0) in vec4 v0;\n"
    "layout(location = 0) out vec4 idx_Varying0;\nlayout(location = 1) out vec4 idx_Varying1;\n"
    "layout(location = 2) out vec4 idx_Varying2;\n"
    "void main()\n{\n"
    "\tidx_Varying0 = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0);\n"
    "\tidx_Varying1 = vec4(0.1, 0.2, 0.3, 0.4);\n\tidx_Varying2 = vec4(0.25, 0.5, 0.75, 1.0);\n}\n";

static const char *passthrough_source =
    "#version 410 core\n// hs_5_0\n// Name: passthrough_hs\n\nlayout(vertices = 3) out;\n"
    "patch out vec4 vPatchConstant0;\nvec4 patchConstantTemp[1];\n\n"
    "void HSControlPointPhase() {}\n\n"
    "void main()\n{\n\tHSControlPointPhase();\n\tbarrier();\n"
    "\tgl_TessLevelOuter[0] = 1.0;\n\tgl_TessLevelOuter[1] = 1.0;\n\tgl_TessLevelOuter[2] = 1.0;\n"
    "\tgl_TessLevelInner[0] = 1.0;\n\tvPatchConstant0 = vec4(0.0);\n}\n";

static const char *writer_source =
    "#version 410 core\n// hs_5_0\n// Name: writer_hs\n\nlayout(vertices = 3) out;\n"
    "layout(location = 0) in vec4 idx_Varying0[];\n"
    "out vec4 vControlPoint[3][1];\n\n"
    "void main()\n{\n"
    "\tvControlPoint[gl_InvocationID][0] = idx_Varying0[gl_InvocationID];\n\tbarrier();\n"
    "\tgl_TessLevelOuter[0] = 1.0;\n\tgl_TessLevelOuter[1] = 1.0;\n\tgl_TessLevelOuter[2] = 1.0;\n"
    "\tgl_TessLevelInner[0] = 1.0;\n}\n";

static const char *evaluation_source =
    "#version 410 core\n// ds_5_0\n// Name: control_points_ds\n\n"
    "in vec4 vControlPoint[][];\nlayout(triangles, ccw, fractional_odd_spacing) in;\n"
    "layout(location = 1) out vec4 idx_Varying1;\n"
    "in vec4 vControlPoint[][3];\nout gl_PerVertex {\n\tvec4 gl_Position;\n};\n\n"
    "void main()\n{\n"
    "\tgl_Position = gl_TessCoord.x * vControlPoint[0][0] + gl_TessCoord.y * vControlPoint[1][0] +\n"
    "\t\tgl_TessCoord.z * vControlPoint[2][0];\n"
    "\tidx_Varying1 = vec4(vControlPoint[1][2].x, vControlPoint[2][1].y, vControlPoint[0][2].z, 1.0);\n}\n";

static const char *fragment_source =
    "#version 410 core\nlayout(location = 1) in vec4 idx_Varying1;\nlayout(location = 0) out vec4 result;\n"
    "void main() { result = idx_Varying1; }\n";

static const char *plain_control_source =
    "#version 410 core\nlayout(vertices = 3) out;\n"
    "void main()\n{\n\tgl_TessLevelOuter[0] = 1.0;\n\tgl_TessLevelOuter[1] = 1.0;\n"
    "\tgl_TessLevelOuter[2] = 1.0;\n\tgl_TessLevelInner[0] = 1.0;\n}\n";

static GLuint stage(GLenum kind, const char *source, const char *label)
{
    GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    GLuint program = glCreateProgram();
    glProgramParameteri(program, GL_PROGRAM_SEPARABLE, GL_TRUE);
    glAttachShader(program, shader);
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    printf("%s compiles %d links %d\n", label, compiled, linked);
    return program;
}

static void draw(GLuint vertex, GLuint control, GLuint evaluation, GLuint fragment, const char *label)
{
    GLuint pipeline;
    glGenProgramPipelines(1, &pipeline);
    glUseProgramStages(pipeline, GL_VERTEX_SHADER_BIT, vertex);
    if (control) glUseProgramStages(pipeline, GL_TESS_CONTROL_SHADER_BIT, control);
    glUseProgramStages(pipeline, GL_TESS_EVALUATION_SHADER_BIT, evaluation);
    glUseProgramStages(pipeline, GL_FRAGMENT_SHADER_BIT, fragment);
    glBindProgramPipeline(pipeline);
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glPatchParameteri(GL_PATCH_VERTICES, 3);
    glDrawArrays(GL_PATCHES, 0, 3);
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s: %d %d %d %d\n", label, p[0], p[1], p[2], p[3]);
    glBindProgramPipeline(0);
    glDeleteProgramPipelines(1, &pipeline);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
                                            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj context = NULL;
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);

    GLuint texture, framebuffer;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 16, 16);
    GLuint array, vertices;
    const float unused[12] = {0};
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, sizeof(unused), unused, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, 0);

    GLuint vertex = stage(GL_VERTEX_SHADER, vertex_source, "vertex");
    GLuint passthrough = stage(GL_TESS_CONTROL_SHADER, passthrough_source, "pass-through hull");
    GLuint writer = stage(GL_TESS_CONTROL_SHADER, writer_source, "writing hull");
    GLuint evaluation = stage(GL_TESS_EVALUATION_SHADER, evaluation_source, "domain");
    GLuint fragment = stage(GL_FRAGMENT_SHADER, fragment_source, "fragment");

    draw(vertex, passthrough, evaluation, fragment, "through the hull");
    draw(vertex, 0, evaluation, fragment, "without a hull");
    draw(vertex, writer, evaluation, fragment, "unwritten registers");

    GLuint plain = glCreateShader(GL_TESS_CONTROL_SHADER);
    glShaderSource(plain, 1, &plain_control_source, NULL);
    GLint length = 0;
    glGetShaderiv(plain, GL_SHADER_SOURCE_LENGTH, &length);
    printf("other control shaders left alone %d\n", length == (GLint)strlen(plain_control_source) + 1);
    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
