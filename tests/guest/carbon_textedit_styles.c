// sdk: 10.6
// Multistyled TextEdit (docs/specs/carbon-dialogs.md, Phase 1, "Styles"). Expected results come
// from documentation only:
// - Inside Macintosh: Text (1993), ch. 2: TEStyleNew "sets the txSize, lineHeight, and fontAscent
//   fields of the edit record to -1, allocates a style record"; the style run table ("A dummy entry
//   at the end of the style run table delimits the length of the last run; its start position is
//   equal to the overall number of characters in the text, plus 1"); the style table ("There is no
//   duplication; each set of character attributes appears exactly once"); TESetStyle and its modes
//   (doToggle: "if an attribute specified in the given newStyle parameter exists across the entire
//   selected range of text, then TESetStyle removes that attribute. Otherwise ... all of the
//   selected text is set to include that character attribute"; addSize; at an insertion point
//   "TextEdit stores the input character attributes in the null scrap"); TEContinuousStyle ("returns
//   TRUE if all of the attributes to be checked are continuous"; "On output, mode identifies only
//   those attributes determined to be continuous"); TEGetStyle; TENumStyles ("counting one for the
//   start of the range"; "For monostyled edit records, TENumStyles always returns 1");
//   TEReplaceStyle; TEGetStyleScrapHandle ("returns a NIL value if called with a handle to a
//   monostyled record"); TEStyleInsert; TEUseStyleScrap ("applies the first element's attributes to
//   the characters from rangeStart up to the scrpStartChar field of the next element ... applies the
//   last set of character attributes in the style scrap record to the remainder of the range");
//   TECopy of multistyled text writes "the character attribute information ... to the TextEdit
//   style scrap, and both are written to the Scrap Manager's desk scrap"; TEStylePaste pastes text
//   and attributes from the desk scrap; TEPaste "applies the character attributes of the character
//   preceding the insertion point"; the line height table is used "if the lineHeight and fontAscent
//   fields in the edit record are negative".
// - TextEdit.h: the StScrpRec layout (ScrpSTElement, 20 bytes) and the doFont ... doToggle modes.
// - Decisions of docs/specs/carbon-dialogs.md, marked "(decision)": a new styled record takes the
//   port's font, face, size and foreground colour; adjacent runs with equal attributes merge.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"

static void style_at(const char *label, TEHandle te, short offset)
{
    TextStyle ts;
    memset(&ts, 0, sizeof(ts));
    short h = -1, a = -1;
    if (te) TEGetStyle(offset, &ts, &h, &a, te);
    printf("%s: font %d face %d size %d color %04x %04x %04x\n", label, ts.tsFont, (int)ts.tsFace, ts.tsSize,
           ts.tsColor.red, ts.tsColor.green, ts.tsColor.blue);
}

static void runs(const char *label, TEHandle te)
{
    TEStyleHandle sh = te ? TEGetStyleHandle(te) : NULL;
    printf("%s: runs %d styles %d starts", label, sh ? (**sh).nRuns : -1, sh ? (**sh).nStyles : -1);
    for (int k = 0; sh && k <= (**sh).nRuns && k < 8; ++k) printf(" %d", (**sh).runs[k].startChar);
    printf("\n");
}

static void continuous(const char *label, TEHandle te, short mode)
{
    TextStyle ts;
    memset(&ts, 0, sizeof(ts));
    Boolean all = te ? TEContinuousStyle(&mode, &ts, te) : false;
    char face[8] = "-", size[8] = "-";
    if (mode & doFace) snprintf(face, sizeof(face), "%d", (int)ts.tsFace);
    if (mode & doSize) snprintf(size, sizeof(size), "%d", ts.tsSize);
    printf("%s: %d mode %d face %s size %s\n", label, all, mode, face, size);
}

static void text(const char *label, TEHandle te)
{
    char out[128];
    dt_handle_text(te ? (**te).hText : NULL, te ? (**te).teLength : 0, out, sizeof(out));
    printf("%s \"%s\"\n", label, out);
}

