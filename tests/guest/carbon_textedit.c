// sdk: 10.6
// Monostyled TextEdit (docs/specs/carbon-dialogs.md, Phase 1, "TextEdit"). Expected results come
// from documentation only:
// - Inside Macintosh: Text (1993), ch. 2: TENew ("The txSize field is set to the value of the
//   current graphics port's text size", lineHeight "corresponds to the ascent plus descent for the
//   font and leading", fontAscent "corresponds to the ascent of the font"); hText "Initially, it
//   points to a zero-length block"; TEGetStyleHandle "returns NIL when used with a monostyled edit
//   record"; TESetText ("The selection range is set to an insertion point at the end of the
//   incorporated text"); TEGetText "doesn't make a copy"; TESetSelect ("If selEnd is anywhere
//   beyond the last character of the text, TESetSelect uses the first position past the last
//   character"); TEKey ("replaces the selection range ... positions the insertion point just past
//   the inserted character"; backspace deletes "the selection range or the character immediately
//   before the insertion point"); caret movement ("When the caret is positioned on the first line
//   ... Up Arrow key, TextEdit moves the caret to the beginning of the text on that line"; "the
//   caret moves up by one line"); TEDelete; TECut, TECopy, TEPaste and the private scrap ("if the
//   selection range is an insertion point, TECopy empties the TextEdit private scrap"; TEPaste "If
//   the private scrap is empty, TEPaste deletes the selection range"); TEToScrap, TEFromScrap;
//   TESetScrapLength; crOnly ("If crOnly is negative, new lines are specified explicitly by Return
//   characters only"); TECalText; TEGetHeight; TEGetPoint ("In the case of an offset being equal to
//   a line end, which is also the start of the next line, TEGetPoint returns a point corresponding
//   to the line start of the next line"); TEScroll ("The destination rectangle is offset by the
//   amount scrolled"); TEPinScroll; TEAutoView and TESelView ("If automatic scrolling is disabled,
//   TESelView has no effect"); TEFeatureFlag ("The effect is the same" as TEAutoView);
//   TESetAlignment; TEActivate and TEDeactivate; TEClick (Shift extends; drags extend "a character
//   at a time"; "In the case of a double-click, the word where the cursor is positioned becomes the
//   selection range"; the click loop "is called repeatedly ... as long as the mouse button is held
//   down"; "Returning FALSE from your click loop routine ... aborts TEClick"); TETextBox and
//   TEUpdate draw only inside their rectangles; the end-of-line hook ("The default routine compares
//   a given character with $0D").
// - Line breaking is docs/specs/text-drawing.md's StyledLineBreak per line; positions are
//   TextWidth's (relations only, never pixel numbers).
// - Decisions of docs/specs/carbon-dialogs.md, marked "(decision)" below: forward delete, TEInsert's
//   selection, arrow keys on a range, TEGetPoint's vertical position, TEPinScroll's exact limit,
//   the hilite region, TEFeatureFlag's result for set and clear.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"
#include "carbon_ui_input.h"
#include "qd_check.h"

#define F(te, field, none) ((te) ? (long)(**(te)).field : (long)(none))

static void sel(const char *label, TEHandle te)
{
    printf("%s %ld %ld\n", label, F(te, selStart, -1), F(te, selEnd, -1));
}

static void text(const char *label, TEHandle te)
{
    char out[256];
    dt_handle_text(te ? (**te).hText : NULL, F(te, teLength, 0), out, sizeof(out));
    printf("%s \"%s\" length %ld\n", label, out, F(te, teLength, -1));
}

static void lines(const char *label, TEHandle te)
{
    printf("%s nLines %ld starts", label, F(te, nLines, -1));
    long n = F(te, nLines, -1);
    for (long k = 0; te && k <= n && k < 8; ++k) printf(" %d", (**te).lineStarts[k]);
    printf("\n");
}

/* Pixels that are not white inside (inside = 1) or outside (0) a rectangle of a 120 x 60 GWorld. */
static int changed(GWorldPtr gw, const Rect *r, int inside)
{
    int n = 0;
    for (int v = 0; v < 60; ++v)
        for (int h = 0; h < 120; ++h) {
            int in = v >= r->top && v < r->bottom && h >= r->left && h < r->right;
            if (in == inside && qd_rgb(gw, h, v) != 0xFFFFFF) ++n;
        }
    return n;
}

