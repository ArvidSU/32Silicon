// sdk: 10.6
// MLTE headless: initialisation, text and encodings, selection, style runs and attributes,
// object controls, undo and change counts, the Scrap Manager, find, keys, offsets and points,
// rectangles, flattening, files, static text boxes, drawing into a GWorld, window attachment and
// Carbon event handlers (docs/specs/carbon-text-browser.md, Phase 2). Expected results come from
// documentation:
// - MacTextEditor.h (10.6) and the Multilingual Text Engine Reference (2008): TXNInitTextension
//   ("If you call this function a second time, it has no effect"); TXNDataSize ("divide the returned ByteCount value by sizeof(UniChar)");
//   TXNGetDataEncoded ("If the iEncoding parameter is not recognized ... Unicode"); TXNSetData (NULL ptr deletes); kTXNUseCurrentSelection, kTXNEndOffset; runs and
//   TXNGetIndexedRunInfoFromRange (kTXNAttributeTagInvalidForRunErr in
//   the entry's dataValue and kTXNSomeOrAllTagsInvalidForRunErr); "Font sizes are always returned
//   as a Fixed value"; kTXNIncrementTypeSize/kTXNDecrementTypeSize; kTXNMonostyledTextMask "MLTE
//   ignores any starting and ending offsets"; the control tags and their defaults (kTXNTabSettingsTag,
//   kTXNMarginsTag "it is currently not possible to set the bottom margin", kTXNAutoIndentStateTag
//   "only if automatic word wrapping is not enabled", kTXNClearThisControl, TXNGetTXNObjectControls
//   with NULL "the default value"); TXNCanUndoAction ("return false if there is an active action
//   group", "the string used to name the group is returned"); kTXNSingleLevelUndoTag ("the second undo is the
//   same as a redo"); TXNFind ("a basic binary
//   compare", kTXNIgnoreCaseMask, kTXNEntireWordMask white space test, kTXNNoMatchErr);
//   kTXNCopyNotAllowedInEchoModeErr; TXNPointToOffset ("out of bounds errors (if the point is out
//   of the ViewRect)"); TXNGetHIRect keys; TXNScroll;
//   TXNWriteRangeToCFURL ("Should point to an existing file"); TXNSave ("does not move the marker"; the change count "is cleared each
//   time the text object is saved"); TXNRevert; TXNDrawCFStringTextBox
//   (kTXNDontDrawTextMask, kTXNDontUpdateBoxRectMask); TXNSetBackground ("MLTE supports only color
//   as the background"); the HITextView disabled functions (kTXNDisabledFunctionalityErr);
//   TXNConvertToPublicScrap "a no-op in OS X".
// - Handling Unicode Text Editing With MLTE (2008): offsets are character offsets; the undo stack
//   ("If the user performs a new action after choosing Redo ... the redone action is no longer
//   available to be undone"; "An uninterrupted sequence of keystrokes ... a single typing
//   command"); the keyboard rules (Backspace, forward delete, arrows interrupt typing, Return and
//   Tab inserted, "All other characters are ignored. This includes all key combinations involving
//   the Command key"); "What's Installed On a Text Object" (text input handlers active while
//   focused, command handlers after TXNSetCommandEventSupport, handlers removed when detached).
// - TN2026: the view rectangle includes the scroll bars, TXNResizeFrame sets the destination's width
//   to the new width minus the vertical scroll bar, TXNSetFrameBounds sets only the view rectangle.
// - Lion 10.7.5: keys reach an object only while it has the focus; the error codes; TXNSetData can be
//   undone; undoing takes back the change count; a style that the whole range has is turned off; text
//   beyond Mac Roman gets the encoding that covers all of it; the constants' text and the action names.
// - Decisions in the specification: printing returns userCanceledErr.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void text_of(TXNObject o, char *out, size_t size)
{
    Handle h = NULL;
    OSStatus e = TXNGetData(o, kTXNStartOffset, kTXNEndOffset, &h);
    out[0] = 0;
    if (e != noErr) {
        snprintf(out, size, "err%d", (int)e);
        return;
    }
    if (!h) return;
    HLock(h);
    CFStringRef s = CFStringCreateWithCharacters(NULL, (const UniChar *)*h, GetHandleSize(h) / 2);
    if (s) {
        CFStringGetCString(s, out, size, kCFStringEncodingUTF8);
        CFRelease(s);
    }
    DisposeHandle(h);
    for (char *p = out; *p; p++) {
        if (*p == '\r') *p = '|';
        if (*p == '\t') *p = '>';
    }
}

static const char *txt(TXNObject o)
{
    static char buffers[4][512];
    static int next;
    char *b = buffers[next++ & 3];
    text_of(o, b, 512);
    return b;
}

static WindowRef window;

static TXNObject focused_object(const HIRect *frame, TXNFrameOptions options)
{
    TXNObject o = NULL;
    TXNCreateObject(frame, options, &o);
    if (!o) return NULL;
    TXNAttachObjectToWindowRef(o, window);
    TXNFocus(o, true);
    return o;
}

static const char *action(CFStringRef name)
{
    static char buffers[4][64];
    static int next;
    char *b = buffers[next++ & 3];
    strcpy(b, "none");
    if (name) CFStringGetCString(name, b, 64, kCFStringEncodingUTF8);
    return b;
}

static void set_utf8(TXNObject o, const char *text, TXNOffset start, TXNOffset end)
{
    CFStringRef s = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    UniChar buf[256];
    CFIndex n = s ? CFStringGetLength(s) : 0;
    if (s) {
        CFStringGetCharacters(s, CFRangeMake(0, n), buf);
        CFRelease(s);
    }
    TXNSetData(o, kTXNUnicodeTextData, buf, n * 2, start, end);
}

static void key(TXNObject o, char c, EventModifiers modifiers)
{
    EventRecord ev;
    memset(&ev, 0, sizeof(ev));
    ev.what = keyDown;
    ev.message = (unsigned char)c;
    ev.modifiers = modifiers;
    TXNKeyDown(o, &ev);
}

static OSStatus run_face(TXNObject o, ItemCount index, TXNOffset start, TXNOffset end, TXNOffset *rs, TXNOffset *re,
                         unsigned long *face)
{
    TXNTypeAttributes a[1] = {{kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}}};
    TXNDataType type = 0;
    OSStatus e = TXNGetIndexedRunInfoFromRange(o, index, start, end, rs, re, &type, 1, a);
    *face = (unsigned long)a[0].data.dataValue;
    return e;
}

