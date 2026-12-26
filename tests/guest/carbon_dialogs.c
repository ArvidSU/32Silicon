// sdk: 10.6
// The Dialog Manager on dialogs built in memory (docs/specs/carbon-dialogs.md, Phase 2). Input is
// posted as Carbon events before each blocking call. Expected results come from documentation
// only:
// - Inside Macintosh: Macintosh Toolbox Essentials (1993), ch. 6: NewDialog; the item types
//   (ctrlItem + btnCtrl 4, chkCtrl 5, radCtrl 6, statText 8, editText 16, userItem 0, itemDisable
//   128); GetDialogItem ("a handle to the item"); GetDialogItemText and SetDialogItemText;
//   SelectDialogItemText ("You can select the entire text by specifying the number 0 in the strtSel
//   parameter and the number 32767 in the endSel parameter"); HideDialogItem and ShowDialogItem
//   ("adds 16,384 ... to both the left and right coordinates"; "If the item is already hidden ...
//   does nothing"); FindDialogItem ("returns 0 for the first item"; "-1" outside); AppendDITL and its
//   methods (overlayDITL, appendDITLRight "relative to the upper-right coordinate", appendDITLBottom
//   "relative to the lower-left coordinate", negative methods "relative to the upper-left corner of
//   item number"; "automatically expands the dialog box"); ShortenDITL ("starting from the last
//   item") and CountDITL; ParamText; ModalDialog ("If the user releases the mouse button while the
//   cursor is in an enabled control, ModalDialog returns the control's item number"; clicks in
//   disabled items do nothing; editable text items take keys through TextEdit; "when the user
//   presses the Tab key, the cursor automatically advances to the next editable text item in the
//   item list resource, wrapping around to the first"; "GetNextEvent with a mask that excludes
//   disk-inserted events"); the event filter ("If your function does handle the event, your
//   function should return TRUE ... ModalDialog ... return this item number"); the standard filter
//   (Return and Enter give the default item); IsDialogEvent ("If any event, including a null event,
//   occurs when your dialog box is active, IsDialogEvent returns TRUE"); DialogSelect ("If the event
//   is an activate or update event for a dialog box, DialogSelect activates or updates it and
//   returns FALSE"; enabled items give TRUE); DrawDialog and UpdateDialog call user item procs
//   "if the items' rectangles are within the update region", with "the current port [set] to the
//   dialog box's graphics port"; DialogCut, DialogCopy, DialogPaste and DialogDelete apply TECut,
//   TECopy, TEPaste and TEDelete; SetDialogFont "sets the font of the dialog or alert box's graphics
//   port"; "the insertion point usually appears in the first editable text item".
// - Dialog Manager Reference (Carbon): SetDialogDefaultItem and SetDialogCancelItem ("If you don't
//   explicitly call SetDialogDefaultItem, the standard filter function treats item 1 as the
//   default item"; Escape and Command-period give the cancel item, which on Mac OS X is none until
//   SetDialogCancelItem names one); StdFilterProc and GetStdFilterProc; GetDialogItemAsControl; NewFeaturesDialog with
//   kDialogFlagsUseControlHierarchy ("Any dialog items become controls"); InsertDialogItem and
//   RemoveDialogItems; MoveDialogItem and SizeDialogItem keep "the control rectangle and the
//   dialog item rectangle ... always the same"; AutoSizeDialog ("Any items below a static text
//   field are moved down"); SetModalDialogEventMask and GetModalDialogEventMask.
// - Dialogs.h: SetDialogTimeout and GetDialogTimeout ("Returns dialogNoTimeoutErr if no timeout
//   has been set"); MacErrors.h: dialogNoTimeoutErr -5640, resNotFound -192.
// - Decisions of docs/specs/carbon-dialogs.md are marked "(decision)".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"

static void item_line(DialogRef d, DialogItemIndex k)
{
    DialogItemType type = -1;
    Handle h = NULL;
    Rect r = {0, 0, 0, 0};
    if (d) GetDialogItem(d, k, &type, &h, &r);
    printf("item %d type %d rect %d %d %d %d\n", k, type, r.top, r.left, r.bottom, r.right);
}

static void item_rect(const char *label, DialogRef d, DialogItemIndex k)
{
    DialogItemType type = -1;
    Handle h = NULL;
    Rect r = {0, 0, 0, 0};
    if (d) GetDialogItem(d, k, &type, &h, &r);
    printf("%s %d %d %d %d\n", label, r.top, r.left, r.bottom, r.right);
}

