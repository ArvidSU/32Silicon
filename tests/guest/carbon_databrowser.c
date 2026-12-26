// sdk: 10.6
// The data browser headless: creation and defaults, columns, callbacks, the request and
// notification sequences for adding, selecting, sorting, opening and closing containers, removing,
// updating and setting the target, part bounds and scrolling, auto-sizing, pixels, and, for
// Phase 4, in-place editing, user state, custom callbacks, accessibility and column view
// (docs/specs/carbon-text-browser.md, Phases 3 and 4). Expected results come from documentation:
// - HIDataBrowser.h (10.6): kControlKindDataBrowser 'datb'; the view styles; item IDs ("0 is
//   reserved"); the property defaults; the notification and property values; the selection set
//   operations; DataBrowserSetMetric/GetMetric ("if the incoming metric isn't known, this function
//   will return paramErr"); kDataBrowserListViewLatestHeaderDesc; GetDataBrowserListViewHeaderDesc
//   ("you do actually need to release these objects").
// - Data Browser Reference: AddDataBrowserItems (errDataBrowserItemNotAdded when the container is
//   not a container); the selection flag defaults ("on by default", "off by default"); the default
//   target kDataBrowserNoItem; header height "currently 17 pixels"; SetDataBrowserSortProperty
//   ("the list is sorted and redrawn"); GetDataBrowserItemPartBounds ("If the item is not visible
//   (scrolled off the screen), returns the result ItemNotFound"); AutoSizeDataBrowserListViewColumns
//   (extra space to the first column up to its maximum; "resizes only if the horizontal scroll bar
//   is turned off"); kDataBrowserContainerClosing/Closed; kDataBrowserRevealOnly ("show the item in
//   a selected state"), kDataBrowserRevealWithoutSelecting; GetDataBrowserItemDataRGBColor "does
//   nothing"; GetDataBrowserEditText "does not work"; GetDataBrowserItemDataText ("must release");
//   SetDataBrowserColumnViewDisplayType "effectively not functional"; GetDataBrowserUserState
//   (QA1270: a CFDictionary the caller releases); the compare callback ("returns true if ... itemOne
//   is less than ... itemTwo").
// - Data Browser Programming Guide, "How a Data Browser Gets Populated With Data": the active
//   request followed by the data request for each column, kDataBrowserItemAdded first in
//   hierarchical lists, the container request; "Setting a Target": the container request, the
//   container-opened message, the sortable request, container-sorting then container-sorted, then
//   target-changed; Table 1-2: kDataBrowserUserToggledContainer "does not get sent if the container
//   is programmatically opened or closed".
// - TN2009: the stable sort ("preserves the ordering of elements that are equal across sorts");
//   GetDataBrowserItems in-order traversal; "adding an item to a container item will have the side
//   effect of opening that container item"; part bounds "relative to the window's top left corner";
//   in-place editing (the IsEditable query, kDataBrowserEditStarted, the set request when the
//   session finishes, kDataBrowserEditStopped).
// - Mac OS X 10.7.5 for what the documentation leaves open: the default sizes and metrics, the
//   order of requests and notifications (data is asked for when a row is drawn, not when it is
//   added), the errors, and the part rectangles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { LOG_OFF, LOG_NOTES, LOG_ALL };
static int logmode;
static char logbuf[4096];
static char itemdata_note[256], editable_note[64];
static ControlRef browser;