int main(void)
{
    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 400, 500, 'W');
    ShowWindow(w);
    SetPortWindowPort(w);
    TextFont(kFontIDGeneva);
    TextSize(12);
    TextFace(0);
    RGBColor black = {0, 0, 0};
    RGBForeColor(&black);
    FontInfo fi = {0, 0, 0, 0};
    GetFontInfo(&fi);
    short lh12 = (short)(fi.ascent + fi.descent + fi.leading);

    Rect dest = {10, 10, 300, 390};
    TEHandle te = TEStyleNew(&dest, &dest);
    printf("TEStyleNew %d\n", te != NULL);
    TextFace(underline);
    TESetText("Hello", 5, te);
    style_at("the first text takes the port's style of that moment", te, 0);
    TextFace(0);
    TESetText("", 0, te);
    printf("txSize %d, lineHeight %d, fontAscent %d\n", te ? (**te).txSize : 0, te ? (**te).lineHeight : 0,
           te ? (**te).fontAscent : 0);
    printf("style handle present %d\n", te && TEGetStyleHandle(te) != NULL);
    TESetText("Hello world", 11, te);
    style_at("new text takes the port's style (decision)", te, 0);
    short h = 0, a = 0;
    TextStyle ts;
    if (te) TEGetStyle(0, &ts, &h, &a, te);
    printf("TEGetStyle line height is ascent+descent+leading %d, ascent %d\n", h == lh12, a == fi.ascent);
    runs("one run", te);

    TESetSelect(0, 5, te);
    TextStyle s_bold = {0, bold, 0, {0, 0, 0}};
    TESetStyle(doFace, &s_bold, true, te);
    style_at("offset 0 after bold", te, 0);
    style_at("offset 5 stays plain", te, 5);
    runs("two runs", te);
    printf("TENumStyles 0..11 %ld, 0..5 %ld\n", te ? TENumStyles(0, 11, te) : -1, te ? TENumStyles(0, 5, te) : -1);
    continuous("continuous face and size over 0..5", te, doFace | doSize);
    TESetSelect(0, 11, te);
    continuous("continuous face and size over 0..11", te, doFace | doSize);

    TESetSelect(0, 5, te);
    TextStyle s_toggle = {0, bold, 0, {0, 0, 0}};
    TESetStyle(doFace | doToggle, &s_toggle, true, te);
    style_at("toggle bold off where all is bold", te, 0);
    runs("runs merge again (decision)", te);
    TESetSelect(3, 8, te);
    TESetSelect(0, 3, te);
    TESetStyle(doFace, &s_bold, true, te);
    TESetSelect(1, 6, te);
    TESetStyle(doFace | doToggle, &s_toggle, true, te);
    style_at("toggle on a mixed range sets bold at 4", te, 4);
    style_at("and keeps 0", te, 0);
    style_at("and leaves 6", te, 6);

    TESetSelect(0, 11, te);
    TextStyle s_plain = {0, 0, 0, {0, 0, 0}}, s_all = {kFontIDGeneva, 0, 12, {0, 0, 0}};
    TESetStyle(doFace, &s_plain, true, te);
    TESetSelect(0, 5, te);
    TextStyle bigger = {0, 0, 6, {0, 0, 0}};
    TESetStyle(doSize | addSize, &bigger, true, te);
    style_at("addSize 6", te, 0);
    bigger.tsSize = 18;
    TESetStyle(doSize, &bigger, true, te);
    printf("a line of 18-point text is taller %d\n", te && TEGetHeight(1, 1, te) > lh12);
    TESetSelect(6, 11, te);
    TextStyle red = {0, 0, 0, {0xFFFF, 0, 0}};
    TESetStyle(doColor, &red, true, te);
    style_at("doColor red", te, 6);
    short courier = 0;
    GetFNum(cc_pstr("Courier"), &courier);
    TextStyle font = {courier, 0, 0, {0, 0, 0}};
    TESetSelect(5, 6, te);
    TESetStyle(doFont, &font, true, te);
    TextStyle got;
    memset(&got, 0, sizeof(got));
    if (te) TEGetStyle(5, &got, &h, &a, te);
    printf("doFont Courier %d\n", courier != 0 && got.tsFont == courier);

    TESetSelect(11, 11, te);
    TextStyle s_italic = {0, italic, 0, {0, 0, 0}};
    TESetStyle(doFace, &s_italic, true, te);
    continuous("an insertion point reads the null scrap", te, doFace);
    TEKey('!', te);
    style_at("the typed character takes the null scrap's face", te, 11);
    TESetSelect(5, 5, te);
    TEKey('_', te);
    style_at("a character typed without a null style takes the preceding one's", te, 5);

    StScrpHandle scrap = te ? TEGetStyleScrapHandle(te) : NULL;
    TESetSelect(0, 7, te);
    if (scrap) DisposeHandle((Handle)scrap);
    scrap = te ? TEGetStyleScrapHandle(te) : NULL;
    printf("TEGetStyleScrapHandle 0..7: %d styles, first starts %ld, second %ld\n", scrap ? (**scrap).scrpNStyles : -1,
           scrap ? (long)(**scrap).scrpStyleTab[0].scrpStartChar : -1L,
           scrap && (**scrap).scrpNStyles > 1 ? (long)(**scrap).scrpStyleTab[1].scrpStartChar : -1L);
    printf("first element size %d\n", scrap ? (**scrap).scrpStyleTab[0].scrpSize : -1);
    if (scrap) DisposeHandle((Handle)scrap);
    Rect d2 = dest;
    TEHandle mono = TENew(&d2, &d2);
    printf("monostyled: style scrap NULL %d, TENumStyles %ld\n", mono ? TEGetStyleScrapHandle(mono) == NULL : -1,
           mono ? TENumStyles(0, 0, mono) : -1);
    if (mono) TEDispose(mono);

    TESetSelect(0, 32767, te);
    TESetStyle(doAll, &s_all, true, te);
    TESetText("plain text", 10, te);
    StScrpHandle mine = (StScrpHandle)NewHandleClear(2 + 2 * sizeof(ScrpSTElement));
    (**mine).scrpNStyles = 1;
    (**mine).scrpStyleTab[0].scrpStartChar = 0;
    (**mine).scrpStyleTab[0].scrpHeight = 16;
    (**mine).scrpStyleTab[0].scrpAscent = 12;
    (**mine).scrpStyleTab[0].scrpFont = kFontIDGeneva;
    (**mine).scrpStyleTab[0].scrpFace = underline;
    (**mine).scrpStyleTab[0].scrpSize = 14;
    TESetSelect(0, 0, te);
    TEStyleInsert("XY", 2, mine, te);
    text("TEStyleInsert", te);
    style_at("inserted text has the scrap's style", te, 0);
    style_at("the old text keeps the first character's style (decision)", te, 3);

    (**mine).scrpNStyles = 2;
    (**mine).scrpStyleTab[0].scrpFace = bold;
    (**mine).scrpStyleTab[0].scrpSize = 12;
    (**mine).scrpStyleTab[1] = (**mine).scrpStyleTab[0];
    (**mine).scrpStyleTab[1].scrpStartChar = 2;
    (**mine).scrpStyleTab[1].scrpFace = italic;
    TEUseStyleScrap(0, 6, mine, true, te);
    style_at("TEUseStyleScrap first element at 1", te, 1);
    style_at("second element at 3", te, 3);
    style_at("the last element covers the rest at 5", te, 5);
    style_at("past the range at 7 unchanged", te, 7);
    DisposeHandle((Handle)mine);

    TESetSelect(0, 12, te);
    TextStyle from = {0, bold, 0, {0, 0, 0}}, to = {0, outline, 0, {0, 0, 0}};
    TEReplaceStyle(doFace, &from, &to, true, te);
    style_at("TEReplaceStyle bold to outline at 1", te, 1);
    style_at("italic at 3 untouched", te, 3);

    TESetText("Hello world", 11, te);
    TESetSelect(0, 11, te);
    TESetStyle(doAll, &s_all, true, te);
    TESetSelect(0, 5, te);
    TESetStyle(doFace, &s_bold, true, te);
    ClearCurrentScrap();
    TECopy(te);
    ScrapRef desk = NULL;
    GetCurrentScrap(&desk);
    Size tsize = 0, ssize = 0;
    OSStatus terr = GetScrapFlavorSize(desk, kScrapFlavorTypeText, &tsize);
    OSStatus serr = GetScrapFlavorSize(desk, kScrapFlavorTypeTextStyle, &ssize);
    printf("styled TECopy: private scrap length %ld, desk TEXT %d size %ld, styl %d size %ld\n", TEGetScrapLength(),
           (int)terr, (long)tsize, (int)serr, (long)ssize);
    TESetSelect(11, 11, te);
    TEStylePaste(te);
    text("TEStylePaste", te);
    style_at("pasted text keeps bold", te, 12);
    TESetSelect(4, 4, te);
    TEPaste(te);
    text("TEPaste", te);
    style_at("TEPaste uses the preceding character's style", te, 5);
    TESetSelect(0, 4, te);
    TECut(te);
    text("styled TECut", te);
    printf("cut leaves %ld runs counted from 0\n", te ? TENumStyles(0, te ? (**te).teLength : 0, te) : -1);

    if (te) TEDispose(te);
    printf("done\n");
    DisposeWindow(w);
    return 0;
}
