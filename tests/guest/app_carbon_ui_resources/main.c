// sdk: 10.6
// Toolbox resources: byte order in memory, and windows made from 'WIND' resources and classic
// procIDs (docs/specs/carbon-ui.md, "Resources"; docs/specs/carbon-windows.md, Phases 1 and 4).
// The resources are in resources.txt, big-endian as on disk. Expected results come from
// documentation only:
// - Universal Binary Programming Guidelines, "Custom Resource Data": "if your application runs on
//   an Intel-based Macintosh, Mac OS X swaps bytes so that your application icon, menus, and other
//   standard resources appear correctly ... if you define your own private resource data types ...
//   you need to account for byte-ordering differences"; CarbonCore Endian.h: "A set of pre-defined
//   flippers are implemented by the Carbon frameworks for most common resource manager ... data
//   types". So GetResource gives the Toolbox's own types in native order and a private type as it
//   is on disk.
// - Inside Macintosh: Macintosh Toolbox Essentials: the 'WIND' (p. 4-124), 'wctb' (4-127), 'MENU'
//   (3-151), 'MBAR' (3-155), 'CNTL' (5-118), 'DLOG' (6-148), 'ALRT' (6-150) and 'DITL' (6-151)
//   formats, with the alignment byte and positioning word of the MacWindows.r and Dialogs.r Rez
//   templates; GetNewCWindow ("behind ... Pointer(-1)" in front, NIL behind all other windows; it
//   returns NIL if the definition function cannot be read; a 'wctb' with the same ID is used);
//   centerMainScreen 0x280A; the window definition IDs (zoomDocProc 8, plainDBox 2, procID = 16 x
//   resource ID + variation code).
// - MacWindows.h: GetWVariant ("the low four bits of a window's procID"); RegisterWindowDefinition
//   ("Since WDEFs can no longer be packaged as code resources on Carbon, the procID can no longer
//   refer directly to a WDEF resource ... Passing NULL allows you to unregister");
//   kWindowMovableModalDialogProc 1043, kWindowFloatGrowProc 1059, floatSideZoomProc 1997;
//   GetWindowContentColor.
// - Decisions in docs/specs/carbon-windows.md: the procID-to-class table (document procIDs get the
//   collapse box; zoom procIDs give kWindowFullZoomAttribute; grow procIDs give
//   kWindowResizableAttribute); CreateWindowFromResource gives resNotFound when there is no 'wind'
//   resource.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static SInt16 word(Handle h, int offset) { return *(SInt16 *)(*h + offset); }
static SInt32 lword(Handle h, int offset) { return *(SInt32 *)(*h + offset); }

static int init_variant = -1;

static long wdef(short variant, WindowRef w, short message, long param)
{
    (void)w;
    (void)param;
    if (message == kWindowMsgInitialize) init_variant = variant;
    return 0;
}

static void describe(const char *label, WindowRef w)
{
    WindowClass cls = 0;
    WindowAttributes a = 0;
    GetWindowClass(w, &cls);
    GetWindowAttributes(w, &a);
    printf("%s: class %u, close %d, zoom %d, resizable %d, collapse %d, side title %d\n", label, (unsigned)cls,
           (a & kWindowCloseBoxAttribute) != 0, (a & kWindowFullZoomAttribute) == kWindowFullZoomAttribute,
           (a & kWindowResizableAttribute) != 0, (a & kWindowCollapseBoxAttribute) != 0,
           (a & kWindowSideTitlebarAttribute) != 0);
}