static ControlRef item_control(DialogRef d, DialogItemIndex k)
{
    ControlRef c = NULL;
    if (d && GetDialogItemAsControl(d, k, &c) != noErr) c = NULL;
    return c;
}

static void item_text(const char *label, DialogRef d, DialogItemIndex k)
{
    char out[256];
    dt_item_text(d, k, out);
    printf("%s \"%s\"\n", label, out);
}

static DialogItemIndex modal(const char *label, ModalFilterUPP filter)
{
    DialogItemIndex item = -99;
    dt_watch(label);
    ModalDialog(filter, &item);
    cc_flush();
    return item;
}

static void click_item(DialogRef d, DialogItemIndex k, UInt32 modifiers)
{
    DialogItemType type;
    Handle h;
    Rect r = {0, 0, 0, 0};
    GetDialogItem(d, k, &type, &h, &r);
    dt_click(GetDialogWindow(d), (short)((r.left + r.right) / 2), (short)((r.top + r.bottom) / 2), modifiers, 1);
}

static int user_draws, user_item, user_port_ok;
static pascal void draw_user(DialogRef d, DialogItemIndex item)
{
    ++user_draws;
    user_item = item;
    GrafPtr port = NULL;
    GetPort(&port);
    user_port_ok = port == (GrafPtr)GetDialogPort(d);
}

static int filter_calls, filter_first_what = -1, filter_dialog_ok;
static pascal Boolean filter(DialogRef d, EventRecord *e, DialogItemIndex *item)
{
    if (!filter_calls++) filter_first_what = e->what;
    filter_dialog_ok = d != NULL;
    if (e->what == keyDown && (e->message & charCodeMask) == 'x') {
        *item = 99;
        return true;
    }
    return false;
}

static pascal Boolean pass_all(DialogRef d, EventRecord *e, DialogItemIndex *item)
{
    (void)d;
    (void)e;
    (void)item;
    return false;
}

static Handle text_handle(const char *s)
{
    Handle h = NewHandle((Size)strlen(s));
    if (h) memcpy(*h, s, strlen(s));
    return h;
}

