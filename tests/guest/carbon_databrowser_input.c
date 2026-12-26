// sdk: 10.6
// Selecting rows of a data browser with the mouse and the keyboard, and sorting with a click on a
// column's title: which clicks select with each highlight style (HIDataBrowser.h,
// kDataBrowserTableViewMinimalHilite and kDataBrowserTableViewFillHilite), shift and command
// (kDataBrowserCmdTogglesSelection), arrow keys, type selection (kDataBrowserListViewTypeSelectColumn)
// and the notifications each one sends.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include "carbon_ui_input.h"

static WindowRef window;
static ControlRef browser;
static char notes[512];

static const char *names[] = {"?", "pear", "apple", "fig", "grape"};

static OSStatus item_data(ControlRef b, DataBrowserItemID item, DataBrowserPropertyID property, DataBrowserItemDataRef data,
                          Boolean set)
{
    (void)b;
    if (set || item > 4) return errDataBrowserPropertyNotSupported;
    if (property == 'NAME') {
        CFStringRef s = CFStringCreateWithCString(NULL, names[item], kCFStringEncodingUTF8);
        OSStatus e = SetDataBrowserItemDataText(data, s);
        CFRelease(s);
        return e;
    }
    if (property == 'SIZE') return SetDataBrowserItemDataText(data, CFSTR("12 K"));
    return errDataBrowserPropertyNotSupported;
}

static Boolean less(ControlRef b, DataBrowserItemID one, DataBrowserItemID two, DataBrowserPropertyID sort)
{
    (void)b;
    return sort == 'SIZE' ? one < two : strcmp(names[one], names[two]) < 0;
}

static void notify(ControlRef b, DataBrowserItemID item, DataBrowserItemNotification message)
{
    (void)b;
    const char *what = message == kDataBrowserItemSelected          ? "selected"
                       : message == kDataBrowserItemDeselected      ? "deselected"
                       : message == kDataBrowserSelectionSetChanged ? "changed"
                       : message == kDataBrowserContainerSorted     ? "sorted"
                       : message == kDataBrowserUserStateChanged    ? "user state"
                                                                    : NULL;
    if (!what) return;
    char piece[40];
    snprintf(piece, sizeof(piece), " %s %lu", what, (unsigned long)item);
    strncat(notes, piece, sizeof(notes) - strlen(notes) - 1);
}

static void dispatch(EventTimeout wait)
{
    EventRef e;
    while (ReceiveNextEvent(0, NULL, wait, true, &e) == noErr) {
        SendEventToEventTarget(e, GetEventDispatcherTarget());
        ReleaseEvent(e);
    }
}

static void show(const char *label)
{
    printf("  %s:%s; now", label, notes[0] ? notes : " nothing");
    for (DataBrowserItemID k = 1; k < 5; ++k)
        if (IsDataBrowserItemSelected(browser, k)) printf(" %lu", (unsigned long)k);
    printf("\n");
    notes[0] = 0;
}

static void click(const char *label, int x, int y, UInt32 modifiers)
{
    x += 100;
    y += 100;
    ui_modifiers = modifiers;
    void (*post)(UInt32, float, float) = ui_real() ? ui_post_real : ui_post_queue;
    post(kEventMouseMoved, x, y);
    if (ui_real()) usleep(50000);
    post(kEventMouseDown, x, y);
    if (ui_real()) usleep(50000);
    post(kEventMouseUp, x, y);
    dispatch(ui_real() ? 0.2 : 0);
    if (ui_real()) usleep(600000);
    show(label);
}

static void key(const char *label, UniChar ch, UInt32 code, UInt32 modifiers)
{
    if (ui_real()) {
        for (int down = 1; down >= 0; --down) {
            CGEventRef e = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)code, down);
            CGEventSetFlags(e, modifiers & shiftKey ? kCGEventFlagMaskShift : 0);
            CGEventPost(kCGHIDEventTap, e);
            CFRelease(e);
        }
        dispatch(0.2);
    } else {
        EventRef e = NULL;
        char mac = (char)ch;
        CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
        SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &mac);
        SetEventParameter(e, kEventParamKeyUnicodes, typeUnicodeText, sizeof(ch), &ch);
        SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
        SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
        PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
        ReleaseEvent(e);
        dispatch(0);
    }
    show(label);
}

