// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static WindowRef window;
static const Rect box = {20, 20, 120, 220};

static void show(const char *name, OSStatus err, ControlRef c)
{
    ControlKind kind = {0, 0};
    Rect r = {0, 0, 0, 0};
    if (!c) {
        printf("%s %d none\n", name, (int)err);
        return;
    }
    GetControlKind(c, &kind);
    GetControlBounds(c, &r);
    printf("%s %d kind %08x %08x bounds %d,%d %dx%d value %d..%d..%d view %d hilite %d\n", name, (int)err, (unsigned)kind.signature,
           (unsigned)kind.kind, r.left, r.top, r.right - r.left, r.bottom - r.top, (int)GetControl32BitMinimum(c),
           (int)GetControl32BitValue(c), (int)GetControl32BitMaximum(c), (int)GetControlViewSize(c), GetControlHilite(c));
}

static void content(const char *name, OSErr err, const ControlButtonContentInfo *info)
{
    printf("%s %d type %d id %d\n", name, err, info->contentType, info->contentType == kControlContentTextOnly ? 0 : info->u.resID);
}

static void creating(void)
{
    ControlRef c = NULL;
    ControlButtonContentInfo info;
    memset(&info, 0, sizeof(info));
    info.contentType = kControlContentTextOnly;
    show("check group", CreateCheckGroupBoxControl(window, &box, CFSTR("Sound"), 1, true, true, &c), c);
    show("secondary", CreateCheckGroupBoxControl(window, &box, CFSTR("Sound"), 0, false, false, &c), c);
    show("popup group", CreatePopupGroupBoxControl(window, &box, CFSTR("Mode"), true, -12345, false, 60, teFlushRight, 0, &c), c);
    show("popup arrow", CreatePopupArrowControl(window, &box, kControlPopupArrowOrientationSouth, kControlPopupArrowSizeSmall, &c), c);
    show("image well", CreateImageWellControl(window, &box, &info, &c), c);
    content("well content", GetImageWellContentInfo(c, &info), &info);
    info.contentType = kControlContentIconSuiteRes;
    info.u.resID = 128;
    printf("set well %d", SetImageWellContentInfo(c, &info));
    printf(" transform %d\n", SetImageWellTransform(c, kTransformSelected));
    memset(&info, 0, sizeof(info));
    content("well content", GetImageWellContentInfo(c, &info), &info);
    memset(&info, 0, sizeof(info));
    info.contentType = kControlContentPictRes;
    info.u.resID = 9999;
    show("picture", CreatePictureControl(window, &box, &info, true, &c), c);
    ListDefSpec spec;
    spec.defType = kListDefStandardTextType;
    show("list box", CreateListBoxControl(window, &box, false, 5, 2, false, true, 16, 80, false, &spec, &c), c);
    ListHandle list = NULL;
    Size size = 0;
    printf("list handle %d size %d", GetControlData(c, kControlEntireControl, kControlListBoxListHandleTag, sizeof(list), &list, &size), (int)size);
    if (list) {
        Point indent = {-1, -1};
        Point *same = GetListCellIndent(list, &indent);
        ListBounds cells;
        GetListDataBounds(list, &cells);
        printf(" indent %d %d cells %d,%d", indent.h, same == &indent, cells.right, cells.bottom);
    }
    printf("\n");
    c = NULL;
    show("scrolling text", CreateScrollingTextBoxControl(window, &box, 9999, true, 10, 5, 1, &c), c);
}

