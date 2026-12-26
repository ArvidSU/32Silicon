// sdk: 10.6
/* QuickDraw: the guest-visible layouts, and the fields of a new GWorld's port, pixel map and
   device. docs/specs/quickdraw.md, "Guest-visible structures" and phase 3.
   The sizes and offsets lines are properties of the 10.6 SDK headers for -target i386
   (OPAQUE_TOOLBOX_STRUCTS 0 exposes GrafPort, CGrafPort and GrafVars, which Carbon makes
   opaque); they pin the layout the runtime must keep in guest memory. Expected values of the
   other lines come from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 4 Table 4-3 (initial CGrafPort values:
     portVersion with the high 2 bits set, clipRgn (-32768,-32768,32767,32767), pnSize (1,1),
     patCopy, pnVis 0, txMode srcOr, fgColor blackColor, bkColor whiteColor, pnLocHFrac 0.5,
     NIL picSave/rgnSave/polySave/grafProcs), PixMap fields (pixelType RGBDirect 16 for direct
     pixels, cmpCount 3, cmpSize 8 or 5, hRes/vRes 72 dpi as Fixed, pmVersion baseAddr32 4 for
     a 32-bit base address), ch. 5 GDevice (gdType directType 2 for direct, clutType 0 for
     indexed devices), ch. 6 NewGWorld (the visible region is the boundary rectangle; depths
     1, 2, 4, 8, 16 and 32).
   - Universal Binary Programming Guidelines, "GWorlds": NewGWorld makes k16BE555PixelFormat and
     k32ARGBPixelFormat by default and the native-endian formats (k16LE555PixelFormat,
     k32BGRAPixelFormat on Intel) with kNativeEndianPixMap. */
#define OPAQUE_TOOLBOX_STRUCTS 0
#include <ApplicationServices/ApplicationServices.h>
#include <stddef.h>
#include "qd_check.h"

#define OFF(type, field) printf(" %s %d", #field, (int)offsetof(type, field))

static void pixmap_line(const char *label, short depth, GWorldFlags flags)
{
    Rect r = {0, 0, 4, 8};
    GWorldPtr gw = NULL;
    OSErr err = NewGWorld(&gw, depth, &r, NULL, NULL, flags);
    if (err || !gw) {
        printf("%s error %d\n", label, err);
        return;
    }
    PixMapHandle pm = GetGWorldPixMap(gw);
    PixMapPtr p = *pm;
    CTabHandle ct = p->pmTable;
    GDHandle gd = GetGWorldDevice(gw);
    printf("%s type %d size %d cmpCount %d cmpSize %d format %08lx flag %04x hRes %08lx vRes %08lx version %d ctSize %d "
           "gdType %d\n",
           label, p->pixelType, p->pixelSize, p->cmpCount, p->cmpSize, (unsigned long)p->pixelFormat,
           p->rowBytes & 0xC000, (unsigned long)p->hRes, (unsigned long)p->vRes, p->pmVersion,
           depth <= 8 && qd_valid(ct) ? (*ct)->ctSize : -1, qd_valid(gd) ? (*gd)->gdType : -1);
    DisposeGWorld(gw);
}