int main(void)
{
    Handle h = GetResource('WIND', 128);
    printf("WIND procID %d, rect %d %d %d %d, refcon %08x\n", h ? word(h, 8) : -1, h ? word(h, 0) : -1, h ? word(h, 2) : -1,
           h ? word(h, 4) : -1, h ? word(h, 6) : -1, h ? (unsigned)lword(h, 14) : 0);
    h = GetResource('wctb', 128);
    printf("wctb size %d, part %d, red %04x\n", h ? word(h, 6) : -1, h ? word(h, 8) : -1, h ? (UInt16)word(h, 10) : 0);
    h = GetResource('MENU', 128);
    printf("MENU id %d, enable flags %08x\n", h ? word(h, 0) : -1, h ? (unsigned)lword(h, 10) : 0);
    h = GetResource('MBAR', 128);
    printf("MBAR count %d, second %d\n", h ? word(h, 0) : -1, h ? word(h, 4) : -1);
    h = GetResource('DLOG', 128);
    printf("DLOG items %d, top %d, procID %d\n", h ? word(h, 18) : -1, h ? word(h, 0) : -1, h ? word(h, 8) : -1);
    h = GetResource('DITL', 129);
    printf("DITL count %d, rect %d %d %d %d, type %d, text %.2s\n", h ? word(h, 0) : -1, h ? word(h, 6) : -1,
           h ? word(h, 8) : -1, h ? word(h, 10) : -1, h ? word(h, 12) : -1, h ? (*h)[14] : -1, h ? *h + 16 : "");
    h = GetResource('ALRT', 130);
    printf("ALRT items %d, stages %04x\n", h ? word(h, 8) : -1, h ? (UInt16)word(h, 10) : 0);
    h = GetResource('CNTL', 131);
    printf("CNTL procID %d, refcon %08x, max %d, title %.*s\n", h ? word(h, 16) : -1, h ? (unsigned)lword(h, 18) : 0,
           h ? word(h, 12) : -1, h ? (*h)[22] : 0, h ? *h + 23 : "");
    h = GetResource('S32d', 128);
    printf("private type stays big-endian %d\n", h ? word(h, 0) : -1);

    WindowRef w = GetNewCWindow(128, NULL, (WindowRef)-1);
    printf("WIND 128 window %d\n", w != NULL);
    describe("zoomDocProc with a close box", w);
    Rect r;
    GetWindowBounds(w, kWindowContentRgn, &r);
    printf("content %d %d %d %d, visible %d, variant %d, kind %d, refcon %08lx\n", r.top, r.left, r.bottom, r.right,
           IsWindowVisible(w), GetWVariant(w), GetWindowKind(w), (unsigned long)GetWRefCon(w));
    Str255 title;
    GetWTitle(w, title);
    printf("title %.*s\n", title[0], (const char *)title + 1);
    RGBColor color = {1, 2, 3};
    OSStatus err = GetWindowContentColor(w, &color);
    printf("content colour from wctb %d: %04x %04x %04x\n", (int)err, color.red, color.green, color.blue);

    WindowRef plain = GetNewWindow(129, NULL, NULL);
    describe("plainDBox", plain);
    printf("visible %d, front is WIND 128 %d\n", IsWindowVisible(plain), GetWindowList() == w);
    WindowRef last = GetWindowList();
    while (last && GetNextWindow(last)) last = GetNextWindow(last);
    printf("behind NULL puts it last %d\n", last == plain);
    Rect screen;
    GetAvailableWindowPositioningBounds(GetMainDevice(), &screen);
    GetWindowBounds(plain, kWindowContentRgn, &r);
    int dh = (r.left - screen.left) - (screen.right - r.right), dv = (r.top - screen.top) - (screen.bottom - r.bottom);
    printf("size kept %d, centred on the main screen %d\n", r.right - r.left == 200 && r.bottom - r.top == 100,
           dh >= -2 && dh <= 2 && dv >= -2 && dv <= 2);

    Rect b;
    SetRect(&b, 100, 100, 300, 200);
    WindowRef m = NewCWindow(NULL, &b, (const unsigned char *)"\005Modal", false, kWindowMovableModalDialogProc, (WindowRef)-1, false, 0);
    describe("kWindowMovableModalDialogProc", m);
    WindowRef f = NewCWindow(NULL, &b, (const unsigned char *)"\005Float", false, kWindowFloatGrowProc, (WindowRef)-1, true, 0);
    describe("kWindowFloatGrowProc", f);
    WindowRef s = NewCWindow(NULL, &b, (const unsigned char *)"\004Side", false, floatSideZoomProc, (WindowRef)-1, false, 0);
    describe("floatSideZoomProc", s);
    WindowRef d = NewWindow(NULL, &b, (const unsigned char *)"\003Doc", false, noGrowDocProc, (WindowRef)-1, true, 0);
    describe("noGrowDocProc", d);

    printf("unregistered WDEF 200 %d\n", NewCWindow(NULL, &b, (const unsigned char *)"\001X", false, 200 * 16, (WindowRef)-1, false, 0) == NULL);
    WindowDefSpec spec;
    spec.defType = kWindowDefProcPtr;
    spec.u.defProc = NewWindowDefUPP(wdef);
    printf("register WDEF 200 %d\n", (int)RegisterWindowDefinition(200, &spec));
    WindowRef c = NewCWindow(NULL, &b, (const unsigned char *)"\006Custom", false, 200 * 16 + 3, (WindowRef)-1, false, 0);
    printf("registered WDEF 200: window %d, initialized with variant %d\n", c != NULL, init_variant);
    RegisterWindowDefinition(200, NULL);
    printf("unregistered again %d\n", NewCWindow(NULL, &b, (const unsigned char *)"\001X", false, 200 * 16, (WindowRef)-1, false, 0) == NULL);

    WindowRef none = (WindowRef)1;
    printf("no wind resource %d\n", (int)CreateWindowFromResource(128, &none));
    return 0;
}