/* The box around the pixels that are not white. */
static Rect ink(GWorldPtr gw)
{
    Rect r = {60, 120, 0, 0};
    for (short v = 0; v < 60; ++v)
        for (short h = 0; h < 120; ++h) {
            if (qd_rgb(gw, h, v) == 0xFFFFFF) continue;
            if (v < r.top) r.top = v;
            if (v >= r.bottom) r.bottom = v + 1;
            if (h < r.left) r.left = h;
            if (h >= r.right) r.right = h + 1;
        }
    return r;
}

static Rect box_ink(GWorldPtr gw, const char *text, short w, short just)
{
    Rect box = {5, 10, 55, (short)(10 + w)};
    qd_fill(gw, 0xFFFFFF);
    TETextBox(text, (long)strlen(text), &box, just);
    return ink(gw);
}

static short width(const char *s, int n) { return TextWidth(s, 0, (short)n); }

static int loop_calls;
static Boolean loop_result = true;
static pascal Boolean click_loop(TEPtr p)
{
    (void)p;
    ++loop_calls;
    return loop_result;
}

static int eol_calls;
static pascal Boolean semicolon_eol(char c, TEPtr p, TEHandle h)
{
    (void)p;
    (void)h;
    ++eol_calls;
    return c == ';' || c == 0x0D;
}

static int draw_calls;
static pascal void count_draws(unsigned short offset, unsigned short length, void *buffer, TEPtr p, TEHandle h)
{
    (void)offset;
    (void)length;
    (void)buffer;
    (void)p;
    (void)h;
    ++draw_calls;
}

static WindowRef w;

/* Not a double-click with the click before. */
static void drag(TEHandle te, short from, short over, short to, short y)
{
    Point a = dt_global(w, from, y), b = dt_global(w, over, y), c = dt_global(w, to, y), at = {y, from};
    for (UInt32 end = TickCount() + GetDblTime() + 6; TickCount() < end;) usleep(20000);
    ui_press(a.h, a.v);
    ui_step(kEventMouseDragged, b.h, b.v);
    ui_step(kEventMouseDragged, c.h, c.v);
    ui_step(kEventMouseUp, c.h, c.v);
    ui_run();
    TEClick(at, false, te);
    ui_end();
}