int main(void)
{
    WindowRef doc = ui_window(kDocumentWindowClass, 0, 60, 20, 500, 700, 'D');
    ShowWindow(doc);
    ParamText(cc_pstr("World"), cc_pstr("Two"), cc_pstr(""), cc_pstr(""));
    Str255 p0, p1, p2, p3;
    p0[0] = p1[0] = p2[0] = p3[0] = 0;
    GetParamText(p0, p1, p2, p3);
    printf("GetParamText \"%.*s\" \"%.*s\" %d %d\n", p0[0], p0 + 1, p1[0], p1 + 1, p2[0], p3[0]);

    dt_item items[8] = {
        {130, 200, 150, 280, kButtonDialogItem, "OK", 0},
        {130, 100, 150, 180, kButtonDialogItem, "Cancel", 0},
        {10, 10, 30, 280, kStaticTextDialogItem | kItemDisableBit, "Name: ^0 and ^1", 0},
        {40, 10, 56, 150, kEditTextDialogItem | kItemDisableBit, "abc", 0},
        {60, 10, 78, 150, kCheckBoxDialogItem, "Box", 0},
        {80, 10, 100, 60, kUserDialogItem, NULL, 0},
        {40, 160, 56, 280, kEditTextDialogItem | kItemDisableBit, "", 0},
        {100, 160, 118, 280, kRadioButtonDialogItem | kItemDisableBit, "Off", 0},
    };
    Rect bounds = {100, 100, 260, 400};
    DialogRef d = NewDialog(NULL, &bounds, cc_pstr("Test"), true, dBoxProc, (WindowRef)-1, false, 'Dlg1',
                            dt_ditl(items, 8));
    WindowRef dw = d ? GetDialogWindow(d) : NULL;
    printf("NewDialog %d\n", d != NULL);
    printf("GetDialogWindow %d, GetDialogFromWindow round trip %d, GetDialogPort is the window port %d\n", dw != NULL,
           dw && GetDialogFromWindow(dw) == d, dw && GetDialogPort(d) == GetWindowPort(dw));
    printf("dialog is its window (decision) %d\n", d && (WindowRef)d == dw);
    WindowClass cls = 0;
    if (dw) GetWindowClass(dw, &cls);
    printf("dBoxProc makes a modal window: class %ld\n", (long)cls);
    printf("refcon %d, visible %d\n", dw && GetWRefCon(dw) == 'Dlg1', dw && IsWindowVisible(dw));
    printf("GetDialogFromWindow of a document window NULL (decision) %d\n", GetDialogFromWindow(doc) == NULL);
    printf("CountDITL %d\n", d ? CountDITL(d) : -1);
    for (DialogItemIndex k = 1; k <= 8; ++k) item_line(d, k);

    DialogItemType type;
    Handle h = NULL;
    Rect r;
    if (d) GetDialogItem(d, 1, &type, &h, &r);
    ControlRef ok = item_control(d, 1);
    printf("button item handle is its control %d, kind", h && (ControlRef)h == ok);
    cc_kind("", ok);
    if (d) GetDialogItem(d, 6, &type, &h, &r);
    printf("user item handle NULL before SetDialogItem (decision) %d\n", h == NULL);
    ControlRef none = (ControlRef)1;
    OSErr cerr = d ? GetDialogItemAsControl(d, 3, &none) : -1;
    printf("static text without a hierarchy is not a control item (decision): %d\n", (int)cerr);
    item_text("item 3 keeps its text (decision)", d, 3);
    item_text("item 4", d, 4);
    item_text("item 7", d, 7);
    if (d) GetDialogItem(d, 4, &type, &h, &r);
    if (h) SetDialogItemText(h, cc_pstr("xyz"));
    item_text("SetDialogItemText item 4", d, 4);
    printf("initial focus item %d\n", d ? GetDialogKeyboardFocusItem(d) : -1);
    TEHandle te = d ? GetDialogTextEditHandle(d) : NULL;
    char out[256];
    dt_handle_text(te ? (**te).hText : NULL, te ? (**te).teLength : 0, out, sizeof(out));
    printf("the dialog's TERec holds the focused item's text \"%s\"\n", out);
    if (d) SelectDialogItemText(d, 4, 0, 32767);
    printf("SelectDialogItemText 0 32767: %d %d\n", te ? (**te).selStart : -1, te ? (**te).selEnd : -1);
    if (d) SelectDialogItemText(d, 7, 0, 0);
    printf("SelectDialogItemText on item 7 moves the focus: %d\n", d ? GetDialogKeyboardFocusItem(d) : -1);
    if (d) SelectDialogItemText(d, 4, 3, 3);

    printf("default item %d, cancel item %d\n", d ? GetDialogDefaultItem(d) : -1, d ? GetDialogCancelItem(d) : -1);
    Boolean isDefault = false;
    if (ok) GetControlData(ok, kControlEntireControl, kControlPushButtonDefaultTag, sizeof(isDefault), &isDefault, NULL);
    printf("item 1 draws as the default button before SetDialogDefaultItem %d\n", isDefault);
    OSErr derr = d ? SetDialogDefaultItem(d, 2) : -1;
    printf("SetDialogDefaultItem 2: %d, now %d\n", (int)derr, d ? GetDialogDefaultItem(d) : -1);
    if (d) SetDialogDefaultItem(d, 1);

    if (d) HideDialogItem(d, 5);
    item_rect("HideDialogItem 5", d, 5);
    ControlRef box = item_control(d, 5);
    printf("HideDialogItem moves the check box control and hides it %d\n", box && !IsControlVisible(box));
    if (d) HideDialogItem(d, 5);
    item_rect("hiding again does nothing", d, 5);
    if (d) ShowDialogItem(d, 5);
    item_rect("ShowDialogItem 5", d, 5);
    printf("shown check box control visible %d\n", box && IsControlVisible(box));
    Point in5 = {69, 20}, outside = {155, 20};
    printf("FindDialogItem in item 5 %d, outside %d\n", d ? FindDialogItem(d, in5) : -9, d ? FindDialogItem(d, outside) : -9);
    if (d) MoveDialogItem(d, 5, 20, 62);
    item_rect("MoveDialogItem 5 to 20 62", d, 5);
    Rect cb = {0, 0, 0, 0};
    if (box) GetControlBounds(box, &cb);
    printf("control follows %d %d %d %d\n", cb.top, cb.left, cb.bottom, cb.right);
    if (d) SizeDialogItem(d, 5, 100, 20);
    item_rect("SizeDialogItem 5 to 100 x 20", d, 5);
    if (d) MoveDialogItem(d, 5, 10, 60);
    if (d) SizeDialogItem(d, 5, 140, 18);

    OSStatus ierr = d ? InsertDialogItem(d, 1, kStaticTextDialogItem, text_handle("Inserted"), &(Rect){110, 10, 126, 90}) : -1;
    printf("InsertDialogItem after 1: %d, count %d\n", (int)ierr, d ? CountDITL(d) : -1);
    item_text("item 2 is the new item", d, 2);
    item_line(d, 3);
    ierr = d ? RemoveDialogItems(d, 2, 1, true) : -1;
    printf("RemoveDialogItems 2: %d, count %d\n", (int)ierr, d ? CountDITL(d) : -1);
    item_line(d, 2);

    dt_item more[1] = {{10, 10, 30, 90, kButtonDialogItem, "More", 0}};
    Handle extra = dt_ditl(more, 1);
    Rect content = {0, 0, 0, 0};
    if (d) AppendDITL(d, extra, appendDITLBottom);
    item_rect("appendDITLBottom", d, 9);
    if (dw) GetWindowBounds(dw, kWindowContentRgn, &content);
    printf("the dialog grew to hold it %d\n", content.bottom - content.top >= 190);
    if (d) AppendDITL(d, extra, appendDITLRight);
    item_rect("appendDITLRight", d, 10);
    if (dw) GetWindowBounds(dw, kWindowContentRgn, &content);
    printf("the dialog grew to hold it %d\n", content.right - content.left >= 390);
    if (d) AppendDITL(d, extra, -2);
    item_rect("relative to item 2", d, 11);
    if (d) AppendDITL(d, extra, overlayDITL);
    item_rect("overlayDITL", d, 12);
    printf("CountDITL after appending %d\n", d ? CountDITL(d) : -1);
    if (d) ShortenDITL(d, 4);
    printf("ShortenDITL 4: %d\n", d ? CountDITL(d) : -1);
    OSErr aerr = d ? AppendDialogItemList(d, 999, appendDITLBottom) : -1;
    printf("AppendDialogItemList of a missing DITL (decision) %d\n", (int)aerr);
    DisposeHandle(extra);

    if (d) GetDialogItem(d, 6, &type, &h, &r);
    UserItemUPP proc = NewUserItemUPP(draw_user);
    if (d) SetDialogItem(d, 6, type, (Handle)proc, &r);
    if (d) GetDialogItem(d, 6, &type, &h, &r);
    printf("SetDialogItem stores the draw proc %d\n", h == (Handle)proc);
    if (d) DrawDialog(d);
    printf("DrawDialog: draws %d, item %d, dialog port current %d\n", user_draws > 0, user_item, user_port_ok);
    user_draws = 0;
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, 200, 10, 220, 30);
    if (d) UpdateDialog(d, rgn);
    printf("UpdateDialog away from item 6 draws it %d\n", user_draws);
    SetRectRgn(rgn, 20, 85, 30, 95);
    if (d) UpdateDialog(d, rgn);
    printf("UpdateDialog over item 6 draws it %d\n", user_draws > 0);
    DisposeRgn(rgn);

    dt_post_key(0x0D, dt_key_return, 0);
    printf("Return: item %d\n", modal("Return", NULL));
    dt_post_key(0x03, dt_key_enter, 0);
    printf("Enter: item %d\n", modal("Enter", NULL));
    dt_post_key(0x1B, dt_key_escape, 0);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("Escape without a cancel item, then Return: item %d\n", modal("Escape", NULL));
    if (d) SetDialogCancelItem(d, 2);
    printf("SetDialogCancelItem 2: now %d\n", d ? GetDialogCancelItem(d) : -1);
    dt_post_key(0x1B, dt_key_escape, 0);
    printf("Escape: item %d\n", modal("Escape", NULL));
    dt_post_key('.', dt_key_period, cmdKey);
    printf("Command-period: item %d\n", modal("Command-period", NULL));
    if (d) SetDialogDefaultItem(d, 2);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("Return after SetDialogDefaultItem 2: item %d\n", modal("Return to 2", NULL));
    if (d) SetDialogDefaultItem(d, 1);
    if (d) SetDialogCancelItem(d, 5);
    dt_post_key(0x1B, dt_key_escape, 0);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("Escape with a check box as the cancel item, then Return: item %d\n", modal("Escape to 5", NULL));
    if (d) SetDialogCancelItem(d, 2);
    if (d) click_item(d, 1, 0);
    printf("click on OK: item %d\n", modal("click OK", NULL));
    if (d) click_item(d, 5, 0);
    printf("click on the check box: item %d\n", modal("click box", NULL));
    printf("check box value unchanged %d\n", box ? (int)GetControlValue(box) : -1);
    if (d) click_item(d, 6, 0);
    printf("click on the enabled user item: item %d\n", modal("click user item", NULL));
    if (d) click_item(d, 8, 0);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("click on the disabled radio button, then Return: item %d\n", modal("click radio", NULL));
    if (d) click_item(d, 3, 0);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("click on static text, then Return: item %d\n", modal("click static text", NULL));
    if (d) dt_click(GetDialogWindow(d), 220, 48, 0, 1);
    dt_post_text("hi");
    dt_post_key(0x0D, dt_key_return, 0);
    printf("click in edit text 7, type, Return: item %d\n", modal("type in 7", NULL));
    printf("focus %d\n", d ? GetDialogKeyboardFocusItem(d) : -1);
    item_text("item 7", d, 7);
    dt_post_key(0x09, dt_key_tab, 0);
    dt_post_text("Q");
    dt_post_key(0x0D, dt_key_return, 0);
    printf("Tab wraps to item 4 and selects its text (decision), type Q: item %d\n", modal("tab", NULL));
    printf("focus %d\n", d ? GetDialogKeyboardFocusItem(d) : -1);
    item_text("item 4", d, 4);
    dt_post_key(0x08, dt_key_delete, 0);
    dt_post_key(0x0D, dt_key_return, 0);
    printf("backspace, Return: item %d\n", modal("backspace", NULL));
    item_text("item 4", d, 4);

    dt_post_key('x', dt_key_x, 0);
    printf("filter: item %d", modal("filter", NewModalFilterUPP(filter)));
    printf(", first event keyDown %d, dialog passed %d\n", filter_first_what == keyDown, filter_dialog_ok);
    if (d) click_item(d, 1, 0);
    printf("a filter returning false lets the click through: item %d\n", modal("pass all", NewModalFilterUPP(pass_all)));
    EventRecord e;
    memset(&e, 0, sizeof(e));
    e.what = keyDown;
    e.message = 0x0D | (dt_key_return << 8);
    DialogItemIndex hit = -99;
    Boolean handled = d ? StdFilterProc(d, &e, &hit) : false;
    printf("StdFilterProc Return %d item %d", handled, hit);
    e.message = 'a';
    hit = -99;
    handled = d ? StdFilterProc(d, &e, &hit) : true;
    printf(", a letter %d\n", handled);
    ModalFilterUPP std = NULL;
    OSErr serr = GetStdFilterProc(&std);
    e.message = 0x0D | (dt_key_return << 8);
    hit = -99;
    handled = std && d ? InvokeModalFilterUPP(d, &e, &hit, std) : false;
    printf("GetStdFilterProc %d, present %d, Return %d item %d\n", (int)serr, std != NULL, handled, hit);
    EventMask mask = 0;
    OSStatus merr = d ? GetModalDialogEventMask(d, &mask) : -1;
    printf("modal event mask %d %04x\n", (int)merr, mask);
    if (d) SetModalDialogEventMask(d, everyEvent);
    mask = 0;
    if (d) GetModalDialogEventMask(d, &mask);
    printf("after SetModalDialogEventMask everyEvent %04x\n", mask);
    printf("SetDialogTracksCursor %d\n", d ? (int)SetDialogTracksCursor(d, true) : -1);

    DialogItemIndex button = 0;
    UInt32 wait = 0, left = 99;
    OSStatus terr = d ? GetDialogTimeout(d, &button, &wait, &left) : -1;
    printf("GetDialogTimeout without one %d\n", (int)terr);
    terr = d ? SetDialogTimeout(d, 2, 1) : -1;
    button = 0;
    terr = d ? GetDialogTimeout(d, &button, &wait, &left) : -1;
    printf("SetDialogTimeout 2 after 1 s: get %d button %d seconds %lu remaining at most 1 %d\n", (int)terr, button,
           (unsigned long)wait, left <= 1);
    printf("timeout: item %d\n", modal("timeout", NULL));

    WindowRef saved = dw;
    if (d) DisposeDialog(d);
    printf("DisposeDialog: window valid %d\n", saved ? IsValidWindowPtr(saved) : 0);

    dt_item mitems[3] = {
        {60, 120, 80, 190, kButtonDialogItem, "Go", 0},
        {10, 10, 26, 190, kEditTextDialogItem, "e", 0},
        {60, 10, 80, 80, kButtonDialogItem | kItemDisableBit, "No", 0},
    };
    Rect mb = {120, 120, 220, 320};
    DialogRef m = NewDialog(NULL, &mb, cc_pstr("Modeless"), true, noGrowDocProc, (WindowRef)-1, true, 0,
                            dt_ditl(mitems, 3));
    WindowRef mw = m ? GetDialogWindow(m) : NULL;
    if (mw) SelectWindow(mw);
    if (m) GetWindowClass(mw, &cls);
    printf("modeless dialog %d, class %ld\n", m != NULL, (long)cls);
    memset(&e, 0, sizeof(e));
    printf("IsDialogEvent null event %d\n", IsDialogEvent(&e));
    dt_post_key('k', 40, 0);
    memset(&e, 0, sizeof(e));
    WaitNextEvent(keyDownMask, &e, 0, NULL);
    DialogRef which = NULL;
    hit = -99;
    Boolean dsel = IsDialogEvent(&e) && DialogSelect(&e, &which, &hit);
    printf("key in the enabled edit text: DialogSelect %d item %d dialog %d\n", dsel, hit, which == m);
    item_text("the first edit text started with the insertion point before its text", m, 2);
    cc_flush();
    if (m) click_item(m, 1, 0);
    memset(&e, 0, sizeof(e));
    WaitNextEvent(mDownMask, &e, 0, NULL);
    which = NULL;
    hit = -99;
    dsel = IsDialogEvent(&e) && DialogSelect(&e, &which, &hit);
    printf("click on Go: DialogSelect %d item %d\n", dsel, hit);
    cc_flush();
    if (m) click_item(m, 3, 0);
    memset(&e, 0, sizeof(e));
    WaitNextEvent(mDownMask, &e, 0, NULL);
    hit = -99;
    dsel = IsDialogEvent(&e) && DialogSelect(&e, &which, &hit);
    printf("click on the disabled button: DialogSelect %d\n", dsel);
    cc_flush();
    memset(&e, 0, sizeof(e));
    e.what = updateEvt;
    e.message = (UInt32)mw;
    printf("update event: IsDialogEvent %d, DialogSelect %d\n", IsDialogEvent(&e), DialogSelect(&e, &which, &hit));
    if (m) SelectDialogItemText(m, 2, 0, 32767);
    if (m) DialogCopy(m);
    printf("DialogCopy: scrap length %ld\n", TEGetScrapLength());
    if (m) DialogCut(m);
    item_text("DialogCut", m, 2);
    if (m) DialogPaste(m);
    item_text("DialogPaste", m, 2);
    if (m) SelectDialogItemText(m, 2, 0, 32767);
    if (m) DialogDelete(m);
    item_text("DialogDelete", m, 2);
    SelectWindow(doc);
    memset(&e, 0, sizeof(e));
    printf("IsDialogEvent with a document window in front %d\n", IsDialogEvent(&e));
    if (m) DisposeDialog(m);

    dt_item hitems[4] = {
        {80, 120, 100, 190, kButtonDialogItem, "OK", 0},
        {10, 10, 26, 190, kStaticTextDialogItem | kItemDisableBit, "Hello ^0", 0},
        {40, 10, 56, 190, kEditTextDialogItem | kItemDisableBit, "edit", 0},
        {60, 10, 76, 60, kUserDialogItem, NULL, 0},
    };
    Rect hb = {150, 150, 260, 360};
    DialogRef hd = NewFeaturesDialog(NULL, &hb, cc_pstr("Hierarchy"), true, kWindowModalDialogProc, (WindowRef)-1,
                                     false, 0, dt_ditl(hitems, 4), kDialogFlagsUseControlHierarchy);
    WindowRef hw = hd ? GetDialogWindow(hd) : NULL;
    ControlRef root = NULL, super = NULL;
    OSErr rerr = hw ? GetRootControl(hw, &root) : -1;
    ControlRef hok = item_control(hd, 1);
    if (hok) GetSuperControl(hok, &super);
    printf("NewFeaturesDialog %d, root control %d, items embedded in it %d\n", hd != NULL, (int)rerr,
           root && super == root);
    cc_kind("static text item kind", item_control(hd, 2));
    cc_kind("edit text item kind", item_control(hd, 3));
    cc_kind("user item kind (decision)", item_control(hd, 4));
    ControlRef stxt = item_control(hd, 2);
    char shown[256] = "";
    Size actual = 0;
    if (stxt && GetControlData(stxt, 0, kControlStaticTextTextTag, sizeof(shown) - 1, shown, &actual) == noErr)
        shown[actual < 255 ? actual : 255] = 0;
    printf("the static text control has the text without its parameters \"%s\"\n", shown);
    item_text("and so has the item", hd, 2);
    ParamText(cc_pstr("Again"), NULL, NULL, NULL);
    actual = 0;
    shown[0] = 0;
    if (stxt && GetControlData(stxt, 0, kControlStaticTextTextTag, sizeof(shown) - 1, shown, &actual) == noErr)
        shown[actual < 255 ? actual : 255] = 0;
    printf("ParamText leaves it alone \"%s\"\n", shown);
    if (hd) GetDialogItem(hd, 3, &type, &h, &r);
    printf("with a hierarchy the edit text item's handle is its control %d\n",
           h && (ControlRef)h == item_control(hd, 3));
    if (h) SetDialogItemText(h, cc_pstr("new"));
    item_text("SetDialogItemText through the control", hd, 3);
    TEHandle ht = NULL;
    ControlRef etxt = item_control(hd, 3);
    if (etxt) GetControlData(etxt, kControlEditTextPart, kControlEditTextTEHandleTag, sizeof(ht), &ht, NULL);
    printf("GetDialogTextEditHandle is the edit control's TERec %d\n", ht && hd && GetDialogTextEditHandle(hd) == ht);
    user_draws = 0;
    if (hd) GetDialogItem(hd, 4, &type, &h, &r);
    if (hd) SetDialogItem(hd, 4, type, (Handle)proc, &r);
    if (hd) DrawDialog(hd);
    printf("user item proc in a hierarchy dialog drawn %d, item %d\n", user_draws > 0, user_item);
    if (hd) SizeDialogItem(hd, 2, 60, 16);
    if (hd) {
        GetDialogItem(hd, 2, &type, &h, &r);
        SetDialogItemText(h, cc_pstr("one two three four five six seven"));
    }
    Rect before2 = {0}, before1 = {0}, after2 = {0}, after1 = {0}, wbefore = {0}, wafter = {0};
    if (hd) GetDialogItem(hd, 2, &type, &h, &before2);
    if (hd) GetDialogItem(hd, 1, &type, &h, &before1);
    if (hw) GetWindowBounds(hw, kWindowContentRgn, &wbefore);
    OSErr serr2 = hd ? AutoSizeDialog(hd) : -1;
    if (hd) GetDialogItem(hd, 2, &type, &h, &after2);
    if (hd) GetDialogItem(hd, 1, &type, &h, &after1);
    if (hw) GetWindowBounds(hw, kWindowContentRgn, &wafter);
    int grew = (after2.bottom - after2.top) - (before2.bottom - before2.top);
    printf("AutoSizeDialog %d: text taller %d, item below moved by as much %d, window taller %d\n", (int)serr2, grew > 0,
           after1.top - before1.top == grew, wafter.bottom - wafter.top > wbefore.bottom - wbefore.top);
    if (hd) DisposeDialog(hd);

    SetDialogFont(kFontIDMonaco);
    DialogRef fd = NewDialog(NULL, &bounds, cc_pstr("Font"), false, dBoxProc, (WindowRef)-1, false, 0, dt_ditl(mitems, 1));
    printf("SetDialogFont applies to new dialogs %d\n", fd && GetPortTextFont(GetDialogPort(fd)) == kFontIDMonaco);
    SetDialogFont(systemFont);
    if (fd) DisposeDialog(fd);
    DisposeWindow(doc);
    printf("done\n");
    return 0;
}
