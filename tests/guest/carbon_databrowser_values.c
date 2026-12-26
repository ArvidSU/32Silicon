// sdk: 10.6
// What an item data callback of a data browser sets and reads back: checks, dates, icons, menus, states.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static ControlRef browser;
static IconRef icon;
static MenuRef menu;
static int told[300];

static void report(const char *name, int slot, OSStatus fresh, long before, OSStatus set, OSStatus get, long after)
{
    if (told[slot]++) return;
    printf("%s: fresh %d", name, (int)fresh);
    if (!fresh) printf(" %ld", before);
    printf(" set %d get %d", (int)set, (int)get);
    if (!get) printf(" %ld", after);
    printf("\n");
}

static void all(const char *kind, DataBrowserItemDataRef data, int base)
{
    char name[64];
    Boolean flag = 7, flag2 = 7;
    ThemeButtonValue button = 77, button2 = 77;
    SInt32 date = 77, date2 = 77;
    LongDateTime wide = 77, wide2 = 77, later = 0x123456789LL;
    ThemeDrawState state = 77, state2 = 77;
    IconRef ref = (IconRef)1, ref2 = (IconRef)1;
    IconTransformType how = 77, how2 = 77;
    MenuRef m = (MenuRef)1, m2 = (MenuRef)1;
    OSStatus a, b, c;
    snprintf(name, sizeof(name), "%s boolean", kind);
    a = GetDataBrowserItemDataBooleanValue(data, &flag);
    b = SetDataBrowserItemDataBooleanValue(data, true);
    c = GetDataBrowserItemDataBooleanValue(data, &flag2);
    report(name, base, a, flag, b, c, flag2);
    snprintf(name, sizeof(name), "%s button", kind);
    a = GetDataBrowserItemDataButtonValue(data, &button);
    b = SetDataBrowserItemDataButtonValue(data, kThemeButtonMixed);
    c = GetDataBrowserItemDataButtonValue(data, &button2);
    report(name, base + 1, a, button, b, c, button2);
    snprintf(name, sizeof(name), "%s date", kind);
    a = GetDataBrowserItemDataDateTime(data, &date);
    b = SetDataBrowserItemDataDateTime(data, 0x12345678);
    c = GetDataBrowserItemDataDateTime(data, &date2);
    report(name, base + 2, a, date, b, c, date2);
    snprintf(name, sizeof(name), "%s long date", kind);
    a = GetDataBrowserItemDataLongDateTime(data, &wide);
    b = SetDataBrowserItemDataLongDateTime(data, &later);
    c = GetDataBrowserItemDataLongDateTime(data, &wide2);
    report(name, base + 3, a, (long)wide, b, c, (long)(wide2 >> 4));
    snprintf(name, sizeof(name), "%s state", kind);
    a = GetDataBrowserItemDataDrawState(data, &state);
    b = SetDataBrowserItemDataDrawState(data, kThemeStatePressed);
    c = GetDataBrowserItemDataDrawState(data, &state2);
    report(name, base + 4, a, state, b, c, state2);
    if (!told[base + 11]++) {
        printf("%s states:", kind);
        for (ThemeDrawState k = 0; k < 9; ++k) printf(" %d", (int)SetDataBrowserItemDataDrawState(data, k));
        printf("\n");
    }
    SetDataBrowserItemDataDrawState(data, kThemeStateActive);
    snprintf(name, sizeof(name), "%s icon", kind);
    a = GetDataBrowserItemDataIcon(data, &ref);
    b = SetDataBrowserItemDataIcon(data, icon);
    c = GetDataBrowserItemDataIcon(data, &ref2);
    report(name, base + 5, a, ref != NULL, b, c, ref2 == icon);
    snprintf(name, sizeof(name), "%s transform", kind);
    a = GetDataBrowserItemDataIconTransform(data, &how);
    b = SetDataBrowserItemDataIconTransform(data, kTransformSelected);
    c = GetDataBrowserItemDataIconTransform(data, &how2);
    report(name, base + 6, a, how, b, c, how2);
    SetDataBrowserItemDataIconTransform(data, kTransformNone);
    snprintf(name, sizeof(name), "%s menu", kind);
    a = GetDataBrowserItemDataMenuRef(data, &m);
    b = SetDataBrowserItemDataMenuRef(data, menu);
    c = GetDataBrowserItemDataMenuRef(data, &m2);
    report(name, base + 7, a, m != NULL, b, c, m2 == menu);
    SInt32 value = 77, value2 = 77;
    snprintf(name, sizeof(name), "%s value", kind);
    a = GetDataBrowserItemDataValue(data, &value);
    b = SetDataBrowserItemDataValue(data, 2);
    c = GetDataBrowserItemDataValue(data, &value2);
    report(name, base + 8, a, value, b, c, value2);
    a = GetDataBrowserItemDataButtonValue(data, &button);
    if (!told[base + 9]++) printf("%s button after value 2: %d %d\n", kind, (int)a, a ? 0 : button);
    snprintf(name, sizeof(name), "%s least", kind);
    a = GetDataBrowserItemDataMinimum(data, &value);
    b = SetDataBrowserItemDataMinimum(data, 1);
    c = GetDataBrowserItemDataMinimum(data, &value2);
    report(name, base + 13, a, value, b, c, value2);
    snprintf(name, sizeof(name), "%s most", kind);
    a = GetDataBrowserItemDataMaximum(data, &value);
    b = SetDataBrowserItemDataMaximum(data, 9);
    c = GetDataBrowserItemDataMaximum(data, &value2);
    report(name, base + 14, a, value, b, c, value2);
    CFStringRef text = (CFStringRef)1;
    a = GetDataBrowserItemDataText(data, &text);
    if (!told[base + 10]++) printf("%s text: %d %d\n", kind, (int)a, text ? text == (CFStringRef)1 ? 1 : 2 : 0);
}

