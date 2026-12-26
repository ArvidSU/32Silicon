// sdk: 10.6
// MLTE documents and files, and the rectangles of a text object (MacTextEditor.h): TXNSetDataFromCFURLRef
// with plain, Unicode and RTF files over all or part of the text, TXNRevert, undo and the change count
// after it, missing files, and TXNSetHIRectBounds with TXNGetHIRect and TXNGetViewRect.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char folder[] = "/tmp/s32_mlte_files_XXXXXX";

static CFURLRef file(const char *name, const void *bytes, size_t n)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    if (bytes) {
        FILE *f = fopen(path, "wb");
        fwrite(bytes, 1, n, f);
        fclose(f);
    }
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
}

static void text(const char *label, TXNObject o)
{
    CFStringRef s = NULL;
    Handle h = NULL;
    TXNGetDataEncoded(o, kTXNStartOffset, kTXNEndOffset, &h, kTXNUnicodeTextData);
    if (h) s = CFStringCreateWithCharacters(NULL, (UniChar *)*h, GetHandleSize(h) / 2);
    char b[200] = "";
    if (s) CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    for (char *p = b; *p; ++p) {
        if (*p == '\r') *p = '/';
        if (*p == '\n') *p = '|';
    }
    TXNOffset start = 0, end = 0;
    TXNGetSelection(o, &start, &end);
    printf("  %s: \"%s\" size %d selection %d %d changes %d undo %d\n", label, b, (int)TXNDataSize(o), (int)start, (int)end,
           (int)TXNGetChangeCount(o), TXNCanUndoAction(o, NULL));
}

static TXNObject new_object(WindowRef w)
{
    TXNObject o = NULL;
    HIRect r = {{10, 20}, {200, 100}};
    TXNCreateObject(&r, kTXNWantVScrollBarMask, &o);
    TXNAttachObjectToWindowRef(o, w);
    return o;
}

static void files(WindowRef w)
{
    static const char rtf[] = "{\\rtf1\\ansi{\\fonttbl\\f0 Helvetica;}\\f0\\fs48 Big \\b bold}";
    static const unsigned char utf16[] = {0xFE, 0xFF, 0x20, 0xAC, 0, 'u'}, utf8[] = {0xE2, 0x82, 0xAC, '8'}, roman[] = {0x8E, 'm'};
    static const unsigned char bom8[] = {0xEF, 0xBB, 0xBF, 0xE2, 0x82, 0xAC, '8'};
    CFURLRef plain = file("plain.txt", "one\ntwo\r\nthree\r", 15), rich = file("rich.rtf", rtf, sizeof(rtf) - 1);
    CFURLRef hidden = file("rich.txt", rtf, sizeof(rtf) - 1), nothing = file("empty.txt", "", 0);
    CFURLRef missing = file("missing.txt", NULL, 0), bare = file("bare", "no extension", 12);
    TXNObject o = new_object(w);
    text("new", o);
    printf("nothing to read %d\n", (int)TXNSetDataFromCFURLRef(o, nothing, kTXNStartOffset, kTXNEndOffset));
    text("text", o);
    printf("plain %d\n", (int)TXNSetDataFromCFURLRef(o, plain, kTXNStartOffset, kTXNEndOffset));
    text("text", o);
    printf("over a part %d\n", (int)TXNSetDataFromCFURLRef(o, bare, 1, 3));
    text("text", o);
    TXNUndo(o);
    text("undone", o);
    TXNRedo(o);
    text("done again", o);
    printf("at the end %d\n", (int)TXNSetDataFromCFURLRef(o, bare, kTXNEndOffset, kTXNEndOffset));
    text("text", o);
    TXNSetSelection(o, 0, 4);
    printf("over the selection %d\n", (int)TXNSetDataFromCFURLRef(o, bare, kTXNUseCurrentSelection, kTXNUseCurrentSelection));
    text("text", o);
    printf("missing %d\n", (int)TXNSetDataFromCFURLRef(o, missing, kTXNStartOffset, kTXNEndOffset));
    text("text", o);
    printf("nothing over everything %d\n", (int)TXNSetDataFromCFURLRef(o, nothing, kTXNStartOffset, kTXNEndOffset));
    printf("  leaves size %d\n", (int)TXNDataSize(o));
    TXNDeleteObject(o);

    o = new_object(w);
    printf("rich text %d", (int)TXNSetDataFromCFURLRef(o, rich, kTXNStartOffset, kTXNEndOffset));
    printf(" size %d\n", (int)TXNDataSize(o));
    for (int k = 0; k < 8; k += 5) {
        TXNSetSelection(o, k, k + 1);
        TXNTypeAttributes a[] = {{kTXNQDFontSizeAttribute, kTXNQDFontSizeAttributeSize, {0}}, {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}}};
        TXNContinuousFlags flags = 0;
        TXNGetContinuousTypeAttributes(o, &flags, 2, a);
        printf("  rich character %d: size %d style %d\n", k, (int)(a[0].data.dataValue >> 16), (int)a[1].data.dataValue);
    }
    TXNDeleteObject(o);
    o = new_object(w);
    printf("rich text in a .txt %d", (int)TXNSetDataFromCFURLRef(o, hidden, kTXNStartOffset, kTXNEndOffset));
    printf(" size %d\n", (int)TXNDataSize(o));
    TXNDeleteObject(o);

    struct {
        const char *name;
        const void *bytes;
        size_t n;
    } encoded[] = {{"utf16.txt", utf16, 6}, {"utf8.txt", utf8, 4}, {"roman.txt", roman, 2}, {"bom8.txt", bom8, 7}};
    for (int k = 0; k < 4; ++k) {
        o = new_object(w);
        printf("%s %d\n", encoded[k].name,
               (int)TXNSetDataFromCFURLRef(o, file(encoded[k].name, encoded[k].bytes, encoded[k].n), kTXNStartOffset, kTXNEndOffset));
        text(encoded[k].name, o);
        TXNDeleteObject(o);
    }
    o = new_object(w);
    CFURLRef web = CFURLCreateWithString(NULL, CFSTR("nothing://example/x.txt"), NULL);
    printf("no url %d other scheme %d", (int)TXNSetDataFromCFURLRef(o, NULL, 0, 0), (int)TXNSetDataFromCFURLRef(o, web, 0, 0));
    printf(" no object %d\n", (int)TXNSetDataFromCFURLRef(NULL, plain, 0, 0));
    TXNDeleteObject(o);
}

