// sdk: 10.6
// framework: GLUT
// framework: OpenGL
// framework: Cocoa
#import <Cocoa/Cocoa.h>
#include <GLUT/glut.h>
#include <stdio.h>
#include <stdlib.h>

static int step, first, anywhere;
static NSWindow *window;

static void display(void) { glClear(GL_COLOR_BUFFER_BIT); glutSwapBuffers(); }
static void key(unsigned char k, int x, int y) { (void)x, (void)y; printf("key %d modifiers %d\n", k, glutGetModifiers()); }
static void key_up(unsigned char k, int x, int y) { (void)x, (void)y; printf("key up %d\n", k); }
static void special(int k, int x, int y) { (void)x, (void)y; printf("special %d modifiers %d\n", k, glutGetModifiers()); }
static void special_up(int k, int x, int y) { (void)x, (void)y; printf("special up %d\n", k); }
static void mouse(int button, int state, int x, int y)
{
    if (anywhere) x = y = 0;
    printf("mouse %d %s at %d %d modifiers %d window %d\n", button, state == GLUT_DOWN ? "down" : "up", x, y, glutGetModifiers(), glutGetWindow());
}
static void motion(int x, int y) { printf("motion %d %d\n", x, y); }
static void passive(int x, int y) { printf("passive %d %d\n", x, y); }
static void entry(int state) { printf("entry %d\n", state); }
static void closing(void) { printf("close box, window %d\n", glutGetWindow()); }
static void visibility(int state) { printf("visible %d\n", state); }
static void status(int state) { printf("status %d\n", state); }
static void reshape(int w, int h)
{
    if (w == glutGet(GLUT_SCREEN_WIDTH) && h == glutGet(GLUT_SCREEN_HEIGHT)) printf("reshape to the whole screen\n");
    else printf("reshape %d %d\n", w, h);
    glViewport(0, 0, w, h);
}

static void post_key(NSEventType type, NSString *text, int code, NSUInteger flags, BOOL again)
{
    [NSApp postEvent:[NSEvent keyEventWithType:type location:NSMakePoint(20, 30) modifierFlags:flags timestamp:0 windowNumber:[window windowNumber]
                                       context:nil characters:text charactersIgnoringModifiers:text isARepeat:again keyCode:code] atStart:NO];
}
static void press(NSString *text, int code, NSUInteger flags)
{
    post_key(NSKeyDown, text, code, flags, NO);
    post_key(NSKeyUp, text, code, flags, NO);
}
static void post_mouse(NSEventType type, float x, float y, NSUInteger flags)
{
    [NSApp postEvent:[NSEvent mouseEventWithType:type location:NSMakePoint(x, y) modifierFlags:flags timestamp:0 windowNumber:[window windowNumber]
                                         context:nil eventNumber:0 clickCount:1 pressure:1] atStart:NO];
}
/* only an event of the window server says which button it was */
static void hand_over(CGEventType type, CGMouseButton button)
{
    CGEventRef made = CGEventCreateMouseEvent(NULL, type, CGPointMake(100, 100), button);
    CGEventSetFlags(made, 0);
    NSEvent *event = [NSEvent eventWithCGEvent:made];
    NSView *view = [window contentView];
    anywhere = 1;
    if (type == kCGEventRightMouseDown) [view rightMouseDown:event];
    if (type == kCGEventRightMouseUp) [view rightMouseUp:event];
    if (type == kCGEventOtherMouseDown) [view otherMouseDown:event];
    if (type == kCGEventOtherMouseUp) [view otherMouseUp:event];
    anywhere = 0;
    CFRelease(made);
}
static NSString *character(unichar c) { return [NSString stringWithCharacters:&c length:1]; }

