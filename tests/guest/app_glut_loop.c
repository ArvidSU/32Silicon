// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int step, idles, first, second;

static int seen(const char *what)
{
    static char list[64][24];
    static int count;
    for (int k = 0; k < count; ++k)
        if (!strcmp(list[k], what)) return 1;
    strcpy(list[count++], what);
    return 0;
}

static void visibility(int state) { if (!seen("visible")) printf("window %d visible %d\n", glutGetWindow(), state); }
static void status(int state) { if (!seen("status")) printf("window %d status %d\n", glutGetWindow(), state); }
static void reshape(int w, int h)
{
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    printf("window %d reshape %d %d get %d %d viewport %d %d\n", glutGetWindow(), w, h, glutGet(GLUT_WINDOW_WIDTH), glutGet(GLUT_WINDOW_HEIGHT), viewport[2], viewport[3]);
    glViewport(0, 0, w, h);
}
static void display(void)
{
    char name[24];
    snprintf(name, sizeof(name), "display %d %d", glutGetWindow(), step);
    unsigned char p[4] = {0};
    glClearColor(1, 0.5, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadPixels(2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    if (!seen(name)) printf("window %d display at step %d pixel %d %d %d\n", glutGetWindow(), step, p[0], (p[1] + 8) / 16, p[2]);
    glutSwapBuffers();
}
static void idle(void)
{
    if (!idles++) printf("idle\n");
}

static void quick(int value) { printf("quick %d ", value); if (value == 3) printf("\n"); }

static void timer(int value)
{
    printf("timer %d in window %d\n", value, glutGetWindow());
    step = value;
    switch (value) {
    case 1:
        glutSetWindow(first);
        glutReshapeWindow(200, 150);
        glutIdleFunc(idle);
        break;
    case 2:
        glutPostRedisplay();
        glutPostWindowRedisplay(second);
        glutIdleFunc(NULL);
        break;
    case 3:
        printf("order: ");
        glutTimerFunc(150, quick, 3);
        glutTimerFunc(100, quick, 2);
        glutTimerFunc(50, quick, 1);
        break;
    case 4:
        glutSetWindow(second);
        glutPositionWindow(20, 30);
        glutHideWindow();
        break;
    case 5:
        glutShowWindow();
        glutSetCursor(GLUT_CURSOR_NONE);
        printf("size %d %d cursor %d\n", glutGet(GLUT_WINDOW_WIDTH), glutGet(GLUT_WINDOW_HEIGHT), glutGet(GLUT_WINDOW_CURSOR));
        break;
    case 6:
        glutDestroyWindow(second);
        printf("after destroying: window %d children %d\n", glutGetWindow(), glutGet(GLUT_WINDOW_NUM_CHILDREN));
        glutSetWindow(first);
        glutDestroyWindow(first);
        printf("after destroying: window %d\n", glutGetWindow());
        exit(0);
    }
    glutTimerFunc(300, timer, value + 1);
}

static void sub_display(void)
{
    char name[24];
    snprintf(name, sizeof(name), "sub display %d", step);
    if (!seen(name)) printf("window %d child display at step %d\n", glutGetWindow(), step);
    glClear(GL_COLOR_BUFFER_BIT);
    glutSwapBuffers();
}

int main(int argc, char **argv)
{
    char *args[] = {argv[0], "-geometry", "320x240+30+40", "one", "-gldebug", "two", NULL};
    int count = 6;
    glutInit(&count, args);
    printf("args %d %s %s\n", count, count > 1 ? args[1] : "", count > 2 ? args[2] : "");
    printf("init %d %d %d %d mode %d\n", glutGet(GLUT_INIT_WINDOW_X), glutGet(GLUT_INIT_WINDOW_Y), glutGet(GLUT_INIT_WINDOW_WIDTH),
           glutGet(GLUT_INIT_WINDOW_HEIGHT), glutGet(GLUT_INIT_DISPLAY_MODE));
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE | GLUT_DEPTH);
    printf("possible %d window %d\n", glutGet(GLUT_DISPLAY_MODE_POSSIBLE), glutGetWindow());
    glutInitWindowPosition(50, 60);
    glutInitWindowSize(240, 180);
    first = glutCreateWindow("first");
    printf("created %d window %d size %d %d\n", first, glutGetWindow(), glutGet(GLUT_WINDOW_WIDTH), glutGet(GLUT_WINDOW_HEIGHT));
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutVisibilityFunc(visibility);
    second = glutCreateSubWindow(first, 10, 20, 60, 50);
    printf("created %d window %d parent %d position %d %d size %d %d\n", second, glutGetWindow(), glutGet(GLUT_WINDOW_PARENT),
           glutGet(GLUT_WINDOW_X), glutGet(GLUT_WINDOW_Y), glutGet(GLUT_WINDOW_WIDTH), glutGet(GLUT_WINDOW_HEIGHT));
    glutDisplayFunc(sub_display);
    glutSetWindow(first);
    printf("children %d parent %d double %d rgba %d depth %d stereo %d colormap %d\n", glutGet(GLUT_WINDOW_NUM_CHILDREN), glutGet(GLUT_WINDOW_PARENT),
           glutGet(GLUT_WINDOW_DOUBLEBUFFER), glutGet(GLUT_WINDOW_RGBA), glutGet(GLUT_WINDOW_DEPTH_SIZE) >= 16, glutGet(GLUT_WINDOW_STEREO),
           glutGet(GLUT_WINDOW_COLORMAP_SIZE));
    glutTimerFunc(400, timer, 1);
    (void)status;
    glutMainLoop();
    return 0;
}
