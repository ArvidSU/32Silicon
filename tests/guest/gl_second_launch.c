// sdk: 10.6
// A program's stage meets the fixed function's stage also when one of them was kept from an earlier launch.
#include "gl_offscreen.h"
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

static GLuint program(GLenum stage, const char *text)
{
    GLuint p = glCreateProgram(), s = glCreateShader(stage);
    glShaderSource(s, 1, &text, NULL), glCompileShader(s), glAttachShader(p, s), glLinkProgram(p);
    return p;
}

static void draw(const char *launch, const char *name)
{
    GLubyte p[4];
    glClear(GL_COLOR_BUFFER_BIT);
    glColor4f(1, .8f, .6f, 1), glSecondaryColor3f(0, .2f, .4f);
    glBegin(GL_QUADS);
    glTexCoord2f(.2f, .4f);
    glVertex2f(-1, -1), glVertex2f(1, -1), glVertex2f(1, 1), glVertex2f(-1, 1);
    glEnd();
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s, %s: %02x%02x%02x%02x\n", launch, name, p[0], p[1], p[2], p[3]);
}

int main(int argc, char **argv)
{
    const char *launch = argc > 1 ? "second launch" : "first launch";
    if (!offscreen_open(8, 8, 0, 0)) return 1;
    glDisable(GL_DITHER);
    if (argc > 1) glEnable(GL_COLOR_SUM), draw(launch, "fixed function"), glDisable(GL_COLOR_SUM);
    glUseProgram(program(GL_FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(gl_TexCoord[0].st, 0.0, 1.0); }")), draw(launch, "coordinates");
    glUseProgram(program(GL_FRAGMENT_SHADER, "void main() { gl_FragColor = gl_Color; }")), draw(launch, "colour");
    glUseProgram(program(GL_FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(gl_SecondaryColor.rgb + gl_TexCoord[0].sss, 1.0); }")), draw(launch, "both");
    glUseProgram(program(GL_VERTEX_SHADER, "void main() { gl_Position = gl_Vertex; gl_FrontColor = gl_Color.bgra; }")), draw(launch, "a vertex shader");
    offscreen_close();
    fflush(stdout);
    if (argc > 1) return 0;
    char *again[] = {argv[0], "again", NULL};
    pid_t child;
    int status = -1;
    if (!posix_spawn(&child, argv[0], NULL, NULL, again, environ)) waitpid(child, &status, 0);
    printf("ended %d\n", status);
    return 0;
}
