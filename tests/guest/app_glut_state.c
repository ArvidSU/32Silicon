// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>

static void choice(int value) { (void)value; }

int main(int argc, char **argv)
{
    int before = glutGet(GLUT_ELAPSED_TIME);
    glutInit(&argc, argv);
    printf("defaults %d %d %d %d mode %d\n", glutGet(GLUT_INIT_WINDOW_X), glutGet(GLUT_INIT_WINDOW_Y), glutGet(GLUT_INIT_WINDOW_WIDTH),
           glutGet(GLUT_INIT_WINDOW_HEIGHT), glutGet(GLUT_INIT_DISPLAY_MODE));
    printf("time %d %d\n", before < 50, glutGet(GLUT_ELAPSED_TIME) < 5000);
    printf("screen %d %d %d %d\n", glutGet(GLUT_SCREEN_WIDTH) >= 640, glutGet(GLUT_SCREEN_HEIGHT) >= 480, glutGet(GLUT_SCREEN_WIDTH_MM) > 0,
           glutGet(GLUT_SCREEN_HEIGHT_MM) > 0);
    for (int k = GLUT_HAS_KEYBOARD; k <= GLUT_JOYSTICK_POLL_RATE; ++k)
        printf("device %d: %d\n", k, k == GLUT_NUM_MOUSE_BUTTONS ? glutDeviceGet(k) >= 3 : glutDeviceGet(k));
    printf("menu %d items %d\n", glutGetMenu(), glutGet(GLUT_MENU_NUM_ITEMS));
    int sub = glutCreateMenu(choice);
    glutAddMenuEntry("one", 1);
    glutAddMenuEntry("two", 2);
    printf("menu %d is %d items %d\n", sub, glutGetMenu(), glutGet(GLUT_MENU_NUM_ITEMS));
    int menu = glutCreateMenu(choice);
    glutAddMenuEntry("a", 1);
    glutAddSubMenu("b", sub);
    glutAddMenuEntry("c", 3);
    glutRemoveMenuItem(1);
    glutChangeToMenuEntry(1, "B", 4);
    glutChangeToSubMenu(2, "C", sub);
    printf("menu %d is %d items %d\n", menu, glutGetMenu(), glutGet(GLUT_MENU_NUM_ITEMS));
    glutSetMenu(sub);
    glutDestroyMenu(sub);
    printf("menu after destroying %d\n", glutGetMenu());
    int again = glutCreateMenu(choice);
    printf("menu %d\n", again);

    glutGameModeString("640x480:32@60");
    printf("game mode active %d changed %d\n", glutGameModeGet(GLUT_GAME_MODE_ACTIVE), glutGameModeGet(GLUT_GAME_MODE_DISPLAY_CHANGED));

    glutInitDisplayMode(GLUT_RGB | GLUT_SINGLE);
    int window = glutCreateWindow("state");
    printf("window %d double %d depth %d stencil %d alpha %d samples %d buffer %d cursor %d\n", window, glutGet(GLUT_WINDOW_DOUBLEBUFFER),
           glutGet(GLUT_WINDOW_DEPTH_SIZE), glutGet(GLUT_WINDOW_STENCIL_SIZE), glutGet(GLUT_WINDOW_ALPHA_SIZE), glutGet(GLUT_WINDOW_NUM_SAMPLES),
           glutGet(GLUT_WINDOW_BUFFER_SIZE), glutGet(GLUT_WINDOW_CURSOR));
    printf("bits %d %d %d\n", glutGet(GLUT_WINDOW_RED_SIZE), glutGet(GLUT_WINDOW_GREEN_SIZE), glutGet(GLUT_WINDOW_BLUE_SIZE));
    printf("accum %d\n", glutGet(GLUT_WINDOW_ACCUM_RED_SIZE));
    glutInitDisplayString("rgba double depth>=16 stencil");
    int other = glutCreateWindow("string");
    printf("window %d double %d depth %d stencil %d\n", other, glutGet(GLUT_WINDOW_DOUBLEBUFFER), glutGet(GLUT_WINDOW_DEPTH_SIZE) >= 16,
           glutGet(GLUT_WINDOW_STENCIL_SIZE) > 0);
    for (int k = GLUT_OVERLAY_POSSIBLE; k <= GLUT_OVERLAY_DAMAGED; ++k) printf("layer %d: %d\n", k, glutLayerGet(k));
    for (int k = GLUT_VIDEO_RESIZE_POSSIBLE; k <= GLUT_VIDEO_RESIZE_HEIGHT; ++k) printf("video %d: %d\n", k, glutVideoResizeGet(k));
    printf("color %g\n", glutGetColor(1, GLUT_RED));
    printf("extension %d %d\n", glutExtensionSupported("GL_ARB_multitexture"), glutExtensionSupported("GL_ARB"));
    printf("proc %d %d %d\n", glutGetProcAddress("glBegin") != NULL, glutGetProcAddress("glutInit") != NULL, glutGetProcAddress("glNothing") != NULL);
    void (*make)(void) = (void (*)(void))glutGetProcAddress("glFinish");
    if (make) make();
    glutReportErrors();
    glutDestroyWindow(window);
    printf("window %d\n", glutGetWindow());
    glutSetWindow(other);
    glutDestroyWindow(other);
    printf("window %d\n", glutGetWindow());
    int third = glutCreateWindow("third");
    printf("window %d unknown %d\n", third, glutGet(12345));
    return 0;
}