static CFDictionaryRef plain_options(void)
{
    CFTypeRef key = kTXNDataOptionDocumentTypeKey, value = kTXNPlainTextDocumentType;
    return CFDictionaryCreate(NULL, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void reverts(WindowRef w)
{
    CFURLRef a = file("a.txt", "alpha", 5), b = file("b.txt", "beta", 4);
    CFDictionaryRef options = plain_options();
    TXNObject o = new_object(w);
    printf("revert\n");
    TXNSetData(o, kTXNTextData, "XY", 2, kTXNStartOffset, kTXNEndOffset);
    text("text", o);
    printf("  revert %d\n", (int)TXNRevert(o));
    text("never read", o);
    TXNReadFromCFURL(o, kTXNStartOffset, kTXNEndOffset, options, a, NULL);
    TXNSetData(o, kTXNTextData, "XY", 2, 1, 1);
    text("read and changed", o);
    static const TXNOffset ranges[][2] = {{3, 6}, {2, 2}, {kTXNStartOffset, kTXNEndOffset}};
    for (int k = 0; k < 3; ++k) {
        TXNSetData(o, kTXNTextData, "Z", 1, ranges[k][0], ranges[k][1]);
        TXNSetSelection(o, 0, 0);
        TXNUndo(o);
        text("data undone", o);
    }
    printf("  revert %d\n", (int)TXNRevert(o));
    text("first file", o);
    TXNReadFromCFURL(o, kTXNStartOffset, kTXNEndOffset, options, b, NULL);
    text("another file", o);
    TXNRevert(o);
    text("still the first file", o);
    TXNReadFromCFURL(o, 1, 2, options, b, NULL);
    text("part", o);
    TXNRevert(o);
    text("whole", o);
    TXNUndo(o);
    printf("  undo brings back %d", (int)TXNDataSize(o));
    printf(" redo %d\n", TXNCanRedoAction(o, NULL));
    TXNDeleteObject(o);

    o = new_object(w);
    TXNSetDataFromCFURLRef(o, a, kTXNStartOffset, kTXNEndOffset);
    TXNRevert(o);
    printf("  after TXNSetDataFromCFURLRef it brings back %d\n", (int)TXNDataSize(o));
    TXNDeleteObject(o);
}

static void where(const char *label, TXNObject o)
{
    static const TXNRectKey keys[] = {kTXNViewRectKey, kTXNDestinationRectKey, kTXNTextRectKey, kTXNVerticalScrollBarRectKey};
    printf("%s:", label);
    for (int k = 0; k < 4; ++k) {
        HIRect r = {{-1, -1}, {-1, -1}};
        OSStatus e = TXNGetHIRect(o, keys[k], &r);
        printf(" %d (%.0f %.0f %.0f %.0f)", (int)e, r.origin.x, r.origin.y, r.size.width, r.size.height);
    }
    Rect v = {-1, -1, -1, -1};
    TXNGetViewRect(o, &v);
    printf(" view %d %d %d %d\n", v.left, v.top, v.right, v.bottom);
}

static void rectangles(WindowRef w)
{
    TXNObject o = new_object(w);
    where("new", o);
    HIRect view = {{5, 6}, {150, 80}}, dest = {{8, 9}, {300, 400}};
    TXNSetHIRectBounds(o, &view, NULL, false);
    where("view only", o);
    TXNSetHIRectBounds(o, NULL, &dest, false);
    where("destination only", o);
    view.size.width = 250;
    dest.size.width = 100;
    TXNSetHIRectBounds(o, &view, &dest, true);
    where("both", o);
    TXNSetHIRectBounds(o, NULL, NULL, false);
    where("neither", o);
    Rect old_view = {1, 2, 91, 102};
    TXNLongRect old_dest = {3, 4, 203, 304};
    TXNSetRectBounds(o, &old_view, &old_dest, false);
    where("short rectangles", o);
    TXNDeleteObject(o);
}

int main(void)
{
    WindowRef w = NULL;
    Rect r = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    ShowWindow(w);
    TXNInitTextension(NULL, 0, 0);
    mkdtemp(folder);
    files(w);
    reverts(w);
    rectangles(w);
    char command[300];
    snprintf(command, sizeof(command), "/bin/rm -rf %s", folder);
    system(command);
    return 0;
}
