// sdk: 10.6
// Feedback, selection and the raster position with a vertex program: they see what the program computes.
#include "gl_offscreen.h"

static GLfloat values[1024];

static void begin(GLenum type)
{
    glFeedbackBuffer(1024, type, values);
    glRenderMode(GL_FEEDBACK);
}

static void finish(const char *label)
{
    int n = glRenderMode(GL_RENDER);
    printf("%s %d:", label, n);
    for (int k = 0; k < n; ++k) printf(" %.4g", values[k]);
    printf(" error %x\n", glGetError());
}

static GLuint program(const char *vertex, const char *fragment)
{
    GLuint p = glCreateProgram(), s = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(s, 1, &vertex, NULL);
    glCompileShader(s);
    glAttachShader(p, s);
    if (fragment) {
        s = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(s, 1, &fragment, NULL);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) printf("link failed\n");
    return p;
}

static void raster(const char *label)
{
    GLfloat p[4], c[4], t[4];
    glGetFloatv(GL_CURRENT_RASTER_POSITION, p);
    glGetFloatv(GL_CURRENT_RASTER_COLOR, c);
    glGetFloatv(GL_CURRENT_RASTER_TEXTURE_COORDS, t);
    printf("%s: %.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f error %x\n", label, p[0], p[1], p[2], p[3], c[0], c[1], c[2],
           c[3], t[0], t[1], t[2], t[3], glGetError());
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 32, 0, 32, 0, 10);
    glMatrixMode(GL_MODELVIEW);

    GLuint p = program("void main() {\n"
                       "    gl_Position = gl_ModelViewProjectionMatrix * (gl_Vertex + vec4(4.0, 0.0, -1.0, 0.0));\n"
                       "    gl_FrontColor = vec4(0.25, 0.5, 0.75, 1.0);\n"
                       "    gl_TexCoord[0] = vec4(5.0, 6.0, 7.0, 8.0);\n"
                       "}\n", NULL);
    glUseProgram(p);
    begin(GL_4D_COLOR_TEXTURE);
    glRectf(1, 1, 5, 5);
    finish("immediate mode");
    begin(GL_4D_COLOR_TEXTURE);
    glRasterPos2f(1, 1);
    glBitmap(0, 0, 0, 0, 0, 0, NULL);
    finish("raster position");
    raster("raster position");
    static const GLfloat corners[] = {0, 0, 5, 5, 5, 0, 9, 9};
    static const GLushort order[] = {3, 2, 1};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    begin(GL_3D_COLOR);
    glDrawArrays(GL_TRIANGLES, 1, 3);
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, order);
    finish("arrays");
    GLuint buffer, hits[16] = {0};
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, NULL);
    glSelectBuffer(16, hits);
    glRenderMode(GL_SELECT);
    glInitNames();
    glPushName(1);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glLoadName(2);
    glTranslatef(23, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glLoadName(3);
    glTranslatef(5, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glLoadIdentity();
    int n = glRenderMode(GL_RENDER);
    printf("selection %d: %.3f %u %.3f %u error %x\n", n, hits[1] / 4294967295.0, hits[3], hits[5] / 4294967295.0, hits[7], glGetError());

    p = program("uniform float size;\nattribute vec4 paint;\nvarying vec4 passed;\n"
                "void main() {\n"
                "    gl_Position = gl_ModelViewProjectionMatrix * (gl_Vertex * vec4(size, size, 1.0, 1.0));\n"
                "    gl_FrontColor = paint;\n    gl_BackColor = gl_Color;\n    passed = paint;\n"
                "}\n", "varying vec4 passed;\nvoid main() { gl_FragColor = passed + gl_Color; }\n");
    glUseProgram(p);
    glUniform1f(glGetUniformLocation(p, "size"), 2);
    glColor4f(0.125f, 0.25f, 0.5f, 1);
    glVertexAttrib4f(glGetAttribLocation(p, "paint"), 0.5f, 0.75f, 2, 1);
    begin(GL_3D_COLOR);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    finish("uniforms and attributes");
    glEnable(GL_VERTEX_PROGRAM_TWO_SIDE);
    begin(GL_3D_COLOR);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, order);
    finish("two sides");
    glDisable(GL_VERTEX_PROGRAM_TWO_SIDE);
    glUseProgram(0);

    static const char assembly[] = "!!ARBvp1.0\n"
                                   "PARAM m[4] = { state.matrix.mvp };\nTEMP r;\n"
                                   "ADD r, vertex.position, {1, 2, 0, 0};\n"
                                   "DP4 result.position.x, m[0], r;\nDP4 result.position.y, m[1], r;\n"
                                   "DP4 result.position.z, m[2], r;\nDP4 result.position.w, m[3], r;\n"
                                   "MOV result.color, {0.5, 0.25, 1, 1};\nMOV result.texcoord[0], vertex.position;\nEND";
    GLuint name;
    glGenProgramsARB(1, &name);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, name);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, sizeof(assembly) - 1, assembly);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    begin(GL_4D_COLOR_TEXTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glRectf(1, 1, 2, 2);
    glRasterPos2f(1, 1);
    glBitmap(0, 0, 0, 0, 0, 0, NULL);
    finish("assembly");
    raster("assembly");
    glDisable(GL_VERTEX_PROGRAM_ARB);

    unsigned char pixel[4];
    glColor3f(1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glRectf(4, 4, 8, 8);
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("rendering again %d error %x\n", pixel[0], glGetError());
    offscreen_close();
    return 0;
}
