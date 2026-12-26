// sdk: 10.6
// Dialogs and alerts made from resources (docs/specs/carbon-dialogs.md, Phase 2, "Resources"; and
// the 'styl' style scrap of Phase 1). The resources are in resources.txt, big-endian as on disk.
// Expected results come from documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials (1993), ch. 6: the compiled 'DLOG', 'ALRT' and
//   'DITL' formats (Figures 6-42 to 6-48 and the Dialogs.r templates); GetNewDialog ("If either the
//   dialog resource or the item list resource can't be read, the function result is NIL"; a 'dctb'
//   with the same ID colours the dialog; the positioning word: noAutoCenter uses the resource's
//   rectangle, alertPositionMainScreen "centers the dialog box near the top of the main screen");
//   window definition IDs dBoxProc 1 and movableDBoxProc 5; a control item's control has the size
//   its control resource gives, at the top left of the item (Mac OS X); Alert ("If no alert box is to be drawn at the
//   current alert stage or the 'ALRT' resource is not found, Alert returns -1"; the four stages,
//   "ordered 4, 3, 2, 1", each with the default button ("If the first bit is set, the Dialog Manager
//   draws a bold outline around the second item ... and ... returns 2 when the user presses the
//   Return or Enter key"), the visibility bit and the sound; "Every consecutive occurrence of the
//   mistake after the fourth alert stage is treated as a fourth-stage alert"); ResetAlertStage;
//   Mac OS X leaves the stage word of an 'ALRT' in the order of the disk, so 44C0 has stages 4, 4,
//   0 and C, and GetAlertStage gives the stage of the next alert;
//   StopAlert, NoteAlert and CautionAlert are Alert with an icon; ParamText substitutes ^0 to ^3.
// - Dialog Manager Reference (Carbon): GetNewDialog reads the 'dlgx' with the same ID and the 'dftb'
//   with the item list's ID; AppendDialogItemList "takes a 'DITL' resource ID"; the 'alrx' resource
//   (kAlertFlagsAlertIsMovable, kAlertFlagsUseControlHierarchy, title "movable only"); an
//   alert's cancel item is item 2.
// - Dialogs.r: the 'dlgx', 'dftb' and 'alrx' templates; Controls.h: ControlFontStyleRec and the
//   kControlUse... masks, the same bits as kDialogFontUse...
// - Inside Macintosh: Macintosh Toolbox Essentials, ch. 6, "The Item Color Table Resource": an
//   'ictb' with the item list's ID holds one item data and item offset per item, then the tables;
//   for a control the data is "the length (in bytes) of its control color table", for static and
//   editable text a bit field (bit 0 font family, 1 typeface, 2 font size, 3 foreground colour, 4
//   "a value to add to the current point size", 13 background colour, 14 mode, 15 "this element
//   contains an offset (in bytes) to a font name element at the end of the resource"); a text style
//   table is 20 bytes: font, style ("the low-order byte"), size, text and background RGB, mode;
//   data and offset 0 mean the default style; a dialog or alert colour table must exist too. That
//   a 'dftb' takes precedence is a decision.
// - 'cicn' 141 is app_icons_resources' 'cicn' 130 with a full mask (Imaging With QuickDraw, ch. 4).
// - Inside Macintosh: Macintosh Toolbox Essentials, ch. 6: an icon item shows the 'ICON' with its
//   resource ID, or the 'cicn' with that ID when there is one; StopAlert draws the stop icon in
//   (10, 20, 42, 52) unless the application has an 'ICON' 0. IconsCore.h: kSystemIconsCreator and
//   kAlertStopIcon, the system's stop icon (carbon-dialogs.md, Alerts). Icons.h: PlotIcon, PlotCIcon,
//   PlotIconRef; icons are compared with what those calls draw in the same port.
// - docs/specs/carbon-ui.md, "Resources": Toolbox resources reach the program in native byte order;
//   this specification's proposed amendments add 'dftb' and 'styl' to its table.
// - Decisions of docs/specs/carbon-dialogs.md are marked "(decision)".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../carbon_dialogs_check.h"

