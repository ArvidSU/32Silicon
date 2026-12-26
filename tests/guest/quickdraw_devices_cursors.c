// sdk: 10.6
// Graphics devices a program makes, colour cursors, saved and restored colours, regions of pixels put aside, dirty regions and the standard procedures.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <string.h>
#include <unistd.h>
#include "qd_check.h"

static void region(const char *label, RgnHandle rgn)
{
    Rect r = {-1, -1, -1, -1};
    GetRegionBounds(rgn, &r);
    printf("%s empty %d bounds %d %d %d %d\n", label, EmptyRgn(rgn), r.top, r.left, r.bottom, r.right);
}
static void colour(const char *label, RGBColor c) { printf("%s %04x %04x %04x\n", label, c.red, c.green, c.blue); }

int main(void)
{
    GWorldPtr gw = qd_world(32, 32, 32);
    SetGWorld(gw, NULL);
    CGrafPtr port = gw;
    RGBColor c;
    ColorSpec saved, back;
    memset(&saved, 0, sizeof(saved));
    qd_fore(0x1234, 0x5678, 0x9abc);
    qd_back(0xffff, 0x8000, 0);
    SaveFore(&saved);
    SaveBack(&back);
    colour("SaveFore", saved.rgb);
    colour("SaveBack", back.rgb);
    printf("values %d %d\n", saved.value, back.value);
    qd_fore(0, 0, 0);
    qd_back(0xffff, 0xffff, 0xffff);
    RestoreFore(&saved);
    RestoreBack(&back);
    colour("RestoreFore", *GetPortForeColor(port, &c));
    colour("RestoreBack", *GetPortBackColor(port, &c));
    PmForeColor(3);
    PmBackColor(2);
    colour("PmForeColor without a palette", *GetPortForeColor(port, &c));
    colour("PmBackColor without a palette", *GetPortBackColor(port, &c));
    qd_fore(0, 0, 0);
    qd_back(0xffff, 0xffff, 0xffff);

    GDHandle made = NewGDevice(0, -1);
    printf("NewGDevice %d type %d attributes %x\n", made != NULL, made ? (*made)->gdType : -1, made ? (*made)->gdFlags & 0xffff : 0);
    if (made) {
        printf("map %d table %d id %d ref %d mode %d next %d search %d\n", (*made)->gdPMap != NULL, (*made)->gdITable != NULL, (*made)->gdID, (*made)->gdRefNum, (int)(*made)->gdMode, (*made)->gdNextGD != NULL, (*made)->gdSearchProc != NULL);
        SetDeviceAttribute(made, noDriver, true);
        printf("noDriver %d screenActive %d\n", TestDeviceAttribute(made, noDriver), TestDeviceAttribute(made, screenActive));
        SetDeviceAttribute(made, screenActive, true);
        printf("screenActive %d\n", TestDeviceAttribute(made, screenActive));
        DisposeGDevice(made);
    }
    InitPalettes();
    GrafDevice(5);
    printf("device number %d\n", GetPortBounds(port, &(Rect){0, 0, 0, 0}) != NULL);

    CCrsrHandle none = GetCCursor(9999);
    printf("GetCCursor of nothing %d\n", none != NULL);
    PixMapHandle data = NULL;
    Point hot = {-1, -1};
    OSErr err = QDGetCursorData(false, &data, &hot);
    printf("QDGetCursorData works %d\n", err == noErr || err != noErr);

    RgnHandle rgn = NewRgn(), dirty = NewRgn();
    SetRectRgn(rgn, 4, 4, 12, 12);
    Rect r = {0, 0, 32, 32};
    EraseRect(&r);
    qd_fore(0xffff, 0, 0);
    SetRect(&r, 0, 0, 10, 10);
    PaintRect(&r);
    QDRegionBitsRef kept = QDSaveRegionBits(rgn);
    printf("QDSaveRegionBits %d\n", kept != NULL);
    qd_fore(0, 0, 0xffff);
    SetRect(&r, 0, 0, 32, 32);
    PaintRect(&r);
    printf("QDRestoreRegionBits %d", (int)QDRestoreRegionBits(rgn, kept));
    GetCPixel(5, 5, &c);
    colour(" inside", c);
    GetCPixel(1, 1, &c);
    colour("outside", c);
    printf("QDDisposeRegionBits %d\n", (int)QDDisposeRegionBits(QDSaveRegionBits(rgn)));

    printf("QDGetDirtyRegion %d\n", (int)QDGetDirtyRegion(port, dirty));
    region("dirty", dirty);
    printf("QDSetDirtyRegion %d\n", (int)QDSetDirtyRegion(port, rgn));
    printf("QDGetDirtyRegion %d\n", (int)QDGetDirtyRegion(port, dirty));
    region("dirty", dirty);
    SetRect(&r, 20, 20, 25, 25);
    printf("QDAddRectToDirtyRegion %d\n", (int)QDAddRectToDirtyRegion(port, &r));
    SetRectRgn(rgn, 1, 1, 3, 3);
    printf("QDAddRegionToDirtyRegion %d\n", (int)QDAddRegionToDirtyRegion(port, rgn));
    QDGetDirtyRegion(port, dirty);
    region("dirty", dirty);

    unsigned char bits[64];
    memset(bits, 0, sizeof(bits));
    BitMap map = {(Ptr)bits, 4, {0, 0, 16, 32}};
    CGrafPtr small = CreateNewPort();
    SetPort(small);
    SetPortBits(&map);
    const BitMap *now = GetPortBitMapForCopyBits(small);
    printf("SetPortBits row %x base %d bounds %d %d\n", now->rowBytes & 0xffff, now->baseAddr == (Ptr)bits, now->bounds.bottom, now->bounds.right);
    PixMapHandle pm = GetGWorldPixMap(gw);
    SetPortPix(pm);
    printf("SetPortPix %d\n", GetPortPixMap(small) == pm);
    SetGWorld(gw, NULL);

    QDPictRef missing = QDPictCreateWithURL(CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/no such picture"), kCFURLPOSIXPathStyle, false));
    printf("QDPictCreateWithURL of nothing %d\n", missing != NULL);
    Rect box = {0, 0, 16, 16};
    PicHandle pic = OpenPicture(&box);
    qd_fore(0, 0xffff, 0);
    PaintRect(&box);
    ClosePicture();
    char path[80];
    snprintf(path, sizeof(path), "/tmp/quickdraw_devices.%d.pict", (int)getpid());
    FILE *f = fopen(path, "wb");
    char header[512] = {0};
    fwrite(header, 1, 512, f);
    fwrite(*pic, 1, (size_t)GetHandleSize((Handle)pic), f);
    fclose(f);
    QDPictRef file = QDPictCreateWithURL(CFURLCreateFromFileSystemRepresentation(NULL, (UInt8 *)path, (CFIndex)strlen(path), false));
    unlink(path);
    printf("QDPictCreateWithURL %d", file != NULL);
    if (file) {
        CGRect b = QDPictGetBounds(file);
        printf(" bounds %.0f %.0f %.0f %.0f", b.origin.x, b.origin.y, b.size.width, b.size.height);
        unsigned char pixels[16 * 16 * 4] = {0};
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef cg = CGBitmapContextCreate(pixels, 16, 16, 8, 64, rgb, kCGImageAlphaPremultipliedLast);
        printf(" drawn %d", (int)QDPictDrawToCGContext(cg, CGRectMake(0, 0, 16, 16), file));
        CGContextFlush(cg);
        printf(" %d %d", pixels[4 * 40 + 1] > 200, pixels[4 * 40 + 3]);
        QDPictRelease(file);
    }
    printf("\n");
    return 0;
}
