// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static ControlRef browser;
static int told;

static OSStatus item_data(ControlRef b, DataBrowserItemID item, DataBrowserPropertyID property, DataBrowserItemDataRef data, Boolean set)
{
    if (property == 'numb') {
        SetDataBrowserItemDataValue(data, 100 - item);
        SetDataBrowserItemDataMinimum(data, 0);
        SetDataBrowserItemDataMaximum(data, 200);
        SInt32 value = -1, low = -1, high = -1;
        DataBrowserItemID same = 0;
        DataBrowserPropertyID which = 0;
        int errors[] = {GetDataBrowserItemDataValue(data, &value), GetDataBrowserItemDataMinimum(data, &low), GetDataBrowserItemDataMaximum(data, &high),
                        GetDataBrowserItemDataItemID(data, &same), GetDataBrowserItemDataProperty(data, &which)};
        if (!told++)
            printf("in the callback %d %d %d %d %d: %d..%d..%d item %d property %d\n", errors[0], errors[1], errors[2], errors[3], errors[4], (int)low,
                   (int)(value + item), (int)high, same == item, which == property);
        return noErr;
    }
    if (property == 'name') {
        char s[32];
        snprintf(s, sizeof(s), "row %u", (unsigned)item);
        CFStringRef text = CFStringCreateWithCString(NULL, s, kCFStringEncodingASCII);
        SetDataBrowserItemDataText(data, text);
        CFRelease(text);
        SetDataBrowserItemDataDrawState(data, kThemeStateActive);
        return noErr;
    }
    return errDataBrowserPropertyNotSupported;
}

static Boolean compare(ControlRef b, DataBrowserItemID one, DataBrowserItemID two, DataBrowserPropertyID property)
{
    return property == 'numb' ? one > two : one < two;
}

static void column(DataBrowserPropertyID property, CFStringRef title, DataBrowserPropertyType type)
{
    DataBrowserListViewColumnDesc d;
    memset(&d, 0, sizeof(d));
    d.propertyDesc.propertyID = property;
    d.propertyDesc.propertyType = type;
    d.propertyDesc.propertyFlags = kDataBrowserListViewDefaultColumnFlags;
    d.headerBtnDesc.version = kDataBrowserListViewLatestHeaderDesc;
    d.headerBtnDesc.minimumWidth = 20;
    d.headerBtnDesc.maximumWidth = 300;
    d.headerBtnDesc.titleString = title;
    d.headerBtnDesc.initialOrder = kDataBrowserOrderIncreasing;
    AddDataBrowserListViewColumn(browser, &d, kDataBrowserListViewAppendColumn);
}

static void order(const char *name)
{
    printf("%s:", name);
    for (DataBrowserTableViewRowIndex row = 0; row < 4; ++row) {
        DataBrowserItemID item = 0;
        GetDataBrowserTableViewItemID(browser, row, &item);
        printf(" %u", (unsigned)item);
    }
    printf("\n");
}

