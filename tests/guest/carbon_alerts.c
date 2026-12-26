// sdk: 10.6
// Standard alerts and sheets (docs/specs/carbon-dialogs.md, Phase 2, "Standard alerts and
// sheets"). Input is posted before each blocking call. Expected results come from documentation
// only:
// - Dialogs.h: GetStandardAlertDefaultParams ("movable; no help button; default button with title
//   kAlertDefaultOKText; no cancel or other buttons"); kAlertDefaultOKText, kAlertDefaultCancelText
//   and kAlertDefaultOtherText (-1: "OK", "Cancel", "Don't Save"); the button numbers
//   kAlertStdAlertOKButton 1, CancelButton 2, OtherButton 3, HelpButton 4 ("On exit, contains the
//   item index of the button that was pressed"); CreateStandardAlert ("After CreateStandardAlert
//   returns, the alert is still invisible"; the strings "will all be retained during the creation of
//   the alert, and released when the alert is disposed by RunStandardAlert. There is no net change
//   to the refcount"); AlertStdCFStringAlertParamRec ("all standard alerts are movable"; the cancel
//   button is "activated by pressing Escape"); RunStandardAlert ("Shows, runs, and destroys";
//   "the DialogRef will be invalid after RunStandardAlert returns"); kStdAlertDoNotCloseOnHelp
//   ("RunStandardAlert will return with the help button item in the itemHit parameter, but the
//   window will remain up"); CreateStandardSheet ("the EventTargetRef passed to CreateStandardSheet
//   will receive a command event with one of the command IDs kHICommandOK, kHICommandCancel, or
//   kHICommandOther. The sheet is hidden and the sheet dialog destroyed before the command is
//   sent"); CloseStandardSheet ("This command, if not zero, will be sent").
// - Dialog Manager Reference (Carbon): StandardAlert "displays an alert box based on the values you
//   pass it ... It ignores alert stages".
// - MacWindows.h: kMovableModalWindowClass 4, kSheetWindowClass 11.
// - Dialogs.h: AlertStdCFStringAlertParamRec's icon, "Custom icon for display in the alert",
//   with kStdCFStringAlertVersionTwo; IconsCore.h: kSystemIconsCreator and kAlertStopIcon; Icons.h:
//   RegisterIconRefFromIconFamily, GetIconRefOwners. The icon is not one of the dialog's items.
// - Decisions of docs/specs/carbon-dialogs.md are marked "(decision)".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"
#include "event_pump.h"

static int filter_calls, filter_saw_alert;
static DialogRef expected_alert;
static pascal Boolean other_filter(DialogRef d, EventRecord *e, DialogItemIndex *item)
{
    ++filter_calls;
    filter_saw_alert = d == expected_alert;
    if (e->what == keyDown && (e->message & charCodeMask) == 'o') {
        *item = kAlertStdAlertOtherButton;
        return true;
    }
    return false;
}

static UInt32 sheet_command;
static int sheet_valid_at_command = -1;
static WindowRef sheet_window;
static pascal OSStatus command_handler(EventHandlerCallRef call, EventRef e, void *data)
{
    (void)call;
    (void)data;
    HICommand cmd;
    if (GetEventParameter(e, kEventParamDirectObject, typeHICommand, NULL, sizeof(cmd), NULL, &cmd) == noErr) {
        sheet_command = cmd.commandID;
        sheet_valid_at_command = sheet_window ? IsValidWindowPtr(sheet_window) : -1;
    }
    return noErr;
}

static void title_of(const char *label, DialogRef d, DialogItemIndex item)
{
    ControlRef c = NULL;
    CFStringRef s = NULL;
    if (d && GetDialogItemAsControl(d, item, &c) == noErr && c) CopyControlTitleAsCFString(c, &s);
    ui_cfstring(label, s);
    if (s) CFRelease(s);
}

static const char *cmd_name(UInt32 c, char out[5]) { return cc_text(c, out); }

