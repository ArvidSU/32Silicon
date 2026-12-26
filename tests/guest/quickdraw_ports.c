// sdk: 10.6
/* QuickDraw phases 1 and 2: the current port and device, threads, coordinates, SetOrigin,
   pattern origin, port size and position, port accessors, definitions in progress, QDError and
   the QuickDraw globals. docs/specs/quickdraw.md, "Model" and phases 1 and 2.
   Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 2 "Bitmaps" (subtracting the boundary
     rectangle's top-left from a local point gives the global point), GlobalToLocal,
     LocalToGlobal, SetOrigin (moves the port rectangle, boundary rectangle and visible region
     but not the clipping region or the pen), PortSize, MovePortTo; ch. 3 OpenRgn ("calling
     SetPort while a region is being formed discontinues formation"; the rgnSave field can be
     set to NIL and restored); ch. 4 Table 4-3 (initial pnLocHFrac 0.5, spExtra 0, chExtra 0);
     ch. 6 GetGWorld/SetGWorld/GetGWorldDevice; QDError's result codes (cDepthErr -157).
   - QuickdrawAPI.h: QDSwapPort (returns whether the port changed; "the GetPort/SetPort calls act
     on per-thread globals"), QDGlobalToLocalPoint/QDLocalToGlobalRect, QDSetPatternOrigin (its
     SetOrigin example), Swap*SaveHandle, IsPort*BeingDefined, SetQDError, CreateNewPort.
   - Listing A-5 of Imaging With QuickDraw gives the ltGray (8822...) and dkGray (77DD...)
     patterns; white is all 0 bits and black all 1 bits (ch. 3 "Bit Patterns"). */
#include <Carbon/Carbon.h>
#include <pthread.h>
#include "qd_check.h"

static GWorldPtr a, b;
static CGrafPtr thread_saw;

static void *other_thread(void *unused)
{
    (void)unused;
    SetPort((GrafPtr)b);
    GrafPtr p = NULL;
    GetPort(&p);
    thread_saw = (CGrafPtr)p;
    return NULL;
}

static void pat_line(const char *label, const Pattern *p)
{
    printf("%s %02x%02x%02x%02x%02x%02x%02x%02x\n", label, p->pat[0], p->pat[1], p->pat[2], p->pat[3], p->pat[4],
           p->pat[5], p->pat[6], p->pat[7]);
}

static void bounds_line(const char *label, CGrafPtr port)
{
    Rect pr = {0, 0, 0, 0}, pb = {0, 0, 0, 0}, vb = {0, 0, 0, 0}, cb = {0, 0, 0, 0};
    RgnHandle vis = NewRgn(), clip = NewRgn();
    GetPortBounds(port, &pr);
    GetPixBounds(GetPortPixMap(port), &pb);
    GetPortVisibleRegion(port, vis);
    GetPortClipRegion(port, clip);
    GetRegionBounds(vis, &vb);
    GetRegionBounds(clip, &cb);
    printf("%s port %d %d %d %d pixmap %d %d %d %d vis %d %d %d %d clip top %d\n", label, pr.top, pr.left, pr.bottom,
           pr.right, pb.top, pb.left, pb.bottom, pb.right, vb.top, vb.left, vb.bottom, vb.right, cb.top);
    DisposeRgn(vis);
    DisposeRgn(clip);
}