int main(void)
{
    WindowRef window;
    Rect r = {100, 100, 400, 500}, inside = {0, 0, 300, 400};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute | kWindowCompositingAttribute, &r, &window);
    CreateDataBrowserControl(window, &inside, kDataBrowserListView, &browser);
    DataBrowserCallbacks callbacks;
    callbacks.version = kDataBrowserLatestCallbacks;
    InitDataBrowserCallbacks(&callbacks);
    callbacks.u.v1.itemDataCallback = NewDataBrowserItemDataUPP(item_data);
    callbacks.u.v1.itemCompareCallback = NewDataBrowserItemCompareUPP(compare);
    SetDataBrowserCallbacks(browser, &callbacks);
    column('name', CFSTR("Name"), kDataBrowserTextType);
    column('numb', CFSTR("Number"), kDataBrowserProgressBarType);
    DataBrowserItemID items[] = {3, 1, 4, 2};
    AddDataBrowserItems(browser, kDataBrowserNoItem, 4, items, kDataBrowserItemNoProperty);
    ShowWindow(window);
    EventRef event;
    for (double end = GetCurrentEventTime() + 0.5; GetCurrentEventTime() < end;)
        if (ReceiveNextEvent(0, NULL, 0.05, true, &event) == noErr) {
            SendEventToEventTarget(event, GetEventDispatcherTarget());
            ReleaseEvent(event);
        }

    SetDataBrowserSortProperty(browser, 'name');
    printf("sort %d\n", (int)SortDataBrowserContainer(browser, kDataBrowserNoItem, true));
    order("by name");
    SetDataBrowserSortProperty(browser, 'numb');
    order("by number");
    SetDataBrowserSortOrder(browser, kDataBrowserOrderDecreasing);
    order("the other way");

    UInt16 height = 0, width = 0;
    printf("geometry %d", (int)SetDataBrowserTableViewGeometry(browser, true, true));
    printf(" row height %d", (int)SetDataBrowserTableViewItemRowHeight(browser, 2, 40));
    printf(" %d", (int)GetDataBrowserTableViewItemRowHeight(browser, 2, &height));
    printf(" %d other %d", height, (int)GetDataBrowserTableViewItemRowHeight(browser, 1, &height));
    printf(" %d\n", height);
    printf("column width %d", (int)SetDataBrowserTableViewColumnWidth(browser, 77));
    GetDataBrowserTableViewColumnWidth(browser, &width);
    printf(" %d", width);
    SetDataBrowserTableViewNamedColumnWidth(browser, 'name', 55);
    GetDataBrowserTableViewNamedColumnWidth(browser, 'name', &width);
    printf(" named %d\n", width);
    DataBrowserTableViewColumnIndex position = 9;
    printf("column position %d", (int)SetDataBrowserTableViewColumnPosition(browser, 'numb', 0));
    GetDataBrowserTableViewColumnPosition(browser, 'numb', &position);
    printf(" %d", (int)position);
    GetDataBrowserTableViewColumnPosition(browser, 'name', &position);
    printf(" %d of a stranger %d\n", (int)position, (int)SetDataBrowserTableViewColumnPosition(browser, 'zzzz', 0));

    Rect inset = {1, 2, 3, 4}, back = {9, 9, 9, 9};
    printf("inset %d", (int)GetDataBrowserScrollBarInset(browser, &back));
    printf(" %d,%d,%d,%d set %d", back.top, back.left, back.bottom, back.right, (int)SetDataBrowserScrollBarInset(browser, &inset));
    GetDataBrowserScrollBarInset(browser, &back);
    printf(" %d,%d,%d,%d\n", back.top, back.left, back.bottom, back.right);
    Boolean active = 9;
    printf("active %d", (int)SetDataBrowserActiveItems(browser, false));
    GetDataBrowserActiveItems(browser, &active);
    printf(" %d", active);
    SetDataBrowserActiveItems(browser, true);
    GetDataBrowserActiveItems(browser, &active);
    printf(" %d\n", active);
    OptionBits bits = 0;
    printf("attributes %d", (int)DataBrowserChangeAttributes(browser, kDataBrowserAttributeListViewAlternatingRowColors, 0));
    DataBrowserGetAttributes(browser, &bits);
    printf(" %x", (unsigned)bits);
    DataBrowserChangeAttributes(browser, 0, kDataBrowserAttributeListViewAlternatingRowColors);
    DataBrowserGetAttributes(browser, &bits);
    printf(" %x plain background %d\n", (unsigned)bits, (int)SetDataBrowserListViewUsePlainBackground(browser, true));
    DataBrowserListViewHeaderDesc header;
    memset(&header, 0, sizeof(header));
    header.version = kDataBrowserListViewLatestHeaderDesc;
    printf("header %d", (int)GetDataBrowserListViewHeaderDesc(browser, 'name', &header));
    header.titleString = CFSTR("Title");
    header.maximumWidth = 222;
    printf(" set %d", (int)SetDataBrowserListViewHeaderDesc(browser, 'name', &header));
    memset(&header, 0, sizeof(header));
    header.version = kDataBrowserListViewLatestHeaderDesc;
    GetDataBrowserListViewHeaderDesc(browser, 'name', &header);
    printf(" %d %d\n", header.titleString && CFEqual(header.titleString, CFSTR("Title")), header.maximumWidth);

    DataBrowserItemID first = 0, last = 0;
    items[0] = 3;
    SetDataBrowserSortProperty(browser, 'name');
    SetDataBrowserSortOrder(browser, kDataBrowserOrderIncreasing);
    SetDataBrowserSelectedItems(browser, 1, items, kDataBrowserItemsAssign);
    static const struct {
        const char *name;
        DataBrowserSelectionAnchorDirection direction;
        Boolean extend;
    } moves[] = {{"up", kDataBrowserSelectionAnchorUp, false}, {"down", kDataBrowserSelectionAnchorDown, false}, {"extend", kDataBrowserSelectionAnchorDown, true},
                 {"past the end", kDataBrowserSelectionAnchorDown, false}};
    for (int k = 0; k < 4; ++k) {
        int err = MoveDataBrowserSelectionAnchor(browser, moves[k].direction, moves[k].extend);
        GetDataBrowserSelectionAnchor(browser, &first, &last);
        printf("%s %d %u..%u;", moves[k].name, err, (unsigned)first, (unsigned)last);
    }
    printf("\n");
    return 0;
}