static DialogItemIndex run_alert(const char *label, SInt16 (*fn)(SInt16, ModalFilterUPP), SInt16 id, ModalFilterUPP f)
{
    dt_watch(label);
    DialogItemIndex item = fn(id, f);
    dt_cancel_later();
    cc_flush();
    return item;
}

static void item_style(DialogRef d, DialogItemIndex k, ControlFontStyleRec *fs)
{
    ControlRef c = NULL;
    memset(fs, 0, sizeof(*fs));
    fs->flags = -1;
    if (d && GetDialogItemAsControl(d, k, &c) == noErr && c)
        GetControlData(c, 0, kControlFontStyleTag, sizeof(*fs), fs, NULL);
}

static unsigned char px_bg[64 * 64 * 4], px_want[64 * 64 * 4], px_got[64 * 64 * 4];

static int same_pixels(DialogRef d, const Rect *r, OSType kind, SInt16 id, IconRef ref, int *drawn)
{
    *drawn = 0;
    if (!d || r->bottom - r->top > 64 || r->right - r->left > 64) return 0;
    GrafPtr old = NULL;
    GetPort(&old);
    SetPortDialogPort(d);
    CGrafPtr port = GetDialogPort(d);
    EraseRect(r);
    long n = dt_grab(port, r, px_bg, sizeof(px_bg));
    if (kind == 'ICON') {
        PlotIcon(r, GetIcon(id));
    } else if (kind == 'cicn') {
        CIconHandle ci = GetCIcon(id);
        if (ci) PlotCIcon(r, ci);
        if (ci) DisposeCIcon(ci);
    } else {
        PlotIconRef(r, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, ref);
    }
    dt_grab(port, r, px_want, sizeof(px_want));
    EraseRect(r);
    DrawDialog(d);
    dt_grab(port, r, px_got, sizeof(px_got));
    SetPort(old);
    *drawn = n > 0 && memcmp(px_got, px_bg, (size_t)n) != 0;
    return n > 0 && !memcmp(px_got, px_want, (size_t)n);
}

static int item_pixels(DialogRef d, DialogItemIndex k, OSType kind, SInt16 id, int *drawn)
{
    DialogItemType t = 0;
    Handle h = NULL;
    Rect r = {0, 0, 0, 0};
    if (d) GetDialogItem(d, k, &t, &h, &r);
    return same_pixels(d, &r, kind, id, NULL, drawn);
}

static IconRef stop_icon;
static int icon_same = -1, icon_drawn = -1;

static int filter_class = -1, filter_hierarchy = -1, filter_size = -1;
static char filter_title[64], filter_shown[64];
static Rect filter_structure;
static pascal Boolean inspect(DialogRef d, EventRecord *e, DialogItemIndex *item)
{
    WindowRef w = GetDialogWindow(d);
    WindowClass cls = 0;
    GetWindowClass(w, &cls);
    filter_class = (int)cls;
    CFStringRef t = NULL;
    CopyWindowTitleAsCFString(w, &t);
    filter_title[0] = 0;
    if (t) {
        CFStringGetCString(t, filter_title, sizeof(filter_title), kCFStringEncodingUTF8);
        CFRelease(t);
    }
    GetWindowBounds(w, kWindowStructureRgn, &filter_structure);
    ControlRef root = NULL, c = NULL;
    filter_hierarchy = GetRootControl(w, &root) == noErr;
    filter_shown[0] = 0;
    Size actual = 0;
    if (GetDialogItemAsControl(d, 3, &c) == noErr && c &&
        GetControlData(c, 0, kControlStaticTextTextTag, sizeof(filter_shown) - 1, filter_shown, &actual) == noErr)
        filter_shown[actual < 63 ? actual : 63] = 0;
    ControlFontStyleRec fs;
    item_style(d, 3, &fs);
    filter_size = (fs.flags & kControlUseSizeMask) ? fs.size : -1;
    if (stop_icon && icon_same < 0) {
        Rect ir = {10, 20, 42, 52};
        int drawn = 0;
        icon_same = same_pixels(d, &ir, 0, 0, stop_icon, &drawn);
        icon_drawn = drawn;
    }
    if (e->what == keyDown) {
        *item = 2;
        return true;
    }
    return false;
}