static void add_column(DataBrowserPropertyID id, CFStringRef title, DataBrowserPropertyFlags flags)
{
    DataBrowserListViewColumnDesc d;
    memset(&d, 0, sizeof(d));
    d.propertyDesc.propertyID = id;
    d.propertyDesc.propertyType = kDataBrowserTextType;
    d.propertyDesc.propertyFlags = kDataBrowserListViewDefaultColumnFlags | flags;
    d.headerBtnDesc.version = kDataBrowserListViewLatestHeaderDesc;
    d.headerBtnDesc.minimumWidth = 100;
    d.headerBtnDesc.maximumWidth = 100;
    d.headerBtnDesc.titleString = title;
    AddDataBrowserListViewColumn(browser, &d, kDataBrowserListViewAppendColumn);
}

static void run(DataBrowserTableViewHiliteStyle style)
{
    enum { ROW = 19, FIRST = 39 };
    SetDataBrowserTableViewHiliteStyle(browser, style);
    SetDataBrowserSelectedItems(browser, 0, NULL, kDataBrowserItemsRemove);
    dispatch(0.05);
    notes[0] = 0;
    printf("%s highlight\n", style == kDataBrowserTableViewFillHilite ? "fill" : "minimal");
    click("the name fig", 30, FIRST + ROW, 0);
    click("beside the name", 100, FIRST + 2 * ROW, 0);
    click("the size", 120, FIRST, 0);
    click("the name fig", 30, FIRST + ROW, 0);
    click("fig again", 30, FIRST + ROW, 0);
    click("grape with shift", 30, FIRST + 2 * ROW, shiftKey);
    click("fig with command", 30, FIRST + ROW, cmdKey);
    click("below the rows", 60, 160, 0);
    key("down", 0x1F, 125, 0);
    key("down", 0x1F, 125, 0);
    key("up", 0x1E, 126, 0);
    key("up at the top", 0x1E, 126, 0);
    key("down with shift", 0x1F, 125, shiftKey);
    if (style == kDataBrowserTableViewMinimalHilite) key("p", 'p', 35, 0);
}

int main(void)
{
    Rect wr = {100, 100, 400, 500}, br = {10, 10, 210, 310};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, &wr, &window);
    CreateDataBrowserControl(window, &br, kDataBrowserListView, &browser);
    add_column('NAME', CFSTR("Name"), kDataBrowserTableViewSelectionColumn | kDataBrowserListViewTypeSelectColumn);
    add_column('SIZE', CFSTR("Size"), 0);
    DataBrowserCallbacks cb = {.version = kDataBrowserLatestCallbacks};
    InitDataBrowserCallbacks(&cb);
    cb.u.v1.itemDataCallback = NewDataBrowserItemDataUPP(item_data);
    cb.u.v1.itemCompareCallback = NewDataBrowserItemCompareUPP(less);
    cb.u.v1.itemNotificationCallback = NewDataBrowserItemNotificationUPP(notify);
    SetDataBrowserCallbacks(browser, &cb);
    SetDataBrowserSortProperty(browser, 'NAME');
    DataBrowserItemID items[] = {1, 2, 3, 4};
    AddDataBrowserItems(browser, kDataBrowserNoItem, 4, items, kDataBrowserItemNoProperty);
    ShowWindow(window);
    SelectWindow(window);
    ui_ready();
    SetKeyboardFocus(window, browser, kControlFocusNextPart);
    run(kDataBrowserTableViewMinimalHilite);
    run(kDataBrowserTableViewFillHilite);
    printf("titles\n");
    const int titles[] = {150, 150, 60};
    for (int k = 0; k < 3; ++k) {
        click(k < 2 ? "size" : "name", titles[k], 21, 0);
        DataBrowserPropertyID sort = 0;
        DataBrowserSortOrder order = 0;
        GetDataBrowserSortProperty(browser, &sort);
        GetDataBrowserSortOrder(browser, &order);
        printf("    by %s, order %d, rows", sort == 'NAME' ? "name" : sort == 'SIZE' ? "size" : "?", order);
        DataBrowserItemID item;
        for (DataBrowserTableViewRowIndex r = 0; r < 4 && GetDataBrowserTableViewItemID(browser, r, &item) == noErr; ++r)
            printf(" %lu", (unsigned long)item);
        printf("\n");
    }
    return 0;
}
