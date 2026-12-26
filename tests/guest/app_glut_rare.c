// sdk: 10.6
// framework: GLUT
// framework: OpenGL
// The calls of GLUT for hardware and windows that few programs ask for.
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>

static int displays, entries, statuses, menus;

static void display(void) { ++displays; glClear(GL_COLOR_BUFFER_BIT); glutSwapBuffers(); }
static void entry(int state) { entries += state >= 0; }
static void status(int state) { statuses += state >= 0; }
static void two(int a, int b) { (void)a, (void)b; }
static void three(int a, int b, int c) { (void)a, (void)b, (void)c; }
static void four(int a, int b, int c, int d) { (void)a, (void)b, (void)c, (void)d; }
static void joystick(unsigned int buttons, int x, int y, int z) { printf("a joystick %u %d %d %d\n", buttons, x, y, z); }
static void menu(int value) { menus += value; }
static void menu_state(int state) { menus += state; }
static void menu_status(int state, int x, int y) { menus += state + 0 * (x + y); }

static void count(const char *name)
{
    int n = 0, w = glutGet(GLUT_WINDOW_WIDTH), h = glutGet(GLUT_WINDOW_HEIGHT);
    unsigned char *p = malloc((size_t)(4 * w * h));
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < w * h; ++k) n += p[4 * k] > 127;
    printf("%s draws %d\n", name, n > 0);
    free(p);
    glClear(GL_COLOR_BUFFER_BIT);
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitWindowSize(100, 80);
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE | GLUT_DEPTH);
    int window = glutCreateWindow("rare");
    glutDisplayFunc(display);
    glutEntryFunc(entry);
    glutWindowStatusFunc(status);
    glutSpaceballMotionFunc(three), glutSpaceballRotateFunc(three), glutSpaceballButtonFunc(two);
    glutButtonBoxFunc(two), glutDialsFunc(two), glutTabletMotionFunc(two), glutTabletButtonFunc(four);
    glutOverlayDisplayFunc(display);
    glutJoystickFunc(joystick, 0), glutForceJoystickFunc();
    glutCheckLoop();
    printf("a pass of the loop: displays %d\n", displays > 0);

    int m = glutCreateMenu(menu);
    glutAddMenuEntry("one", 1);
    glutAttachMenu(GLUT_RIGHT_BUTTON), glutDetachMenu(GLUT_RIGHT_BUTTON);
    glutMenuStatusFunc(menu_status), glutMenuStateFunc(menu_state);
    printf("menu %d, items %d, in use %d\n", m, glutGet(GLUT_MENU_NUM_ITEMS), menus);

    glutEstablishOverlay();
    printf("overlay %d, in use %d\n", glutLayerGet(GLUT_HAS_OVERLAY), glutLayerGet(GLUT_LAYER_IN_USE));
    glutShowOverlay(), glutHideOverlay(), glutPostOverlayRedisplay(), glutPostWindowOverlayRedisplay(window), glutUseLayer(GLUT_NORMAL), glutRemoveOverlay();
    glutSetColor(1, 1, 0, 0), glutCopyColormap(window);
    printf("video resizing %d\n", glutVideoResizeGet(GLUT_VIDEO_RESIZE_POSSIBLE));
    glutSetKeyRepeat(GLUT_KEY_REPEAT_OFF), printf("key repeat %d", glutDeviceGet(GLUT_DEVICE_KEY_REPEAT));
    glutSetKeyRepeat(GLUT_KEY_REPEAT_ON), printf(" %d\n", glutDeviceGet(GLUT_DEVICE_KEY_REPEAT));

    glClear(GL_COLOR_BUFFER_BIT);
    glRasterPos2f(-.5f, 0), glutBitmapCharacter(GLUT_BITMAP_8_BY_13, 'M'), count("a bitmap character");
    glPushMatrix(), glScalef(.01f, .01f, .01f), glutStrokeCharacter(GLUT_STROKE_ROMAN, 'M'), glPopMatrix(), count("a stroke character");
    glPushMatrix(), glScalef(.01f, .01f, .01f), glutStrokeCharacter(GLUT_STROKE_MONO_ROMAN, 'M'), glPopMatrix(), count("a mono stroke character");

    int other = glutCreateWindow("other");
    glutDisplayFunc(display);
    glutPushWindow(), glutPopWindow();
    printf("windows %d %d, current %d\n", window, other, glutGetWindow());
    glutIconifyWindow(), glutCheckLoop();
    glutSetWindow(window);
    GLuint texture;
    glGenTextures(1, &texture), glBindTexture(GL_TEXTURE_RECTANGLE_ARB, texture);
    glutSurfaceTexture(GL_TEXTURE_RECTANGLE_ARB, GL_RGBA, other), printf("glutSurfaceTexture %x\n", glGetError());
    printf("events %d %d\n", entries >= 0, statuses >= 0);

    glutGameModeString("640x480:32");
    int game = glutEnterGameMode();
    glutDisplayFunc(display);
    printf("game mode %d, active %d, current %d\n", game > other, glutGameModeGet(GLUT_GAME_MODE_ACTIVE), glutGetWindow() == game);
    glutLeaveGameMode();
    printf("left it, active %d\n", glutGameModeGet(GLUT_GAME_MODE_ACTIVE));
    fflush(stdout);
    glutSetupVideoResizing(), glutVideoResize(0, 0, 10, 10), glutVideoPan(0, 0, 10, 10), glutStopVideoResizing();
    return 0;
}
