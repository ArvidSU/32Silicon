// sdk: 10.6
// Toolbars built from identifiers, the attributes of items in general and in one window, and their icons, images and menus

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static HIToolbarRef bar;
static int events;

static void text_of(CFStringRef s, char *out, size_t size)
{
    out[0] = 0;
    if (s) CFStringGetCString(s, out, size, kCFStringEncodingUTF8);
}

static OSStatus handler(EventHandlerCallRef next, EventRef event, void *data)
{
    CFMutableArrayRef list = NULL;
    CFStringRef wanted = NULL;
    HIToolbarItemRef item = NULL;
    char name[100];
    switch (GetEventKind(event)) {
    case kEventToolbarGetDefaultIdentifiers:
    case kEventToolbarGetAllowedIdentifiers:
        GetEventParameter(event, kEventParamMutableArray, typeCFMutableArrayRef, NULL, sizeof(list), NULL, &list);
        CFArrayAppendValue(list, CFSTR("com.test.one"));
        CFArrayAppendValue(list, CFSTR("com.test.two"));
        CFArrayAppendValue(list, CFSTR("com.test.three"));
        return noErr;
    case kEventToolbarCreateItemWithIdentifier:
        GetEventParameter(event, kEventParamToolbarItemIdentifier, typeCFStringRef, NULL, sizeof(wanted), NULL, &wanted);
        text_of(wanted, name, sizeof(name));
        events++;
        if (CFStringHasSuffix(wanted, CFSTR("missing"))) return eventNotHandledErr;
        HIToolbarItemCreate(wanted, CFStringHasSuffix(wanted, CFSTR("two")) ? kHIToolbarItemAllowDuplicates : kHIToolbarItemNoAttributes, &item);
        HIToolbarItemSetLabel(item, wanted);
        SetEventParameter(event, kEventParamToolbarItem, typeHIToolbarItemRef, sizeof(item), &item);
        return noErr;
    }
    return eventNotHandledErr;
}

static void items(const char *what)
{
    CFArrayRef list = NULL;
    OSStatus e = HIToolbarCopyItems(bar, &list);
    printf("%s: %d", what, (int)e);
    for (CFIndex i = 0; list && i < CFArrayGetCount(list); ++i) {
        CFStringRef id = NULL;
        char name[100];
        OptionBits bits = 99;
        HIToolbarItemRef item = (HIToolbarItemRef)CFArrayGetValueAtIndex(list, i);
        HIToolbarItemCopyIdentifier(item, &id);
        text_of(id, name, sizeof(name));
        HIToolbarItemGetAttributes(item, &bits);
        printf(" %s/%x", name + (strncmp(name, "com.test.", 9) ? 0 : 9), (unsigned)bits);
        if (id) CFRelease(id);
    }
    printf("\n");
    if (list) CFRelease(list);
}

static HIToolbarItemRef item_at(CFIndex i)
{
    CFArrayRef list = NULL;
    HIToolbarCopyItems(bar, &list);
    HIToolbarItemRef item = list && i < CFArrayGetCount(list) ? (HIToolbarItemRef)CFArrayGetValueAtIndex(list, i) : NULL;
    if (item) CFRetain(item);
    if (list) CFRelease(list);
    return item;
}

static void attributes(const char *what, HIToolbarItemRef item, WindowRef window)
{
    OptionBits all = 99, over = 99, both = 99;
    OSStatus e = HIToolbarItemGetAttributes(item, &all);
    OSStatus f = HIToolbarItemGetAttributesInWindow(item, window, &over, &both);
    printf("%s: %d %x in window %d %x %x\n", what, (int)e, (unsigned)all, (int)f, (unsigned)over, (unsigned)both);
}

static CGImageRef picture(int w, int h)
{
    static unsigned char bits[64 * 64 * 4];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(bits, w, h, 8, w * 4, space, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, w, h));
    CGImageRef image = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    CGColorSpaceRelease(space);
    return image;
}

