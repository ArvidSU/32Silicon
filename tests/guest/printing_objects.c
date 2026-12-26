// sdk: 10.6
// Printing Manager objects: sessions, papers, page formats, print settings, their rectangles
// and fields, the deprecated accessors, flattening, old print records and document formats.
// Expected results come from the MacOSX10.6.sdk PMCore.h, PMCoreDeprecated.h,
// PMDefinitions.h and PMDefinitionsDeprecated.h comments, the Carbon Printing Manager
// Reference and its deprecation appendix, and Inside Macintosh: Imaging With QuickDraw
// chapter 9 (the 120-byte TPrint record). The paper is made by the test (400 by 300 points,
// margins 10, 20, 30 and 40) so nothing depends on the host's printers. Choices the sources
// leave open are docs/specs/printing.md's decisions (Phase 1). Files are made only under $TMPDIR.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "printing_check.h"

static short big16(const unsigned char *p)
{
    short v;
    memcpy(&v, p, 2);
    return CFSwapInt16BigToHost(v);
}

static void print_record(const char *label, Handle h)
{
    if (!h || GetHandleSize(h) < 120) {
        printf("%s: none\n", label);
        return;
    }
    const unsigned char *p = (const unsigned char *)*h;
    printf("%s: %ld bytes version %d vres %d hres %d page %d %d %d %d paper %d %d %d %d first %d last %d copies %d\n",
           label, (long)GetHandleSize(h), big16(p), big16(p + 4), big16(p + 6),
           big16(p + 8), big16(p + 10), big16(p + 12), big16(p + 14),
           big16(p + 16), big16(p + 18), big16(p + 20), big16(p + 22),
           big16(p + 62), big16(p + 64), big16(p + 66));
}