int main(void)
{
    Handle h = GetResource('dlgx', 128);
    printf("dlgx native order %d\n", h && *(UInt32 *)(*h + 2) == 3);
    h = GetResource('dftb', 128);
    printf("dftb native order (proposed amendment) %d\n", h && *(SInt16 *)*h == 0 && *(SInt16 *)(*h + 2) == 5);
    StScrpHandle styl = (StScrpHandle)GetResource('styl', 128);
    printf("styl native order (proposed amendment) %d\n",
           styl && (**styl).scrpNStyles == 1 && (**styl).scrpStyleTab[0].scrpSize == 14);
    h = GetResource('ictb', 132);
    printf("ictb native order %d\n", h && *(SInt16 *)(*h + 2) == 20 && *(SInt16 *)(*h + 26) == 2 &&
           *(SInt16 *)(*h + 52) == 3 && *(SInt16 *)(*h + 56) == 18 && *(UInt16 *)(*h + 58) == 0xFFFF);

    ParamText(cc_pstr("World"), cc_pstr("Bob"), cc_pstr(""), cc_pstr(""));
    DialogRef d = GetNewDialog(128, NULL, (WindowRef)-1);
    WindowRef dw = d ? GetDialogWindow(d) : NULL;
    printf("GetNewDialog 128 %d\n", d != NULL);
    WindowClass cls = 0;
    if (dw) GetWindowClass(dw, &cls);
    printf("movableDBoxProc gives class %ld\n", (long)cls);
    CFStringRef title = NULL;
    if (dw) CopyWindowTitleAsCFString(dw, &title);
    ui_cfstring("title", title);
    if (title) CFRelease(title);
    Rect content = {0, 0, 0, 0};
    if (dw) GetWindowBounds(dw, kWindowContentRgn, &content);
    ui_rect("noAutoCenter keeps the rectangle", &content);
    printf("refcon %08lx, visible %d\n", dw ? (unsigned long)GetWRefCon(dw) : 0UL, dw && IsWindowVisible(dw));
    printf("CountDITL %d\n", d ? CountDITL(d) : -1);
    for (DialogItemIndex k = 1; k <= 5; ++k) {
        DialogItemType type = -1;
        Handle ih = NULL;
        Rect r = {0, 0, 0, 0};
        if (d) GetDialogItem(d, k, &type, &ih, &r);
        printf("item %d type %d rect %d %d %d %d\n", k, type, r.top, r.left, r.bottom, r.right);
    }
    char text[256];
    dt_item_text(d, 3, text);
    printf("item 3 \"%s\"\n", text);
    dt_item_text(d, 4, text);
    printf("item 4 \"%s\"\n", text);
    ControlRef root = NULL;
    printf("dlgx gives a control hierarchy %d\n", dw && GetRootControl(dw, &root) == noErr);
    ControlRef stxt = NULL;
    ControlFontStyleRec fs;
    memset(&fs, 0, sizeof(fs));
    if (d && GetDialogItemAsControl(d, 3, &stxt) == noErr && stxt)
        GetControlData(stxt, 0, kControlFontStyleTag, sizeof(fs), &fs, NULL);
    printf("dftb gives item 3 size %d face %d, flags have size and face %d\n", fs.size, fs.style,
           (fs.flags & (kControlUseSizeMask | kControlUseFaceMask)) == (kControlUseSizeMask | kControlUseFaceMask));
    char shown[64] = "";
    Size actual = 0;
    if (stxt && GetControlData(stxt, 0, kControlStaticTextTextTag, sizeof(shown) - 1, shown, &actual) == noErr)
        shown[actual < 63 ? actual : 63] = 0;
    printf("item 3 holds \"%s\"\n", shown);
    ControlRef box = NULL;
    if (d) GetDialogItemAsControl(d, 5, &box);
    cc_kind("resource control item kind", box);
    Rect cb = {0, 0, 0, 0};
    if (box) GetControlBounds(box, &cb);
    CFStringRef ct = NULL;
    if (box) CopyControlTitleAsCFString(box, &ct);
    printf("its value %d, at the place of its item %d %d %d %d\n", box ? (int)GetControlValue(box) : -1, cb.top, cb.left,
           cb.bottom, cb.right);
    ui_cfstring("its title", ct);
    if (ct) CFRelease(ct);
    OSErr aerr = d ? AppendDialogItemList(d, 130, appendDITLBottom) : -1;
    printf("AppendDialogItemList 130 %d, count %d\n", (int)aerr, d ? CountDITL(d) : -1);
    if (d) DisposeDialog(d);

    DialogRef d2 = GetNewDialog(129, NULL, (WindowRef)-1);
    WindowRef w2 = d2 ? GetDialogWindow(d2) : NULL;
    printf("GetNewDialog 129 %d, invisible %d\n", d2 != NULL, w2 && !IsWindowVisible(w2));
    Rect screen = {0, 0, 0, 0}, s2 = {0, 0, 0, 0};
    GetAvailableWindowPositioningBounds(GetMainDevice(), &screen);
    if (w2) GetWindowBounds(w2, kWindowStructureRgn, &s2);
    int centre = (s2.left + s2.right) / 2 - (screen.left + screen.right) / 2;
    printf("alertPositionMainScreen centres it %d, in the upper half %d\n", centre >= -1 && centre <= 1,
           s2.top >= screen.top && s2.top < (screen.top + screen.bottom) / 2);
    RGBColor col = {1, 1, 1};
    if (w2) GetWindowContentColor(w2, &col);
    printf("dctb content colour %04x %04x %04x\n", col.red, col.green, col.blue);
    DialogItemType ptype = -1;
    Handle pic = NULL;
    Rect pr;
    if (d2) GetDialogItem(d2, 2, &ptype, &pic, &pr);
    printf("picture item type %d, its handle is the PICT 129 resource %d\n", ptype, pic && pic == GetResource('PICT', 129));
    if (d2) DisposeDialog(d2);
    DialogRef d3 = GetNewDialog(132, NULL, (WindowRef)-1);
    printf("GetNewDialog 132 %d\n", d3 != NULL);
    ControlFontStyleRec i1, i2, i3, i4, i5;
    item_style(d3, 1, &i1);
    item_style(d3, 2, &i2);
    item_style(d3, 3, &i3);
    item_style(d3, 4, &i4);
    item_style(d3, 5, &i5);
    printf("ictb item 2: font %d face %d size %d mode %d, flags font face size colours mode %d\n", i2.font, i2.style,
           i2.size, i2.mode, (i2.flags & 0x3F) == 0x3F);
    printf("ictb item 2: text %04x %04x %04x, background %04x %04x %04x\n", i2.foreColor.red, i2.foreColor.green,
           i2.foreColor.blue, i2.backColor.red, i2.backColor.green, i2.backColor.blue);
    short geneva = -1;
    GetFNum(cc_pstr("Geneva"), &geneva);
    printf("ictb item 3: the named font %d, adds %d to the size %d\n", (i3.flags & kControlUseFontMask) && i3.font == geneva,
           i3.size, (i3.flags & (kControlAddFontSizeMask | kControlUseSizeMask)) == kControlAddFontSizeMask);
    TEHandle te3 = d3 ? GetDialogTextEditHandle(d3) : NULL;
    printf("ictb edit text item 4: size %d, its TERec's size %d\n", (i4.flags & kControlUseSizeMask) ? i4.size : -1,
           te3 ? (**te3).txSize : -1);
    printf("default style for item 5 without an entry %d, for button item 1 with a control colour table %d\n",
           i5.flags == 0, i1.flags == 0);
    if (d3) ShowWindow(GetDialogWindow(d3));
    int drawn = 0, same = item_pixels(d3, 6, 'ICON', 140, &drawn);
    printf("icon item 6 is ICON 140 as PlotIcon draws it %d, drawn %d\n", same, drawn);
    same = item_pixels(d3, 7, 'cicn', 141, &drawn);
    printf("icon item 7 is cicn 141 as PlotCIcon draws it %d, drawn %d\n", same, drawn);
    if (d3) DisposeDialog(d3);
    DialogRef d4 = GetNewDialog(133, NULL, (WindowRef)-1);
    item_style(d4, 1, &i1);
    printf("with a dftb 133, ictb 133 is not applied (decision) %d\n",
           d4 && i1.size == 20 && (i1.flags & (kControlUseSizeMask | kControlUseForeColorMask)) == kControlUseSizeMask);
    if (d4) DisposeDialog(d4);
    printf("missing DLOG NULL %d, missing DITL NULL %d\n", GetNewDialog(999, NULL, (WindowRef)-1) == NULL,
           GetNewDialog(131, NULL, (WindowRef)-1) == NULL);

    dt_post_key_later(0x0D, dt_key_return, 0);
    DialogItemIndex item = run_alert("Alert 128", Alert, 128, NULL);
    printf("Alert 128, Return: item %d, stage %d\n", item, GetAlertStage());
    dt_post_key_later(0x0D, dt_key_return, 0);
    item = run_alert("Alert 128 again", Alert, 128, NULL);
    printf("again: item %d, stage %d\n", item, GetAlertStage());
    ResetAlertStage();
    printf("ResetAlertStage: stage %d\n", GetAlertStage());
    for (int k = 0; k < 5; ++k) {
        dt_post_key_later(0x0D, dt_key_return, 0);
        item = run_alert("Alert 129", Alert, 129, NULL);
        printf("Alert 129, Return: item %d, stage %d\n", item, GetAlertStage());
    }
    printf("missing ALRT %d\n", run_alert("Alert 999", Alert, 999, NULL));

    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertStopIcon, &stop_icon);
    dt_post_key_later('z', dt_key_z, 0);
    item = run_alert("StopAlert", StopAlert, 128, NewModalFilterUPP(inspect));
    if (stop_icon) ReleaseIconRef(stop_icon);
    stop_icon = NULL;
    printf("StopAlert with a filter: item %d\n", item);
    printf("alrx: class %d, title %s, hierarchy %d, static text holds \"%s\"\n", filter_class, filter_title,
           filter_hierarchy, filter_shown);
    printf("ictb 129 gives the alert's item 3 size %d\n", filter_size);
    printf("without an icon 0 resource, StopAlert shows an icon %d\n", icon_drawn);
    dt_post_key_later(0x1B, dt_key_escape, 0);
    printf("NoteAlert, Escape: item %d\n", run_alert("NoteAlert", NoteAlert, 128, NULL));
    dt_post_key_later(0x03, dt_key_enter, 0);
    printf("CautionAlert, Enter: item %d\n", run_alert("CautionAlert", CautionAlert, 128, NULL));
    dt_post_key_later('z', dt_key_z, 0);
    run_alert("Alert 130", Alert, 130, NewModalFilterUPP(inspect));
    centre = (filter_structure.left + filter_structure.right) / 2 - (screen.left + screen.right) / 2;
    printf("ALRT alertPositionMainScreen centres the alert %d\n", centre >= -1 && centre <= 1);

    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    SetPortWindowPort(w);
    Rect dest = {10, 10, 100, 290};
    TEHandle te = TEStyleNew(&dest, &dest);
    Handle textres = GetResource('TEXT', 128);
    if (te && textres) {
        HLock(textres);
        TEStyleInsert(*textres, GetHandleSize(textres), styl, te);
        HUnlock(textres);
    }
    TextStyle ts;
    memset(&ts, 0, sizeof(ts));
    short lh = 0, asc = 0;
    if (te) TEGetStyle(0, &ts, &lh, &asc, te);
    printf("TEStyleInsert with the styl resource: length %d, face %d, size %d\n", te ? (**te).teLength : -1,
           (int)ts.tsFace, ts.tsSize);
    if (te) TEDispose(te);
    DisposeWindow(w);
    printf("done\n");
    return 0;
}