static void bevel(void)
{
    ControlRef c = NULL, plain = NULL;
    ControlButtonContentInfo info;
    memset(&info, 0, sizeof(info));
    MenuRef menu = NULL, got = (MenuRef)1;
    MenuItemIndex value = 77;
    CreateNewMenu(300, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("One"), 0, 0, NULL);
    AppendMenuItemTextWithCFString(menu, CFSTR("Two"), 0, 0, NULL);
    InsertMenu(menu, kInsertHierarchicalMenu);
    info.contentType = kControlContentTextOnly;
    CreateBevelButtonControl(window, &box, CFSTR("Plain"), kControlBevelButtonNormalBevel, kControlBehaviorPushbutton, &info, 0, 0, 0, &plain);
    show("bevel with a menu", CreateBevelButtonControl(window, &box, CFSTR("Menu"), kControlBevelButtonNormalBevel, kControlBehaviorPushbutton, &info, 300, kControlBehaviorMultiValueMenu, 0, &c), c);
    printf("menu handle %d", GetBevelButtonMenuHandle(c, &got));
    printf(" same %d", got == menu);
    printf(" value %d", GetBevelButtonMenuValue(c, &value));
    printf(" %d set %d", value, SetBevelButtonMenuValue(c, 2));
    printf(" get %d", GetBevelButtonMenuValue(c, &value));
    printf(" %d beyond %d", value, SetBevelButtonMenuValue(c, 9));
    printf(" get %d", GetBevelButtonMenuValue(c, &value));
    printf(" %d\n", value);
    got = (MenuRef)1;
    value = 77;
    printf("below %d", SetBevelButtonMenuValue(c, -3));
    printf(" get %d", GetBevelButtonMenuValue(c, &value));
    printf(" %d\n", value);
    value = 77;
    printf("no menu: handle %d", GetBevelButtonMenuHandle(plain, &got));
    printf(" null %d value %d", got == NULL, GetBevelButtonMenuValue(plain, &value));
    printf(" %d set %d\n", value, SetBevelButtonMenuValue(plain, 1));
    memset(&info, 0x55, sizeof(info));
    content("content", GetBevelButtonContentInfo(c, &info), &info);
    info.contentType = kControlContentIconSuiteRes;
    info.u.resID = 200;
    printf("set content %d", SetBevelButtonContentInfo(c, &info));
    printf(" transform %d", SetBevelButtonTransform(c, kTransformDisabled));
    printf(" graphic %d", SetBevelButtonGraphicAlignment(c, kControlBevelButtonAlignLeft, 4, 5));
    printf(" text %d", SetBevelButtonTextAlignment(c, kControlBevelButtonAlignTextFlushRight, 6));
    printf(" place %d\n", SetBevelButtonTextPlacement(c, kControlBevelButtonPlaceBelowGraphic));
    memset(&info, 0, sizeof(info));
    content("content", GetBevelButtonContentInfo(c, &info), &info);
    static const struct {
        const char *name;
        FourCharCode tag;
        int size;
    } tags[] = {{"transform", kControlBevelButtonTransformTag, 2}, {"graphic align", kControlBevelButtonGraphicAlignTag, 2},
                {"graphic offset", kControlBevelButtonGraphicOffsetTag, 4}, {"text align", kControlBevelButtonTextAlignTag, 2},
                {"text offset", kControlBevelButtonTextOffsetTag, 2}, {"text place", kControlBevelButtonTextPlaceTag, 2}};
    for (unsigned k = 0; k < sizeof(tags) / sizeof(*tags); ++k) {
        SInt16 v[2] = {-1, -1};
        Size size = 0;
        int err = GetControlData(c, kControlEntireControl, tags[k].tag, tags[k].size, v, &size);
        printf(" %s %d %d,%d size %d;", tags[k].name, err, v[0], v[1], (int)size);
    }
    for (int place = 0; place < 5; ++place) {
        SInt16 align = 9, offset = 9;
        SetBevelButtonTextPlacement(c, place);
        GetControlData(c, kControlEntireControl, kControlBevelButtonTextAlignTag, 2, &align, NULL);
        GetControlData(c, kControlEntireControl, kControlBevelButtonTextOffsetTag, 2, &offset, NULL);
        printf("%s%d text %d,%d;", place ? " " : "\nplace ", place, align, offset);
    }
    ControlRef other = NULL;
    CreatePushButtonControl(window, &box, CFSTR("Push"), &other);
    printf("\nof a push button %d %d %d\n", GetBevelButtonMenuValue(other, &value),
           SetBevelButtonTextPlacement(other, 1), SetImageWellTransform(other, 0));
    DeleteMenu(300);
}

static void colour(ControlRef c, SInt16 message, SInt16 depth, Boolean is_color)
{
}

