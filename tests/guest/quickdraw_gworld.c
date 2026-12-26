// sdk: 10.6
/* QuickDraw phase 3: GWorlds in full, pixel maps, pixel patterns, colour tables, the Color
   Manager, the Palette Manager and graphics devices. docs/specs/quickdraw.md, "Phase 3".
   Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 6 UpdateGWorld (clipPix keeps the image
     clipped at the bottom and right, stretchPix scales it, newDepth translates it; gwFlagErr
     on failure), GetPixelsState/LockPixels/UnlockPixels/AllowPurgePixels/NoPurgePixels
     (pixelsLocked bit 7, pixelsPurgeable bit 6), NewGWorld with noNewDevice (uses the given
     device's depth), PixMap32Bit; ch. 4 NewPixMap (fields copied from the current device's pixel
     map, 72 dpi), CopyPixMap (the colour table is copied, the base address pointer is shared),
     NewPixPat (pat1Data 50% gray), MakeRGBPat (patMap bounds (0,0,8,8)), PenPixPat/BackPixPat/
     FillCRect (pixel patterns ignore the pattern mode and the colours), GetCTable (32 + depth
     gives the gray tables, NIL for a missing ID), CTabChanged (a new seed from GetCTSeed);
     ch. 5 SetDeviceAttribute/TestDeviceAttribute, NewGDevice (all gdFlags false; mode 128 or
     -1 leaves gdDevType clear), GetMaxDevice, DeviceLoop.
   - Inside Macintosh: Advanced Color Imaging Reference, ch. 1 (Palette Manager: NewPalette,
     Get/SetEntryColor, Get/SetEntryUsage, CTab2Palette, Palette2CTab, CopyPalette,
     ResizePalette, PMgrVersion $0202 for System 7, Set/GetPaletteUpdates) and ch. 5 (Color
     Manager: Color2Index, Index2Color, InvertColor (one's complement by default), RealColor,
     GetSubTable, GetCTSeed).
   Indexed results are checked as round trips; the standard tables' entry order is not
   documented. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static Boolean device_proc_seen;
static short device_depth;

static void device_proc(short depth, short flags, GDHandle device, long data)
{
    (void)flags;
    (void)device;
    device_proc_seen = data == 42;
    device_depth = depth;
}

static void rgb_line(const char *label, const RGBColor *c)
{
    printf("%s %04x %04x %04x\n", label, c->red, c->green, c->blue);
}

int main(void)
{
    Rect small = {0, 0, 4, 4}, large = {0, 0, 8, 8};
    GWorldPtr gw = NULL;
    if (NewGWorld(&gw, 32, &small, NULL, NULL, 0) || !gw) {
        printf("no gworld\n");
        return 0;
    }
    PixMapHandle pm = GetGWorldPixMap(gw);
    GWorldFlags s0 = GetPixelsState(pm);
    Boolean locked = LockPixels(pm);
    GWorldFlags s1 = GetPixelsState(pm);
    UnlockPixels(pm);
    GWorldFlags s2 = GetPixelsState(pm);
    AllowPurgePixels(pm);
    GWorldFlags s3 = GetPixelsState(pm);
    NoPurgePixels(pm);
    GWorldFlags s4 = GetPixelsState(pm);
    printf("pixel states %lx lock %d %lx %lx purgeable %lx %lx 32-bit %d\n", (unsigned long)s0, locked,
           (unsigned long)s1, (unsigned long)s2, (unsigned long)s3, (unsigned long)s4, PixMap32Bit(pm));

    LockPixels(pm);
    SetGWorld(gw, NULL);
    EraseRect(&small);
    qd_set(gw, 1, 1, 0xFF0000);
    GWorldFlags flags = UpdateGWorld(&gw, 32, &large, NULL, NULL, clipPix);
    pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    Rect b;
    GetPortBounds(gw, &b);
    printf("clipPix ok %d bounds %d %d %d %d pixel %c\n", !(flags & gwFlagErr), b.top, b.left, b.bottom, b.right,
           qd_char(qd_rgb(gw, 1, 1)));
    flags = UpdateGWorld(&gw, 32, &small, NULL, NULL, clipPix);
    pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    flags = UpdateGWorld(&gw, 32, &large, NULL, NULL, stretchPix);
    pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    printf("stretchPix ok %d red block %c %c outside %c\n", !(flags & gwFlagErr), qd_char(qd_rgb(gw, 2, 2)),
           qd_char(qd_rgb(gw, 3, 3)), qd_char(qd_rgb(gw, 5, 5)));
    flags = UpdateGWorld(&gw, 16, &large, NULL, NULL, clipPix);
    pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    unsigned char *p16 = (unsigned char *)GetPixBaseAddr(pm) + 2 * GetPixRowBytes(pm) + 2 * 2;
    printf("newDepth %d size %d pixel %02x%02x\n", (flags & newDepth) != 0, (*pm)->pixelSize, p16[0], p16[1]);

    GWorldPtr eight = NULL, borrowed = NULL;
    NewGWorld(&eight, 8, &small, NULL, NULL, 0);
    if (!eight) {
        printf("no 8-bit gworld\n");
        return 0;
    }
    GDHandle eight_device = GetGWorldDevice(eight);
    OSErr err = NewGWorld(&borrowed, 32, &small, NULL, eight_device, noNewDevice);
    printf("noNewDevice %d depth %d same device %d\n", err, borrowed ? (*GetGWorldPixMap(borrowed))->pixelSize : 0,
           borrowed && GetGWorldDevice(borrowed) == eight_device);

    SetGWorld(eight, NULL);
    PixMapHandle fresh = NewPixMap();
    if (qd_valid(fresh)) {
        printf("NewPixMap size %d hRes %08lx table %d\n", (*fresh)->pixelSize, (unsigned long)(*fresh)->hRes,
               (*fresh)->pmTable != NULL);
        PixMapHandle src = GetGWorldPixMap(eight);
        CopyPixMap(src, fresh);
        printf("CopyPixMap base shared %d table copied %d entries %d\n", (*fresh)->baseAddr == (*src)->baseAddr,
               (*fresh)->pmTable != (*src)->pmTable,
               qd_valid((*fresh)->pmTable) ? (*(*fresh)->pmTable)->ctSize : -1);
        DisposePixMap(fresh);
    } else {
        printf("NewPixMap null\n");
    }

    RGBColor c;
    qd_color(&c, 0xFFFF, 0xFFFF, 0xFFFF);
    long white = Color2Index(&c);
    qd_color(&c, 0, 0, 0);
    long black = Color2Index(&c);
    RGBColor w2, k2;
    qd_color(&w2, 1, 2, 3);
    qd_color(&k2, 1, 2, 3);
    Index2Color(white, &w2);
    Index2Color(black, &k2);
    printf("Color2Index white and black differ %d, back %04x%04x%04x %04x%04x%04x\n", white != black, w2.red, w2.green,
           w2.blue, k2.red, k2.green, k2.blue);
    qd_color(&c, 0xFFFF, 0, 0x1234);
    InvertColor(&c);
    rgb_line("InvertColor", &c);
    qd_color(&c, 0xFFFF, 0xFFFF, 0xFFFF);
    printf("RealColor white %d\n", RealColor(&c));
    CTabHandle mine = (CTabHandle)NewHandleClear(sizeof(ColorTable) + sizeof(ColorSpec));
    if (qd_valid(mine)) {
        (*mine)->ctSize = 1;
        qd_color(&(*mine)->ctTable[0].rgb, 0xFFFF, 0, 0);
        qd_color(&(*mine)->ctTable[1].rgb, 0xFFFF, 0xFFFF, 0xFFFF);
        GetSubTable(mine, 4, NULL);
        RGBColor back1, back2;
        qd_color(&back1, 1, 1, 1);
        qd_color(&back2, 1, 1, 1);
        Index2Color((*mine)->ctTable[0].value, &back1);
        Index2Color((*mine)->ctTable[1].value, &back2);
        printf("GetSubTable red %04x%04x%04x white %04x%04x%04x\n", back1.red, back1.green, back1.blue, back2.red,
               back2.green, back2.blue);
    }

    CTabHandle gray1 = GetCTable(33), gray8 = GetCTable(40), color8 = GetCTable(8), none = GetCTable(999);
    printf("GetCTable 33 %d 40 %d 8 %d 999 null %d\n", qd_valid(gray1) ? (*gray1)->ctSize : -1,
           qd_valid(gray8) ? (*gray8)->ctSize : -1, qd_valid(color8) ? (*color8)->ctSize : -1, none == NULL);
    if (qd_valid(gray1)) {
        ColorSpec *e = (*gray1)->ctTable;
        int has_white = 0, has_black = 0;
        for (int k = 0; k <= (*gray1)->ctSize; ++k) {
            if (e[k].rgb.red == 0xFFFF && e[k].rgb.green == 0xFFFF && e[k].rgb.blue == 0xFFFF) has_white = 1;
            if (!e[k].rgb.red && !e[k].rgb.green && !e[k].rgb.blue) has_black = 1;
        }
        printf("1-bit gray table white %d black %d\n", has_white, has_black);
    }
    if (qd_valid(color8)) {
        long seed = (*color8)->ctSeed;
        CTabChanged(color8);
        long seed2 = (*color8)->ctSeed;
        long next = GetCTSeed();
        printf("CTabChanged new seed %d, GetCTSeed unique %d\n", seed2 != seed, next != seed2 && next != seed);
        DisposeCTable(color8);
    }

    UpdateGWorld(&gw, 32, &large, NULL, NULL, 0);
    SetGWorld(gw, NULL);
    PixPatHandle pp = NewPixPat();
    if (qd_valid(pp)) {
        Pattern *g = &(*pp)->pat1Data;
        int checker = 1;
        for (int k = 0; k < 8; ++k)
            if (k && g->pat[k] != (unsigned char)~g->pat[k - 1]) checker = 0;
        printf("NewPixPat gray %d map %d\n", checker, qd_valid((*pp)->patMap));
        PixMapHandle map = (*pp)->patMap;
        (*map)->rowBytes = (short)(0x8000 | 8);
        SetRect(&(*map)->bounds, 0, 0, 2, 2);
        (*map)->pixelType = RGBDirect;
        (*map)->pixelSize = 32;
        (*map)->cmpCount = 3;
        (*map)->cmpSize = 8;
        (*map)->pixelFormat = k32ARGBPixelFormat;
        SetHandleSize((*pp)->patData, 16);
        static const unsigned char tile[16] = {0xFF, 0xFF, 0, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0, 0};
        memcpy(*(*pp)->patData, tile, 16);
        PixPatChanged(pp);
        printf("PixPatChanged patXValid %d\n", (*pp)->patXValid);
        PenMode(patXor);
        PenPixPat(pp);
        PaintRect(&large);
        PenNormal();
        qd_rows("PenPixPat", gw, 0, 0, 4, 2);
        EraseRect(&large);
        BackPixPat(pp);
        SetRect(&b, 1, 0, 4, 2);
        EraseRect(&b);
        qd_rows("BackPixPat", gw, 0, 0, 4, 2);
        PixPatHandle white_pp = NewPixPat();
        if (qd_valid(white_pp)) {
            MakeRGBPat(white_pp, &(RGBColor){0xFFFF, 0xFFFF, 0xFFFF});
            BackPixPat(white_pp);
        }
        EraseRect(&large);
        FillCRect(&b, pp);
        qd_rows("FillCRect", gw, 0, 0, 4, 2);
        PixPatHandle red = NewPixPat();
        if (qd_valid(red)) {
            MakeRGBPat(red, &(RGBColor){0xFFFF, 0, 0});
            PixMapHandle rm = (*red)->patMap;
            printf("MakeRGBPat type %d bounds %d %d %d %d\n", (*red)->patType, (*rm)->bounds.top, (*rm)->bounds.left,
                   (*rm)->bounds.bottom, (*rm)->bounds.right);
            FillCRect(&large, red);
            printf("MakeRGBPat red on a direct port %c %c\n", qd_char(qd_rgb(gw, 0, 0)), qd_char(qd_rgb(gw, 3, 1)));
        }
    } else {
        printf("NewPixPat null\n");
    }

    CTabHandle two = (CTabHandle)NewHandleClear(sizeof(ColorTable) + sizeof(ColorSpec));
    if (qd_valid(two)) {
        (*two)->ctSize = 1;
        qd_color(&(*two)->ctTable[0].rgb, 0xFFFF, 0, 0);
        qd_color(&(*two)->ctTable[1].rgb, 0, 0, 0xFFFF);
    }
    PaletteHandle pal = NewPalette(4, two, pmTolerant, 0x1000);
    printf("PMgrVersion %04x NewPalette %d\n", (unsigned short)PMgrVersion(), qd_valid(pal));
    if (qd_valid(pal)) {
        short usage = -1, tolerance = -1;
        qd_color(&c, 1, 1, 1);
        GetEntryColor(pal, 1, &c);
        GetEntryUsage(pal, 1, &usage, &tolerance);
        printf("palette entries %d entry 1 %04x%04x%04x usage %d tolerance %04x\n", (*pal)->pmEntries, c.red, c.green,
               c.blue, usage, (unsigned short)tolerance);
        SetEntryColor(pal, 3, &(RGBColor){0x1111, 0x2222, 0x3333});
        SetEntryUsage(pal, 3, pmCourteous, 0);
        GetEntryColor(pal, 3, &c);
        GetEntryUsage(pal, 3, &usage, &tolerance);
        printf("entry 3 %04x%04x%04x usage %d\n", c.red, c.green, c.blue, usage);
        ResizePalette(pal, 6);
        GetEntryUsage(pal, 5, &usage, &tolerance);
        printf("resized entries %d new usage %d\n", (*pal)->pmEntries, usage);
        PaletteHandle copy = NewPalette(6, NULL, pmCourteous, 0);
        if (qd_valid(copy)) {
            CopyPalette(pal, copy, 3, 0, 1);
            GetEntryColor(copy, 0, &c);
            printf("CopyPalette %04x%04x%04x\n", c.red, c.green, c.blue);
            DisposePalette(copy);
        }
        CTabHandle out = (CTabHandle)NewHandleClear(sizeof(ColorTable));
        Palette2CTab(pal, out);
        printf("Palette2CTab entries %d entry 3 %04x\n", qd_valid(out) ? (*out)->ctSize + 1 : -1,
               qd_valid(out) && (*out)->ctSize >= 3 ? (*out)->ctTable[3].rgb.green : 0);
        CTab2Palette(two, pal, pmExplicit, 0);
        GetEntryUsage(pal, 0, &usage, &tolerance);
        printf("CTab2Palette entries %d usage %d\n", (*pal)->pmEntries, usage);
        SetPaletteUpdates(pal, (short)pmFgUpdates);
        printf("palette updates %04x\n", (unsigned short)GetPaletteUpdates(pal));
        DisposePalette(pal);
    }

    GDHandle dev = NewGDevice(0, -1);
    if (qd_valid(dev)) {
        printf("NewGDevice flags %04x color %d\n", (unsigned short)(*dev)->gdFlags, TestDeviceAttribute(dev, gdDevType));
        SetDeviceAttribute(dev, gdDevType, true);
        printf("SetDeviceAttribute color %d\n", TestDeviceAttribute(dev, gdDevType));
        DisposeGDevice(dev);
    } else {
        printf("NewGDevice null\n");
    }
    GDHandle main = GetMainDevice();
    Rect world = {0, 0, 10, 10};
    printf("GetMaxDevice is the main device %d, main screen %d, next device %d\n", GetMaxDevice(&world) == main,
           TestDeviceAttribute(main, mainScreen), GetNextDevice(main) == NULL);
    RgnHandle area = NewRgn();
    SetRectRgn(area, 0, 0, 4, 4);
    DeviceLoopDrawingUPP upp = NewDeviceLoopDrawingUPP(device_proc);
    DeviceLoop(area, upp, 42, 0);
    printf("DeviceLoop called %d depth %d\n", device_proc_seen, device_depth);
    return 0;
}
