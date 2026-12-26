// sdk: 10.6
// The Printing Manager's non-session calls (PM_USE_SESSION_APIS 0 in PMCoreDeprecated.h and
// PMApplicationDeprecated.h): PMBegin and PMEnd, PMError, page formats and print settings,
// the print loop with PMGetGrafPtr, the dialogs, printer information, old print records,
// PMGeneral and PostScript. Expected results come from those headers' comments, the Carbon
// Printing Manager Reference (2003) and its deprecation appendix (PMSessionGeneral "returns the
// result code kPMNotImplemented for any unsupported opcodes"; PICT + PS "is not available on
// Intel-based systems"; PMSetIdleProc "does nothing in Mac OS X"), the Carbon printing guide's
// scope rules ("Functions used out of sequence return the result code kPMOutOfScope"), and
// docs/specs/printing.md's decisions (Phase 4). A headless printer job is written to a PDF file
// under $TMPDIR; nothing is sent to a printer.
#define PM_USE_SESSION_APIS 0
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <string.h>
#include <sys/utsname.h>
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "printing_check.h"

static void pages_in(const char *label, const char *name)
{
    char path[1024];
    pr_path(path, sizeof(path), name);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGPDFDocumentRef doc = url && access(path, R_OK) == 0 ? CGPDFDocumentCreateWithURL(url) : NULL;
    if (url) CFRelease(url);
    printf("%s: %d pages\n", label, doc ? (int)CGPDFDocumentGetNumberOfPages(doc) : -1);
    if (doc) CGPDFDocumentRelease(doc);
}

