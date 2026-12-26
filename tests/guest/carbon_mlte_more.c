// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static WindowRef window;
static TXNObject object;
static int named;

static CFStringRef name_for(CFStringRef key, UInt32 command, void *data)
{
    ++named;
    return CFSTR("Something");
}

static void type(const char *s)
{
    UniChar text[64];
    unsigned n = 0;
    for (; s[n]; ++n)
        text[n] = s[n];
    TXNSetData(object, kTXNUnicodeTextData, text, n * 2, kTXNUseCurrentSelection, kTXNUseCurrentSelection);
}

static void selection(const char *name)
{
    TXNOffset from = 9, to = 9;
    TXNGetSelection(object, &from, &to);
    printf("%s %u..%u\n", name, (unsigned)from, (unsigned)to);
}

static void actions(void)
{
    ItemCount count = 9;
    TXNActionKey key = 77;
    printf("undo %d redo %d", TXNCanUndo(object, NULL), TXNCanRedo(object, NULL));
    printf(" changes %d", (int)TXNGetActionChangeCount(object, kTXNAllCountMask, &count));
    printf(" %d\n", (int)count);
    type("hello world");
    printf("after text: undo %d", TXNCanUndo(object, &key));
    printf(" changes %d", (int)TXNGetActionChangeCount(object, kTXNAllCountMask, &count));
    printf(" %d\n", count > 0);
    TXNSelectAll(object);
    TXNClear(object);
    printf("after clearing: undo %d size %d", TXNCanUndo(object, &key), (int)TXNDataSize(object));
    TXNUndo(object);
    printf(" undone %d redo %d", (int)TXNDataSize(object), TXNCanRedo(object, NULL));
    TXNRedo(object);
    printf(" redone %d\n", (int)TXNDataSize(object));
    TXNUndo(object);
    printf("clear the count %d", (int)TXNClearActionChangeCount(object, kTXNAllCountMask));
    TXNGetActionChangeCount(object, kTXNAllCountMask, &count);
    printf(" %d one kind %d\n", (int)count, (int)TXNClearCountForActionType(object, kTXNActionClear));
    printf("mapper %d", (int)TXNSetActionNameMapper(object, NewTXNActionNameMapperUPP(name_for), NULL));
    printf(" none %d\n", (int)TXNSetActionNameMapper(object, NULL, NULL));
}

static void places(void)
{
    Point p = {-1, -1}, q = {-1, -1};
    printf("offset to point %d", (int)TXNOffsetToPoint(object, 0, &p));
    printf(" later %d", (int)TXNOffsetToPoint(object, 6, &q));
    printf(" to the right %d same line %d beyond %d\n", q.h > p.h, p.v == q.v, (int)TXNOffsetToPoint(object, 5000, &q));
    printf("at the end %d and the end of the text %d\n", (int)TXNOffsetToPoint(object, 11, &q), (int)TXNOffsetToPoint(object, kTXNEndOffset, &q));
    TXNOffsetToPoint(object, 6, &q);
    HIPoint at = {q.h, q.v - 3};
    TXNOffset offset = 99;
    printf("point to offset %d", (int)TXNHIPointToOffset(object, &at, &offset));
    printf(" %d\n", (int)offset);
    Rect view = {0, 0, 0, 0};
    TXNLongRect whole = {0, 0, 0, 0}, text = {0, 0, 0, 0};
    printf("bounds %d", (int)TXNGetRectBounds(object, &view, &whole, &text));
    printf(" view %d,%d %dx%d text %d\n", view.left, view.top, view.right - view.left, view.bottom - view.top, text.bottom > text.top);
    Rect smaller = {10, 10, 100, 150};
    TXNSetViewRect(object, &smaller);
    TXNGetRectBounds(object, &view, NULL, NULL);
    printf("moved view %d,%d %dx%d\n", view.left, view.top, view.right - view.left, view.bottom - view.top);
    Fixed width = 0, height = 0;
    printf("line metrics %d", (int)TXNGetLineMetrics(object, 0, &width, &height));
    printf(" %d %d beyond %d\n", width > 0, height > 0, (int)TXNGetLineMetrics(object, 50, &width, &height));
    ItemCount lines = 0;
    TXNRecalcTextLayout(object);
    TXNGetLineCount(object, &lines);
    printf("lines %d\n", (int)lines);
    TXNSetSelection(object, 2, 4);
    TXNShowSelection(object, true);
    TXNShowOffset(object, 0);
    selection("selection");
}