static void logw(const char *fmt, ...)
{
    char piece[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(piece, sizeof(piece), fmt, ap);
    va_end(ap);
    if (logbuf[0]) strncat(logbuf, " ", sizeof(logbuf) - strlen(logbuf) - 1);
    strncat(logbuf, piece, sizeof(logbuf) - strlen(logbuf) - 1);
}

static const char *take_log(void)
{
    static char out[4096];
    strcpy(out, logbuf[0] ? logbuf : "(none)");
    logbuf[0] = 0;
    return out;
}

static const char *prop(DataBrowserPropertyID p)
{
    static char text[4][16];
    static int next;
    char *t = text[next++ & 3];
    if (p >= 1024)
        snprintf(t, 16, "%c%c%c%c", (char)(p >> 24), (char)(p >> 16), (char)(p >> 8), (char)p);
    else
        snprintf(t, 16, "%lu", (unsigned long)p);
    return t;
}

static const char *name_of(DataBrowserItemID item)
{
    switch (item) {
    case 1: return "pear";
    case 2: return "apple";
    case 3: return "fig";
    case 4: return "fig";
    case 5: return "zebra";
    case 31: return "beta";
    case 32: return "alpha";
    }
    return "?";
}

static OSStatus item_data(ControlRef b, DataBrowserItemID item, DataBrowserPropertyID property,
                          DataBrowserItemDataRef data, Boolean setValue)
{
    (void)b;
    if (setValue) {
        CFStringRef s = NULL;
        char text[64] = "?";
        if (GetDataBrowserItemDataText(data, &s) == noErr && s) {
            CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
            CFRelease(s);
        }
        if (logmode != LOG_OFF) logw("s%lu:%s=%s", (unsigned long)item, prop(property), text);
        return noErr;
    }
    if (logmode == LOG_ALL) logw("g%lu:%s", (unsigned long)item, prop(property));
    switch (property) {
    case kDataBrowserItemIsActiveProperty:
        return SetDataBrowserItemDataBooleanValue(data, true);
    case kDataBrowserItemIsContainerProperty:
        return SetDataBrowserItemDataBooleanValue(data, item == 3);
    case kDataBrowserItemIsEditableProperty:
        if (!editable_note[0]) {
            DataBrowserPropertyID p = 0;
            OSStatus pe = GetDataBrowserItemDataProperty(data, &p);
            snprintf(editable_note, sizeof(editable_note), "editable property %d %s", (int)pe, prop(p));
        }
        return SetDataBrowserItemDataBooleanValue(data, item == 1);
    case kDataBrowserItemParentContainerProperty:
        return SetDataBrowserItemDataItemID(data, item == 31 || item == 32 ? 3 : kDataBrowserNoItem);
    case 'NAME': {
        if (!itemdata_note[0]) {
            DataBrowserPropertyID p = 0;
            OSStatus pe = GetDataBrowserItemDataProperty(data, &p);
            RGBColor c = {1, 2, 3};
            OSStatus se = SetDataBrowserItemDataRGBColor(data, &c);
            RGBColor back = {7, 8, 9};
            OSStatus ge = GetDataBrowserItemDataRGBColor(data, &back);
            snprintf(itemdata_note, sizeof(itemdata_note), "itemdata property %d %s rgb %d %d unchanged %d", (int)pe,
                     prop(p), (int)se, (int)ge, back.red == 7 && back.green == 8 && back.blue == 9);
        }
        CFStringRef s = CFStringCreateWithCString(NULL, name_of(item), kCFStringEncodingUTF8);
        OSStatus e = SetDataBrowserItemDataText(data, s);
        CFRelease(s);
        return e;
    }
    case 'CHEK':
        return SetDataBrowserItemDataButtonValue(data, (item & 1) ? kThemeButtonOn : kThemeButtonOff);
    }
    return errDataBrowserPropertyNotSupported;
}

static Boolean compare(ControlRef b, DataBrowserItemID one, DataBrowserItemID two, DataBrowserPropertyID sortProperty)
{
    (void)b;
    (void)sortProperty;
    return strcmp(name_of(one), name_of(two)) < 0;
}

static void notify(ControlRef b, DataBrowserItemID item, DataBrowserItemNotification message)
{
    if (logmode != LOG_OFF) logw("n%lu:%lu", (unsigned long)item, (unsigned long)message);
    if (message == kDataBrowserContainerOpened) {
        if (item == 3) {
            DataBrowserItemID kids[2] = {31, 32};
            AddDataBrowserItems(b, 3, 2, kids, kDataBrowserItemNoProperty);
        }
    }
}

static void each(DataBrowserItemID item, DataBrowserItemState state, void *ud)
{
    (void)state;
    (void)ud;
    logw("%lu", (unsigned long)item);
}

static void rows(const char *label)
{
    printf("%s", label);
    for (DataBrowserTableViewRowIndex r = 0; r < 16; r++) {
        DataBrowserItemID item = 0;
        if (GetDataBrowserTableViewItemID(browser, r, &item) != noErr) break;
        printf(" %lu", (unsigned long)item);
    }
    printf("\n");
}

static void bounds(const char *label, DataBrowserItemID item, DataBrowserPropertyID property,
                   DataBrowserPropertyPart part)
{
    Rect r = {-1, -1, -1, -1};
    OSStatus e = GetDataBrowserItemPartBounds(browser, item, property, part, &r);
    if (e == noErr)
        printf(" %s %d %d %d %d %d", label, (int)e, r.top, r.left, r.bottom, r.right);
    else
        printf(" %s %d", label, (int)e);
}

static DataBrowserListViewColumnDesc column(DataBrowserPropertyID id, DataBrowserPropertyType type, CFStringRef title,
                                            UInt16 minimum, UInt16 maximum)
{
    DataBrowserListViewColumnDesc d;
    memset(&d, 0, sizeof(d));
    d.propertyDesc.propertyID = id;
    d.propertyDesc.propertyType = type;
    d.propertyDesc.propertyFlags = kDataBrowserListViewDefaultColumnFlags;
    d.headerBtnDesc.version = kDataBrowserListViewLatestHeaderDesc;
    d.headerBtnDesc.minimumWidth = minimum;
    d.headerBtnDesc.maximumWidth = maximum;
    d.headerBtnDesc.titleString = title;
    d.headerBtnDesc.initialOrder = kDataBrowserOrderIncreasing;
    return d;
}

static int coloured(ControlRef b, int x)
{
    CGImageRef image = NULL;
    HIViewCreateOffscreenImage(b, 0, NULL, &image);
    if (!image) return -1;
    int h = (int)CGImageGetHeight(image), n = 0;
    unsigned char *p = calloc((size_t)h, 4);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(p, 1, (size_t)h, 8, 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextDrawImage(c, CGRectMake(-x, 0, CGImageGetWidth(image), h), image);
    for (int k = 0; k < h; k++) n += p[4 * k] != 255 || p[4 * k + 1] != 255 || p[4 * k + 2] != 255;
    CGContextRelease(c);
    CGColorSpaceRelease(rgb);
    CGImageRelease(image);
    free(p);
    return n;
}

static void settle(void)
{
    EventRef e = NULL;
    while (ReceiveNextEvent(0, NULL, 0.05, true, &e) == noErr) {
        SendEventToEventTarget(e, GetEventDispatcherTarget());
        ReleaseEvent(e);
    }
}

int main(void)
{
    WindowRef w = NULL;
    Rect wr = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowStandardHandlerAttribute, &wr, &w);
    Rect br = {10, 10, 210, 310};
    ControlRef b = NULL;
    OSStatus e = CreateDataBrowserControl(w, &br, kDataBrowserListView, &b);
    printf("create %d %d", (int)e, b != NULL);
    if (!b) {
        printf("\n");
        return 0;
    }
    browser = b;
    ShowWindow(w);
    ControlKind kind = {0, 0};
    GetControlKind(b, &kind);
    DataBrowserViewStyle style = 0;
    GetDataBrowserViewStyle(b, &style);
    printf(" kind %s %s style %s\n", prop(kind.signature), prop(kind.kind), prop(style));
    ControlRef bad = NULL;
    printf("create unknown style %d\n", (int)CreateDataBrowserControl(w, &br, 'zzzz', &bad));
    if (bad) DisposeControl(bad);

    {
        DataBrowserSelectionFlags flags = 0;
        DataBrowserItemID target = 99;
        DataBrowserPropertyID sortp = 99;
        DataBrowserSortOrder order = 0;
        UInt16 row = 0, width = 0, header = 0;
        DataBrowserTableViewHiliteStyle hilite = 9;
        Boolean hs = 0, vs = 0, active = 0, plain = 0, vw = 9, vh = 9, usingDefault = 0;
        OptionBits attributes = 99;
        CGFloat metric = 0;
        GetDataBrowserSelectionFlags(b, &flags);
        GetDataBrowserTarget(b, &target);
        GetDataBrowserSortProperty(b, &sortp);
        GetDataBrowserSortOrder(b, &order);
        GetDataBrowserTableViewRowHeight(b, &row);
        GetDataBrowserTableViewColumnWidth(b, &width);
        GetDataBrowserListViewHeaderBtnHeight(b, &header);
        GetDataBrowserTableViewHiliteStyle(b, &hilite);
        GetDataBrowserHasScrollBars(b, &hs, &vs);
        GetDataBrowserActiveItems(b, &active);
        GetDataBrowserListViewUsePlainBackground(b, &plain);
        GetDataBrowserTableViewGeometry(b, &vw, &vh);
        DataBrowserGetAttributes(b, &attributes);
        e = DataBrowserGetMetric(b, kDataBrowserMetricCellContentInset, &usingDefault, &metric);
        printf("defaults flags %lx target %lu sort %lu %u row %u width %u header %u hilite %lu scroll %d %d active %d "
               "plain %d geometry %d %d attributes %lu metric %d %d %d\n",
               (unsigned long)flags, (unsigned long)target, (unsigned long)sortp, order, row, width, header,
               (unsigned long)hilite, hs, vs, active, plain, vw, vh, (unsigned long)attributes, (int)e, usingDefault,
               (int)metric);
        printf("metric errors %d %d\n", (int)DataBrowserSetMetric(b, 99, false, 3),
               (int)DataBrowserGetMetric(b, 99, NULL, &metric));
        DataBrowserSetMetric(b, kDataBrowserMetricCellContentInset, false, 6);
        DataBrowserGetMetric(b, kDataBrowserMetricCellContentInset, &usingDefault, &metric);
        printf("metric set %d %d", usingDefault, (int)metric);
        DataBrowserSetMetric(b, kDataBrowserMetricCellContentInset, true, 0);
        DataBrowserGetMetric(b, kDataBrowserMetricCellContentInset, &usingDefault, &metric);
        printf(" reset %d %d\n", usingDefault, (int)metric);
    }

    {
        DataBrowserListViewColumnDesc d = column('NAME', kDataBrowserTextType, CFSTR("Name"), 50, 400);
        d.headerBtnDesc.version = 1;
        OSStatus c1 = AddDataBrowserListViewColumn(b, &d, kDataBrowserListViewAppendColumn);
        d = column(5, kDataBrowserTextType, CFSTR("Low"), 50, 400);
        OSStatus c2 = AddDataBrowserListViewColumn(b, &d, kDataBrowserListViewAppendColumn);
        printf("column version 1 %d property 5 %d\n", (int)c1, (int)c2);
        RemoveDataBrowserTableViewColumn(b, 5);
        d = column('NAME', kDataBrowserTextType, CFSTR("Name"), 50, 400);
        OSStatus a1 = AddDataBrowserListViewColumn(b, &d, kDataBrowserListViewAppendColumn);
        d = column('CHEK', kDataBrowserCheckboxType, CFSTR("Done"), 20, 150);
        OSStatus a2 = AddDataBrowserListViewColumn(b, &d, kDataBrowserListViewAppendColumn);
        UInt32 count = 0;
        GetDataBrowserTableViewColumnCount(b, &count);
        DataBrowserTableViewColumnID id1 = 0;
        GetDataBrowserTableViewColumnProperty(b, 1, &id1);
        DataBrowserTableViewColumnIndex pos = 99;
        GetDataBrowserTableViewColumnPosition(b, 'NAME', &pos);
        UInt16 width = 0;
        GetDataBrowserTableViewNamedColumnWidth(b, 'NAME', &width);
        printf("columns %d %d count %lu index1 %s position %lu width %u\n", (int)a1, (int)a2, (unsigned long)count,
               prop(id1), (unsigned long)pos, width);
        UInt16 widths[5] = {0};
        static const UInt16 limits[5][2] = {{0, 0}, {60, 60}, {100, 50}, {0, 1000}, {50, 101}};
        for (int i = 0; i < 5; i++) {
            d = column('MORE', kDataBrowserTextType, CFSTR("More"), limits[i][0], limits[i][1]);
            AddDataBrowserListViewColumn(b, &d, 0);
            GetDataBrowserTableViewNamedColumnWidth(b, 'MORE', &widths[i]);
            RemoveDataBrowserTableViewColumn(b, 'MORE');
        }
        printf("widths between the limits %u %u %u %u %u\n", widths[0], widths[1], widths[2], widths[3], widths[4]);
        printf("missing: set width %d", (int)SetDataBrowserTableViewNamedColumnWidth(b, 'GONE', 80));
        printf(" get width %d remove %d\n", (int)GetDataBrowserTableViewNamedColumnWidth(b, 'GONE', &width),
               (int)RemoveDataBrowserTableViewColumn(b, 'GONE'));
        SetDataBrowserTableViewNamedColumnWidth(b, 'NAME', 1000);
        GetDataBrowserTableViewNamedColumnWidth(b, 'NAME', &width);
        printf("width over the maximum %u\n", width);
        e = SetDataBrowserTableViewNamedColumnWidth(b, 'NAME', 120);
        GetDataBrowserTableViewNamedColumnWidth(b, 'NAME', &width);
        printf("named width %d %u\n", (int)e, width);
        DataBrowserListViewHeaderDesc hd;
        memset(&hd, 0, sizeof(hd));
        hd.version = kDataBrowserListViewLatestHeaderDesc;
        e = GetDataBrowserListViewHeaderDesc(b, 'NAME', &hd);
        char title[64] = "(null)";
        if (hd.titleString) {
            CFStringGetCString(hd.titleString, title, sizeof(title), kCFStringEncodingUTF8);
            CFRelease(hd.titleString);
        }
        if (hd.btnContentInfo.contentType == kControlContentIconRef && hd.btnContentInfo.u.iconRef)
            ReleaseIconRef(hd.btnContentInfo.u.iconRef);
        printf("header %d %s min %u max %u\n", (int)e, title, hd.minimumWidth, hd.maximumWidth);
        DataBrowserTableViewColumnID none = 0;
        printf("column index %d\n", (int)GetDataBrowserTableViewColumnProperty(b, 5, &none));
    }

    {
        DataBrowserCallbacks cb;
        memset(&cb, 0x55, sizeof(cb));
        cb.version = 1;
        printf("init callbacks bad %d\n", (int)InitDataBrowserCallbacks(&cb));
        cb.version = kDataBrowserLatestCallbacks;
        e = InitDataBrowserCallbacks(&cb);
        printf("init callbacks %d null %d\n", (int)e,
               !cb.u.v1.itemDataCallback && !cb.u.v1.itemCompareCallback && !cb.u.v1.itemNotificationCallback &&
                   !cb.u.v1.selectContextualMenuCallback);
        cb.u.v1.itemDataCallback = NewDataBrowserItemDataUPP(item_data);
        cb.u.v1.itemCompareCallback = NewDataBrowserItemCompareUPP(compare);
        cb.u.v1.itemNotificationCallback = NewDataBrowserItemNotificationUPP(notify);
        OSStatus s = SetDataBrowserCallbacks(b, &cb);
        DataBrowserCallbacks back;
        memset(&back, 0, sizeof(back));
        back.version = kDataBrowserLatestCallbacks;
        OSStatus g = GetDataBrowserCallbacks(b, &back);
        printf("callbacks set %d get %d same %d\n", (int)s, (int)g,
               back.u.v1.itemDataCallback == cb.u.v1.itemDataCallback &&
                   back.u.v1.itemNotificationCallback == cb.u.v1.itemNotificationCallback);
        printf("upp %d\n", (NewDataBrowserItemDataUPP)(item_data) == item_data);
        printf("invoke compare %d\n", (InvokeDataBrowserItemCompareUPP)(b, 2, 1, 'NAME', compare) ? 1 : 0);
    }

    {
        DataBrowserItemID one[1] = {1};
        logmode = LOG_ALL;
        e = AddDataBrowserItems(b, kDataBrowserNoItem, 1, one, kDataBrowserItemNoProperty);
        printf("add %d %s\n", (int)e, take_log());
        settle();
        printf("drawn %s\n", take_log());
        printf("%s\n", itemdata_note[0] ? itemdata_note : "itemdata (no request)");
        logmode = LOG_OFF;
        DataBrowserItemID more[3] = {2, 3, 4};
        AddDataBrowserItems(b, kDataBrowserNoItem, 3, more, kDataBrowserItemNoProperty);
        ItemCount n = 0;
        GetDataBrowserItemCount(b, kDataBrowserNoItem, false, kDataBrowserItemAnyState, &n);
        Handle h = NewHandle(0);
        GetDataBrowserItems(b, kDataBrowserNoItem, false, kDataBrowserItemAnyState, h);
        printf("count %lu items", (unsigned long)n);
        for (long i = 0; h && i < GetHandleSize(h) / (long)sizeof(DataBrowserItemID); i++)
            printf(" %lu", (unsigned long)((DataBrowserItemID *)*h)[i]);
        printf("\n");
        DisposeHandle(h);
        logmode = LOG_ALL;
        DataBrowserItemID dup[1] = {2};
        e = AddDataBrowserItems(b, kDataBrowserNoItem, 1, dup, kDataBrowserItemNoProperty);
        GetDataBrowserItemCount(b, kDataBrowserNoItem, false, kDataBrowserItemAnyState, &n);
        printf("dup %d %s count %lu\n", (int)e, take_log(), (unsigned long)n);
        settle();
        printf("drawn %s\n", take_log());
        Draw1Control(b);
        printf("drawn again %s\n", take_log());
        rows("rows");
    }

    {
        logmode = LOG_NOTES;
        DataBrowserItemID a[2] = {1, 3};
        SetDataBrowserSelectedItems(b, 2, a, kDataBrowserItemsAssign);
        printf("assign %s\n", take_log());
        DataBrowserItemID t[2] = {1, 2};
        SetDataBrowserSelectedItems(b, 2, t, kDataBrowserItemsToggle);
        printf("toggle %s\n", take_log());
        ItemCount n = 0;
        GetDataBrowserItemCount(b, kDataBrowserNoItem, true, kDataBrowserItemIsSelected, &n);
        printf("selected %d %d %d count %lu\n", IsDataBrowserItemSelected(b, 1), IsDataBrowserItemSelected(b, 2),
               IsDataBrowserItemSelected(b, 3), (unsigned long)n);
        DataBrowserItemID first = 99, last = 99;
        e = GetDataBrowserSelectionAnchor(b, &first, &last);
        printf("anchor %d %lu %lu\n", (int)e, (unsigned long)first, (unsigned long)last);
        DataBrowserItemID unknown[1] = {9};
        SetDataBrowserSelectedItems(b, 1, unknown, kDataBrowserItemsRemove);
        printf("remove unknown %s\n", take_log());
        DataBrowserItemID same[2] = {2, 3};
        SetDataBrowserSelectedItems(b, 2, same, kDataBrowserItemsAssign);
        printf("assign same %s\n", take_log());
        logmode = LOG_OFF;
        ForEachDataBrowserItem(b, kDataBrowserNoItem, true, kDataBrowserItemIsSelected,
                               NewDataBrowserItemUPP(each), NULL);
        printf("foreach %s\n", take_log());
        DataBrowserItemState state = 99;
        GetDataBrowserItemState(b, 2, &state);
        printf("state 2 %lu unknown %d\n", (unsigned long)state, (int)GetDataBrowserItemState(b, 77, &state));
        logmode = LOG_NOTES;
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsAssign);
        printf("clear %s\n", take_log());
        printf("bad operation %d\n", (int)SetDataBrowserSelectedItems(b, 1, same, 9));
        SetDataBrowserSelectedItems(b, 0, same, kDataBrowserItemsAssign);
        printf("assign no items %s\n", take_log());
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsToggle);
        printf("toggle all %s\n", take_log());
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsRemove);
        printf("remove all %s\n", take_log());
        SetDataBrowserSelectionFlags(b, kDataBrowserSelectOnlyOne);
        logmode = LOG_ALL;
        SetDataBrowserSelectedItems(b, 2, same, kDataBrowserItemsAssign);
        printf("only one %s\n", take_log());
        SetDataBrowserSelectionFlags(b, kDataBrowserNeverEmptySelectionSet);
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsRemove);
        printf("never empty %s\n", take_log());
        SetDataBrowserSelectionFlags(b, kDataBrowserDragSelect | kDataBrowserCmdTogglesSelection);
        logmode = LOG_OFF;
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsRemove);
    }

    {
        logmode = LOG_ALL;
        e = SetDataBrowserSortProperty(b, 'NAME');
        printf("sort %d %s\n", (int)e, take_log());
        rows("rows");
        settle();
        take_log();
        e = SetDataBrowserSortOrder(b, kDataBrowserOrderDecreasing);
        printf("decreasing %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
        rows("rows");
        DataBrowserPropertyID p = 0;
        DataBrowserSortOrder order = 0;
        GetDataBrowserSortProperty(b, &p);
        GetDataBrowserSortOrder(b, &order);
        printf("sort state %s %u\n", prop(p), order);
        e = SetDataBrowserSortOrder(b, kDataBrowserOrderUndefined);
        GetDataBrowserSortOrder(b, &order);
        printf("order undefined %d %u\n", (int)e, order);
        e = SetDataBrowserSortProperty(b, 'ZZZZ');
        GetDataBrowserSortProperty(b, &p);
        printf("sort missing %d %s\n", (int)e, prop(p));
        DataBrowserTableViewRowIndex row = 99;
        e = GetDataBrowserTableViewItemRow(b, 1, &row);
        DataBrowserItemID item = 0;
        printf("row %d %lu item 99 %d\n", (int)e, (unsigned long)row,
               (int)GetDataBrowserTableViewItemID(b, 99, &item));
    }

    {
        e = SetDataBrowserListViewDisclosureColumn(b, 'NAME', false);
        DataBrowserTableViewColumnID dc = 0;
        Boolean expand = 9;
        GetDataBrowserListViewDisclosureColumn(b, &dc, &expand);
        printf("disclosure %d %s %d\n", (int)e, prop(dc), expand);
        settle();
        logmode = LOG_ALL;
        e = OpenDataBrowserContainer(b, 1);
        printf("open item %d %s\n", (int)e, take_log());
        e = OpenDataBrowserContainer(b, 3);
        printf("open %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
        rows("rows");
        DataBrowserItemState state = 0;
        GetDataBrowserItemState(b, 3, &state);
        ItemCount all = 0, top = 0;
        GetDataBrowserItemCount(b, kDataBrowserNoItem, true, kDataBrowserItemAnyState, &all);
        GetDataBrowserItemCount(b, kDataBrowserNoItem, false, kDataBrowserItemAnyState, &top);
        printf("state 3 %lu count recurse %lu top %lu\n", (unsigned long)state, (unsigned long)all,
               (unsigned long)top);
        Handle h = NewHandle(0);
        GetDataBrowserItems(b, kDataBrowserNoItem, true, kDataBrowserItemAnyState, h);
        printf("items recurse");
        for (long i = 0; h && i < GetHandleSize(h) / (long)sizeof(DataBrowserItemID); i++)
            printf(" %lu", (unsigned long)((DataBrowserItemID *)*h)[i]);
        printf("\n");
        DisposeHandle(h);
        settle();
        printf("bounds");
        bounds("name", 1, 'NAME', kDataBrowserPropertyEnclosingPart);
        bounds("content", 1, 'NAME', kDataBrowserPropertyContentPart);
        bounds("triangle", 3, 'NAME', kDataBrowserPropertyDisclosurePart);
        bounds("child", 31, 'NAME', kDataBrowserPropertyContentPart);
        printf("\n");
        logmode = LOG_ALL;
        take_log();
        e = CloseDataBrowserContainer(b, 3);
        printf("close %d %s", (int)e, take_log());
        logmode = LOG_OFF;
        GetDataBrowserItemCount(b, kDataBrowserNoItem, true, kDataBrowserItemAnyState, &all);
        printf(" after %lu\n", (unsigned long)all);
        settle();
        logmode = LOG_ALL;
        DataBrowserItemID kid[1] = {11};
        e = AddDataBrowserItems(b, 1, 1, kid, kDataBrowserItemNoProperty);
        printf("add to item %d %s\n", (int)e, take_log());
        e = AddDataBrowserItems(b, 77, 1, kid, kDataBrowserItemNoProperty);
        printf("add to unknown %d %s\n", (int)e, take_log());
        ItemCount none = 99;
        e = GetDataBrowserItemCount(b, 1, false, kDataBrowserItemAnyState, &none);
        printf("count in item %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
        DataBrowserItemID four[1] = {4};
        SetDataBrowserSelectedItems(b, 1, four, kDataBrowserItemsAssign);
        logmode = LOG_NOTES;
        e = RemoveDataBrowserItems(b, kDataBrowserNoItem, 1, four, kDataBrowserItemNoProperty);
        printf("remove %d %s", (int)e, take_log());
        logmode = LOG_OFF;
        GetDataBrowserItemCount(b, kDataBrowserNoItem, true, kDataBrowserItemAnyState, &all);
        printf(" count %lu again %d\n", (unsigned long)all,
               (int)RemoveDataBrowserItems(b, kDataBrowserNoItem, 1, four, kDataBrowserItemNoProperty));
        settle();
        logmode = LOG_ALL;
        DataBrowserItemID two[1] = {2};
        e = UpdateDataBrowserItems(b, kDataBrowserNoItem, 1, two, kDataBrowserItemNoProperty, 'NAME');
        printf("update %d %s\n", (int)e, take_log());
        settle();
        printf("drawn %s\n", take_log());
        e = SetDataBrowserTarget(b, 3);
        printf("target %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
        DataBrowserItemID target = 0;
        GetDataBrowserTarget(b, &target);
        GetDataBrowserItemCount(b, kDataBrowserNoItem, true, kDataBrowserItemAnyState, &all);
        ItemCount under = 0;
        GetDataBrowserItemCount(b, 3, false, kDataBrowserItemAnyState, &under);
        printf("target now %lu count %lu %lu\n", (unsigned long)target, (unsigned long)all, (unsigned long)under);
        settle();
        logmode = LOG_ALL;
        e = SetDataBrowserTarget(b, kDataBrowserNoItem);
        printf("back to root %d %s\n", (int)e, take_log());
        rows("rows");
        e = SetDataBrowserTarget(b, 1);
        GetDataBrowserTarget(b, &target);
        printf("target item %d %s now %lu\n", (int)e, take_log(), (unsigned long)target);
        DataBrowserItemID roots[3] = {1, 2, 5};
        e = AddDataBrowserItems(b, kDataBrowserNoItem, 3, roots, kDataBrowserItemNoProperty);
        printf("add %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
    }

    {
        SetDataBrowserSortProperty(b, kDataBrowserItemNoProperty);
        SetDataBrowserListViewDisclosureColumn(b, kDataBrowserItemNoProperty, false);
        rows("unsorted");
        settle();
        printf("bounds");
        bounds("name", 5, 'NAME', kDataBrowserPropertyEnclosingPart);
        bounds("content", 5, 'NAME', kDataBrowserPropertyContentPart);
        bounds("chek", 1, 'CHEK', kDataBrowserPropertyEnclosingPart);
        printf("\n");
        Rect r;
        printf("bounds errors %d %d %d\n", (int)GetDataBrowserItemPartBounds(b, 5, 'ZZZZ', 0, &r),
               (int)GetDataBrowserItemPartBounds(b, 5, 0, 0, &r), (int)GetDataBrowserItemPartBounds(b, 77, 'NAME', 0, &r));
        printf("other parts");
        bounds("triangle", 5, 'NAME', kDataBrowserPropertyDisclosurePart);
        bounds("check box", 5, 'CHEK', kDataBrowserPropertyCheckboxPart);
        printf("\n");
        UInt32 top = 99, left = 99;
        e = SetDataBrowserScrollPosition(b, 10, 0);
        GetDataBrowserScrollPosition(b, &top, &left);
        printf("scroll %d %lu %lu\n", (int)e, (unsigned long)top, (unsigned long)left);
        SetDataBrowserTableViewRowHeight(b, 100);
        printf("tall");
        bounds("hidden", 2, 'NAME', kDataBrowserPropertyEnclosingPart);
        bounds("visible", 1, 'NAME', kDataBrowserPropertyEnclosingPart);
        printf("\n");
        SetDataBrowserScrollPosition(b, 200, 0);
        GetDataBrowserScrollPosition(b, &top, &left);
        printf("scrolled past the end %lu %lu", (unsigned long)top, (unsigned long)left);
        bounds("scrolled", 2, 'NAME', kDataBrowserPropertyEnclosingPart);
        printf("\n");
        SetDataBrowserScrollPosition(b, 0, 0);
        e = RevealDataBrowserItem(b, 2, 'NAME', kDataBrowserRevealWithoutSelecting);
        GetDataBrowserScrollPosition(b, &top, &left);
        printf("reveal %d %lu selected %d\n", (int)e, (unsigned long)top, IsDataBrowserItemSelected(b, 2));
        e = RevealDataBrowserItem(b, 5, kDataBrowserItemNoProperty, kDataBrowserRevealOnly);
        GetDataBrowserScrollPosition(b, &top, &left);
        printf("reveal select %d %lu selected %d\n", (int)e, (unsigned long)top, IsDataBrowserItemSelected(b, 5));
        SetDataBrowserTableViewRowHeight(b, 19);
        SetDataBrowserScrollPosition(b, 0, 0);
        SetDataBrowserListViewHeaderBtnHeight(b, 0);
        printf("no header");
        bounds("name", 5, 'NAME', kDataBrowserPropertyEnclosingPart);
        printf("\n");
        for (int wide = 0; wide < 2; wide++) {
            Rect ar = {0, 0, 100, wide ? 500 : 300};
            ControlRef a = NULL;
            CreateDataBrowserControl(w, &ar, kDataBrowserListView, &a);
            HIViewSetVisible(a, false);
            DataBrowserListViewColumnDesc d = column('NAME', kDataBrowserTextType, CFSTR("Name"), 50, 400);
            AddDataBrowserListViewColumn(a, &d, kDataBrowserListViewAppendColumn);
            d = column('CHEK', kDataBrowserCheckboxType, CFSTR("Done"), 20, 150);
            AddDataBrowserListViewColumn(a, &d, kDataBrowserListViewAppendColumn);
            UInt16 w1 = 0, w2 = 0;
            for (int off = 0; off < 2; off++) {
                if (off) SetDataBrowserHasScrollBars(a, false, true);
                e = AutoSizeDataBrowserListViewColumns(a);
                GetDataBrowserTableViewNamedColumnWidth(a, 'NAME', &w1);
                GetDataBrowserTableViewNamedColumnWidth(a, 'CHEK', &w2);
                printf("%s %d %u %u", off ? ", without horizontal scroll bar" : "autosize", (int)e, w1, w2);
            }
            printf("\n");
            DisposeControl(a);
        }
        printf("itemdata null %d\n", (int)SetDataBrowserItemDataText(NULL, CFSTR("x")));
        DataBrowserItemID five[1] = {5};
        SetDataBrowserSelectedItems(b, 1, five, kDataBrowserItemsAssign);
        SetDataBrowserTableViewHiliteStyle(b, kDataBrowserTableViewFillHilite);
        settle();
        int filled = coloured(b, 240);
        SetDataBrowserTableViewHiliteStyle(b, kDataBrowserTableViewMinimalHilite);
        settle();
        printf("fill highlight reaches past the columns, height %d\n", filled - coloured(b, 240));
    }

    {
        DataBrowserAccessibilityItemInfo info;
        memset(&info, 0, sizeof(info));
        info.version = 0;
        info.u.v0.container = kDataBrowserNoItem;
        info.u.v0.item = 1;
        AXUIElementRef el = AXUIElementCreateWithDataBrowserAndItemInfo(b, &info);
        DataBrowserAccessibilityItemInfo out;
        memset(&out, 0, sizeof(out));
        e = el ? AXUIElementGetDataBrowserItemInfo(el, b, 0, &out) : -1;
        printf("ax %d %d item %lu\n", el != NULL, (int)e, (unsigned long)out.u.v0.item);
        if (el) CFRelease(el);

        DataBrowserPropertyFlags flags = 0;
        GetDataBrowserPropertyFlags(b, 'NAME', &flags);
        SetDataBrowserPropertyFlags(b, 'NAME', flags | kDataBrowserPropertyIsMutable);
        logmode = LOG_NOTES;
        e = SetDataBrowserEditItem(b, 1, 'NAME');
        printf("edit %d %s, %s\n", (int)e, take_log(), editable_note);
        DataBrowserItemID item = 0;
        DataBrowserPropertyID property = 0;
        e = GetDataBrowserEditItem(b, &item, &property);
        printf("edit item %d %lu %s\n", (int)e, (unsigned long)item, prop(property));
        CFStringRef text = NULL;
        e = CopyDataBrowserEditText(b, &text);
        char t[64] = "(null)";
        if (text) {
            CFStringGetCString(text, t, sizeof(t), kCFStringEncodingUTF8);
            CFRelease(text);
        }
        printf("edit text %d %s\n", (int)e, t);
        CFMutableStringRef m = CFStringCreateMutable(NULL, 0);
        e = GetDataBrowserEditText(b, m);
        printf("edit get %d [%ld]\n", (int)e, (long)CFStringGetLength(m));
        CFRelease(m);
        printf("edit enable %d\n", EnableDataBrowserEditCommand(b, kDataBrowserEditMsgSelectAll) ? 1 : 0);
        SetDataBrowserEditText(b, CFSTR("plum"));
        e = SetDataBrowserEditItem(b, kDataBrowserNoItem, kDataBrowserItemNoProperty);
        printf("edit end %d %s\n", (int)e, take_log());
        SetDataBrowserSelectedItems(b, 0, NULL, kDataBrowserItemsRemove);
        take_log();
        e = ExecuteDataBrowserEditCommand(b, kDataBrowserEditMsgSelectAll);
        printf("select all without editing %d %s\n", (int)e, take_log());
        logmode = LOG_OFF;
        GetDataBrowserEditItem(b, &item, &property);
        printf("edit none %lu %lu enable %d", (unsigned long)item, (unsigned long)property,
               EnableDataBrowserEditCommand(b, kDataBrowserEditMsgSelectAll) ? 1 : 0);
        printf(" copy %d delete %d", EnableDataBrowserEditCommand(b, kDataBrowserEditMsgCopy) ? 1 : 0,
               EnableDataBrowserEditCommand(b, kDataBrowserEditMsgClear) ? 1 : 0);
        text = NULL;
        printf(" copy %d\n", (int)CopyDataBrowserEditText(b, &text));

        CFDictionaryRef state = NULL;
        e = GetDataBrowserUserState(b, &state);
        printf("userstate %d dict %d columns %d", (int)e,
               state && CFGetTypeID(state) == CFDictionaryGetTypeID(),
               state && CFDictionaryContainsKey(state, CFSTR("COLUMNS")));
        printf(" set null %d", (int)SetDataBrowserUserState(b, NULL));
        printf(" set %d\n", state ? (int)SetDataBrowserUserState(b, state) : -1);
        if (state) CFRelease(state);

        DataBrowserCustomCallbacks cc;
        memset(&cc, 0x55, sizeof(cc));
        cc.version = 1;
        OSStatus i1 = InitDataBrowserCustomCallbacks(&cc);
        cc.version = kDataBrowserLatestCustomCallbacks;
        OSStatus i2 = InitDataBrowserCustomCallbacks(&cc);
        int null = !cc.u.v1.drawItemCallback && !cc.u.v1.receiveDragCallback;
        OSStatus s = SetDataBrowserCustomCallbacks(b, &cc);
        DataBrowserCustomCallbacks back;
        memset(&back, 0x55, sizeof(back));
        back.version = kDataBrowserLatestCustomCallbacks;
        OSStatus g = GetDataBrowserCustomCallbacks(b, &back);
        printf("custom %d %d null %d set %d get %d %d\n", (int)i1, (int)i2, null, (int)s, (int)g,
               back.u.v1.drawItemCallback == NULL);

        e = SetDataBrowserViewStyle(b, kDataBrowserColumnView);
        DataBrowserViewStyle style = 0;
        GetDataBrowserViewStyle(b, &style);
        UInt32 count = 99;
        GetDataBrowserTableViewColumnCount(b, &count);
        DataBrowserPropertyType type = 0, type2 = 0;
        GetDataBrowserColumnViewDisplayType(b, &type);
        OSStatus sd = SetDataBrowserColumnViewDisplayType(b, kDataBrowserTextType);
        GetDataBrowserColumnViewDisplayType(b, &type2);
        printf("column view %d %s columns %lu display %s set %d %s\n", (int)e, prop(style), (unsigned long)count,
               prop(type), (int)sd, prop(type2));
        DataBrowserItemID path[2] = {kDataBrowserNoItem, 3};
        UInt32 length = 0;
        logmode = LOG_NOTES;
        take_log();
        e = SetDataBrowserColumnViewPath(b, 1, path + 1);
        GetDataBrowserColumnViewPathLength(b, &length);
        printf("path %d length %lu %s\n", (int)e, (unsigned long)length, take_log());
        e = SetDataBrowserColumnViewPath(b, 2, path);
        printf("path %s\n", take_log());
        logmode = LOG_OFF;
        GetDataBrowserColumnViewPathLength(b, &length);
        Handle h = NewHandle(0);
        GetDataBrowserColumnViewPath(b, h);
        printf("path %d length %lu items", (int)e, (unsigned long)length);
        for (long i = 0; h && i < GetHandleSize(h) / (long)sizeof(DataBrowserItemID); i++)
            printf(" %lu", (unsigned long)((DataBrowserItemID *)*h)[i]);
        printf("\n");
        DisposeHandle(h);
    }

    DisposeControl(b);
    DisposeWindow(w);
    return 0;
}