int main(void)
{
    OSStatus s = PMNewPageFormat(NULL);
    printf("before PMBegin: %d, error %d\n", (int)s, (int)PMError());
    s = PMBegin();
    printf("begin: %d, error %d\n", (int)s, (int)PMError());
    PMPageFormat pf = NULL;
    PMPrintSettings ps = NULL;
    s = PMNewPageFormat(&pf);
    OSStatus s2 = pf ? PMDefaultPageFormat(pf) : -1;
    Boolean changed = true;
    OSStatus s3 = pf ? PMValidatePageFormat(pf, &changed) : -1;
    printf("page format: %d %d %d changed %d\n", (int)s, (int)s2, (int)s3, changed);
    s = PMNewPrintSettings(&ps);
    s2 = ps ? PMDefaultPrintSettings(ps) : -1;
    s3 = ps ? PMValidatePrintSettings(ps, &changed) : -1;
    printf("print settings: %d %d %d\n", (int)s, (int)s2, (int)s3);
    PMRect page = {0, 0, 0, 0};
    if (pf) PMGetAdjustedPageRect(pf, &page);
    printf("page rectangle at the origin: %s, not empty: %s\n", page.top == 0 && page.left == 0 ? "yes" : "no",
           page.bottom > 0 && page.right > 0 ? "yes" : "no");

    UInt32 count = 0;
    s = PMGetPrinterResolutionCount(&count);
    PMResolution res = {0, 0};
    s2 = PMGetPrinterResolution(kPMDefaultResolution, &res);
    printf("printer resolutions: %d count at least 1 %s, default %d positive %s\n", (int)s, count >= 1 ? "yes" : "no",
           (int)s2, res.hRes > 0 && res.vRes > 0 ? "yes" : "no");
    PMResolution first = {0, 0};
    s = PMGetIndexedPrinterResolution(1, &first);
    printf("first resolution: %d positive %s\n", (int)s, first.hRes > 0 && first.vRes > 0 ? "yes" : "no");
    Boolean postscript = true;
    s = PMIsPostScriptDriver(&postscript);
    printf("PostScript driver: %d %d\n", (int)s, postscript);
    s = PMSetIdleProc(NULL);
    printf("idle proc: %d\n", (int)s);

    Handle rec = NULL;
    s = ps && pf ? PMMakeOldPrintRecord(ps, pf, &rec) : -1;
    printf("old print record: %d %ld bytes\n", (int)s, rec ? (long)GetHandleSize(rec) : -1L);
    PMPrintSettings ps2 = NULL;
    PMPageFormat pf2 = NULL;
    s = rec ? PMConvertOldPrintRecord(rec, &ps2, &pf2) : -1;
    printf("converted: %d %s %s\n", (int)s, ps2 ? "settings" : "none", pf2 ? "format" : "none");
    struct {
        short iOpCode, iError;
        long lReserved;
        Handle hPrint;
    } general = {8, 0, 0, rec};
    s = PMGeneral((Ptr)&general);
    printf("general getRotnOp: %d\n", (int)s);
    s = PMPostScriptBegin();
    printf("PostScript outside a page: %d\n", (int)s);
    s = PMEnableColorSync();
    printf("ColorSync outside a page: %d\n", (int)s);

    char path[1024];
    pr_path(path, sizeof(path), "32Silicon print 1.pdf");
    unlink(path);
    PMPrintContext context = NULL;
    s = ps && pf ? PMBeginDocument(ps, pf, &context) : -1;
    printf("begin document: %d %s\n", (int)s, context ? "context" : "none");
    s = context ? PMBeginPage(context, NULL) : -1;
    GrafPtr port = NULL;
    s2 = context ? PMGetGrafPtr(context, &port) : -1;
    printf("page: %d port %d %s\n", (int)s, (int)s2, port ? "given" : "none");
    if (port) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort(port);
        Rect r = {0, 0, 40, 40};
        PaintRect(&r);
        SetPort(saved);
    }
    s = PMPostScriptBegin();
    printf("PostScript in a PDF job: %d\n", (int)s);
    s = context ? PMEndPage(context) : -1;
    s2 = context ? PMEndDocument(context) : -1;
    printf("end page %d, end document %d, error %d\n", (int)s, (int)s2, (int)PMError());
    pages_in("headless printer job", "32Silicon print 1.pdf");
    s = PMSetError(kPMCancel);
    printf("set error: %d, error now %d\n", (int)s, (int)PMError());
    PMSetError(noErr);
    if (rec) DisposeHandle(rec);
    s = pf ? PMDisposePageFormat(pf) : -1;
    s2 = ps ? PMDisposePrintSettings(ps) : -1;
    printf("dispose: %d %d\n", (int)s, (int)s2);
    s = PMEnd();
    printf("end: %d\n", (int)s);
    s = PMNewPrintSettings(&ps);
    printf("after PMEnd: %d, error %d\n", (int)s, (int)PMError());
    s = PMBegin();
    s2 = PMBegin();
    printf("begin %d, begin again %d\n", (int)s, (int)s2);
    pf = NULL;
    PMNewPageFormat(&pf);
    s = PMDefaultPageFormat(pf);
    s2 = PMDefaultPrintSettings(ps);
    printf("defaults %d %d\n", (int)s, (int)s2);

    struct utsname os;
    uname(&os);
    if (!strncmp(os.release, "11.", 3)) {
        printf("[the dialogs wait for a person]\n");
        PMEnd();
        return 0;
    }
    unsetenv("S32_PRINT_DIALOG");
    Boolean accepted = true;
    s = ps && pf ? PMPrintDialog(ps, pf, &accepted) : -1;
    printf("print dialog, no answer: %d accepted %d\n", (int)s, accepted);
    setenv("S32_PRINT_DIALOG", "ok", 1);
    accepted = false;
    s = pf ? PMPageSetupDialog(pf, &accepted) : -1;
    printf("page setup, ok: %d accepted %d\n", (int)s, accepted);
    PMDialog dialog = NULL;
    s = ps ? PMPrintDialogInit(ps, &dialog) : -1;
    PMDialog dialog2 = NULL;
    s2 = ps && pf ? PMPrintDialogInitWithPageFormat(ps, pf, &dialog2) : -1;
    accepted = false;
    s3 = ps && pf ? PMPrintDialogMain(ps, pf, &accepted, NULL) : -1;
    printf("custom print dialogs: %d %d main %d accepted %d\n", (int)s, (int)s2, (int)s3, accepted);
    dialog = NULL;
    s = pf ? PMPageSetupDialogInit(pf, &dialog) : -1;
    accepted = false;
    s2 = pf ? PMPageSetupDialogMain(pf, &accepted, NULL) : -1;
    printf("custom page setup: %d main %d accepted %d\n", (int)s, (int)s2, accepted);
    unsetenv("S32_PRINT_DIALOG");
    PMEnd();
    return 0;
}