static OSStatus item_data(ControlRef b, DataBrowserItemID item, DataBrowserPropertyID property, DataBrowserItemDataRef data, Boolean set)
{
    (void)b;
    (void)item;
    if (set) return noErr;
    switch (property) {
    case 'text': all("text", data, 0); return SetDataBrowserItemDataText(data, CFSTR("a row"));
    case 'chck': all("checkbox", data, 20); return SetDataBrowserItemDataButtonValue(data, kThemeButtonOn);
    case 'date': all("date", data, 40); return SetDataBrowserItemDataDateTime(data, 0x70000000);
    case 'icon': all("icon", data, 60); return noErr;
    case 'both': all("icon and text", data, 80); return SetDataBrowserItemDataText(data, CFSTR("named"));
    case 'popm': all("popup", data, 100); return SetDataBrowserItemDataValue(data, 1);
    case 'bar ': all("progress", data, 120); return noErr;
    case kDataBrowserItemIsContainerProperty: all("container", data, 180); return SetDataBrowserItemDataBooleanValue(data, false);
    case kDataBrowserItemIsActiveProperty: all("active", data, 200); return SetDataBrowserItemDataBooleanValue(data, true);
    case 'rank': all("relevance", data, 140); return SetDataBrowserItemDataValue(data, 50);
    }
    return errDataBrowserPropertyNotSupported;
}

static void column(DataBrowserPropertyID property, DataBrowserPropertyType type)
{
    DataBrowserListViewColumnDesc d;
    memset(&d, 0, sizeof(d));
    d.propertyDesc.propertyID = property;
    d.propertyDesc.propertyType = type;
    d.propertyDesc.propertyFlags = kDataBrowserListViewDefaultColumnFlags;
    d.headerBtnDesc.version = kDataBrowserListViewLatestHeaderDesc;
    d.headerBtnDesc.minimumWidth = 60;
    d.headerBtnDesc.maximumWidth = 100;
    d.headerBtnDesc.titleString = CFSTR("Title");
    d.headerBtnDesc.initialOrder = kDataBrowserOrderIncreasing;
    printf("column %d\n", (int)AddDataBrowserListViewColumn(browser, &d, kDataBrowserListViewAppendColumn));
}

int main(void)
{
    WindowRef window;
    Rect r = {60, 20, 360, 720}, inside = {0, 0, 300, 700};
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericFolderIcon, &icon);
    CreateNewMenu(300, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("First"), 0, 0, NULL);
    AppendMenuItemTextWithCFString(menu, CFSTR("Second"), 0, 0, NULL);
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute | kWindowCompositingAttribute, &r, &window);
    CreateDataBrowserControl(window, &inside, kDataBrowserListView, &browser);
    DataBrowserCallbacks callbacks;
    callbacks.version = kDataBrowserLatestCallbacks;
    InitDataBrowserCallbacks(&callbacks);
    callbacks.u.v1.itemDataCallback = NewDataBrowserItemDataUPP(item_data);
    SetDataBrowserCallbacks(browser, &callbacks);
    column('text', kDataBrowserTextType);
    column('chck', kDataBrowserCheckboxType);
    column('date', kDataBrowserDateTimeType);
    column('icon', kDataBrowserIconType);
    column('both', kDataBrowserIconAndTextType);
    column('popm', kDataBrowserPopupMenuType);
    column('bar ', kDataBrowserProgressBarType);
    column('rank', kDataBrowserRelevanceRankType);
    column('cust', kDataBrowserCustomType);
    DataBrowserItemID items[] = {1, 2, 3};
    AddDataBrowserItems(browser, kDataBrowserNoItem, 3, items, kDataBrowserItemNoProperty);
    ShowWindow(window);
    EventRef event;
    for (double end = GetCurrentEventTime() + 0.6; GetCurrentEventTime() < end;)
        if (ReceiveNextEvent(0, NULL, 0.05, true, &event) == noErr) {
            SendEventToEventTarget(event, GetEventDispatcherTarget());
            ReleaseEvent(event);
        }

    Boolean flag = 7;
    printf("no data %d %d %d\n", (int)GetDataBrowserItemDataBooleanValue(NULL, &flag), (int)SetDataBrowserItemDataDateTime(NULL, 0),
           (int)SetDataBrowserItemDataMenuRef(NULL, menu));
    DataBrowserTableViewRowIndex row = 9;
    OSStatus e = GetDataBrowserTableViewItemRow(browser, 3, &row);
    printf("row of 3: %d %d", (int)e, (int)row);
    printf(" stranger %d", (int)GetDataBrowserTableViewItemRow(browser, 44, &row));
    printf(" move %d", (int)SetDataBrowserTableViewItemRow(browser, 3, 0));
    printf(" stranger %d past the end %d\n", (int)SetDataBrowserTableViewItemRow(browser, 44, 0), (int)SetDataBrowserTableViewItemRow(browser, 3, 50));
    DisposeWindow(window);
    return 0;
}
