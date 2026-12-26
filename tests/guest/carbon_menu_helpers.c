// sdk: 10.6
// Font menus kept up to date, resource menus, the views of menu items, menu drawing helpers and window helpers of MLTE

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static CGContextRef canvas(unsigned char *bits, int w, int h)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    memset(bits, 0, (size_t)(w * h * 4));
    CGContextRef c = CGBitmapContextCreate(bits, (size_t)w, (size_t)h, 8, (size_t)w * 4, space, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    CGContextTranslateCTM(c, 0, h);
    CGContextScaleCTM(c, 1, -1);
    return c;
}

static int painted(const unsigned char *bits, int w, int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) n += bits[(y * w + x) * 4 + 3] != 0;
    return n;
}

static void view_of(const char *what, MenuRef menu, MenuItemIndex item)
{
    CFStringRef id = (CFStringRef)1;
    EventRef init = (EventRef)1;
    OSStatus e = HIMenuCopyItemViewClass(menu, item, &id, &init);
    char name[100] = "-";
    if (id && id != (CFStringRef)1) CFStringGetCString(id, name, sizeof(name), kCFStringEncodingUTF8);
    printf("%s: %d class %s%s event %d\n", what, (int)e, name, id ? "" : " none", init == NULL ? 0 : init == (EventRef)1 ? 1 : 2);
}

int main(void)
{
    MenuRef fonts = NULL;
    ItemCount hier = 99, hier2 = 99;
    CreateNewMenu(20, 0, &fonts);
    printf("update before create %d\n", (int)UpdateStandardFontMenu(fonts, &hier));
    OSStatus e = CreateStandardFontMenu(fonts, 0, 100, kNilOptions, &hier);
    int count = CountMenuItems(fonts);
    printf("create %d some fonts %d no submenus %d\n", (int)e, count > 10, (int)hier);
    e = UpdateStandardFontMenu(fonts, &hier2);
    printf("update %d the same %d submenus %d\n", (int)e, CountMenuItems(fonts) == count, (int)hier2);
    DeleteMenuItem(fonts, 1);
    hier2 = 99;
    e = UpdateStandardFontMenu(fonts, &hier2);
    printf("update after a change %d missing %d submenus %d\n", (int)e, count - CountMenuItems(fonts), (int)hier2);
    printf("no menu %d no count %d\n", (int)UpdateStandardFontMenu(NULL, &hier2), (int)UpdateStandardFontMenu(fonts, NULL));

    MenuRef menu = NULL;
    CreateNewMenu(21, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("First"), 0, 'frst', NULL);
    AppendMenuItemTextWithCFString(menu, CFSTR("Second"), 0, 'scnd', NULL);
    InsertFontResMenu(menu, 1, 0);
    int with = CountMenuItems(menu);
    CFStringRef text = NULL;
    CopyMenuItemTextAsCFString(menu, (MenuItemIndex)with, &text);
    printf("font names inserted %d the last is still second %d\n", with > 12, text && CFEqual(text, CFSTR("Second")));
    MenuRef same = NULL;
    CreateNewMenu(22, 0, &same);
    AppendResMenu(same, 'FONT');
    printf("not more than appended %d\n", CountMenuItems(same) >= with - 2);
    MenuRef scripts = NULL;
    CreateNewMenu(23, 0, &scripts);
    InsertIntlResMenu(scripts, 'FONT', 0, smRoman);
    printf("roman fonts %d\n", CountMenuItems(scripts) > 10);
    MenuRef odd = NULL;
    CreateNewMenu(24, 0, &odd);
    InsertIntlResMenu(odd, 'Zzz9', 0, smRoman);
    printf("no such resources %d\n", CountMenuItems(odd));

    MenuRef plain = NULL;
    CreateNewMenu(30, 0, &plain);
    AppendMenuItemTextWithCFString(plain, CFSTR("One"), 0, 'one ', NULL);
    AppendMenuItemTextWithCFString(plain, NULL, kMenuItemAttrSeparator, 0, NULL);
    AppendMenuItemTextWithCFString(plain, CFSTR("Three"), 0, 'thre', NULL);
    view_of("text item", plain, 1);
    view_of("separator", plain, 2);
    view_of("no such item", plain, 9);
    view_of("no menu", NULL, 1);
    HIViewRef content = NULL;
    e = HIMenuGetContentView(plain, kThemeMenuTypePopUp, &content);
    printf("content view %d made %d\n", (int)e, content != NULL);
    HIViewRef first = content ? HIViewGetFirstSubview(content) : NULL;
    printf("item views %d\n", first != NULL);
    printf("select 1 %d", (int)HIMenuSetSelection(plain, kThemeMenuTypePopUp, 1));
    printf(" 3 %d", (int)HIMenuSetSelection(plain, kThemeMenuTypePopUp, 3));
    printf(" none %d", (int)HIMenuSetSelection(plain, kThemeMenuTypePopUp, 0));
    printf(" 9 %d", (int)HIMenuSetSelection(plain, kThemeMenuTypePopUp, 9));
    printf(" no menu %d\n", (int)HIMenuSetSelection(NULL, kThemeMenuTypePopUp, 1));
    printf("cancel tracking: no view %d", (int)HIMenuItemViewCancelMenuTracking(NULL, true, kHIMenuDismissedByActivationChange));
    printf(" content view %d\n", (int)HIMenuItemViewCancelMenuTracking(content, true, kHIMenuDismissedByActivationChange));

    static unsigned char bits[40 * 40 * 4];
    CGContextRef c = canvas(bits, 40, 40);
    Rect r = {10, 10, 20, 30};
    printf("erase %d", (int)EraseMenuBackground(plain, &r, c));
    CGContextFlush(c);
    printf(" inside %d outside %d", painted(bits, 40, 10, 10, 30, 20), painted(bits, 40, 0, 0, 40, 40) - painted(bits, 40, 10, 10, 30, 20));
    printf(" no menu %d", (int)EraseMenuBackground(NULL, &r, c));
    printf(" scroll %d", (int)ScrollMenuImage(plain, &r, 0, 5, c));
    printf(" no menu %d\n", (int)ScrollMenuImage(NULL, &r, 0, 5, c));

    Rect wr = {100, 100, 300, 400}, size;
    WindowRef window = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &wr, &window);
    TXNObject object = NULL;
    TXNFrameID frame = 0;
    TXNNewObject(NULL, window, NULL, kTXNDrawGrowIconMask | kTXNWantVScrollBarMask, kTXNTextEditStyleFrameType, kTXNTextensionFile, kTXNSystemDefaultEncoding, &object, &frame, NULL);
    TXNZoomWindow(object, inZoomOut);
    GetWindowBounds(window, kWindowContentRgn, &size);
    printf("zoomed bigger %d\n", size.right - size.left > 300 && size.bottom - size.top > 200);
    TXNZoomWindow(object, inZoomIn);
    GetWindowBounds(window, kWindowContentRgn, &size);
    printf("back %dx%d\n", size.right - size.left, size.bottom - size.top);
    Rect frame_now;
    TXNGetViewRect(object, &frame_now);
    printf("text %d,%d %dx%d\n", frame_now.left, frame_now.top, frame_now.right - frame_now.left, frame_now.bottom - frame_now.top);
    return 0;
}
