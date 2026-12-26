// sdk: 10.6
// What a vertex shader can hand to a fragment shader: matrices, arrays, arrays of matrices.
#include "gl_offscreen.h"

enum { SIZE = 8 };

static void show(const char *name, const char *varying, const char *set, const char *get)
{
    char text[2][2048];
    snprintf(text[0], sizeof(text[0]), "#version 120\n%s\nvoid main() { gl_Position = gl_Vertex; %s }", varying, set);
    snprintf(text[1], sizeof(text[1]), "#version 120\n%s\nvoid main() { %s }", varying, get);
    GLuint p = glCreateProgram();
    GLint ok;
    for (int k = 0; k < 2; ++k) {
        const char *source = text[k];
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &source, NULL);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) printf("%s: shader %d does not compile\n", name, k);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    glUseProgram(p);
    glClear(GL_COLOR_BUFFER_BIT);
    glRectf(-1, -1, 1, 1);
    GLubyte c[4];
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
    printf("%s: linked %d, %02x%02x%02x%02x, error %x\n", name, ok, c[0], c[1], c[2], c[3], glGetError());
    glUseProgram(0);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    show("mat3", "varying mat3 m;", "m = mat3(0.2, 0.0, 0.0, 0.0, 0.4, 0.0, 0.0, 0.0, 0.6);", "gl_FragColor = vec4(m * vec3(1.0), 1.0);");
    show("mat4", "varying mat4 m;", "m = mat4(0.4);", "gl_FragColor = m * vec4(1.0);");
    show("mat2", "varying mat2 m;", "m = mat2(0.2, 0.4, 0.6, 0.8);", "gl_FragColor = vec4(m[0], m[1]);");
    show("mat2x4", "varying mat2x4 m;", "m = mat2x4(0.2, 0.4, 0.6, 0.8, 0.2, 0.2, 0.2, 0.2);", "gl_FragColor = m[0] + m[1];");
    show("vec2[3]", "varying vec2 v[3];", "v[0] = vec2(0.2, 0.4); v[1] = vec2(0.6, 0.8); v[2] = vec2(0.0, 0.2);", "gl_FragColor = vec4(v[0], v[1]) + v[2].xyxy;");
    show("float[4]", "varying float v[4];", "for (int i = 0; i < 4; ++i) v[i] = 0.2 * float(i + 1);", "gl_FragColor = vec4(v[0], v[1], v[2], v[3]);");
    show("mat3[2]", "varying mat3 m[2];", "m[0] = mat3(0.2); m[1] = mat3(0.0); m[1][0] = vec3(0.2, 0.4, 0.6);", "gl_FragColor = vec4(m[0] * vec3(1.0) + m[1][0], 1.0);");
    show("mat4[2]", "varying mat4 m[2];", "for (int i = 0; i < 2; ++i) m[i] = mat4(0.2 * float(i + 1));", "gl_FragColor = m[0] * vec4(1.0) + m[1] * vec4(0.5);");
    show("mat2[3] by a variable", "varying mat2 m[3];", "for (int i = 0; i < 3; ++i) m[i] = mat2(0.2 * float(i));", "vec2 s = vec2(0.0); for (int i = 0; i < 3; ++i) s += m[i] * vec2(1.0); gl_FragColor = vec4(s, s);");
    show("a matrix array among others", "varying vec4 a; varying mat3 m[2]; varying vec2 b;", "a = vec4(0.2); m[0] = mat3(0.2); m[1] = mat3(0.4); b = vec2(0.2, 0.4);",
         "gl_FragColor = a + vec4(m[1] * vec3(1.0) - m[0] * vec3(1.0), 0.0) + b.xyxy;");
    offscreen_close();
    return 0;
}
