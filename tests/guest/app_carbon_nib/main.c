// sdk: 10.6
// Opening a nib of the program's own bundle by name. Expected results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    IBNibRef nib = NULL;
    WindowRef window = NULL;
    printf("nib that is not there %d", (int)CreateNibReference(CFSTR("Missing"), &nib));
    printf(" %d\n", nib != NULL);
    printf("nib %d", (int)CreateNibReference(CFSTR("Test"), &nib));
    printf(" %d\n", nib != NULL);
    printf("window that is not there %d", (int)CreateWindowFromNib(nib, CFSTR("Missing"), &window));
    printf(" %d\n", window != NULL);
    MenuRef menu = NULL;
    Handle bar = NULL;
    printf("menu that is not there %d", (int)CreateMenuFromNib(nib, CFSTR("Missing"), &menu));
    printf(", menu bar %d", (int)CreateMenuBarFromNib(nib, CFSTR("Missing"), &bar));
    printf(", window as a menu %d", (int)CreateMenuFromNib(nib, CFSTR("Welcome"), &menu));
    printf(", as a menu bar %d", (int)CreateMenuBarFromNib(nib, CFSTR("Welcome"), &bar));
    printf(", set the menu bar %d", (int)SetMenuBarFromNib(nib, CFSTR("Missing")));
    printf(", without a nib %d, without a bundle %d\n", (int)CreateWindowFromNib(NULL, CFSTR("Welcome"), &window),
           (int)CreateNibReferenceWithCFBundle(NULL, CFSTR("Test"), &nib));
    OSStatus err = CreateWindowFromNib(nib, CFSTR("Welcome"), &window);
    CFStringRef title = NULL;
    char text[80] = "";
    WindowClass class = 0;
    Rect r = {0, 0, 0, 0};
    CopyWindowTitleAsCFString(window, &title);
    CFStringGetCString(title, text, sizeof(text), kCFStringEncodingUTF8);
    GetWindowClass(window, &class);
    GetWindowBounds(window, kWindowContentRgn, &r);
    printf("window %d, title %s, class %d, visible %d, %d by %d\n", (int)err, text, (int)class, IsWindowVisible(window),
           r.right - r.left, r.bottom - r.top);
    DisposeNibReference(nib);
    ControlID id = {'Test', 3};
    ControlRef button = NULL;
    err = GetControlByID(window, &id, &button);
    GetControlBounds(button, &r);
    UInt32 command = 0;
    GetControlCommandID(button, &command);
    printf("button %d at %d %d %d %d, command %.4s\n", (int)err, r.top, r.left, r.bottom, r.right,
           (char *)(UInt32[]){CFSwapInt32HostToBig(command)});
    return 0;
}
