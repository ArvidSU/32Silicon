// sdk: 10.6
// The Print and Page Setup dialogs, their sheets and the custom dialog calls, answered headless.
// Expected results come from the Carbon Printing Reference (PMSessionPrintDialog and
// PMSessionPageSetupDialog: OK updates the objects, Cancel leaves them unchanged, accepted
// true or false; PMSessionUseSheets: the dialog calls "return control immediately ... at which
// time the printing system calls your sheet-done function"; PMShowPrintDialogWithOptions
// "synchronous", the AsSheet calls "asynchronous"; PMSheetDoneProcPtr's arguments;
// PMSessionEnablePrinterPresets), the Carbon Printing Manager Reference's custom dialog group
// (PMSessionPrintDialogInit returns a PMDialog "ready for customization"; the Main calls call the
// initialization function before showing the dialog; PMGetDialogPtr; PMSetItemProc;
// PMSetDialogAccepted and PMSetDialogDone), PMApplication.h and PMApplicationDeprecated.h. The
// answers come from S32_PRINT_DIALOG, read at each call (docs/specs/printing.md, Phase 3);
// nothing is shown and nothing is printed.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "printing_check.h"

static int sheet_calls;
static PMPrintSession sheet_session;
static WindowRef sheet_window;
static Boolean sheet_accepted;

static void sheet_done(PMPrintSession session, WindowRef window, Boolean accepted)
{
    ++sheet_calls;
    sheet_session = session;
    sheet_window = window;
    sheet_accepted = accepted;
}

static int init_calls;
static PMPrintSettings init_settings;

static void print_init(PMPrintSettings settings, PMDialog *dialog)
{
    ++init_calls;
    init_settings = settings;
    (void)dialog;
}

static int setup_calls;

static void setup_init(PMPageFormat format, PMDialog *dialog)
{
    ++setup_calls;
    (void)format;
    (void)dialog;
}

static void item_proc(DialogRef dialog, short item)
{
    (void)dialog;
    (void)item;
}

static void run_loop(void)
{
    for (int k = 0; k < 20 && !sheet_calls; ++k) RunCurrentEventLoop(0.05);
}