static void drawing(void)
{
    printf("draw %d", (int)TXNDrawObject(object, NULL, kTXNDrawItemAllMask));
    TXNForceUpdate(object);
    TXNUpdate(object);
    TXNIdle(object);
    TXNAdjustCursor(object, NULL);
    printf(" sleep %d", TXNGetSleepTicks(object) > 0);
    printf(" activate %d", (int)TXNSetScrollbarState(object, kScrollBarsAlwaysActive));
    Boolean attached = 9;
    printf(" window %d", (int)TXNIsObjectAttachedToSpecificWindow(object, window, &attached));
    printf(" %d", attached);
    printf(" spelling %d set %d", TXNGetSpellCheckAsYouType(object), (int)TXNSetSpellCheckAsYouType(object, true));
    printf(" %d\n", TXNGetSpellCheckAsYouType(object));
    TXNSetSpellCheckAsYouType(object, false);
    ItemCount count = 0;
    printf("font defaults %d", (int)TXNGetFontDefaults(object, &count, NULL));
    printf(" count %d", (int)count);
    TXNMacOSPreferredFontDescription font = {FMGetFontFamilyFromName("\7Courier"), 14 << 16, kTextEncodingMacRoman, 0};
    printf(" set %d", (int)TXNSetFontDefaults(object, 1, &font));
    TXNMacOSPreferredFontDescription back[4];
    count = 4;
    memset(back, 0, sizeof(back));
    printf(" get %d", (int)TXNGetFontDefaults(object, &count, back));
    printf(" count %d size %d\n", (int)count, (int)(back[0].pointSize >> 16));
    HIObjectRef accessible = NULL;
    printf("accessible %d event target %d\n", (int)TXNGetAccessibilityHIObject(object, &accessible), (int)TXNSetEventTarget(object, NULL));
    CFArrayRef types = NULL;
    printf("types %d", (int)TXNCopyTypeIdentifiersForRange(object, 0, 5, &types));
    for (CFIndex k = 0; types && k < CFArrayGetCount(types); ++k) {
        char name[64] = "";
        CFStringGetCString(CFArrayGetValueAtIndex(types, k), name, sizeof(name), kCFStringEncodingUTF8);
        printf(" %s", name);
    }
    printf("\n");
    UniChar text[] = {'b', 'o', 'x'};
    Rect box = {0, 0, 50, 100};
    printf("text box %d\n", (int)TXNDrawUnicodeTextBox(text, 3, &box, NULL, NULL));
}

static void fonts(void)
{
    MenuRef menu = NULL, back = NULL;
    TXNFontMenuObject fonts = NULL;
    CreateNewMenu(210, 0, &menu);
    printf("font menu %d", (int)TXNNewFontMenuObject(menu, 210, 160, &fonts));
    printf(" handle %d", (int)TXNGetFontMenuHandle(fonts, &back));
    printf(" same %d items %d", back == menu, CountMenuItems(menu) > 3);
    printf(" prepare %d", (int)TXNPrepareFontMenu(object, fonts));
    TXNSelectAll(object);
    printf(" choose %d", (int)TXNDoFontMenuSelection(object, fonts, 210, 1));
    printf(" dispose %d\n", (int)TXNDisposeFontMenuObject(fonts));
}

int main(void)
{
    Rect r = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    ShowWindow(window);
    SetPortWindowPort(window);
    TXNFrameID frame = 0;
    printf("object %d\n", (int)TXNNewObject(NULL, window, NULL, kTXNWantVScrollBarMask, kTXNTextEditStyleFrameType, kTXNTextensionFile, kTXNSystemDefaultEncoding, &object, &frame, NULL));
    printf("activate %d\n", (int)TXNActivate(object, frame, kScrollBarsAlwaysActive));
    TXNFocus(object, true);
    actions();
    places();
    drawing();
    fonts();
    TXNDeleteObject(object);
    return 0;
}