int main(void)
{
    static const EventTypeSpec kinds[] = {
        {kEventClassToolbar, kEventToolbarGetDefaultIdentifiers},
        {kEventClassToolbar, kEventToolbarGetAllowedIdentifiers},
        {kEventClassToolbar, kEventToolbarCreateItemWithIdentifier},
    };
    printf("create %d\n", (int)HIToolbarCreate(CFSTR("com.test.bar"), kHIToolbarNoAttributes, &bar));
    InstallEventHandler(HIObjectGetEventTarget((HIObjectRef)bar), handler, 3, kinds, NULL, NULL);
    OptionBits bits = 99;
    printf("attributes %d", (int)HIToolbarGetAttributes(bar, &bits));
    printf(" %x", (unsigned)bits);
    printf(" change %d", (int)HIToolbarChangeAttributes(bar, kHIToolbarIsConfigurable, 0));
    HIToolbarGetAttributes(bar, &bits);
    printf(" %x", (unsigned)bits);
    printf(" clear %d", (int)HIToolbarChangeAttributes(bar, 0, kHIToolbarIsConfigurable));
    HIToolbarGetAttributes(bar, &bits);
    printf(" %x", (unsigned)bits);
    printf(" unknown %d", (int)HIToolbarChangeAttributes(bar, 0x100, 0));
    HIToolbarGetAttributes(bar, &bits);
    printf(" %x none %d\n", (unsigned)bits, (int)HIToolbarChangeAttributes(NULL, 0, 0));

    WindowRef window = NULL, other = NULL;
    Rect r = {100, 100, 300, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute | kWindowToolbarButtonAttribute, &r, &window);
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &other);
    SetWindowToolbar(window, bar);
    ShowHideWindowToolbar(window, true, false);
    items("default");

    const void *names[] = {CFSTR("com.test.three"), CFSTR("com.test.one"), CFSTR("com.test.missing"), CFSTR("com.test.two"), CFSTR("com.test.two"), CFSTR("com.test.one"),
                           kHIToolbarFlexibleSpaceIdentifier};
    CFArrayRef list = CFArrayCreate(NULL, names, 7, &kCFTypeArrayCallBacks);
    events = 0;
    printf("set %d", (int)HIToolbarSetItemsWithIdentifiers(bar, list));
    printf(" asked %d\n", events);
    items("set");
    printf("set none %d", (int)HIToolbarSetItemsWithIdentifiers(bar, NULL));
    printf(" no bar %d\n", (int)HIToolbarSetItemsWithIdentifiers(NULL, list));
    items("after none");
    CFTypeRef pair[] = {CFSTR("com.test.two"), CFSTR("data")};
    CFStringRef keys[] = {kHIToolbarIdentifierKey, kHIToolbarDataKey};
    CFDictionaryRef with = CFDictionaryCreate(NULL, (const void **)keys, (const void **)pair, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const void *mixed[] = {CFSTR("com.test.one"), with};
    list = CFArrayCreate(NULL, mixed, 2, &kCFTypeArrayCallBacks);
    printf("set with data %d\n", (int)HIToolbarSetItemsWithIdentifiers(bar, list));
    items("with data");

    HIToolbarItemRef loose = NULL;
    HIToolbarItemCreate(CFSTR("com.test.loose"), kHIToolbarItemCantBeRemoved, &loose);
    printf("insert %d", (int)HIToolbarInsertItemAtIndex(bar, loose, 1));
    printf(" again %d", (int)HIToolbarInsertItemAtIndex(bar, loose, 0));
    printf(" none %d no bar %d\n", (int)HIToolbarInsertItemAtIndex(bar, NULL, 0), (int)HIToolbarInsertItemAtIndex(NULL, loose, 0));
    items("inserted");
    HIToolbarItemRef end = NULL;
    HIToolbarItemCreate(CFSTR("com.test.end"), kHIToolbarItemNoAttributes, &end);
    printf("past the end %d\n", (int)HIToolbarInsertItemAtIndex(bar, end, 50));
    items("past the end");
    HIToolbarItemRef twin = NULL;
    HIToolbarItemCreate(CFSTR("com.test.one"), kHIToolbarItemNoAttributes, &twin);
    printf("the same identifier %d", (int)HIToolbarInsertItemAtIndex(bar, twin, 0));
    printf(" %d\n", (int)HIToolbarAppendItem(bar, twin));
    items("twins");
    if (item_at(0) == twin) HIToolbarRemoveItemAtIndex(bar, 0);

    HIToolbarItemRef item = item_at(0);
    attributes("fresh", item, window);
    printf("change %d\n", (int)HIToolbarItemChangeAttributes(item, kHIToolbarItemSelected | kHIToolbarItemLabelDisabled, 0));
    attributes("selected", item, window);
    printf("allow duplicates %d", (int)HIToolbarItemChangeAttributes(item, kHIToolbarItemAllowDuplicates, 0));
    printf(" separator %d", (int)HIToolbarItemChangeAttributes(item, kHIToolbarItemIsSeparator, 0));
    printf(" focus %d", (int)HIToolbarItemChangeAttributes(item, kHIToolbarItemSendCmdToUserFocus, 0));
    printf(" unknown %d none %d\n", (int)HIToolbarItemChangeAttributes(item, 0x8000, 0), (int)HIToolbarItemChangeAttributes(NULL, 0, 0));
    attributes("refused", item, window);
    printf("in window %d\n", (int)HIToolbarItemChangeAttributesInWindow(item, window, kHIToolbarItemDisabled, kHIToolbarItemSelected, 0));
    attributes("in window", item, window);
    attributes("in another window", item, other);
    printf("no longer %d", (int)HIToolbarItemChangeAttributesInWindow(item, window, 0, 0, kHIToolbarItemSelected));
    printf(" the other %d", (int)HIToolbarItemChangeAttributesInWindow(item, window, 0, 0, kHIToolbarItemDisabled));
    printf(" with a change %d", (int)HIToolbarItemChangeAttributesInWindow(item, window, kHIToolbarItemCantBeRemoved, 0, kHIToolbarItemDisabled));
    printf(" nothing %d\n", (int)HIToolbarItemChangeAttributesInWindow(item, window, 0, 0, 0));
    attributes("no longer", item, window);
    printf("not mutable %d no window %d\n", (int)HIToolbarItemChangeAttributesInWindow(item, window, kHIToolbarItemAllowDuplicates, 0, 0),
           (int)HIToolbarItemChangeAttributesInWindow(item, NULL, kHIToolbarItemDisabled, 0, 0));
    HIToolbarItemRef chosen = (HIToolbarItemRef)1;
    printf("selected in window %d", (int)HIToolbarGetSelectedItemInWindow(bar, window, &chosen));
    printf(" is it %d nothing %d", chosen == item, chosen == NULL);
    HIToolbarItemChangeAttributesInWindow(end, window, kHIToolbarItemSelected, 0, 0);
    chosen = (HIToolbarItemRef)1;
    HIToolbarGetSelectedItemInWindow(bar, window, &chosen);
    printf(" the last %d", chosen == end);
    chosen = (HIToolbarItemRef)1;
    printf(" no window %d", (int)HIToolbarGetSelectedItemInWindow(bar, NULL, &chosen));
    printf(" is it %d nothing %d\n", chosen == item, chosen == NULL);

    IconRef icon = (IconRef)1, note = NULL;
    printf("icon %d", (int)HIToolbarItemCopyIconRef(item, &icon));
    printf(" none %d", icon == NULL);
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertNoteIcon, &note);
    printf(" set %d", (int)HIToolbarItemSetIconRef(item, note));
    HIToolbarItemCopyIconRef(item, &icon);
    printf(" same %d", icon == note);
    CGImageRef image = (CGImageRef)1;
    printf(" image %d", (int)HIToolbarItemCopyImage(item, &image));
    printf(" none %d %dx%d\n", image == NULL, image && image != (CGImageRef)1 ? (int)CGImageGetWidth(image) : 0, image && image != (CGImageRef)1 ? (int)CGImageGetHeight(image) : 0);
    CGImageRef mine = picture(32, 32);
    printf("set image %d", (int)HIToolbarItemSetImage(item, mine));
    image = NULL;
    HIToolbarItemCopyImage(item, &image);
    printf(" same %d %dx%d", image == mine, image ? (int)CGImageGetWidth(image) : 0, image ? (int)CGImageGetHeight(image) : 0);
    icon = (IconRef)1;
    printf(" icon now %d", (int)HIToolbarItemCopyIconRef(item, &icon));
    printf(" none %d same %d", icon == NULL, icon == note);
    printf(" remove %d", (int)HIToolbarItemSetImage(item, NULL));
    image = (CGImageRef)1;
    HIToolbarItemCopyImage(item, &image);
    printf(" gone %d\n", image == NULL);
    icon = (IconRef)1;
    printf("no icon %d", (int)HIToolbarItemSetIconRef(item, NULL));
    printf(" copy %d", (int)HIToolbarItemCopyIconRef(item, &icon));
    printf(" none %d", icon == NULL);
    HIToolbarItemSetIconRef(item, note);
    printf(" set %d no icon again %d", (int)HIToolbarItemSetIconRef(item, note), (int)HIToolbarItemSetIconRef(item, NULL));
    icon = (IconRef)1;
    HIToolbarItemCopyIconRef(item, &icon);
    image = (CGImageRef)1;
    HIToolbarItemCopyImage(item, &image);
    printf(" none %d same %d no image %d\n", icon == NULL, icon == note, image == NULL);
    image = (CGImageRef)1;
    printf("fresh item's image %d", (int)HIToolbarItemCopyImage(loose, &image));
    printf(" none %d\n", image == NULL);
    printf("no item %d %d %d %d\n", (int)HIToolbarItemSetImage(NULL, mine), (int)HIToolbarItemCopyImage(NULL, &image), (int)HIToolbarItemSetIconRef(NULL, note),
           (int)HIToolbarItemCopyIconRef(NULL, &icon));

    MenuRef menu = NULL, got = (MenuRef)1;
    CreateNewMenu(7, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("Item"), 0, 'item', NULL);
    printf("menu %d", (int)HIToolbarItemCopyMenu(item, &got));
    printf(" none %d count %d", got == NULL, (int)GetMenuRetainCount(menu));
    printf(" set %d count %d", (int)HIToolbarItemSetMenu(item, menu), (int)GetMenuRetainCount(menu));
    HIToolbarItemCopyMenu(item, &got);
    printf(" same %d count %d", got == menu, (int)GetMenuRetainCount(menu));
    printf(" remove %d count %d", (int)HIToolbarItemSetMenu(item, NULL), (int)GetMenuRetainCount(menu));
    printf(" no item %d %d\n", (int)HIToolbarItemSetMenu(NULL, menu), (int)HIToolbarItemCopyMenu(NULL, &got));
    printf("config data %d none %d\n", (int)HIToolbarItemConfigDataChanged(item), (int)HIToolbarItemConfigDataChanged(NULL));

    HIViewRef view = NULL, back = NULL;
    HIRect frame = {{0, 0}, {200, 40}};
    HIObjectCreate(kHIUserPaneClassID, NULL, (HIObjectRef *)&view);
    HIViewSetFrame(view, &frame);
    printf("toolbar view %d", (int)HIWindowSetToolbarView(other, view));
    HIViewFindByID(HIViewGetRoot(other), kHIViewWindowContentID, &back);
    printf(" in the window %d", GetControlOwner(view) == other);
    printf(" shown %d", IsWindowToolbarVisible(other));
    HIToolbarRef theirs = (HIToolbarRef)1;
    GetWindowToolbar(other, &theirs);
    printf(" toolbar none %d", theirs == NULL);
    printf(" remove %d", (int)HIWindowSetToolbarView(other, NULL));
    printf(" no window %d\n", (int)HIWindowSetToolbarView(NULL, view));
    printf("on a window with a toolbar %d\n", (int)HIWindowSetToolbarView(window, NULL));
    return 0;
}