static unsigned owners(IconRef r)
{
    UInt16 n = 0;
    return GetIconRefOwners(r, &n) ? 0xFFFFu : n;
}

/* The pixels left of the alert's text, where its icon is. */
static long icon_pixels(DialogRef d, unsigned char *out, long cap)
{
    Rect r = {10, 10, 80, 96};
    ShowWindow(GetDialogWindow(d));
    pump_events(0.3);
    DrawDialog(d);
    return dt_grab(GetDialogPort(d), &r, out, cap);
}

static int plain(const unsigned char *px, long n)
{
    for (long k = 4; k < n; ++k)
        if (px[k] != px[k - 4]) return 0;
    return 1;
}

int main(void)
{
    AlertStdCFStringAlertParamRec p;
    memset(&p, 0x55, sizeof(p));
    OSStatus err = GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionOne);
    printf("GetStandardAlertDefaultParams %d: version %lu movable %d help %d\n", (int)err, (unsigned long)p.version,
           p.movable, p.helpButton);
    printf("default text is kAlertDefaultOKText %d, cancel NULL %d, other NULL %d\n",
           p.defaultText == (CFStringRef)kAlertDefaultOKText, p.cancelText == NULL, p.otherText == NULL);
    printf("default button %d, cancel button %d, position %d, flags %lu\n", p.defaultButton, p.cancelButton, p.position,
           (unsigned long)p.flags);

    CFStringRef error = CFStringCreateWithCString(NULL, "The error", kCFStringEncodingUTF8);
    CFStringRef why = CFStringCreateWithCString(NULL, "The explanation", kCFStringEncodingUTF8);
    CFIndex before = CFGetRetainCount(error);
    p.cancelText = (CFStringRef)kAlertDefaultCancelText;
    p.otherText = (CFStringRef)kAlertDefaultOtherText;
    p.cancelButton = kAlertStdAlertCancelButton;
    DialogRef alert = NULL;
    err = CreateStandardAlert(kAlertCautionAlert, error, why, &p, &alert);
    WindowRef aw = alert ? GetDialogWindow(alert) : NULL;
    printf("CreateStandardAlert %d, alert %d, window %d\n", (int)err, alert != NULL, aw != NULL);
    printf("items %d", alert ? CountDITL(alert) : 0);
    for (DialogItemIndex k = 1; alert && k <= CountDITL(alert); ++k) {
        DialogItemType t = 0;
        Handle h = NULL;
        Rect r = {0, 0, 0, 0};
        GetDialogItem(alert, k, &t, &h, &r);
        printf(", type %d", t & 127);
    }
    printf("\n");
    printf("invisible until run %d\n", aw && !IsWindowVisible(aw));
    WindowClass cls = 0;
    if (aw) GetWindowClass(aw, &cls);
    printf("window class %ld\n", (long)cls);
    printf("the error string is retained %d\n", CFGetRetainCount(error) == before + 1);
    title_of("button 1 title", alert, kAlertStdAlertOKButton);
    title_of("button 2 title", alert, kAlertStdAlertCancelButton);
    title_of("button 3 title", alert, kAlertStdAlertOtherButton);
    dt_post_key_later(0x1B, dt_key_escape, 0);
    DialogItemIndex hit = -99;
    dt_watch("RunStandardAlert Escape");
    err = RunStandardAlert(alert, NULL, &hit);
    cc_flush();
    printf("RunStandardAlert with Escape %d: item %d\n", (int)err, hit);
    printf("the alert is destroyed %d, no net retain on the strings %d\n", aw ? !IsValidWindowPtr(aw) : 0,
           CFGetRetainCount(error) == before);

    GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionOne);
    p.otherText = CFSTR("Other");
    alert = NULL;
    CreateStandardAlert(kAlertNoteAlert, error, NULL, &p, &alert);
    title_of("custom other button title", alert, kAlertStdAlertOtherButton);
    expected_alert = alert;
    dt_post_key_later('o', dt_key_o, 0);
    hit = -99;
    dt_watch("RunStandardAlert filter");
    err = alert ? RunStandardAlert(alert, NewModalFilterUPP(other_filter), &hit) : -1;
    cc_flush();
    printf("RunStandardAlert with a filter %d: item %d, filter called with the alert %d\n", (int)err, hit,
           filter_calls > 0 && filter_saw_alert);

    GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionOne);
    p.helpButton = true;
    p.flags = kStdAlertDoNotCloseOnHelp;
    alert = NULL;
    CreateStandardAlert(kAlertStopAlert, error, why, &p, &alert);
    aw = alert ? GetDialogWindow(alert) : NULL;
    ControlRef help = NULL;
    if (alert) GetDialogItemAsControl(alert, kAlertStdAlertHelpButton, &help);
    printf("help button present %d\n", help != NULL);
    Point centre = cc_centre(help);
    if (help) dt_click(aw, centre.h, centre.v, 0, 1);
    hit = -99;
    dt_watch("RunStandardAlert help");
    err = alert ? RunStandardAlert(alert, NULL, &hit) : -1;
    cc_flush();
    printf("help with kStdAlertDoNotCloseOnHelp: item %d, window still up %d\n", hit,
           aw && IsValidWindowPtr(aw) && IsWindowVisible(aw));
    dt_post_key_later(0x0D, dt_key_return, 0);
    hit = -99;
    dt_watch("RunStandardAlert again");
    err = aw && IsValidWindowPtr(aw) ? RunStandardAlert(alert, NULL, &hit) : -1;
    cc_flush();
    printf("run again, Return: item %d\n", hit);

    dt_post_key_later(0x0D, dt_key_return, 0);
    SInt16 shit = -99;
    dt_watch("StandardAlert");
    OSErr serr = StandardAlert(kAlertPlainAlert, cc_pstr("Pascal error"), cc_pstr("Pascal explanation"), NULL, &shit);
    cc_flush();
    printf("StandardAlert with NULL parameters, Return %d: item %d\n", (int)serr, shit);
    AlertStdAlertParamRec pp;
    memset(&pp, 0, sizeof(pp));
    pp.defaultText = (ConstStringPtr)kAlertDefaultOKText;
    pp.cancelText = (ConstStringPtr)kAlertDefaultCancelText;
    pp.defaultButton = kAlertStdAlertOKButton;
    pp.cancelButton = kAlertStdAlertCancelButton;
    dt_post_key_later('.', dt_key_period, cmdKey);
    shit = -99;
    dt_watch("StandardAlert cancel");
    serr = StandardAlert(kAlertCautionAlert, cc_pstr("Pascal error"), NULL, &pp, &shit);
    cc_flush();
    printf("StandardAlert with a cancel button, Command-period %d: item %d\n", (int)serr, shit);

    WindowRef parent = ui_window(kDocumentWindowClass, kWindowStandardHandlerAttribute, 80, 80, 400, 500, 'P');
    ShowWindow(parent);
    SelectWindow(parent);
    EventTypeSpec spec = {kEventClassCommand, kEventCommandProcess};
    InstallEventHandler(GetWindowEventTarget(parent), NewEventHandlerUPP(command_handler), 1, &spec, NULL, NULL);
    GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionOne);
    p.cancelText = (CFStringRef)kAlertDefaultCancelText;
    p.otherText = (CFStringRef)kAlertDefaultOtherText;
    p.cancelButton = kAlertStdAlertCancelButton;
    DialogRef sheet = NULL;
    err = CreateStandardSheet(kAlertCautionAlert, error, why, &p, GetWindowEventTarget(parent), &sheet);
    sheet_window = sheet ? GetDialogWindow(sheet) : NULL;
    cls = 0;
    if (sheet_window) GetWindowClass(sheet_window, &cls);
    printf("CreateStandardSheet %d, class %ld, invisible %d\n", (int)err, (long)cls,
           sheet_window && !IsWindowVisible(sheet_window));
    err = sheet_window ? ShowSheetWindow(sheet_window, parent) : -1;
    printf("ShowSheetWindow %d, returns at once with the sheet up %d\n", (int)err,
           sheet_window && IsWindowVisible(sheet_window));
    dt_post_key_later(0x0D, dt_key_return, 0);
    dt_watch("sheet Return");
    pump_events(1.2);
    char name[5];
    printf("Return in the sheet sends %s, sheet already destroyed %d\n", cmd_name(sheet_command, name),
           sheet_valid_at_command == 0);
    sheet_command = 0;
    sheet = NULL;
    CreateStandardSheet(kAlertCautionAlert, error, why, &p, GetWindowEventTarget(parent), &sheet);
    sheet_window = sheet ? GetDialogWindow(sheet) : NULL;
    if (sheet_window) ShowSheetWindow(sheet_window, parent);
    dt_post_key_later(0x1B, dt_key_escape, 0);
    dt_watch("sheet Escape");
    pump_events(1.2);
    printf("Escape in the sheet sends %s\n", cmd_name(sheet_command, name));
    sheet_command = 0;
    sheet = NULL;
    CreateStandardSheet(kAlertCautionAlert, error, why, &p, GetWindowEventTarget(parent), &sheet);
    sheet_window = sheet ? GetDialogWindow(sheet) : NULL;
    if (sheet_window) ShowSheetWindow(sheet_window, parent);
    err = sheet ? CloseStandardSheet(sheet, kHICommandOther) : -1;
    printf("CloseStandardSheet %d sends %s, sheet destroyed %d\n", (int)err, cmd_name(sheet_command, name),
           sheet_window ? !IsValidWindowPtr(sheet_window) : 0);
    cc_flush();

    IconRef stop = NULL;
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertStopIcon, &stop);
    GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionOne);
    alert = NULL;
    CreateStandardAlert(kAlertStopAlert, error, NULL, &p, &alert);
    static unsigned char stop_px[70 * 86 * 4], custom_px[70 * 86 * 4];
    long n = alert ? icon_pixels(alert, stop_px, sizeof(stop_px)) : 0;
    printf("the stop alert shows an icon %d\n", n > 0 && !plain(stop_px, n));
    if (alert) DisposeDialog(alert);
    Handle fam = NewHandleClear(8 + 8 + 256);
    unsigned char *f = (unsigned char *)*fam;
    memcpy(f, "icns\0\0\1\x10ICN#\0\0\1\x08", 16);
    memset(f + 16, 0xFF, 256);
    IconRef custom = NULL;
    OSErr rerr = RegisterIconRefFromIconFamily('S32A', 'alrt', (IconFamilyHandle)fam, &custom);
    unsigned held = owners(custom);
    GetStandardAlertDefaultParams(&p, kStdCFStringAlertVersionTwo);
    p.icon = custom;
    alert = NULL;
    err = CreateStandardAlert(kAlertStopAlert, error, NULL, &p, &alert);
    printf("version 2 alert with an icon %d %d\n", (int)rerr, (int)err);
    long m = alert ? icon_pixels(alert, custom_px, sizeof(custom_px)) : 0;
    printf("it shows another icon %d\n", m == n && m > 0 && !plain(custom_px, m) && memcmp(custom_px, stop_px, (size_t)m) != 0);
    if (alert) DisposeDialog(alert);
    printf("disposing the alert releases the icon %d\n", owners(custom) == held);
    if (custom) UnregisterIconRef('S32A', 'alrt');
    if (custom) ReleaseIconRef(custom);
    if (stop) ReleaseIconRef(stop);
    DisposeHandle(fam);

    CFRelease(error);
    CFRelease(why);
    DisposeWindow(parent);
    printf("done\n");
    return 0;
}