int main(void)
{
    Rect r;
    SetRect(&r, 0, 0, 8, 8);
    a = qd_world(8, 8, 32);
    SetRect(&r, 20, 10, 50, 30);
    if (!a || NewGWorld(&b, 32, &r, NULL, NULL, 0) || !b) {
        printf("no gworld\n");
        return 0;
    }
    SetPort((GrafPtr)a);
    GrafPtr p = NULL;
    GetPort(&p);
    printf("SetPort/GetPort %d\n", p == (GrafPtr)a);
    CGrafPtr old = NULL;
    Boolean changed = QDSwapPort(b, &old);
    GetPort(&p);
    printf("QDSwapPort changed %d old is a %d now b %d\n", changed, old == a, p == (GrafPtr)b);
    printf("QDSwapPort same %d\n", QDSwapPort(b, NULL));
    CGrafPtr gp = NULL;
    GDHandle gd = NULL;
    GetGWorld(&gp, &gd);
    printf("GetGWorld b %d device is b's %d\n", gp == b, gd == GetGWorldDevice(b));
    SetGWorld(a, NULL);
    printf("GetGDevice after SetGWorld(a) is a's %d\n", GetGDevice() == GetGWorldDevice(a));
    pthread_t t;
    pthread_create(&t, NULL, other_thread, NULL);
    pthread_join(t, NULL);
    GetPort(&p);
    printf("thread saw b %d, main still a %d\n", thread_saw == b, p == (GrafPtr)a);

    SetGWorld(b, NULL);
    Point pt = {0, 0};
    GlobalToLocal(&pt);
    printf("GlobalToLocal of 0,0 in b %d,%d\n", pt.h, pt.v);
    LocalToGlobal(&pt);
    printf("LocalToGlobal back %d,%d\n", pt.h, pt.v);
    SetGWorld(a, NULL);
    Point q = {0, 0};
    QDGlobalToLocalPoint(b, &q);
    Rect lr = {10, 20, 12, 25};
    QDLocalToGlobalRect(b, &lr);
    printf("QDGlobalToLocalPoint %d,%d QDLocalToGlobalRect %d %d %d %d\n", q.h, q.v, lr.top, lr.left, lr.bottom, lr.right);

    Rect all;
    SetRect(&all, 0, 0, 8, 8);
    EraseRect(&all);
    MoveTo(1, 2);
    SetOrigin(5, 3);
    bounds_line("SetOrigin", a);
    GetPen(&pt);
    printf("pen after SetOrigin %d,%d\n", pt.h, pt.v);
    pt.h = 0;
    pt.v = 0;
    GlobalToLocal(&pt);
    printf("GlobalToLocal after SetOrigin %d,%d\n", pt.h, pt.v);
    SetRect(&r, 5, 3, 6, 4);
    PaintRect(&r);
    printf("local 5,3 is buffer 0,0: %c\n", qd_char(qd_rgb(a, 0, 0)));
    EraseRect(&r);
    Pattern diagonal = {{0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01}};
    SetRect(&r, 5, 3, 13, 11);
    FillRect(&r, &diagonal);
    printf("pattern at buffer 0,0 %c 3,5 %c\n", qd_char(qd_rgb(a, 0, 0)), qd_char(qd_rgb(a, 3, 5)));
    Point origin;
    SetPt(&origin, -5, -3);
    QDSetPatternOrigin(origin);
    SetPt(&origin, 0, 0);
    QDGetPatternOrigin(&origin);
    FillRect(&r, &diagonal);
    printf("pattern origin %d,%d buffer 0,0 %c 3,5 %c\n", origin.h, origin.v, qd_char(qd_rgb(a, 0, 0)),
           qd_char(qd_rgb(a, 3, 5)));
    SetPt(&origin, 0, 0);
    QDSetPatternOrigin(origin);
    SetOrigin(0, 0);
    bounds_line("SetOrigin back", a);
    PortSize(4, 6);
    MovePortTo(2, 1);
    bounds_line("PortSize MovePortTo", a);
    PortSize(8, 8);
    MovePortTo(0, 0);

    printf("spExtra %ld chExtra %d fracH %u color %d offscreen %d\n", (long)GetPortSpExtra(a), GetPortChExtra(a),
           (unsigned short)GetPortFracHPenLocation(a), IsPortColor(a), IsPortOffscreen(a));
    SetPortFracHPenLocation(a, 0x4000);
    printf("fracH set %u\n", (unsigned short)GetPortFracHPenLocation(a));
    SetPortTextFont(a, 3);
    SetPortTextSize(a, 18);
    SetPortTextFace(a, bold | italic);
    SetPortTextMode(a, srcXor);
    printf("text font %d size %d face %d mode %d\n", GetPortTextFont(a), GetPortTextSize(a), GetPortTextFace(a),
           GetPortTextMode(a));
    printf("grafProcs %d\n", GetPortGrafProcs(a) == NULL);

    printf("defining region %d", IsPortRegionBeingDefined(a));
    RgnHandle rgn = NewRgn();
    OpenRgn();
    printf(" %d", IsPortRegionBeingDefined(a));
    SetRect(&r, 0, 0, 2, 2);
    FrameRect(&r);
    Handle save = SwapPortRegionSaveHandle(a, NULL);
    SetRect(&r, 4, 4, 6, 6);
    FrameRect(&r);
    printf(" %d", IsPortRegionBeingDefined(a));
    SwapPortRegionSaveHandle(a, save);
    CloseRgn(rgn);
    Rect rb = {0, 0, 0, 0};
    GetRegionBounds(rgn, &rb);
    printf(" %d, suspended part left out: bbox %d %d %d %d\n", IsPortRegionBeingDefined(a), rb.top, rb.left, rb.bottom,
           rb.right);
    printf("defining polygon %d", IsPortPolyBeingDefined(a));
    PolyHandle poly = OpenPoly();
    printf(" %d", IsPortPolyBeingDefined(a));
    ClosePoly();
    printf(" %d\n", IsPortPolyBeingDefined(a));
    if (poly) KillPoly(poly);
    printf("defining picture %d", IsPortPictureBeingDefined(a));
    PicHandle pic = OpenPicture(&all);
    printf(" %d", IsPortPictureBeingDefined(a));
    ClosePicture();
    printf(" %d\n", IsPortPictureBeingDefined(a));
    if (pic) KillPicture(pic);

    GWorldPtr bad = NULL;
    OSErr err = NewGWorld(&bad, 3, &all, NULL, NULL, 0);
    printf("NewGWorld depth 3 %d QDError %d\n", err, QDError());
    SetQDError(paramErr);
    printf("SetQDError %d\n", QDError());

    Pattern pat;
    memset(&pat, 0x33, sizeof pat);
    pat_line("white", GetQDGlobalsWhite(&pat));
    pat_line("black", GetQDGlobalsBlack(&pat));
    pat_line("ltGray", GetQDGlobalsLightGray(&pat));
    pat_line("dkGray", GetQDGlobalsDarkGray(&pat));
    GetQDGlobalsGray(&pat);
    int checker = 1;
    for (int k = 0; k < 8; ++k) {
        int bits = 0;
        for (int bit = 0; bit < 8; ++bit) bits += (pat.pat[k] >> bit) & 1;
        if (bits != 4 || (k && pat.pat[k] != (unsigned char)~pat.pat[k - 1])) checker = 0;
    }
    printf("gray is a checkerboard %d\n", checker);
    BitMap screen;
    memset(&screen, 0, sizeof screen);
    GetQDGlobalsScreenBits(&screen);
    printf("screenBits bounds origin %d,%d nonempty %d\n", screen.bounds.left, screen.bounds.top,
           screen.bounds.right > screen.bounds.left && screen.bounds.bottom > screen.bounds.top);
    printf("QDDone %d %d\n", QDDone(NULL), QDDone((GrafPtr)a));

    CGrafPtr fresh = CreateNewPort();
    printf("CreateNewPort valid %d color %d\n", fresh && IsValidPort(fresh), fresh && IsPortColor(fresh));
    if (fresh) {
        DisposePort(fresh);
    }
    return 0;
}