static void state(void)
{
    ControlRef c = NULL, boss = NULL, triangle = NULL, popup = NULL;
    CreatePushButtonControl(window, &box, CFSTR("One"), &c);
    CreateUserPaneControl(window, &box, kControlSupportsEmbedding, &boss);
    Handle h = NewHandle(12);
    printf("data handle null %d", GetControlDataHandle(c) == NULL);
    SetControlDataHandle(c, h);
    printf(" same %d", GetControlDataHandle(c) == h);
    SetControlDataHandle(c, NULL);
    printf(" cleared %d\n", GetControlDataHandle(c) == NULL);
    printf("supervisor %d none %d self %d\n", SetControlSupervisor(c, boss), SetControlSupervisor(c, NULL), SetControlSupervisor(c, c));
    ControlColorUPP upp = NewControlColorUPP((ControlColorProcPtr)colour);
    printf("colour proc %d null %d\n", (int)SetControlColorProc(c, upp), (int)SetControlColorProc(c, NULL));
    DisposeControlColorUPP(upp);
    show("triangle", CreateDisclosureTriangleControl(window, &box, kControlDisclosureTrianglePointDefault, CFSTR("More"), 0, true, true, &triangle), triangle);
    printf("last value %d of a button %d shows title %d of a button %d\n", SetDisclosureTriangleLastValue(triangle, 1),
           SetDisclosureTriangleLastValue(c, 1), (int)HIDisclosureTriangleSetDisplaysTitle(triangle, true),
           (int)HIDisclosureTriangleSetDisplaysTitle(c, true));
    MenuRef menu;
    CreateNewMenu(301, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("One"), 0, 0, NULL);
    InsertMenu(menu, kInsertHierarchicalMenu);
    CreatePopupButtonControl(window, &box, CFSTR("Popup"), 301, false, 0, 0, 0, &popup);
    printf("popup menu id %d", GetControlPopupMenuID(popup));
    SetControlPopupMenuID(popup, 444);
    printf(" then %d of a button %d\n", GetControlPopupMenuID(popup), GetControlPopupMenuID(c));
    Point inside = {30, 30};
    Boolean shown = 9;
    printf("contextual click %d", (int)HandleControlContextualMenuClick(c, inside, &shown));
    printf(" shown %d\n", shown);
    CGrafPtr old;
    GDHandle device;
    GetGWorld(&old, &device);
    GWorldPtr world = NULL;
    Rect all = {0, 0, 200, 300};
    NewGWorld(&world, 32, &all, NULL, NULL, 0);
    SetGWorld(world, NULL);
    LockPixels(GetGWorldPixMap(world));
    EraseRect(&all);
    DrawControlInCurrentPort(c);
    int drawn = 0;
    for (int h = 20; h < 220; ++h) {
        RGBColor pixel;
        GetCPixel(h, 70, &pixel);
        drawn += pixel.red != 0xFFFF || pixel.green != 0xFFFF || pixel.blue != 0xFFFF;
    }
    printf("drawn in another port %d\n", drawn > 20);
    RGBColor back = {1, 2, 3}, fore = {1, 2, 3};
    printf("control background %d text colour %d", SetUpControlBackground(c, 32, true), SetUpControlTextColor(c, 32, true));
    GetForeColor(&fore);
    GetBackColor(&back);
    printf(" fore %04x %04x %04x\n", fore.red, fore.green, fore.blue);
    SetGWorld(old, device);
    DisposeGWorld(world);
}

static void focus(void)
{
    WindowRef w = NULL;
    Rect r = {200, 200, 400, 500}, a = {10, 10, 30, 200}, b = {50, 10, 70, 200};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    ControlRef one = NULL, two = NULL, got = NULL, root = NULL;
    printf("no root advance %d reverse %d\n", AdvanceKeyboardFocus(w), ReverseKeyboardFocus(w));
    CreateRootControl(w, &root);
    CreateEditUnicodeTextControl(w, &a, CFSTR("one"), false, NULL, &one);
    CreateEditUnicodeTextControl(w, &b, CFSTR("two"), false, NULL, &two);
    ShowWindow(w);
    for (int k = 0; k < 3; ++k) {
        int err = AdvanceKeyboardFocus(w);
        GetKeyboardFocus(w, &got);
        printf("advance %d %s;", err, got == one ? "one" : got == two ? "two" : got ? "other" : "none");
    }
    for (int k = 0; k < 3; ++k) {
        int err = ReverseKeyboardFocus(w);
        GetKeyboardFocus(w, &got);
        printf(" reverse %d %s;", err, got == one ? "one" : got == two ? "two" : got ? "other" : "none");
    }
    IdleControls(w);
    printf("\nembed %d again %d\n", AutoEmbedControl(one, w), AutoEmbedControl(one, w));
    printf("focused window %d %d\n", HIApplicationGetFocus(false) == w, HIApplicationGetFocus(true) == w);
    DisposeWindow(w);
}

int main(void)
{
    Rect r = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    ControlRef root;
    CreateRootControl(window, &root);
    creating();
    bevel();
    state();
    focus();
    return 0;
}
