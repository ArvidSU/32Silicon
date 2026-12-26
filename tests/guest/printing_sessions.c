// sdk: 10.6
// Print jobs: Core Graphics and QuickDraw documents printed to PDF files under $TMPDIR, the
// scope rules, and a headless printer destination. Expected results come from the Carbon
// Printing Manager guide "Supporting Printing in Your Carbon Application" (the print loop, "Functions
// used out of sequence return the result code kPMOutOfScope", the page rectangle's (0,0) at the
// upper left of the imageable area, the file destination with kPMDocumentFormatPDF), the Core
// Printing Reference (PMSessionGetCGGraphicsContext: "The context's origin is at the lower-left
// corner of the sheet of paper, not the imageable area"; PMSessionSetDestination), the deprecation
// appendix ("the origin for the QuickDraw port is the upper-left corner of the imageable area";
// PMSessionBeginDocumentNoDialog draws into a QuickDraw port; PMSessionGetGraphicsContext), the
// Carbon Printing Reference (PMSessionBeginPage's pageFrame "currently unsupported"), Q&A QA1216,
// and PMCore.h. The PDF file names for a headless printer destination are docs/specs/printing.md's
// (Phase 2). Nothing is sent to a printer.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "printing_check.h"

static PMPageFormat test_format(void)
{
    PMPrinter generic = NULL;
    PMPaper paper = NULL;
    PMPageFormat pf = NULL;
    PMPaperMargins margins = {10, 20, 30, 40};
    if (PMCreateGenericPrinter(&generic) || !generic) return NULL;
    if (PMPaperCreateCustom(generic, CFSTR("scp-paper"), CFSTR("SCP Test"), 400, 300, &margins, &paper) || !paper)
        return NULL;
    return PMCreatePageFormatWithPMPaper(&pf, paper) == noErr ? pf : NULL;
}

int main(void)
{
    PMPrintSession session = NULL;
    PMCreateSession(&session);
    PMPageFormat pf = test_format();
    PMPrintSettings ps = NULL;
    PMCreatePrintSettings(&ps);
    printf("objects: %s\n", session && pf && ps ? "made" : "missing");
    if (!session || !pf || !ps) return 0;
    PMSessionValidatePageFormat(session, pf, kPMDontWantBoolean);
    PMPrintSettingsSetJobName(ps, CFSTR("SCP Job"));

    OSStatus s = PMSessionBeginPageNoDialog(session, pf, NULL);
    printf("begin page outside a document: %d\n", (int)s);
    CGContextRef ctx = NULL;
    s = PMSessionGetCGGraphicsContext(session, &ctx);
    printf("context outside a page: %d\n", (int)s);

    CFURLRef url = pr_url("scp-cg.pdf");
    s = PMSessionSetDestination(session, ps, kPMDestinationFile, kPMDocumentFormatPDF, url);
    PMDestinationType type = 0;
    PMSessionGetDestinationType(session, ps, &type);
    printf("file destination: %d type %u\n", (int)s, (unsigned)type);
    s = PMSessionBeginCGDocumentNoDialog(session, ps, pf);
    printf("begin Core Graphics document: %d\n", (int)s);
    s = PMSessionBeginPageNoDialog(session, NULL, NULL);
    ctx = NULL;
    OSStatus s2 = PMSessionGetCGGraphicsContext(session, &ctx);
    printf("page 1: %d, context %d %s\n", (int)s, (int)s2, ctx ? "given" : "none");
    if (ctx) {
        CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
        CGContextFillRect(ctx, CGRectMake(100, 100, 50, 50));
    }
    s = PMSessionEndPageNoDialog(session);
    printf("end page 1: %d\n", (int)s);
    PMRect frame = {0, 0, 10, 10};
    s = PMSessionBeginPageNoDialog(session, pf, &frame);
    ctx = NULL;
    PMSessionGetCGGraphicsContext(session, &ctx);
    if (ctx) {
        CGContextSetRGBFillColor(ctx, 0, 0, 1, 1);
        CGContextFillRect(ctx, CGRectMake(200, 150, 40, 40));
    }
    void *port = NULL;
    s2 = PMSessionGetGraphicsContext(session, kPMGraphicsContextQuickdraw, &port);
    printf("page 2 with a page frame: %d, graphics context %d, the Core Graphics context %s\n", (int)s, (int)s2,
           port && port == (void *)ctx ? "yes" : "no");
    s = PMSessionEndPageNoDialog(session);
    s2 = PMSessionEndDocumentNoDialog(session);
    printf("end page 2: %d, end document: %d, session error %d\n", (int)s, (int)s2, (int)PMSessionError(session));
    s = PMSessionEndDocumentNoDialog(session);
    printf("end document again: %d\n", (int)s);
    static const int cg_probes[3][2] = {{125, 125}, {300, 250}, {60, 200}};
    pr_pdf("Core Graphics PDF", "scp-cg.pdf", 1, cg_probes, 3);
    static const int cg_probes2[2][2] = {{220, 170}, {125, 125}};
    pr_pdf("Core Graphics PDF", "scp-cg.pdf", 2, cg_probes2, 2);

    url = pr_url("scp-qd.pdf");
    PMSessionSetDestination(session, ps, kPMDestinationFile, kPMDocumentFormatPDF, url);
    s = PMSessionBeginDocumentNoDialog(session, ps, pf);
    printf("begin QuickDraw document: %d\n", (int)s);
    PMSessionBeginPageNoDialog(session, pf, NULL);
    port = NULL;
    s = PMSessionGetGraphicsContext(session, kPMGraphicsContextQuickdraw, &port);
    Rect bounds = {0, 0, 0, 0};
    if (port) GetPortBounds((CGrafPtr)port, &bounds);
    printf("QuickDraw port: %d %s bounds %d %d %d %d\n", (int)s, port ? "given" : "none", bounds.top, bounds.left,
           bounds.bottom, bounds.right);
    if (port) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort((GrafPtr)port);
        RGBColor red = {0xFFFF, 0, 0};
        RGBForeColor(&red);
        Rect r = {0, 0, 50, 50};
        PaintRect(&r);
        Rect outside = {-10, -20, 0, 0};
        PaintRect(&outside);
        SetPort(saved);
    }
    ctx = NULL;
    s2 = PMSessionGetCGGraphicsContext(session, &ctx);
    printf("Core Graphics context in a QuickDraw document: %d\n", (int)s2);
    PMSessionEndPageNoDialog(session);
    s = PMSessionEndDocumentNoDialog(session);
    printf("end QuickDraw document: %d\n", (int)s);
    static const int qd_probes[4][2] = {{45, 265}, {100, 100}, {75, 265}, {10, 295}};
    pr_pdf("QuickDraw PDF", "scp-qd.pdf", 1, qd_probes, 4);

    char path[1024];
    pr_path(path, sizeof(path), "32Silicon print 1.pdf");
    unlink(path);
    PMSessionSetDestination(session, ps, kPMDestinationPrinter, NULL, NULL);
    s = PMSessionBeginCGDocumentNoDialog(session, ps, pf);
    PMSessionBeginPageNoDialog(session, NULL, NULL);
    PMSessionEndPageNoDialog(session);
    s2 = PMSessionEndDocumentNoDialog(session);
    printf("headless printer job: %d %d\n", (int)s, (int)s2);
    pr_pdf("headless printer job", "32Silicon print 1.pdf", 0, NULL, 0);
    PMRelease(ps);
    PMRelease(pf);
    PMRelease(session);
    return 0;
}