int main(void)
{
    PMPrintSession session = NULL;
    OSStatus s = PMCreateSession(&session);
    printf("session: %d %s, error %d\n", (int)s, session ? "made" : "none", session ? (int)PMSessionError(session) : -1);
    PMPrinter generic = NULL;
    s = PMCreateGenericPrinter(&generic);
    printf("generic printer: %d %s\n", (int)s, generic ? "made" : "none");
    PMPaperMargins margins = {10, 20, 30, 40};
    PMPaper paper = NULL;
    s = PMPaperCreateCustom(generic, CFSTR("scp-paper"), CFSTR("SCP Test"), 400, 300, &margins, &paper);
    double w = 0, h = 0;
    if (paper) PMPaperGetWidth(paper, &w), PMPaperGetHeight(paper, &h);
    printf("custom paper: %d %.0f by %.0f\n", (int)s, w, h);
    PMPaper old = NULL;
    s = PMPaperCreate(generic, CFSTR("scp-old"), CFSTR("SCP Old"), 612, 792, &margins, &old);
    PMPaperMargins m = {0, 0, 0, 0};
    if (old) PMPaperGetMargins(old, &m);
    w = h = 0;
    if (old) PMPaperGetWidth(old, &w), PMPaperGetHeight(old, &h);
    printf("deprecated paper: %d %.0f by %.0f margins %.0f %.0f %.0f %.0f\n", (int)s, w, h, m.top, m.left, m.bottom, m.right);
    if (old) PMRelease(old);

    PMPageFormat pf = NULL;
    s = paper ? PMCreatePageFormatWithPMPaper(&pf, paper) : -1;
    printf("page format: %d %s\n", (int)s, pf ? "made" : "none");
    PMRect r = {0, 0, 0, 0};
    s = pf ? PMGetAdjustedPageRect(pf, &r) : -1;
    pr_rect("adjusted page", s, &r);
    s = pf ? PMGetAdjustedPaperRect(pf, &r) : -1;
    pr_rect("adjusted paper", s, &r);
    s = pf ? PMGetUnadjustedPageRect(pf, &r) : -1;
    pr_rect("unadjusted page", s, &r);
    s = pf ? PMGetPhysicalPageSize(pf, &r) : -1;
    pr_rect("physical page size", s, &r);
    s = pf ? PMGetPhysicalPaperSize(pf, &r) : -1;
    pr_rect("physical paper size", s, &r);
    PMResolution res = {0, 0};
    s = pf ? PMGetResolution(pf, &res) : -1;
    printf("drawing resolution: %d %.0f %.0f\n", (int)s, res.hRes, res.vRes);
    PMResolution twice = {144, 144};
    s = pf ? PMSetResolution(pf, &twice) : -1;
    if (pf) PMSessionValidatePageFormat(session, pf, kPMDontWantBoolean), PMGetAdjustedPageRect(pf, &r);
    pr_rect("page at 144 dpi", s, &r);
    PMResolution normal = {72, 72};
    if (pf) PMSetResolution(pf, &normal);
    s = pf ? PMSetScale(pf, 50.0) : -1;
    if (pf) PMSessionValidatePageFormat(session, pf, kPMDontWantBoolean), PMGetAdjustedPageRect(pf, &r);
    pr_rect("page at 50 percent", s, &r);
    if (pf) PMSetScale(pf, 100.0);
    s = pf ? PMSetOrientation(pf, kPMLandscape, kPMUnlocked) : -1;
    if (pf) PMSessionValidatePageFormat(session, pf, kPMDontWantBoolean), PMGetAdjustedPageRect(pf, &r);
    printf("landscape page: %d %.0f by %.0f\n", (int)s, r.right - r.left, r.bottom - r.top);
    if (pf) PMSetOrientation(pf, kPMPortrait, kPMUnlocked), PMSessionValidatePageFormat(session, pf, kPMDontWantBoolean);

    PMPrintSettings ps = NULL;
    s = PMCreatePrintSettings(&ps);
    printf("print settings: %d %s\n", (int)s, ps ? "made" : "none");
    s = ps ? PMSetJobNameCFString(ps, CFSTR("SCP Job")) : -1;
    CFStringRef name = NULL;
    OSStatus s2 = ps ? PMGetJobNameCFString(ps, &name) : -1;
    pr_cfstring("job name", s2, name);
    Str255 pname;
    memset(pname, 0, sizeof(pname));
    s = ps ? PMGetJobName(ps, pname) : -1;
    printf("job name as a Pascal string: %d \"%.*s\"\n", (int)s, pname[0], (const char *)pname + 1);
    s = ps ? PMSetJobName(ps, "\012Pascal Job") : -1;
    name = NULL;
    if (ps) PMGetJobNameCFString(ps, &name);
    pr_cfstring("job name set from Pascal", s, name);
    s = ps ? PMSetCopies(ps, 3, kPMUnlocked) : -1;
    if (ps) PMSetFirstPage(ps, 2, kPMUnlocked), PMSetLastPage(ps, 5, kPMUnlocked);
    UInt32 copies = 0, first = 0, last = 0;
    if (ps) PMGetCopies(ps, &copies), PMGetFirstPage(ps, &first), PMGetLastPage(ps, &last);
    printf("copies %u pages %u to %u\n", (unsigned)copies, (unsigned)first, (unsigned)last);
    PMColorMode mode = 0;
    s = ps ? PMGetColorMode(ps, &mode) : -1;
    printf("color mode: %d %u\n", (int)s, (unsigned)mode);
    s = ps ? PMSetColorMode(ps, kPMGray) : -1;
    mode = 0;
    if (ps) PMGetColorMode(ps, &mode);
    printf("set color mode: %d %u\n", (int)s, (unsigned)mode);
    PMDestinationType dest = 99;
    CFURLRef durl = (CFURLRef)1;
    s = ps ? PMGetDestination(ps, &dest, &durl) : -1;
    printf("destination: %d type %u url %s\n", (int)s, (unsigned)dest, durl ? "set" : "NULL");
    static const unsigned char blob[6] = {1, 2, 3, 4, 5, 6};
    s = ps ? PMSetPrintSettingsExtendedData(ps, 'scp!', sizeof(blob), (void *)blob) : -1;
    UInt32 bsize = 0;
    s2 = ps ? PMGetPrintSettingsExtendedData(ps, 'scp!', &bsize, NULL) : -1;
    unsigned char bback[6] = {0};
    if (ps) PMGetPrintSettingsExtendedData(ps, 'scp!', &bsize, bback);
    printf("extended data: set %d size %d %u, same %s\n", (int)s, (int)s2, (unsigned)bsize, !memcmp(bback, blob, 6) ? "yes" : "no");
    bsize = 0;
    s = ps ? PMGetPrintSettingsExtendedData(ps, 'none', &bsize, NULL) : -1;
    printf("missing extended data: %d\n", (int)s);

    Handle flat = NULL;
    s = pf ? PMFlattenPageFormat(pf, &flat) : -1;
    PMPageFormat pf2 = NULL;
    s2 = flat ? PMUnflattenPageFormat(flat, &pf2) : -1;
    if (pf2) PMGetAdjustedPaperRect(pf2, &r);
    printf("page format through a handle: %d %d\n", (int)s, (int)s2);
    pr_rect("unflattened paper", s2, &r);
    CFDataRef data = NULL;
    s = ps ? PMFlattenPrintSettingsToCFData(ps, &data) : -1;
    PMPrintSettings ps2 = NULL;
    s2 = data ? PMUnflattenPrintSettingsWithCFData(data, &ps2) : -1;
    name = NULL;
    copies = 0;
    if (ps2) PMGetJobNameCFString(ps2, &name), PMGetCopies(ps2, &copies);
    printf("print settings through data: %d %d copies %u\n", (int)s, (int)s2, (unsigned)copies);
    pr_cfstring("unflattened job name", s2, name);
    CFURLRef url = pr_url("scp-format.plist");
    s = pf ? PMFlattenPageFormatToURL(pf, url) : -1;
    PMPageFormat pf3 = NULL;
    s2 = PMUnflattenPageFormatWithURL(url, &pf3);
    if (pf3) PMGetAdjustedPageRect(pf3, &r);
    printf("page format through a file: %d %d\n", (int)s, (int)s2);
    pr_rect("page from the file", s2, &r);
    Handle bad = NewHandle(4);
    PMPageFormat pf4 = NULL;
    s = PMUnflattenPageFormat(bad, &pf4);
    printf("unflatten garbage: %d %s\n", (int)s, pf4 ? "made" : "none");

    Handle rec = NULL;
    s = session && ps && pf ? PMSessionMakeOldPrintRecord(session, ps, pf, &rec) : -1;
    printf("old print record: %d\n", (int)s);
    print_record("record", rec);
    PMPrintSettings ps3 = NULL;
    PMPageFormat pf5 = NULL;
    s = rec ? PMSessionConvertOldPrintRecord(session, rec, &ps3, &pf5) : -1;
    if (pf5) PMGetAdjustedPageRect(pf5, &r);
    copies = 0;
    if (ps3) PMGetCopies(ps3, &copies);
    printf("converted back: %d copies %u\n", (int)s, (unsigned)copies);
    pr_rect("converted page", s, &r);

    CFArrayRef formats = NULL;
    s = session ? PMSessionGetDocumentFormatGeneration(session, &formats) : -1;
    printf("document formats: %d %ld\n", (int)s, formats ? (long)CFArrayGetCount(formats) : -1L);
    if (formats && CFArrayGetCount(formats) > 0)
        pr_cfstring("first document format", s, CFArrayGetValueAtIndex(formats, 0));
    Boolean ok = false;
    s = session ? PMSessionIsDocumentFormatSupported(session, kPMDocumentFormatPDF, &ok) : -1;
    printf("PDF supported: %d %d\n", (int)s, ok);
    CFStringRef cg = kPMGraphicsContextCoreGraphics;
    CFArrayRef contexts = CFArrayCreate(NULL, (const void **)&cg, 1, &kCFTypeArrayCallBacks);
    s = session ? PMSessionSetDocumentFormatGeneration(session, kPMDocumentFormatPDF, contexts, NULL) : -1;
    printf("generate PDF through Core Graphics: %d\n", (int)s);

    s = session ? PMSessionEndPage(session) : -1;
    printf("end page outside a document: %d, session error %d\n", (int)s, session ? (int)PMSessionError(session) : -1);
    if (session) PMSessionSetError(session, noErr);
    s = session ? PMSessionError(session) : -1;
    printf("error after reset: %d\n", (int)s);
    if (ps) PMRelease(ps);
    if (pf) PMRelease(pf);
    s = session ? PMRelease(session) : -1;
    printf("release: %d\n", (int)s);
    return 0;
}