static int scrap_text(ScrapFlavorType flavor, char *out, size_t size)
{
    ScrapRef scrap = NULL;
    char buf[256];
    Size n = sizeof(buf);
    out[0] = 0;
    if (GetCurrentScrap(&scrap) != noErr) return -1;
    if (GetScrapFlavorData(scrap, flavor, &n, buf) != noErr) return -1;
    if (flavor == kScrapFlavorTypeUnicode) {
        CFStringRef s = CFStringCreateWithCharacters(NULL, (const UniChar *)buf, n / 2);
        if (s) {
            CFStringGetCString(s, out, size, kCFStringEncodingUTF8);
            CFRelease(s);
        }
    } else {
        snprintf(out, size, "%.*s", (int)n, buf);
    }
    return (int)n;
}

static OSStatus find(TXNObject o, const char *what, TXNMatchOptions options, TXNOffset start, TXNOffset *ms,
                     TXNOffset *me)
{
    TXNMatchTextRecord m;
    m.iTextPtr = what;
    m.iTextToMatchLength = (long)strlen(what);
    m.iTextEncoding = kTextEncodingMacRoman;
    *ms = *me = 0;
    return TXNFind(o, &m, kTXNTextData, options, start, kTXNEndOffset, NULL, 0, ms, me);
}

static void scroll_proc(SInt32 value, SInt32 maximum, TXNScrollBarOrientation orientation, SRefCon refcon)
{
    printf("invoke scroll %ld %ld %d %ld\n", (long)value, (long)maximum, (int)orientation, (long)refcon);
}

static void hirect(const char *label, TXNObject o, TXNRectKey which)
{
    HIRect r = CGRectMake(-1, -1, -1, -1);
    TXNGetHIRect(o, which, &r);
    printf(" %s %d %d %d %d", label, (int)r.origin.x, (int)r.origin.y, (int)r.size.width, (int)r.size.height);
}

static void file_text(const char *path, char *out, size_t size, int *bytes)
{
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    out[0] = 0;
    if (f) {
        n = fread(out, 1, size - 1, f);
        fclose(f);
    }
    out[n] = 0;
    *bytes = (int)n;
}

