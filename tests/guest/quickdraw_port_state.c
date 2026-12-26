// sdk: 10.6
// The accessors of a colour port: colours, patterns, pictures being saved, dirty and visible regions, and the graphics device globals.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"

static void colour(const char *label, RGBColor c) { printf("%s %04x %04x %04x\n", label, c.red, c.green, c.blue); }
static void rect(const char *label, Rect r) { printf("%s %d %d %d %d\n", label, r.top, r.left, r.bottom, r.right); }
static void region(const char *label, RgnHandle rgn)
{
    Rect r = {-1, -1, -1, -1};
    GetRegionBounds(rgn, &r);
    printf("%s empty %d rect %d bounds %d %d %d %d\n", label, EmptyRgn(rgn), IsRegionRectangular(rgn), r.top, r.left, r.bottom, r.right);
}

int main(void)
{
    GWorldPtr gw = qd_world(64, 48, 32);
    CGrafPtr port = gw;
    SetGWorld(gw, NULL);
    RGBColor c;
    colour("fore", *GetPortForeColor(port, &c));
    colour("back", *GetPortBackColor(port, &c));
    qd_fore(0x1234, 0x5678, 0x9ABC);
    qd_back(0xFFFF, 0x8000, 0x0001);
    colour("fore set", *GetPortForeColor(port, &c));
    colour("back set", *GetPortBackColor(port, &c));
    ForeColor(redColor);
    BackColor(cyanColor);
    colour("ForeColor red", *GetPortForeColor(port, &c));
    colour("BackColor cyan", *GetPortBackColor(port, &c));
    ForeColor(blackColor);
    BackColor(whiteColor);
    RGBColor op = {0x1111, 0x2222, 0x3333};
    SetPortOpColor(port, &op);
    colour("op colour", *GetPortOpColor(port, &c));
    Point pen = {7, 9};
    MoveTo(11, 13);
    GetPortPenLocation(port, &pen);
    printf("pen location %d %d\n", pen.v, pen.h);

    PixPatHandle a = NewPixPat(), b = NewPixPat(), got;
    RGBColor green = {0, 0xFFFF, 0};
    MakeRGBPat(a, &green);
    got = NewPixPat();
    printf("pen pattern type %d\n", (*GetPortPenPixPat(port, got))->patType);
    printf("back pattern type %d\n", (*GetPortBackPixPat(port, got))->patType);
    printf("fill pattern type %d\n", (*GetPortFillPixPat(port, got))->patType);
    SetPortPenPixPat(port, a);
    printf("pen pattern type set %d\n", (*GetPortPenPixPat(port, got))->patType);
    Rect box = {2, 2, 5, 5};
    PaintRect(&box);
    printf("painted %06lx\n", qd_rgb(gw, 3, 3));
    PenNormal();
    SetPortBackPixPat(port, a);
    EraseRect(&box);
    printf("erased %06lx\n", qd_rgb(gw, 3, 3));
    SetPortBackPixPat(port, b);
    SetPortFillPixPat(port, a);
    printf("fill pattern type set %d\n", (*GetPortFillPixPat(port, got))->patType);

    Rect bounds = {0, 0, 0, 0};
    SetPortBounds(port, &(Rect){10, 20, 58, 84});
    rect("bounds moved", *GetPortBounds(port, &bounds));
    Point point = {0, 0};
    LocalToGlobal(&point);
    printf("local 0 0 is global %d %d\n", point.v, point.h);
    Rect moved = {1, 2, 3, 4};
    rect("QDLocalToGlobalRect", *QDLocalToGlobalRect(port, &moved));
    rect("QDGlobalToLocalRect", *QDGlobalToLocalRect(port, &moved));
    Point there = {5, 6};
    QDLocalToGlobalPoint(port, &there);
    printf("QDLocalToGlobalPoint %d %d\n", there.v, there.h);
    RgnHandle rgn = NewRgn(), other = NewRgn();
    SetRectRgn(rgn, 1, 1, 9, 9);
    printf("returned the region %d\n", QDLocalToGlobalRegion(port, rgn) == rgn);
    region("QDLocalToGlobalRegion", rgn);
    QDGlobalToLocalRegion(port, rgn);
    region("QDGlobalToLocalRegion", rgn);
    SetPortBounds(port, &(Rect){0, 0, 48, 64});

    SetRectRgn(rgn, 5, 5, 20, 25);
    SetPortClipRegion(port, rgn);
    GetPortClipRegion(port, other);
    region("clip region", other);
    printf("visible region empty %d\n", IsPortVisibleRegionEmpty(port));
    SetRectRgn(rgn, 60, 40, 100, 100);
    SectRegionWithPortVisibleRegion(port, rgn);
    region("cut to the visible region", rgn);
    SetEmptyRgn(rgn);
    SetPortVisibleRegion(port, rgn);
    printf("visible region emptied %d\n", IsPortVisibleRegionEmpty(port));
    SetRectRgn(rgn, 0, 0, 64, 48);
    SetPortVisibleRegion(port, rgn);
    SetPortClipRegion(port, rgn);
    printf("valid %d", IsValidRgnHandle(rgn));
    printf(" NULL %d\n", IsValidRgnHandle(NULL));

    SetPort(port);
    printf("IsPortPictureBeingDefined %d", IsPortPictureBeingDefined(port));
    PicHandle picture = OpenPicture(&bounds);
    printf(" recording %d", IsPortPictureBeingDefined(port));
    Handle saved = SwapPortPicSaveHandle(port, NULL);
    printf(" saved %d while swapped %d", saved != NULL, IsPortPictureBeingDefined(port));
    SwapPortPicSaveHandle(port, saved);
    printf(" again %d", IsPortPictureBeingDefined(port));
    ClosePicture();
    KillPicture(picture);
    printf(" closed %d\n", IsPortPictureBeingDefined(port));
    printf("IsPortPolyBeingDefined %d", IsPortPolyBeingDefined(port));
    PolyHandle poly = OpenPoly();
    printf(" recording %d", IsPortPolyBeingDefined(port));
    saved = SwapPortPolySaveHandle(port, NULL);
    printf(" saved %d while swapped %d", saved != NULL, IsPortPolyBeingDefined(port));
    SwapPortPolySaveHandle(port, saved);
    ClosePoly();
    KillPoly(poly);
    printf(" closed %d\n", IsPortPolyBeingDefined(port));

    PortChanged((GrafPtr)port);
    printf("QDError %d\n", QDError());
    GDHandle device = GetGWorldDevice(gw), before = GetGDevice();
    printf("offscreen device current %d\n", device == before);
    GDeviceChanged(device);
    SetGDevice(GetMainDevice());
    printf("main device current %d low memory %d %d\n", GetGDevice() == GetMainDevice(), LMGetTheGDevice() == GetGDevice(), LMGetMainDevice() == GetMainDevice());
    LMSetTheGDevice(device);
    printf("LMSetTheGDevice %d\n", GetGDevice() == device);
    SetGDevice(before);
    printf("LMGetDeviceList %d\n", LMGetDeviceList() == GetDeviceList());
    LMSetDeviceList(LMGetDeviceList());
    LMSetMainDevice(LMGetMainDevice());
    printf("LMGetQDColors %d\n", LMGetQDColors() != NULL);
    RGBColor hilite = {1, 2, 3}, old;
    LMGetHiliteRGB(&old);
    LMSetHiliteRGB(&hilite);
    LMGetHiliteRGB(&c);
    colour("hilite", c);
    LMSetHiliteRGB(&old);
    short h = LMGetScrHRes(), v = LMGetScrVRes(), hr = 0, vr = 0;
    ScreenRes(&hr, &vr);
    printf("resolution %d %d ScreenRes %d %d\n", h, v, hr, vr);
    LMSetScrHRes(100);
    LMSetScrVRes(90);
    ScreenRes(&hr, &vr);
    printf("resolution set %d %d ScreenRes %d %d\n", LMGetScrHRes(), LMGetScrVRes(), hr, vr);
    LMSetScrHRes(h);
    LMSetScrVRes(v);
    printf("LMGetCursorNew %d", LMGetCursorNew());
    LMSetCursorNew(false);
    printf(" cleared %d\n", LMGetCursorNew());
    LMSetFractEnable(true);
    printf("LMGetFractEnable %d\n", LMGetFractEnable() != 0);
    LMSetFractEnable(false);

    UInt32 flags = QDSwapPortTextFlags(port, kQDUseCGTextRendering);
    printf("QDSwapPortTextFlags was %lu", (unsigned long)flags);
    flags = QDSwapPortTextFlags(port, kQDUseDefaultTextRendering);
    printf(" then %lu\n", (unsigned long)flags);

    printf("OffscreenVersion %lx\n", (unsigned long)OffscreenVersion());
    DisposePixPat(a);
    DisposePixPat(b);
    DisposePixPat(got);
    DisposeRgn(rgn);
    DisposeRgn(other);
    DisposeGWorld(gw);
    return 0;
}