int main(void)
{
    w = ui_window(kDocumentWindowClass, 0, 100, 100, 400, 500, 'W');
    ShowWindow(w);
    SelectWindow(w);
    SetPortWindowPort(w);
    ui_ready();
    TextFont(kFontIDGeneva);
    TextSize(12);
    TextFace(0);
    FontInfo fi = {0, 0, 0, 0};
    GetFontInfo(&fi);
    short lh = (short)(fi.ascent + fi.descent + fi.leading);

    Rect dest = {10, 10, 200, 12 + width("aaaa aaaa", 9)};
    Rect view = dest;
    TEHandle te = TENew(&dest, &view);
    printf("TENew %d\n", te != NULL);
    printf("txFont %d, txSize %d, txFace %d\n", F(te, txFont, -1) == kFontIDGeneva, F(te, txSize, -1) == 12,
           (int)F(te, txFace, -1));
    printf("lineHeight is ascent+descent+leading %d, fontAscent is ascent %d\n", F(te, lineHeight, -1) == lh,
           F(te, fontAscent, -1) == fi.ascent);
    printf("dest and view as given %d %d, inPort is the port %d\n",
           te && (**te).destRect.right == dest.right && (**te).destRect.top == 10,
           te && (**te).viewRect.bottom == 200, te && (**te).inPort == (GrafPtr)GetWindowPort(w));
    printf("teLength %ld, hText size %ld, just %ld, active %ld\n", F(te, teLength, -1),
           te && (**te).hText ? (long)GetHandleSize((**te).hText) : -1L, F(te, just, -9), F(te, active, -1));
    printf("monostyled style handle NULL %d\n", te ? TEGetStyleHandle(te) == NULL : -1);
    sel("new selection", te);

    TESetText("aaaa aaaa aaaa", 14, te);
    text("set text", te);
    sel("selection after set text", te);
    printf("TEGetText is hText %d\n", te && (Handle)TEGetText(te) == (**te).hText);
    lines("wrapped at the space that fits", te);
    printf("TEGetHeight(2,1) is 2 lines %d, (1,1) is 1 line %d\n", te && TEGetHeight(2, 1, te) == 2 * lh,
           te && TEGetHeight(1, 1, te) == lh);

    if (te) (**te).destRect.right = (short)(12 + width("aaaa aaa", 8));
    TECalText(te);
    lines("narrower after TECalText", te);
    if (te) (**te).destRect.right = (short)(12 + width("aaaaaaa", 7));
    TESetText("aaaaaaaaaaaaaaaaaaaa", 20, te);
    lines("a word longer than the line breaks at the character", te);
    if (te) (**te).crOnly = -1;
    TESetText("aaaa aaaa aaaa\raa", 17, te);
    lines("crOnly -1 breaks at Returns only", te);
    if (te) (**te).crOnly = 0;
    if (te) (**te).destRect.right = (short)(12 + width("aaaa aaaa", 9));
    TESetText("aaaa aaaa aaaa", 14, te);

    TESetSelect(0, 5, te);
    sel("TESetSelect 0 5", te);
    TESetSelect(3, 1000, te);
    sel("TESetSelect 3 1000", te);
    TESetSelect(0, 4, te);
    TEKey('X', te);
    text("typed over 0..4", te);
    sel("after typing", te);
    TEKey(0x08, te);
    text("backspace", te);
    sel("after backspace", te);
    TEKey(0x08, te);
    text("backspace at 0 changes nothing", te);
    TESetSelect(5, 9, te);
    TEKey(0x08, te);
    text("backspace over a range", te);
    sel("after deleting the range", te);
    TESetText("aaaa aaaa aaaa", 14, te);
    TESetSelect(4, 4, te);
    TEKey(0x7F, te);
    text("forward delete (decision)", te);
    TESetText("aaaa aaaa aaaa", 14, te);

    TESetSelect(3, 3, te);
    TEKey(0x1D, te);
    sel("right arrow from 3", te);
    TEKey(0x1C, te);
    TEKey(0x1C, te);
    sel("left arrow twice", te);
    TEKey(0x1E, te);
    sel("up arrow on the first line", te);
    TESetSelect(12, 12, te);
    TEKey(0x1E, te);
    sel("up arrow from 12 keeps the column", te);
    TEKey(0x1F, te);
    sel("down arrow back", te);
    TEKey(0x1F, te);
    sel("down arrow on the last line", te);
    TESetSelect(2, 7, te);
    TEKey(0x1C, te);
    sel("left arrow on a range collapses to its start (decision)", te);
    TESetSelect(2, 7, te);
    TEKey(0x1D, te);
    sel("right arrow on a range collapses to its end (decision)", te);

    TESetText("ab", 2, te);
    TESetSelect(1, 1, te);
    TEKey(0x0D, te);
    lines("Return starts a line", te);
    TESetText("ab\r", 3, te);
    lines("the empty line after the last Return is not counted", te);
    Point after = TEGetPoint(3, te);
    printf("but the end of the text is on it %d\n", after.h == 11 && after.v == 10 + 2 * lh);
    TESetText("", 0, te);
    lines("no text", te);
    TESetText("Hello", 5, te);
    TESetSelect(0, 0, te);
    TEInsert("Say ", 4, te);
    text("TEInsert", te);
    sel("TEInsert keeps the selected characters (decision)", te);
    TESetSelect(0, 4, te);
    TEDelete(te);
    text("TEDelete", te);
    sel("after TEDelete", te);

    TESetText("copy this", 9, te);
    TESetSelect(5, 9, te);
    TECopy(te);
    char out[64];
    dt_handle_text(TEScrapHandle(), TEGetScrapLength(), out, sizeof(out));
    printf("TECopy: scrap \"%s\" length %ld, text kept %ld\n", out, TEGetScrapLength(), F(te, teLength, -1));
    printf("TEGetScrapHandle is TEScrapHandle %d\n", TEGetScrapHandle() == TEScrapHandle());
    TESetSelect(0, 5, te);
    TECut(te);
    dt_handle_text(TEScrapHandle(), TEGetScrapLength(), out, sizeof(out));
    printf("TECut: scrap \"%s\"\n", out);
    text("after TECut", te);
    sel("selection after TECut", te);
    TESetSelect(4, 4, te);
    TEPaste(te);
    text("TEPaste", te);
    sel("insertion point after the pasted text", te);
    TESetSelect(2, 2, te);
    TECopy(te);
    printf("TECopy of an insertion point empties the scrap: length %ld\n", TEGetScrapLength());
    TESetSelect(0, 2, te);
    TEPaste(te);
    text("TEPaste with an empty scrap changes nothing", te);

    ClearCurrentScrap();
    TESetText("desk", 4, te);
    TESetSelect(0, 4, te);
    TECopy(te);
    OSErr err = TEToScrap();
    ScrapRef scrap = NULL;
    GetCurrentScrap(&scrap);
    Size size = 0;
    OSStatus got = GetScrapFlavorSize(scrap, kScrapFlavorTypeText, &size);
    printf("TEToScrap %d, desk scrap TEXT %d size %ld\n", (int)err, (int)got, (long)size);
    ClearCurrentScrap();
    GetCurrentScrap(&scrap);
    PutScrapFlavor(scrap, kScrapFlavorTypeText, kScrapFlavorMaskNone, 3, "xyz");
    err = TEFromScrap();
    dt_handle_text(TEScrapHandle(), TEGetScrapLength(), out, sizeof(out));
    printf("TEFromScrap %d, private scrap \"%s\"\n", (int)err, out);
    TESetScrapLength(2);
    printf("TESetScrapLength 2: %ld\n", TEGetScrapLength());
    Handle mine = NewHandle(0);
    Handle previous = TEScrapHandle();
    TESetScrapHandle(mine);
    printf("TESetScrapHandle: TEScrapHandle is it %d\n", TEScrapHandle() == mine);
    TESetScrapHandle(previous);

    TESetText("aaaa aaaa aaaa", 14, te);
    Point p0 = TEGetPoint(0, te), p3 = TEGetPoint(3, te), p10 = TEGetPoint(10, te), p12 = TEGetPoint(12, te);
    printf("TEGetPoint(0).h is one pixel inside the left edge %d\n", p0.h == 11);
    printf("TEGetPoint(3).h - (0).h is TextWidth of 3 %d\n", p3.h - p0.h == width("aaa", 3));
    printf("TEGetPoint at a line end is the next line's start: h %d, one line lower %d\n", p10.h == 11,
           p10.v - p0.v == lh);
    printf("TEGetPoint(0).v is the line's bottom %d\n", p0.v == 10 + lh);
    Point *points[4] = {&p0, &p3, &p10, &p12};
    for (int k = 0; k < 4; ++k) points[k]->v -= 1;
    printf("TEGetOffset of a point one pixel above TEGetPoint: 0 %d, 3 %d, 10 %d, 12 %d\n", TEGetOffset(p0, te),
           TEGetOffset(p3, te), TEGetOffset(p10, te), TEGetOffset(p12, te));
    Point below = {(short)(10 + 10 * lh), 10}, above = {5, 40};
    printf("TEGetOffset below the text is its end %d, above it its start %d\n", TEGetOffset(below, te),
           TEGetOffset(above, te));

    TESetAlignment(teCenter, te);
    printf("TESetAlignment center: just %ld\n", F(te, just, -9));
    TESetAlignment(teFlushDefault, te);
    TEActivate(te);
    printf("TEActivate: active %d\n", F(te, active, 0) != 0);
    TEDeactivate(te);
    printf("TEDeactivate: active %ld\n", F(te, active, -1));
    TEActivate(te);

    printf("TEFeatureFlag autoscroll test %d\n", TEFeatureFlag(teFAutoScroll, teBitTest, te));
    TEAutoView(true, te);
    printf("after TEAutoView(true) the flag is %d\n", TEFeatureFlag(teFAutoScroll, teBitTest, te));
    printf("TEFeatureFlag set returns the old state (decision) %d\n", TEFeatureFlag(teFOutlineHilite, teBitSet, te));
    printf("outline hilite test %d\n", TEFeatureFlag(teFOutlineHilite, teBitTest, te));
    printf("TEFeatureFlag clear returns the old state (decision) %d\n",
           TEFeatureFlag(teFOutlineHilite, teBitClear, te));
    printf("outline hilite test %d\n", TEFeatureFlag(teFOutlineHilite, teBitTest, te));

    if (te) (**te).viewRect.bottom = (short)(10 + lh);
    TEPinScroll(0, -1000, te);
    printf("TEPinScroll up stops with the last line at the view's bottom (decision) %d\n",
           te && (**te).destRect.top == 10 + lh - 2 * lh);
    TEPinScroll(0, 1000, te);
    printf("TEPinScroll down stops at the view's top (decision) %d\n", te && (**te).destRect.top == 10);
    TEScroll(0, (short)-lh, te);
    printf("TEScroll moves the destination: top %d, view kept %d\n", te && (**te).destRect.top == 10 - lh,
           te && (**te).viewRect.top == 10);
    TEScroll(0, lh, te);
    TESetSelect(12, 12, te);
    TEAutoView(false, te);
    TESelView(te);
    printf("TESelView with auto view off does nothing %d\n", te && (**te).destRect.top == 10);
    TEAutoView(true, te);
    TESelView(te);
    Point caret = TEGetPoint(12, te);
    printf("TESelView scrolls the selection into view %d\n",
           te && caret.v - lh >= (**te).viewRect.top - 1 && caret.v <= (**te).viewRect.bottom + 1);
    if (te) {
        (**te).viewRect = view;
        OffsetRect(&(**te).destRect, 0, (short)(10 - (**te).destRect.top));
    }

    RgnHandle hilite = NewRgn();
    TESetSelect(0, 4, te);
    OSErr hr = TEGetHiliteRgn(hilite, te);
    Rect hb = {0, 0, 0, 0};
    GetRegionBounds(hilite, &hb);
    printf("TEGetHiliteRgn %d: the selection's box on line 1 %d\n", (int)hr,
           hb.top == 10 && hb.bottom == 10 + lh && hb.left == 11 && hb.right == 11 + width("aaaa", 4));
    TESetSelect(0, 12, te);
    TEGetHiliteRgn(hilite, te);
    GetRegionBounds(hilite, &hb);
    printf("a line selected to its end reaches both edges of the destination %d\n",
           hb.left == 10 && hb.right == dest.right && hb.bottom == 10 + 2 * lh);
    TESetSelect(2, 2, te);
    TEGetHiliteRgn(hilite, te);
    printf("hilite region of an insertion point empty %d\n", EmptyRgn(hilite));
    DisposeRgn(hilite);

    short x2 = (short)(11 + width("aa", 2)), x5 = (short)(11 + width("aaaa ", 5)), x8 = (short)(11 + width("aaaa aaa", 8));
    short y = (short)(10 + lh / 2);
    dt_click(w, x2, y, 0, 1);
    dt_watch("TEClick");
    dt_take_mouse_down();
    Point at2 = {y, x2};
    TEClick(at2, false, te);
    sel("click at 2", te);
    cc_flush();
    drag(te, x2, x5, x8, y);
    sel("drag from 2 to 8", te);
    TESetSelect(1, 1, te);
    dt_click(w, x5, y, shiftKey, 1);
    dt_take_mouse_down();
    Point at5 = {y, x5};
    TEClick(at5, true, te);
    sel("shift-click at 5 extends from 1", te);
    cc_flush();
    dt_click(w, x2, y, 0, 1);
    dt_take_mouse_down();
    TEClick(at2, false, te);
    dt_click(w, x2, y, 0, 2);
    dt_take_mouse_down();
    TEClick(at2, false, te);
    sel("double-click selects the word", te);
    cc_flush();

    TESetClickLoop(NewTEClickLoopUPP(click_loop), te);
    printf("TESetClickLoop stores it in clickLoop %d\n", te && (**te).clickLoop == (TEClickLoopUPP)click_loop);
    loop_calls = 0;
    drag(te, x2, x5, x5, y);
    printf("click loop called while the button is down %d\n", loop_calls >= 1);
    loop_result = false;
    drag(te, x2, x8, x8, y);
    sel("a click loop returning false aborts TEClick", te);
    loop_result = true;

    UniversalProcPtr hook = (UniversalProcPtr)NewEOLHookUPP(semicolon_eol);
    TECustomHook(intEOLHook, &hook, te);
    printf("TECustomHook returns the default EOL hook %d\n", hook != NULL);
    TESetText("ab;cd", 5, te);
    lines("an EOL hook ends lines at ';'", te);
    printf("EOL hook called %d\n", eol_calls > 0);
    TECustomHook(intEOLHook, &hook, te);
    TECalText(te);
    lines("default EOL hook restored", te);
    UniversalProcPtr draw = (UniversalProcPtr)NewDrawHookUPP(count_draws);
    TECustomHook(intDrawHook, &draw, te);
    Rect all = {0, 0, 300, 400};
    TEUpdate(&all, te);
    printf("draw hook called by TEUpdate %d\n", draw_calls > 0);
    TECustomHook(intDrawHook, &draw, te);

    TEDoTextUPP dt = TEGetDoTextHook();
    printf("default do-text hook present %d\n", dt != NULL);
    TESetDoTextHook(dt);
    printf("TESetDoTextHook round trip %d\n", TEGetDoTextHook() == dt);
    printf("default recalc and find-word hooks present %d %d\n", TEGetRecalcHook() != NULL, TEGetFindWordHook() != NULL);
    LMSetWordRedraw(1);
    printf("LMSetWordRedraw stores %d\n", LMGetWordRedraw());

    GWorldPtr gw = qd_world(120, 60, 32);
    if (gw) {
        CGrafPtr savePort;
        GDHandle saveDevice;
        GetGWorld(&savePort, &saveDevice);
        SetGWorld(gw, NULL);
        RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF}, black = {0, 0, 0};
        RGBBackColor(&white);
        RGBForeColor(&black);
        qd_fill(gw, 0xFFFFFF);
        TextFont(kFontIDGeneva);
        TextSize(12);
        Rect box = {10, 10, 40, 100};
        TETextBox("Box text", 8, &box, teFlushLeft);
        printf("TETextBox draws inside its box %d, nothing outside %d\n", changed(gw, &box, 1) > 0,
               changed(gw, &box, 0) == 0);
        qd_fill(gw, 0xFFFFFF);
        Rect d2 = {5, 5, 55, 115};
        TEHandle t2 = TENew(&d2, &d2);
        TESetText("Update text here", 16, t2);
        TEUpdate(&d2, t2);
        Rect line = ink(gw);
        Rect same = {5, 5, 55, 115};
        qd_fill(gw, 0xFFFFFF);
        TETextBox("Update text here", 16, &same, teFlushLeft);
        printf("TETextBox starts %d pixel left of TEUpdate\n", line.left - ink(gw).left);
        short hh = width("HHHH HHHH", 9);
        Rect one = box_ink(gw, "HHHH HHHH", (short)(hh + 1), teFlushLeft), two = box_ink(gw, "HHHH HHHH", hh, teFlushLeft);
        printf("TETextBox breaks a line as wide as its box: %d lines, one pixel narrower %d\n",
               (two.bottom - two.top + lh - 1) / lh, (one.bottom - one.top + lh - 1) / lh);
        Rect left = box_ink(gw, "HH", 80, teFlushLeft), center = box_ink(gw, "HH", 80, teCenter);
        Rect right = box_ink(gw, "HH", 80, teFlushRight), spaced = box_ink(gw, "HH ", 80, teFlushRight);
        short room = (short)(80 - width("HH", 2));
        printf("TETextBox centre %d, right %d, a space at the line's end counts %d\n", center.left - left.left == room / 2,
               right.left - left.left == room, right.left - spaced.left == width(" ", 1));
        qd_fill(gw, 0xFFFFFF);
        Rect part = {5, 5, 30, 60};
        TEUpdate(&part, t2);
        printf("TEUpdate draws inside the update rectangle %d, nothing outside %d\n", changed(gw, &part, 1) > 0,
               changed(gw, &part, 0) == 0);
        if (t2) TEDispose(t2);
        SetGWorld(savePort, saveDevice);
        DisposeGWorld(gw);
    } else {
        printf("NewGWorld failed\n");
    }

    if (te) TEDispose(te);
    printf("TEDispose done\n");
    DisposeWindow(w);
    return 0;
}