int main(void)
{
    printf("sizes GrafPort %d CGrafPort %d GrafVars %d PixMap %d BitMap %d Region %d Picture %d Polygon %d GDevice %d\n",
           (int)sizeof(GrafPort), (int)sizeof(CGrafPort), (int)sizeof(GrafVars), (int)sizeof(PixMap),
           (int)sizeof(BitMap), (int)sizeof(MacRegion), (int)sizeof(Picture), (int)sizeof(MacPolygon),
           (int)sizeof(GDevice));
    printf("sizes ColorTable %d ColorSpec %d PixPat %d Cursor %d CCrsr %d PenState %d CQDProcs %d QDProcs %d ITab %d "
           "OpenCPicParams %d\n",
           (int)sizeof(ColorTable), (int)sizeof(ColorSpec), (int)sizeof(PixPat), (int)sizeof(Cursor),
           (int)sizeof(CCrsr), (int)sizeof(PenState), (int)sizeof(CQDProcs), (int)sizeof(QDProcs), (int)sizeof(ITab),
           (int)sizeof(OpenCPicParams));
    printf("CGrafPort");
    OFF(CGrafPort, portPixMap);
    OFF(CGrafPort, portVersion);
    OFF(CGrafPort, grafVars);
    OFF(CGrafPort, chExtra);
    OFF(CGrafPort, pnLocHFrac);
    OFF(CGrafPort, portRect);
    OFF(CGrafPort, visRgn);
    OFF(CGrafPort, clipRgn);
    OFF(CGrafPort, bkPixPat);
    OFF(CGrafPort, rgbFgColor);
    OFF(CGrafPort, rgbBkColor);
    OFF(CGrafPort, pnLoc);
    OFF(CGrafPort, pnSize);
    OFF(CGrafPort, pnMode);
    OFF(CGrafPort, pnPixPat);
    OFF(CGrafPort, fillPixPat);
    OFF(CGrafPort, pnVis);
    OFF(CGrafPort, txFont);
    OFF(CGrafPort, txFace);
    OFF(CGrafPort, txMode);
    OFF(CGrafPort, txSize);
    OFF(CGrafPort, spExtra);
    OFF(CGrafPort, fgColor);
    OFF(CGrafPort, bkColor);
    OFF(CGrafPort, colrBit);
    OFF(CGrafPort, picSave);
    OFF(CGrafPort, rgnSave);
    OFF(CGrafPort, polySave);
    OFF(CGrafPort, grafProcs);
    printf("\nPixMap");
    OFF(PixMap, rowBytes);
    OFF(PixMap, bounds);
    OFF(PixMap, pmVersion);
    OFF(PixMap, packType);
    OFF(PixMap, packSize);
    OFF(PixMap, hRes);
    OFF(PixMap, vRes);
    OFF(PixMap, pixelType);
    OFF(PixMap, pixelSize);
    OFF(PixMap, cmpCount);
    OFF(PixMap, cmpSize);
    OFF(PixMap, pixelFormat);
    OFF(PixMap, pmTable);
    OFF(PixMap, pmExt);
    printf("\nGDevice");
    OFF(GDevice, gdType);
    OFF(GDevice, gdITable);
    OFF(GDevice, gdResPref);
    OFF(GDevice, gdSearchProc);
    OFF(GDevice, gdCompProc);
    OFF(GDevice, gdFlags);
    OFF(GDevice, gdPMap);
    OFF(GDevice, gdRefCon);
    OFF(GDevice, gdNextGD);
    OFF(GDevice, gdRect);
    OFF(GDevice, gdMode);
    printf("\nPixPat");
    OFF(PixPat, patMap);
    OFF(PixPat, patData);
    OFF(PixPat, patXData);
    OFF(PixPat, patXValid);
    OFF(PixPat, patXMap);
    OFF(PixPat, pat1Data);
    printf("\nCCrsr");
    OFF(CCrsr, crsrMap);
    OFF(CCrsr, crsrData);
    OFF(CCrsr, crsr1Data);
    OFF(CCrsr, crsrMask);
    OFF(CCrsr, crsrHotSpot);
    OFF(CCrsr, crsrXTable);
    OFF(CCrsr, crsrID);
    printf("\nGrafVars");
    OFF(GrafVars, rgbOpColor);
    OFF(GrafVars, rgbHiliteColor);
    OFF(GrafVars, pmFgColor);
    OFF(GrafVars, pmFgIndex);
    OFF(GrafVars, pmBkColor);
    OFF(GrafVars, pmBkIndex);
    OFF(GrafVars, pmFlags);
    printf("\n");

    Rect r = {0, 0, 4, 8};
    GWorldPtr gw = NULL;
    if (NewGWorld(&gw, 32, &r, NULL, NULL, 0) || !gw) {
        printf("no gworld\n");
        return 0;
    }
    CGrafPtr port = gw;
    printf("port version bits %d pixmap %d portRect %d %d %d %d pnSize %d,%d pnMode %d pnVis %d\n",
           (port->portVersion & 0xC000) == 0xC000, port->portPixMap == GetGWorldPixMap(gw), port->portRect.top,
           port->portRect.left, port->portRect.bottom, port->portRect.right, port->pnSize.h, port->pnSize.v,
           port->pnMode, port->pnVis);
    printf("port text font %d face %d mode %d size %d spExtra %ld chExtra %d fgColor %ld bkColor %ld colrBit %d "
           "pnLocHFrac %04x\n",
           port->txFont, port->txFace, port->txMode, port->txSize, (long)port->spExtra, port->chExtra,
           (long)port->fgColor, (long)port->bkColor, port->colrBit, (unsigned short)port->pnLocHFrac);
    printf("port rgbFg %04x %04x %04x rgbBk %04x %04x %04x saves %d %d %d grafProcs %d\n", port->rgbFgColor.red,
           port->rgbFgColor.green, port->rgbFgColor.blue, port->rgbBkColor.red, port->rgbBkColor.green,
           port->rgbBkColor.blue, port->picSave == NULL, port->rgnSave == NULL, port->polySave == NULL,
           port->grafProcs == NULL);
    Rect cb = {0, 0, 0, 0}, vb = {0, 0, 0, 0};
    GetRegionBounds(port->clipRgn, &cb);
    GetRegionBounds(port->visRgn, &vb);
    printf("port clip %d %d %d %d vis %d %d %d %d\n", cb.top, cb.left, cb.bottom, cb.right, vb.top, vb.left, vb.bottom,
           vb.right);
    SetGWorld(gw, NULL);
    qd_fore(0x1234, 0x5678, 0x9ABC);
    printf("RGBForeColor stored %04x %04x %04x\n", port->rgbFgColor.red, port->rgbFgColor.green, port->rgbFgColor.blue);
    PenSize(3, 4);
    PenMode(patXor);
    MoveTo(5, 6);
    printf("pen fields %d,%d size %d,%d mode %d\n", port->pnLoc.h, port->pnLoc.v, port->pnSize.h, port->pnSize.v,
           port->pnMode);
    GDHandle gd = GetGWorldDevice(gw);
    if (qd_valid(gd))
        printf("device pmap %d rect %d %d %d %d\n", (*gd)->gdPMap == GetGWorldPixMap(gw), (*gd)->gdRect.top,
               (*gd)->gdRect.left, (*gd)->gdRect.bottom, (*gd)->gdRect.right);
    GDHandle main = GetMainDevice();
    if (qd_valid(main) && qd_valid((*main)->gdPMap)) {
        PixMapPtr mp = *(*main)->gdPMap;
        printf("main device type %d pixel type %d size %d cmpCount %d cmpSize %d top-left %d,%d\n", (*main)->gdType,
               mp->pixelType, mp->pixelSize, mp->cmpCount, mp->cmpSize, (*main)->gdRect.left, (*main)->gdRect.top);
    }

    pixmap_line("depth 32", 32, 0);
    pixmap_line("depth 16", 16, 0);
    pixmap_line("depth 32 native", 32, kNativeEndianPixMap);
    pixmap_line("depth 16 native", 16, kNativeEndianPixMap);
    pixmap_line("depth 8", 8, 0);
    pixmap_line("depth 4", 4, 0);
    pixmap_line("depth 2", 2, 0);
    pixmap_line("depth 1", 1, 0);
    return 0;
}