static void timer(int unused)
{
    (void)unused;
    printf("-- %d\n", ++step);
    glutTimerFunc(150, timer, 0);
    switch (step) {
    case 1:
        window = [[NSApp windows] objectAtIndex:0];
        for (NSWindow *w in [NSApp windows]) if ([[w title] isEqualToString:@"events"]) window = w;
        printf("title %s resizable %d content %g %g key %d\n", [[window title] UTF8String], ([window styleMask] & NSResizableWindowMask) != 0, [[window contentView] frame].size.width, [[window contentView] frame].size.height, [window isKeyWindow]);
        press(@"a", 0, 0);
        press(@"A", 0, NSShiftKeyMask);
        press(character(1), 0, NSControlKeyMask);
        press(@"\r", 36, 0);
        press(character(0x7f), 51, 0);
        press(character(27), 53, 0);
        press(@"\t", 48, 0);
        press(@"a", 0, NSAlternateKeyMask);
        press(character(0xe5), 0, NSAlternateKeyMask);
        press(character(0x20ac), 0, 0);
        break;
    case 2:
        press(character(NSUpArrowFunctionKey), 126, NSFunctionKeyMask);
        press(character(NSLeftArrowFunctionKey), 123, NSFunctionKeyMask | NSShiftKeyMask);
        press(character(NSF1FunctionKey), 122, NSFunctionKeyMask);
        press(character(NSF12FunctionKey), 111, NSFunctionKeyMask);
        press(character(NSHomeFunctionKey), 115, NSFunctionKeyMask);
        press(character(NSPageDownFunctionKey), 121, NSFunctionKeyMask);
        press(character(NSInsertFunctionKey), 114, NSFunctionKeyMask);
        press(character(NSDeleteFunctionKey), 117, NSFunctionKeyMask);
        press(character(3), 76, 0);
        break;
    case 3:
        post_key(NSKeyDown, @"r", 15, 0, NO);
        post_key(NSKeyDown, @"r", 15, 0, YES);
        post_key(NSKeyUp, @"r", 15, 0, NO);
        break;
    case 4:
        glutIgnoreKeyRepeat(1);
        post_key(NSKeyDown, @"r", 15, 0, NO);
        post_key(NSKeyDown, @"r", 15, 0, YES);
        post_key(NSKeyUp, @"r", 15, 0, NO);
        break;
    case 5:
        post_mouse(NSLeftMouseDown, 20, 30, 0);
        post_mouse(NSLeftMouseDragged, 25, 35, 0);
        post_mouse(NSLeftMouseUp, 25, 35, 0);
        break;
    case 6:
        hand_over(kCGEventRightMouseDown, kCGMouseButtonRight);
        hand_over(kCGEventRightMouseUp, kCGMouseButtonRight);
        break;
    case 7:
        hand_over(kCGEventOtherMouseDown, kCGMouseButtonCenter);
        hand_over(kCGEventOtherMouseUp, kCGMouseButtonCenter);
        break;
    case 8:
        post_mouse(NSLeftMouseDown, 20, 30, NSControlKeyMask);
        post_mouse(NSLeftMouseDragged, 25, 35, NSControlKeyMask);
        post_mouse(NSLeftMouseUp, 25, 35, NSControlKeyMask);
        break;
    case 9:
        post_mouse(NSLeftMouseDown, 20, 30, NSAlternateKeyMask);
        post_mouse(NSLeftMouseUp, 25, 35, 0);
        break;
    case 10:
        post_mouse(NSMouseMoved, 40, 50, 0);
        break;
    case 11:
        [window performClose:nil];
        break;
    case 12:
        glutSetWindow(first);
        glutPositionWindow(100, 180);
        printf("position %d %d\n", glutGet(GLUT_WINDOW_X), glutGet(GLUT_WINDOW_Y));
        break;
    case 13: {
        NSRect f = [window contentRectForFrameRect:[window frame]];
        printf("position %d %d window %g %g\n", glutGet(GLUT_WINDOW_X), glutGet(GLUT_WINDOW_Y), f.origin.x, [[[NSScreen screens] objectAtIndex:0] frame].size.height - NSMaxY(f));
        glutSetWindowTitle("renamed");
        glutSetIconTitle("icon");
        printf("title %s\n", [[window title] UTF8String]);
        [window setContentSize:NSMakeSize(260, 170)];
        break;
    }
    case 14:
        glutHideWindow();
        break;
    case 15:
        printf("shown %d\n", [window isVisible]);
        glutShowWindow();
        break;
    case 16:
        printf("shown %d\n", [window isVisible]);
        glutFullScreen();
        break;
    case 17:
        printf("covers %d\n", glutGet(GLUT_WINDOW_WIDTH) == glutGet(GLUT_SCREEN_WIDTH) && glutGet(GLUT_WINDOW_HEIGHT) == glutGet(GLUT_SCREEN_HEIGHT));
        glutReshapeWindow(200, 150);
        break;
    case 18:
        printf("size %d %d\n", glutGet(GLUT_WINDOW_WIDTH), glutGet(GLUT_WINDOW_HEIGHT));
        exit(0);
    }
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE);
    glutInitWindowPosition(50, 160);
    glutInitWindowSize(240, 180);
    first = glutCreateWindow("events");
    glutDisplayFunc(display);
    glutKeyboardFunc(key);
    glutKeyboardUpFunc(key_up);
    glutSpecialFunc(special);
    glutSpecialUpFunc(special_up);
    glutMouseFunc(mouse);
    glutMotionFunc(motion);
    glutPassiveMotionFunc(passive);
    glutWMCloseFunc(closing);
    glutVisibilityFunc(visibility);
    glutReshapeFunc(reshape);
    (void)entry;
    (void)status;
    glutTimerFunc(600, timer, 0);
    glutMainLoop();
    return 0;
}