static OSStatus spec_for(const char *path, FSSpec *spec)
{
    FSRef ref;
    OSStatus e = FSPathMakeRef((const UInt8 *)path, &ref, NULL);
    if (e == noErr) e = FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, spec, NULL);
    return e;
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    char base[900];
    snprintf(base, sizeof(base), "%s", tmp && tmp[0] ? tmp : "/tmp/");
    if (base[strlen(base) - 1] != '/') strncat(base, "/", sizeof(base) - strlen(base) - 1);

    OSStatus i1 = TXNInitTextension(NULL, 0, 0);
    OSStatus i2 = TXNInitTextension(NULL, 0, 0);
    TXNTerminateTextension();
    OSStatus i3 = TXNInitTextension(NULL, 0, 0);
    printf("init %d %d %d\n", (int)i1, (int)i2, (int)i3);
    TXNFeatureBits features = 0;
    TXNVersionValue version = TXNVersionInformation(&features);
    printf("version %08lx features %lu\n", (unsigned long)version, (unsigned long)features);

    Rect bounds = {100, 100, 400, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &bounds, &window);
    ShowWindow(window);
    HIRect frame = CGRectMake(20, 10, 200, 100);
    TXNObject o = NULL;
    OSStatus e = TXNCreateObject(&frame, kTXNWantVScrollBarMask, &o);
    printf("create %d %d\n", (int)e, o != NULL);
    if (!o) return 0;
    key(o, 'n', 0);
    printf("a key without focus [%s]\n", txt(o));
    TXNAttachObjectToWindowRef(o, window);
    TXNFocus(o, true);

    TXNOffset s0 = 99, s1 = 99;
    TXNGetSelection(o, &s0, &s1);
    Handle h = (Handle)1;
    e = TXNGetData(o, 0, 0, &h);
    ItemCount lines = 0;
    TXNGetLineCount(o, &lines);
    printf("empty size %lu sel %lu %lu empty %d data %d, %ld bytes lines %lu\n", (unsigned long)TXNDataSize(o),
           (unsigned long)s0, (unsigned long)s1, TXNIsSelectionEmpty(o), (int)e, h ? (long)GetHandleSize(h) : -1L,
           (unsigned long)lines);

    UniChar hello[11] = {'H', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd'};
    e = TXNSetData(o, kTXNUnicodeTextData, hello, sizeof(hello), 0, 0);
    TXNGetSelection(o, &s0, &s1);
    printf("set %d size %lu sel %lu %lu text [%s]\n", (int)e, (unsigned long)TXNDataSize(o), (unsigned long)s0,
           (unsigned long)s1, txt(o));
    h = NULL;
    e = TXNGetData(o, 0, 5, &h);
    {
        char t[64] = "";
        if (h) {
            CFStringRef s = CFStringCreateWithCharacters(NULL, (const UniChar *)*h, GetHandleSize(h) / 2);
            if (s) {
                CFStringGetCString(s, t, sizeof(t), kCFStringEncodingUTF8);
                CFRelease(s);
            }
        }
        printf("get %d [%s] %ld\n", (int)e, t, h ? (long)GetHandleSize(h) : -1L);
        if (h) DisposeHandle(h);
    }
    e = TXNSetData(o, kTXNTextData, " caf\x8e", 5, kTXNEndOffset, kTXNEndOffset);
    printf("set text %d size %lu text [%s]\n", (int)e, (unsigned long)TXNDataSize(o), txt(o));
    h = NULL;
    e = TXNGetDataEncoded(o, kTXNStartOffset, kTXNEndOffset, &h, kTXNTextData);
    printf("encoded text %d %ld last %02x\n", (int)e, h ? (long)GetHandleSize(h) : -1L,
           h && GetHandleSize(h) ? (unsigned char)(*h)[GetHandleSize(h) - 1] : 0);
    if (h) DisposeHandle(h);
    h = NULL;
    e = TXNGetDataEncoded(o, kTXNStartOffset, kTXNEndOffset, &h, kTXNUnicodeTextData);
    printf("encoded utxt %d %ld\n", (int)e, h ? (long)GetHandleSize(h) : -1L);
    if (h) DisposeHandle(h);
    UniChar han = 0x4E2D;
    TXNSetData(o, kTXNUnicodeTextData, &han, 2, kTXNEndOffset, kTXNEndOffset);
    h = NULL;
    TXNGetDataEncoded(o, kTXNStartOffset, kTXNEndOffset, &h, kTXNTextData);
    printf("unmappable %ld %02x\n", h ? (long)GetHandleSize(h) : -1L,
           h && GetHandleSize(h) ? (unsigned char)(*h)[GetHandleSize(h) - 1] : 0);
    if (h) DisposeHandle(h);
    e = TXNSetData(o, kTXNUnicodeTextData, NULL, 0, 16, 17);
    printf("delete %d size %lu\n", (int)e, (unsigned long)TXNDataSize(o));
    printf("null insert %d\n", (int)TXNSetData(o, kTXNUnicodeTextData, NULL, 0, 3, 3));

    e = TXNSetSelection(o, 6, 11);
    TXNGetSelection(o, &s0, &s1);
    printf("sel %d %lu %lu", (int)e, (unsigned long)s0, (unsigned long)s1);
    TXNSetSelection(o, 11, 6);
    TXNGetSelection(o, &s0, &s1);
    printf(" back %lu %lu", (unsigned long)s0, (unsigned long)s1);
    TXNSetSelection(o, 12, kTXNEndOffset);
    TXNGetSelection(o, &s0, &s1);
    printf(" end %lu %lu", (unsigned long)s0, (unsigned long)s1);
    TXNSelectAll(o);
    TXNGetSelection(o, &s0, &s1);
    printf(" all %lu %lu empty %d\n", (unsigned long)s0, (unsigned long)s1, TXNIsSelectionEmpty(o));
    TXNSetSelection(o, 0, 5);
    h = NULL;
    TXNGetData(o, kTXNUseCurrentSelection, kTXNUseCurrentSelection, &h);
    printf("get selection %ld\n", h ? (long)GetHandleSize(h) : -1L);
    if (h) DisposeHandle(h);

    {
        ItemCount runs = 0;
        TXNCountRunsInRange(o, 0, 16, &runs);
        RGBColor color = {1, 1, 1};
        TXNTypeAttributes a[3] = {{kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}},
                                  {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}},
                                  {kTXNQDFontColorAttribute, kTXNQDFontColorAttributeSize, {0}}};
        a[2].data.dataPtr = &color;
        TXNOffset rs = 99, re = 99;
        TXNDataType type = 0;
        e = TXNGetIndexedRunInfoFromRange(o, 0, 0, 16, &rs, &re, &type, 3, a);
        printf("runs %lu run %d %lu %lu %c%c%c%c size %08lx face %lu color %u %u %u\n", (unsigned long)runs, (int)e,
               (unsigned long)rs, (unsigned long)re, (char)(type >> 24), (char)(type >> 16), (char)(type >> 8),
               (char)type, (unsigned long)a[0].data.dataValue, (unsigned long)a[1].data.dataValue, color.red,
               color.green, color.blue);
    }
    {
        TXNTypeAttributes bold = {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}};
        bold.data.dataValue = 1;
        e = TXNSetTypeAttributes(o, 1, &bold, 6, 11);
        ItemCount runs = 0;
        TXNCountRunsInRange(o, 0, 16, &runs);
        TXNOffset rs = 0, re = 0;
        unsigned long face = 99;
        run_face(o, 1, 0, 16, &rs, &re, &face);
        printf("bold %d runs %lu run1 %lu %lu face %lu\n", (int)e, (unsigned long)runs, (unsigned long)rs,
               (unsigned long)re, face);
        TXNCountRunsInRange(o, 8, 16, &runs);
        run_face(o, 0, 8, 16, &rs, &re, &face);
        printf("range runs %lu run0 %lu %lu face %lu\n", (unsigned long)runs, (unsigned long)rs, (unsigned long)re,
               face);
        printf("bad index %d\n", (int)run_face(o, 5, 0, 16, &rs, &re, &face));
        TXNTypeAttributes a[2] = {{kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}}, {'zzzz', 4, {0}}};
        TXNDataType type = 0;
        e = TXNGetIndexedRunInfoFromRange(o, 0, 0, 16, &rs, &re, &type, 2, a);
        printf("bad tag %d %ld %08lx\n", (int)e, (long)a[1].data.dataValue, (unsigned long)a[0].data.dataValue);
        TXNTypeAttributes size = {kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}};
        size.data.dataValue = kTXNIncrementTypeSize;
        TXNSetTypeAttributes(o, 1, &size, 0, 5);
        TXNTypeAttributes q[1] = {{kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}}};
        TXNGetIndexedRunInfoFromRange(o, 0, 0, 5, &rs, &re, &type, 1, q);
        unsigned long inc = (unsigned long)q[0].data.dataValue;
        size.data.dataValue = kTXNDecrementTypeSize;
        TXNSetTypeAttributes(o, 1, &size, 0, 5);
        TXNSetTypeAttributes(o, 1, &size, 0, 5);
        TXNGetIndexedRunInfoFromRange(o, 0, 0, 5, &rs, &re, &type, 1, q);
        printf("size inc %08lx dec %08lx\n", inc, (unsigned long)q[0].data.dataValue);
        RGBColor red = {65535, 0, 0}, back = {1, 1, 1};
        TXNTypeAttributes c = {kTXNQDFontColorAttribute, kTXNQDFontColorAttributeSize, {0}};
        c.data.dataPtr = &red;
        TXNSetTypeAttributes(o, 1, &c, 0, 5);
        c.data.dataPtr = &back;
        TXNGetIndexedRunInfoFromRange(o, 0, 0, 5, &rs, &re, &type, 1, &c);
        printf("color %u %u %u\n", back.red, back.green, back.blue);
        TXNSetSelection(o, 6, 11);
        TXNContinuousFlags flags = 0;
        TXNTypeAttributes k[2] = {{kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}},
                                  {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}}};
        e = TXNGetContinuousTypeAttributes(o, &flags, 2, k);
        printf("continuous %d %lx %08lx %lu", (int)e, (unsigned long)(flags & 0xF), (unsigned long)k[0].data.dataValue,
               (unsigned long)k[1].data.dataValue);
        TXNSetSelection(o, 0, 16);
        flags = 0;
        TXNGetContinuousTypeAttributes(o, &flags, 2, k);
        printf(" all %lx\n", (unsigned long)(flags & 0xF));
        TXNSetSelection(o, 16, 16);
        TXNTypeAttributes italic = {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}};
        italic.data.dataValue = 2;
        e = TXNSetTypeAttributes(o, 1, &italic, 16, 16);
        key(o, '!', 0);
        unsigned long face2 = 99;
        run_face(o, 0, 16, 17, &rs, &re, &face2);
        printf("insertion %d face %lu text [%s]\n", (int)e, face2, txt(o));
    }
    {
        TXNObject m = focused_object(NULL, kTXNMonostyledTextMask);
        set_utf8(m, "abc", 0, 0);
        TXNTypeAttributes bold = {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}};
        bold.data.dataValue = 1;
        TXNSetTypeAttributes(m, 1, &bold, 1, 2);
        ItemCount runs = 0;
        TXNCountRunsInRange(m, 0, 3, &runs);
        TXNOffset rs, re;
        unsigned long face = 99;
        run_face(m, 0, 0, 3, &rs, &re, &face);
        printf("mono runs %lu face %lu\n", (unsigned long)runs, face);
        TXNDeleteObject(m);
    }

    {
        TXNControlTag tags[10] = {kTXNJustificationTag, kTXNWordWrapStateTag, kTXNIOPrivilegesTag, kTXNNoUserIOTag,
                                  kTXNSelectionStateTag, kTXNAutoIndentStateTag, kTXNTabSettingsTag,
                                  kTXNSingleLevelUndoTag, kTXNVisibilityTag, kTXNAutoScrollBehaviorTag};
        TXNControlData data[10];
        memset(data, 0x55, sizeof(data));
        e = TXNGetTXNObjectControls(NULL, 10, tags, data);
        printf("defaults %d just %lu wrap %lu io %lu nuio %lu sel %lu indent %lu tab %d %d undo %lu visb %lu sbev %lu\n",
               (int)e, data[0].uValue, data[1].uValue, data[2].uValue, data[3].uValue, data[4].uValue, data[5].uValue,
               data[6].tabValue.value, data[6].tabValue.tabType, data[7].uValue, data[8].uValue, data[9].uValue);
        TXNObject c = focused_object(NULL, 0);
        TXNControlTag t = kTXNJustificationTag;
        TXNControlData d;
        d.uValue = kTXNCenter;
        e = TXNSetTXNObjectControls(c, false, 1, &t, &d);
        TXNControlData got;
        got.uValue = 99;
        TXNGetTXNObjectControls(c, 1, &t, &got);
        unsigned long centred = got.uValue;
        d.uValue = (unsigned long)kTXNClearThisControl;
        TXNSetTXNObjectControls(c, false, 1, &t, &d);
        TXNGetTXNObjectControls(c, 1, &t, &got);
        printf("just %d %lu %lu\n", (int)e, centred, got.uValue);
        t = kTXNAutoIndentStateTag;
        d.uValue = 1;
        OSStatus a1 = TXNSetTXNObjectControls(c, false, 1, &t, &d);
        TXNControlTag t2[2] = {kTXNWordWrapStateTag, kTXNAutoIndentStateTag};
        TXNControlData d2[2];
        d2[0].uValue = kTXNNoAutoWrap;
        d2[1].uValue = 1;
        OSStatus a2 = TXNSetTXNObjectControls(c, false, 2, t2, d2);
        OSStatus a3 = TXNSetTXNObjectControls(c, false, 1, t2, d2);
        OSStatus a4 = TXNSetTXNObjectControls(c, false, 1, t2 + 1, d2 + 1);
        printf("indent %d %d, after turning wrapping off %d %d\n", (int)a1, (int)a2, (int)a3, (int)a4);
        TXNMargins in = {5, 6, 7, 8}, out = {-1, -1, -1, -1};
        t = kTXNMarginsTag;
        d.marginsPtr = &in;
        e = TXNSetTXNObjectControls(c, false, 1, &t, &d);
        got.marginsPtr = &out;
        TXNGetTXNObjectControls(c, 1, &t, &got);
        printf("margins %d %d %d %d %d\n", (int)e, out.topMargin, out.leftMargin, out.bottomMargin, out.rightMargin);
        t = 'zzzz';
        d.uValue = 1;
        printf("unknown tag %d\n", (int)TXNSetTXNObjectControls(c, false, 1, &t, &d));
        t = kTXNIOPrivilegesTag;
        d.uValue = kTXNReadOnly;
        TXNSetTXNObjectControls(c, false, 1, &t, &d);
        UniChar x = 'x';
        printf("readonly %d\n", (int)TXNSetData(c, kTXNUnicodeTextData, &x, 2, 0, 0));
        TXNDeleteObject(c);
    }

    {
        TXNObject u = focused_object(NULL, 0);
        CFStringRef name = NULL;
        printf("undo fresh %d", TXNCanUndoAction(u, &name) ? 1 : 0);
        printf(" %s", action(name));
        printf(" redo %d", TXNCanRedoAction(u, &name) ? 1 : 0);
        printf(" %s count %lu\n", action(name), (unsigned long)TXNGetChangeCount(u));
        key(u, 'x', 0);
        key(u, 'y', 0);
        name = NULL;
        Boolean can = TXNCanUndoAction(u, &name);
        printf("typed [%s] can %d %s count %lu\n", txt(u), can, action(name), (unsigned long)TXNGetChangeCount(u));
        TXNUndo(u);
        name = NULL;
        can = TXNCanRedoAction(u, &name);
        printf("undo [%s] redo %d %s count %lu\n", txt(u), can, action(name), (unsigned long)TXNGetChangeCount(u));
        TXNRedo(u);
        printf("redo [%s] count %lu\n", txt(u), (unsigned long)TXNGetChangeCount(u));
        set_utf8(u, "abc", kTXNEndOffset, kTXNEndOffset);
        name = NULL;
        can = TXNCanUndoAction(u, &name);
        printf("set data [%s] can %d %s\n", txt(u), can, action(name));
        TXNUndo(u);
        printf("undone [%s]", txt(u));
        TXNRedo(u);
        printf(" redone [%s]\n", txt(u));
        TXNSetSelection(u, 0, 0);
        key(u, 'z', 0);
        printf("typed in front [%s]", txt(u));
        TXNUndo(u);
        printf(" undone [%s]\n", txt(u));
        TXNRedo(u);
        TXNClearUndo(u);
        printf("clear undo %d\n", TXNCanUndoAction(u, NULL) ? 1 : 0);
        ItemCount changes = TXNGetChangeCount(u);
        TXNSetSelection(u, 0, 1);
        e = TXNCut(u);
        char sc[64], st[64];
        int un = scrap_text(kScrapFlavorTypeUnicode, sc, sizeof(sc));
        int tn = scrap_text(kScrapFlavorTypeText, st, sizeof(st));
        name = NULL;
        can = TXNCanUndoAction(u, &name);
        printf("cut %d [%s] scrap utxt %d %s TEXT %d %s undo %d %s redo %d count %+ld\n", (int)e, txt(u), un, sc, tn, st,
               can, action(name), TXNCanRedoAction(u, NULL) ? 1 : 0, (long)(TXNGetChangeCount(u) - changes));
        TXNSetSelection(u, kTXNEndOffset, kTXNEndOffset);
        e = TXNPaste(u);
        TXNOffset a0, a1;
        TXNGetSelection(u, &a0, &a1);
        TXNCanUndoAction(u, &name);
        printf("paste %d [%s] sel %lu %lu %s\n", (int)e, txt(u), (unsigned long)a0, (unsigned long)a1, action(name));
        TXNSetSelection(u, 0, 1);
        e = TXNClear(u);
        scrap_text(kScrapFlavorTypeUnicode, sc, sizeof(sc));
        TXNCanUndoAction(u, &name);
        printf("clear %d [%s] scrap %s %s\n", (int)e, txt(u), sc, action(name));
        TXNSetSelection(u, 0, 2);
        changes = TXNGetChangeCount(u);
        e = TXNCopy(u);
        printf("copy %d scrap %d count %+ld\n", (int)e, scrap_text(kScrapFlavorTypeUnicode, sc, sizeof(sc)),
               (long)(TXNGetChangeCount(u) - changes));
        TXNSetSelection(u, 1, 1);
        e = TXNCopy(u);
        printf("copy empty %d pastable %d\n", (int)e, TXNIsScrapPastable() ? 1 : 0);
        TXNSetSelection(u, kTXNEndOffset, kTXNEndOffset);
        OSStatus g1 = TXNBeginActionGroup(u, CFSTR("Group"));
        OSStatus g2 = TXNBeginActionGroup(u, CFSTR("Group"));
        int inside = TXNCanUndoAction(u, NULL) ? 1 : 0;
        key(u, '1', 0);
        key(u, '2', 0);
        OSStatus g3 = TXNEndActionGroup(u);
        name = NULL;
        can = TXNCanUndoAction(u, &name);
        printf("group %d %d inside %d end %d [%s] can %d", (int)g1, (int)g2, inside, (int)g3, txt(u), can);
        TXNUndo(u);
        printf(" undo [%s] end again %d\n", txt(u), (int)TXNEndActionGroup(u));
        printf("group named %s\n", action(name));
        TXNControlTag t = kTXNSingleLevelUndoTag;
        TXNControlData d;
        d.uValue = 1;
        TXNSetTXNObjectControls(u, false, 1, &t, &d);
        TXNSetSelection(u, kTXNEndOffset, kTXNEndOffset);
        key(u, 'q', 0);
        printf("single %d", TXNCanRedoAction(u, &name) ? 1 : 0);
        printf(" %s [%s]", action(name), txt(u));
        TXNUndo(u);
        printf(" [%s]", txt(u));
        TXNUndo(u);
        printf(" [%s]\n", txt(u));
        t = kTXNSingleLevelUndoTag;
        d.uValue = 0;
        TXNSetTXNObjectControls(u, false, 1, &t, &d);
        ItemCount nt = 99, ns = 99, nt1 = 99, ns1 = 99;
        TXNGetCountForActionType(u, kTXNActionCountOfTextChanges, &nt);
        TXNGetCountForActionType(u, kTXNActionCountOfStyleChanges, &ns);
        TXNSetSelection(u, 0, 0);
        key(u, 'w', 0);
        key(u, 'v', 0);
        TXNTypeAttributes bold = {kTXNQDFontStyleAttribute, kTXNQDFontStyleAttributeSize, {0}};
        bold.data.dataValue = 1;
        TXNSetTypeAttributes(u, 1, &bold, 0, 1);
        TXNCanUndoAction(u, &name);
        TXNGetCountForActionType(u, kTXNActionCountOfTextChanges, &nt1);
        TXNGetCountForActionType(u, kTXNActionCountOfStyleChanges, &ns1);
        printf("counts text %+ld style %+ld %s\n", (long)(nt1 - nt), (long)(ns1 - ns), action(name));
        TXNTypeAttributes looks[2] = {{kTXNQDFontSizeAttribute, kTXNFontSizeAttributeSize, {0}},
                                      {kTXNQDFontColorAttribute, kTXNQDFontColorAttributeSize, {0}}};
        RGBColor blue = {0, 0, 65535};
        looks[0].data.dataValue = 24 << 16;
        looks[1].data.dataPtr = &blue;
        for (int i = 0; i < 2; i++) {
            TXNSetTypeAttributes(u, 1, &looks[i], 0, 1);
            TXNCanUndoAction(u, &name);
            printf("%s %s", i ? "" : "names", action(name));
        }
        printf("\n");
        e = TXNEchoMode(u, 0x2022, kTextEncodingUnicodeDefault, true);
        TXNSelectAll(u);
        OSStatus c1 = TXNCopy(u);
        OSStatus c2 = TXNCut(u);
        printf("echo %d copy %d cut %d [%s]\n", (int)e, (int)c1, (int)c2, txt(u));
        TXNDeleteObject(u);
    }

    {
        TXNObject f = focused_object(NULL, 0);
        set_utf8(f, "the cat sat on the mat", 0, 0);
        TXNOffset ms, me;
        e = find(f, "the", 0, 0, &ms, &me);
        printf("find %d %lu %lu", (int)e, (unsigned long)ms, (unsigned long)me);
        e = find(f, "the", 0, 1, &ms, &me);
        printf(" from 1 %d %lu %lu\n", (int)e, (unsigned long)ms, (unsigned long)me);
        e = find(f, "THE", 0, 0, &ms, &me);
        printf("find case %d %lx %lx", (int)e, (unsigned long)ms, (unsigned long)me);
        e = find(f, "THE", kTXNIgnoreCaseMask, 0, &ms, &me);
        printf(" ignore %d %lu %lu\n", (int)e, (unsigned long)ms, (unsigned long)me);
        e = find(f, "at", kTXNEntireWordMask, 0, &ms, &me);
        printf("find word at %d", (int)e);
        e = find(f, "on", kTXNEntireWordMask, 0, &ms, &me);
        printf(" on %d %lu %lu\n", (int)e, (unsigned long)ms, (unsigned long)me);
        UniChar mat[3] = {'m', 'a', 't'};
        TXNMatchTextRecord m = {mat, sizeof(mat), kTextEncodingUnicodeDefault};
        e = TXNFind(f, &m, kTXNUnicodeTextData, 0, kTXNStartOffset, kTXNEndOffset, NULL, 0, &ms, &me);
        TXNOffset a0, a1;
        TXNGetSelection(f, &a0, &a1);
        printf("find unicode %d %lu %lu sel %lu %lu\n", (int)e, (unsigned long)ms, (unsigned long)me,
               (unsigned long)a0, (unsigned long)a1);
        TXNDeleteObject(f);
    }

    {
        TXNObject k = focused_object(NULL, 0);
        set_utf8(k, "ab", 0, 0);
        TXNOffset a0, a1;
        TXNSetSelection(k, 1, 1);
        key(k, 'X', 0);
        printf("keys [%s]", txt(k));
        key(k, 0x08, 0);
        TXNGetSelection(k, &a0, &a1);
        printf(" [%s] %lu", txt(k), (unsigned long)a0);
        key(k, 0x7F, 0);
        TXNGetSelection(k, &a0, &a1);
        printf(" [%s] %lu", txt(k), (unsigned long)a0);
        key(k, 0x1C, 0);
        TXNGetSelection(k, &a0, &a1);
        printf(" %lu", (unsigned long)a0);
        key(k, 0x0D, 0);
        ItemCount n = 0;
        TXNGetLineCount(k, &n);
        printf(" [%s] lines %lu", txt(k), (unsigned long)n);
        key(k, 0x09, 0);
        printf(" [%s]", txt(k));
        key(k, 'c', cmdKey);
        key(k, 0x02, 0);
        printf(" ignored [%s]\n", txt(k));
        set_utf8(k, "a\rb\r", kTXNStartOffset, kTXNEndOffset);
        TXNGetLineCount(k, &n);
        printf("lines trailing %lu\n", (unsigned long)n);
        TXNDeleteObject(k);
    }

    {
        int ok = 1;
        TXNOffset offsets[3] = {0, 5, 11};
        for (int i = 0; i < 3; i++) {
            HIPoint pt = {-1, -1};
            TXNOffset back = 99;
            if (TXNOffsetToHIPoint(o, offsets[i], &pt) != noErr || TXNPointToOffset(o, (Point){pt.y, pt.x}, &back) != noErr ||
                back != offsets[i])
                ok = 0;
        }
        printf("roundtrip %d\n", ok);
        Point far = {5000, 5000};
        TXNOffset off = 0;
        printf("outside %d", (int)TXNPointToOffset(o, far, &off));
        far.h = 100;
        printf(" below the text %d %lu\n", (int)TXNPointToOffset(o, far, &off), (unsigned long)off);
        SInt32 dv = 10, dh = 10;
        e = TXNScroll(o, kTXNScrollUnitsInPixels, kTXNScrollUnitsInPixels, &dv, &dh);
        printf("scroll %d %ld %ld\n", (int)e, (long)dv, (long)dh);
        printf("rects");
        hirect("view", o, kTXNViewRectKey);
        hirect("vbar", o, kTXNVerticalScrollBarRectKey);
        HIRect dest = CGRectZero;
        TXNGetHIRect(o, kTXNDestinationRectKey, &dest);
        printf(" dest %d %d %d\n", (int)dest.origin.x, (int)dest.origin.y, (int)dest.size.width);
        TXNResizeFrame(o, 300, 150, 0);
        printf("resize");
        hirect("view", o, kTXNViewRectKey);
        TXNGetHIRect(o, kTXNDestinationRectKey, &dest);
        printf(" dest %d\n", (int)dest.size.width);
        TXNSetFrameBounds(o, 10, 20, 60, 120, 0);
        printf("bounds");
        hirect("view", o, kTXNViewRectKey);
        TXNGetHIRect(o, kTXNDestinationRectKey, &dest);
        printf(" dest %d\n", (int)dest.size.width);
    }

    {
        CFDataRef d1 = NULL, d2 = NULL, d3 = NULL;
        OSStatus f1 = TXNFlattenObjectToCFDataRef(o, kTXNUnicodeTextData, &d1);
        OSStatus f2 = TXNFlattenObjectToCFDataRef(o, kTXNTextData, &d2);
        OSStatus f3 = TXNFlattenObjectToCFDataRef(o, 'zzzz', &d3);
        printf("flatten %d %ld %d %ld %d\n", (int)f1, d1 ? (long)CFDataGetLength(d1) : -1L, (int)f2,
               d2 ? (long)CFDataGetLength(d2) : -1L, (int)f3);
        if (d1) CFRelease(d1);
        if (d2) CFRelease(d2);
        if (d3) CFRelease(d3);
    }

    {
        char path[1024], content[512];
        int bytes = 0;
        snprintf(path, sizeof(path), "%smlte-out.txt", base);
        remove(path);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
        const void *keys[2] = {kTXNDataOptionDocumentTypeKey, kTXNDataOptionCharacterEncodingKey};
        CFStringEncoding utf8 = kCFStringEncodingUTF8;
        CFNumberRef num = CFNumberCreate(NULL, kCFNumberSInt32Type, &utf8);
        const void *values[2] = {kTXNPlainTextDocumentType, num};
        CFDictionaryRef opts = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                                                  &kCFTypeDictionaryValueCallBacks);
        printf("write without a file %d\n", (int)TXNWriteRangeToCFURL(o, kTXNStartOffset, kTXNEndOffset, opts, NULL, url));
        FILE *made = fopen(path, "wb");
        if (made) fclose(made);
        e = TXNWriteRangeToCFURL(o, kTXNStartOffset, kTXNEndOffset, opts, NULL, url);
        file_text(path, content, sizeof(content), &bytes);
        const char *text = content;
        while (!strncmp(text, "\xEF\xBB\xBF", 3)) text += 3;
        printf("write %d [%s] marked as UTF-8 %d\n", (int)e, text, text > content);
        made = fopen(path, "wb");
        if (made) {
            fputs("\xEF\xBB\xBFHello caf\u00e9", made);
            fclose(made);
        }
        TXNObject r = focused_object(NULL, 0);
        CFDictionaryRef attrs = (CFDictionaryRef)1;
        e = TXNReadFromCFURL(r, kTXNStartOffset, kTXNEndOffset, opts, url, &attrs);
        printf("read %d [%s] attrs %d\n", (int)e, txt(r), attrs == NULL);
        char gone[1024];
        snprintf(gone, sizeof(gone), "%smlte-missing.txt", base);
        remove(gone);
        CFURLRef missing = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)gone, strlen(gone), false);
        printf("read missing %d\n", (int)TXNReadFromCFURL(r, kTXNStartOffset, kTXNEndOffset, opts, missing, NULL));
        made = fopen(path, "wb");
        if (made) {
            fputs("Other", made);
            fclose(made);
        }
        printf("revert to the changed file %d [%s]\n", (int)TXNRevert(r), txt(r));
        CFRelease(missing);
        CFRelease(opts);
        CFRelease(num);
        CFRelease(url);

        TXNDeleteObject(r);

        snprintf(path, sizeof(path), "%smlte-in.txt", base);
        FILE *fp = fopen(path, "wb");
        if (fp) {
            fputs("From file", fp);
            fclose(fp);
        }
        FSSpec spec;
        memset(&spec, 0, sizeof(spec));
        spec_for(path, &spec);
        Rect qr = {0, 0, 100, 200};
        TXNObject n = NULL;
        TXNFrameID fid = 99;
        e = TXNNewObject(&spec, window, &qr, 0, kTXNTextEditStyleFrameType, kTXNTextFile, kTXNSystemDefaultEncoding, &n,
                         &fid, 0);
        printf("newobject %d [%s] frame %lu\n", (int)e, n ? txt(n) : "-", (unsigned long)fid);
        TXNObject bad = (TXNObject)1;
        e = TXNNewObject(&spec, window, &qr, 0, kTXNPageFrameType, kTXNTextFile, kTXNSystemDefaultEncoding, &bad, &fid,
                         0);
        printf("newobject frame type %d %d\n", (int)e, bad == (TXNObject)1);
        if (n) {
            snprintf(path, sizeof(path), "%smlte-saved.txt", base);
            fp = fopen(path, "wb");
            if (fp) fclose(fp);
            FSSpec saved;
            memset(&saved, 0, sizeof(saved));
            spec_for(path, &saved);
            SInt16 ref = 0;
            OSStatus oe = FSpOpenDF(&saved, fsRdWrPerm, &ref);
            TXNFocus(n, true);
            TXNSetSelection(n, 0, 0);
            key(n, 'Z', 0);
            TXNSetData(n, kTXNUnicodeTextData, NULL, 0, 0, 1);
            OSStatus se = oe == noErr ? TXNSave(n, kTXNTextFile, 0, kTXNSystemDefaultEncoding, &saved, ref, 0) : oe;
            if (oe == noErr) FSClose(ref);
            file_text(path, content, sizeof(content), &bytes);
            printf("save %d bytes %d [%s] count %lu\n", (int)se, bytes, content,
                   (unsigned long)TXNGetChangeCount(n));
            TXNSetSelection(n, 0, 0);
            key(n, 'Y', 0);
            e = TXNRevert(n);
            printf("revert file %d [%s]\n", (int)e, txt(n));
            TXNDeleteObject(n);
        }
    }

    printf("pict %d\n", (int)TXNSetData(o, kTXNPictureData, "0123456789", 10, kTXNEndOffset, kTXNEndOffset));

    {
        GWorldPtr gw = NULL;
        Rect gr = {0, 0, 100, 200};
        NewGWorld(&gw, 32, &gr, NULL, NULL, 0);
        CGrafPtr savedPort;
        GDHandle savedDevice;
        GetGWorld(&savedPort, &savedDevice);
        if (gw) {
            SetGWorld(gw, NULL);
            EraseRect(&gr);
            Rect box = {10, 10, 60, 210};
            TXNTextBoxOptionsData opts = {kTXNDontDrawTextMask, 0, 0, 0, NULL};
            e = TXNDrawCFStringTextBox(CFSTR("Hi"), &box, NULL, &opts);
            printf("textbox %d %d %d %d\n", (int)e, box.top == 10 && box.left == 10,
                   box.right > box.left && box.right < 210, box.bottom > box.top && box.bottom < 60);
            Rect fixed = {10, 10, 60, 210};
            opts.optionTags = kTXNDontDrawTextMask | kTXNDontUpdateBoxRectMask;
            e = TXNDrawCFStringTextBox(CFSTR("Hi"), &fixed, NULL, &opts);
            printf("textbox fixed %d %d %d %d %d\n", (int)e, fixed.top, fixed.left, fixed.bottom, fixed.right);

            HIRect df = CGRectMake(0, 0, 100, 50);
            TXNObject d = NULL;
            TXNCreateObject(&df, 0, &d);
            OSStatus ae = TXNAttachObjectToWindow(d, (GWorldPtr)gw, false);
            TXNBackground bg;
            bg.bgType = kTXNBackgroundTypeRGB;
            bg.bg.color.red = 0;
            bg.bg.color.green = 65535;
            bg.bg.color.blue = 0;
            OSStatus be = TXNSetBackground(d, &bg);
            TXNDraw(d, NULL);
            PixMapHandle pm = GetGWorldPixMap(gw);
            unsigned char *pixels = (unsigned char *)GetPixBaseAddr(pm);
            long rowBytes = GetPixRowBytes(pm);
            unsigned char *in = pixels + 25 * rowBytes + 80 * 4;
            unsigned char *outside = pixels + 75 * rowBytes + 150 * 4;
            printf("draw %d %d inside %02x%02x%02x outside %02x%02x%02x\n", (int)ae, (int)be, in[1], in[2], in[3],
                   outside[1], outside[2], outside[3]);
            bg.bgType = 99;
            printf("background bad %d\n", (int)TXNSetBackground(d, &bg));
            TXNDeleteObject(d);
            SetGWorld(savedPort, savedDevice);
            DisposeGWorld(gw);
        } else {
            printf("no gworld\n");
        }
    }

    {
        HIViewRef view = NULL;
        HIRect vr = CGRectMake(0, 0, 100, 100);
        e = HITextViewCreate(&vr, 0, 0, &view);
        TXNObject t = view ? HITextViewGetTXNObject(view) : NULL;
        WindowRef w = NULL;
        Rect wr = {100, 100, 300, 400};
        CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &wr, &w);
        printf("textview %d %d attach %d\n", (int)e, t != NULL, t ? (int)TXNAttachObjectToWindowRef(t, w) : 0);
        if (view) CFRelease(view);

        TXNObject a = NULL;
        TXNCreateObject(NULL, 0, &a);
        e = TXNAttachObjectToWindowRef(a, w);
        HIObjectRef target = NULL;
        TXNGetEventTarget(a, &target);
        printf("attach %d window %d attached %d target %d\n", (int)e, TXNGetWindowRef(a) == w,
               TXNIsObjectAttachedToWindow(a) ? 1 : 0, target == (HIObjectRef)w);
        EventRef ev = NULL;
        UniChar q = 'Q';
        CreateEvent(NULL, kEventClassTextInput, kEventTextInputUnicodeForKeyEvent, GetCurrentEventTime(), 0, &ev);
        SetEventParameter(ev, kEventParamTextInputSendText, typeUnicodeText, sizeof(q), &q);
        EventRef raw = NULL;
        char letter = 'Q';
        UInt32 code = 12, none = 0;
        CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, GetCurrentEventTime(), 0, &raw);
        SetEventParameter(raw, kEventParamKeyMacCharCodes, typeChar, 1, &letter);
        SetEventParameter(raw, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
        SetEventParameter(raw, kEventParamKeyModifiers, typeUInt32, sizeof(none), &none);
        SetEventParameter(ev, kEventParamTextInputSendKeyboardEvent, typeEventRef, sizeof(raw), &raw);
        SendEventToEventTarget(ev, GetWindowEventTarget(w));
        printf("text event unfocused [%s]\n", txt(a));
        TXNFocus(a, true);
        e = SendEventToEventTarget(ev, GetWindowEventTarget(w));
        printf("text event focused %d [%s]\n", (int)e, txt(a));
        e = TXNSetCommandEventSupport(a, kTXNSupportEditCommandProcessing);
        HICommand cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.commandID = kHICommandSelectAll;
        EventRef ce = NULL;
        CreateEvent(NULL, kEventClassCommand, kEventCommandProcess, GetCurrentEventTime(), 0, &ce);
        SetEventParameter(ce, kEventParamDirectObject, typeHICommand, sizeof(cmd), &cmd);
        TXNSetSelection(a, 0, 0);
        OSStatus pe = SendEventToEventTarget(ce, GetWindowEventTarget(w));
        TXNOffset a0 = 9, a1 = 9;
        TXNGetSelection(a, &a0, &a1);
        TXNCommandEventSupportOptions support = 99;
        TXNGetCommandEventSupport(a, &support);
        printf("command %d %lu %d sel %lu %lu\n", (int)e, (unsigned long)support, (int)pe, (unsigned long)a0,
               (unsigned long)a1);
        printf("command font %d\n", (int)TXNSetCommandEventSupport(a, kTXNSupportFontCommandUpdating));
        printf("spell %d\n", (int)TXNSetSpellCheckAsYouType(a, true));
        e = TXNAttachObjectToWindowRef(a, NULL);
        SendEventToEventTarget(ev, GetWindowEventTarget(w));
        printf("detach %d window %d [%s]\n", (int)e, TXNGetWindowRef(a) != NULL, txt(a));
        ReleaseEvent(raw);
        ReleaseEvent(ev);
        ReleaseEvent(ce);
        TXNDeleteObject(a);
        DisposeWindow(w);
    }

    printf("upp %d\n", (NewTXNScrollInfoUPP)(scroll_proc) == scroll_proc);
    (InvokeTXNScrollInfoUPP)(7, 9, kTXNVertical, 77, scroll_proc);
    printf("public scrap %d\n", (int)TXNConvertToPublicScrap());
    TXNDeleteObject(o);
    {
        char name[64] = "?";
        CFStringGetCString(kTXNActionTyping, name, sizeof(name), kCFStringEncodingUTF8);
        printf("action name %s\n", name);
    }
    {
        TXNObject p = focused_object(NULL, 0);
        printf("print %d %d\n", (int)TXNPageSetup(p), (int)TXNPrint(p));
        char path[1024];
        snprintf(path, sizeof(path), "%smlte-out.rtf", base);
        FILE *made = fopen(path, "wb");
        if (made) {
            fputs("{\\rtf1\\ansi{\\fonttbl\\f0\\fnil Geneva;}\\f0\\fs24 some \\b bold\\b0  text}", made);
            fclose(made);
        }
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
        const void *keys[1] = {kTXNDataOptionDocumentTypeKey}, *values[1] = {kTXNRTFDocumentType};
        CFDictionaryRef options =
            CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        e = TXNReadFromCFURL(p, kTXNStartOffset, kTXNEndOffset, options, url, NULL);
        ItemCount runs = 0;
        TXNCountRunsInRange(p, kTXNStartOffset, kTXNEndOffset, &runs);
        TXNOffset rs = 0, re = 0;
        unsigned long face = 99;
        run_face(p, 1, kTXNStartOffset, kTXNEndOffset, &rs, &re, &face);
        printf("rtf read %d [%s] runs %lu run1 %lu %lu face %lu\n", (int)e, txt(p), (unsigned long)runs,
               (unsigned long)rs, (unsigned long)re, face);
        e = TXNWriteRangeToCFURL(p, 5, 9, options, NULL, url);
        TXNReadFromCFURL(p, kTXNStartOffset, kTXNEndOffset, options, url, NULL);
        printf("rtf written %d [%s]\n", (int)e, txt(p));
    }
    return 0;
}