int main(void)
{
    PMPrintSession session = NULL;
    PMPrintSettings ps = NULL;
    PMPageFormat pf = NULL;
    PMCreateSession(&session);
    PMCreatePrintSettings(&ps);
    PMPrinter generic = NULL;
    PMPaper paper = NULL;
    PMPaperMargins margins = {10, 20, 30, 40};
    if (PMCreateGenericPrinter(&generic) == noErr &&
        PMPaperCreateCustom(generic, CFSTR("scp-paper"), CFSTR("SCP Test"), 400, 300, &margins, &paper) == noErr)
        PMCreatePageFormatWithPMPaper(&pf, paper);
    printf("objects: %s\n", session && ps && pf ? "made" : "missing");
    if (!session || !ps || !pf) return 0;
    PMSetCopies(ps, 2, kPMUnlocked);

    unsetenv("S32_PRINT_DIALOG");
    Boolean accepted = true;
    OSStatus s = PMSessionPrintDialog(session, ps, pf, &accepted);
    UInt32 copies = 0;
    PMGetCopies(ps, &copies);
    printf("print dialog, no answer: %d accepted %d copies %u session error %d\n", (int)s, accepted, (unsigned)copies,
           (int)PMSessionError(session));
    setenv("S32_PRINT_DIALOG", "ok", 1);
    accepted = false;
    s = PMSessionPrintDialog(session, ps, pf, &accepted);
    printf("print dialog, ok: %d accepted %d\n", (int)s, accepted);
    setenv("S32_PRINT_DIALOG", "cancel", 1);
    accepted = true;
    s = PMSessionPageSetupDialog(session, pf, &accepted);
    printf("page setup, cancel: %d accepted %d\n", (int)s, accepted);
    setenv("S32_PRINT_DIALOG", "ok", 1);
    accepted = false;
    s = PMSessionPageSetupDialog(session, pf, &accepted);
    printf("page setup, ok: %d accepted %d\n", (int)s, accepted);
    accepted = false;
    s = PMShowPrintDialogWithOptions(session, ps, pf, kPMShowDefaultInlineItems | kPMShowInlineOrientation, &accepted);
    printf("print dialog with options: %d accepted %d\n", (int)s, accepted);

    char path[1024], answer[1100];
    pr_path(path, sizeof(path), "scp-saved.pdf");
    unlink(path);
    snprintf(answer, sizeof(answer), "pdf:%s", path);
    setenv("S32_PRINT_DIALOG", answer, 1);
    accepted = false;
    s = PMSessionPrintDialog(session, ps, pf, &accepted);
    PMDestinationType type = 0;
    PMSessionGetDestinationType(session, ps, &type);
    CFURLRef where = NULL;
    PMSessionCopyDestinationLocation(session, ps, &where);
    char wpath[1024] = "";
    if (where) CFURLGetFileSystemRepresentation(where, true, (UInt8 *)wpath, sizeof(wpath));
    printf("print dialog, save as PDF: %d accepted %d destination %u location %s\n", (int)s, accepted, (unsigned)type,
           !strcmp(wpath, path) ? "the answer" : "other");
    s = PMSessionBeginCGDocument(session, ps, pf);
    PMSessionBeginPage(session, pf, NULL);
    PMSessionEndPage(session);
    OSStatus s2 = PMSessionEndDocument(session);
    printf("print the job: %d %d\n", (int)s, (int)s2);
    pr_pdf("saved PDF", "scp-saved.pdf", 0, NULL, 0);

    setenv("S32_PRINT_DIALOG", "ok", 1);
    Rect bounds = {100, 100, 300, 400};
    WindowRef window = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &bounds, &window);
    PMPrintSession sheets = NULL;
    PMCreateSession(&sheets);
    s = PMSessionUseSheets(sheets, window, sheet_done);
    accepted = true;
    s2 = PMSessionPrintDialog(sheets, ps, pf, &accepted);
    printf("use sheets: %d, print dialog %d returned with %d done calls\n", (int)s, (int)s2, sheet_calls);
    run_loop();
    printf("sheet done: %d calls, session %s window %s accepted %d\n", sheet_calls, sheet_session == sheets ? "same" : "other",
           sheet_window == window ? "same" : "other", sheet_accepted);
    sheet_calls = 0;
    setenv("S32_PRINT_DIALOG", "cancel", 1);
    s = PMShowPageSetupDialogAsSheet(sheets, pf, window, sheet_done);
    printf("page setup sheet: %d returned with %d done calls\n", (int)s, sheet_calls);
    run_loop();
    printf("page setup sheet done: %d calls accepted %d\n", sheet_calls, sheet_accepted);
    sheet_calls = 0;
    setenv("S32_PRINT_DIALOG", "ok", 1);
    s = PMShowPrintDialogWithOptionsAsSheet(sheets, ps, pf, kPMHideInlineItems, window, sheet_done);
    run_loop();
    printf("print sheet with options: %d, %d calls accepted %d\n", (int)s, sheet_calls, sheet_accepted);
    PMRelease(sheets);

    s = PMSessionEnablePrinterPresets(session, kPMPresetGraphicsTypePhoto);
    s2 = PMSessionDisablePrinterPresets(session);
    printf("presets: %d %d\n", (int)s, (int)s2);

    PMDialog dialog = NULL;
    s = PMSessionPrintDialogInit(session, ps, pf, &dialog);
    DialogRef dref = NULL;
    s2 = dialog ? PMGetDialogPtr(dialog, &dref) : -1;
    printf("custom print dialog: %d %s, dialog %d %s\n", (int)s, dialog ? "made" : "none", (int)s2, dref ? "given" : "none");
    PMItemUPP item = NULL;
    if (dialog) PMSetItemProc(dialog, item_proc), PMGetItemProc(dialog, &item);
    ModalFilterUPP filter = (ModalFilterUPP)1;
    if (dialog) PMSetModalFilterProc(dialog, NULL), PMGetModalFilterProc(dialog, &filter);
    Boolean flag1 = false, flag2 = false;
    if (dialog) PMSetDialogAccepted(dialog, true), PMGetDialogAccepted(dialog, &flag1);
    if (dialog) PMSetDialogDone(dialog, true), PMGetDialogDone(dialog, &flag2);
    printf("dialog fields: item proc %s filter %s accepted %d done %d\n", item == item_proc ? "same" : "other",
           filter ? "set" : "NULL", flag1, flag2);
    accepted = false;
    s = PMSessionPrintDialogMain(session, ps, pf, &accepted, print_init);
    printf("custom print dialog main: %d accepted %d, init called %d with %s settings\n", (int)s, accepted, init_calls,
           init_settings == ps ? "the" : "other");
    PMDialog setup = NULL;
    s = PMSessionPageSetupDialogInit(session, pf, &setup);
    accepted = false;
    s2 = PMSessionPageSetupDialogMain(session, pf, &accepted, setup_init);
    printf("custom page setup: %d %d accepted %d, init called %d\n", (int)s, (int)s2, accepted, setup_calls);
    unsetenv("S32_PRINT_DIALOG");
    PMRelease(ps);
    PMRelease(pf);
    PMRelease(session);
    return 0;
}
