// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static CFStringRef words(void)
{
    return CFSTR("Your user account does not have what this program asks for. It has to be started once from an account that may "
                 "change this computer, and after that it can be started from here as often as you like, without being asked again.");
}

static int text_height(ControlRef control)
{
    SInt16 height = -1;
    Size size = 0;
    GetControlData(control, kControlEntireControl, kControlStaticTextTextHeightTag, sizeof(height), &height, &size);
    return height;
}

int main(void)
{
    WindowRef window;
    Rect r = {100, 100, 400, 500}, box = {10, 10, 290, 310};
    CreateNewWindow(kDocumentWindowClass, 0, &r, &window);
    int heights[3];
    ThemeFontID fonts[3] = {kThemeSystemFont, kThemeSmallSystemFont, kThemeMiniSystemFont};
    for (int k = 0; k < 3; ++k) {
        ControlFontStyleRec style = {0};
        style.flags = kControlUseThemeFontIDMask;
        style.font = fonts[k];
        ControlRef text;
        CreateStaticTextControl(window, &box, words(), &style, &text);
        heights[k] = text_height(text);
        Point size = {0, 300};
        SInt16 baseline;
        GetThemeTextDimensions(words(), fonts[k], kThemeStateActive, true, &size, &baseline);
        printf("font %d: as tall as its text %d\n", k, abs(size.v - heights[k]) <= 1);
    }
    printf("small is shorter %d, mini shorter still %d\n", heights[1] < heights[0], heights[2] < heights[1]);

    DialogRef alert;
    OSStatus err = CreateStandardAlert(kAlertStopAlert, CFSTR("Cannot install something."), words(), NULL, &alert);
    int texts = 0, cut = 0;
    for (DialogItemIndex k = 1; k <= CountDITL(alert); ++k) {
        ControlRef control;
        ControlKind kind;
        if (GetDialogItemAsControl(alert, k, &control) || GetControlKind(control, &kind) || kind.kind != kControlKindStaticText) continue;
        Rect b;
        GetControlBounds(control, &b);
        ++texts;
        cut += text_height(control) > b.bottom - b.top;
    }
    printf("alert %d: texts %d, cut off %d\n", (int)err, texts, cut);
    DisposeDialog(alert);
    DisposeWindow(window);
    return 0;
}
