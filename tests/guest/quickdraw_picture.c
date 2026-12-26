// sdk: 10.6
/* QuickDraw phase 4: recording and playing pictures, picture comments, Picture Utilities and
   QDPictToCGContext. docs/specs/quickdraw.md, "Phase 4". Expected output written from the
   documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), Appendix A: Listing A-4 (the drawing code
     run here) recorded with OpenCPicture gives exactly the bytes of Listing A-5, and with
     OpenPicture in a colour port those of Listing A-6 (both 120 bytes); opcode table A-2
     (LongComment $00A1: kind, size, data; ShortComment $00A0: kind).
   - ch. 7 OpenCPicture/OpenPicture/ClosePicture/DrawPicture ("shrinks or expands the picture as
     necessary to align the borders of its bounding rectangle with" dstRect; drawing a picture
     replays its drawing operations, so pixels it does not draw keep their colour), PicComment,
     KillPicture, GetPictInfo (rectCount, ovalCount, polyCount, commentCount; hRes/vRes,
     sourceRect, version 0).
   - Universal Binary Programming Guidelines: QDGetPictureBounds returns picFrame byte-swapped
     (picture data is big-endian).
   - QDPictToCGContext.h: QDPictCreateWithProvider finds the header at byte 0 or 512,
     QDPictGetBounds is in 1/72 inch units, QDPictDrawToCGContext scales to the rect. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static const unsigned char listing_a5[120] = {
    0x00, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x6C, 0x00, 0xA8, 0x00, 0x11, 0x02, 0xFF, 0x0C, 0x00, 0xFF, 0xFE, 0x00,
    0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x6E, 0x00, 0xAA, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x1E, 0x00, 0x01, 0x00, 0x0A, 0x00, 0x02, 0x00, 0x02, 0x00, 0x6E, 0x00, 0xAA, 0x00, 0x0A, 0x77,
    0xDD, 0x77, 0xDD, 0x77, 0xDD, 0x77, 0xDD, 0x00, 0x34, 0x00, 0x02, 0x00, 0x02, 0x00, 0x6E, 0x00, 0xAA, 0x00, 0x0A,
    0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x00, 0x5C, 0x00, 0x08, 0x00, 0x08, 0x00, 0x71, 0x00, 0x1A, 0x00,
    0x02, 0x00, 0x02, 0x00, 0x6E, 0x00, 0xAA, 0x00, 0x6E, 0x00, 0x02, 0x00, 0x02, 0x00, 0x54, 0x00, 0x6E, 0x00, 0xAA,
    0x00, 0x6E, 0x00, 0x02, 0x00, 0xFF};

static void compare(const char *label, PicHandle pic, const unsigned char *want)
{
    if (!qd_valid(pic)) {
        printf("%s null\n", label);
        return;
    }
    long size = GetHandleSize((Handle)pic);
    const unsigned char *got = (const unsigned char *)*pic;
    int first = -1;
    for (int k = 0; k < 120 && k < size; ++k)
        if (got[k] != want[k]) {
            first = k;
            break;
        }
    printf("%s size %ld first difference %d\n", label, size, first);
}

static PicHandle listing_a4(int extended)
{
    Rect frame;
    SetRect(&frame, 2, 2, 170, 110);
    PicHandle pic;
    if (extended) {
        OpenCPicParams params;
        params.srcRect = frame;
        params.hRes = 72L << 16;
        params.vRes = 72L << 16;
        params.version = -2;
        params.reserved1 = 0;
        params.reserved2 = 0;
        pic = OpenCPicture(&params);
    } else {
        pic = OpenPicture(&frame);
    }
    ClipRect(&frame);
    Pattern dk, lt;
    FillRect(&frame, GetQDGlobalsDarkGray(&dk));
    FillOval(&frame, GetQDGlobalsLightGray(&lt));
    PolyHandle triangle = OpenPoly();
    MoveTo(frame.left, frame.bottom);
    LineTo((frame.right - frame.left) / 2, frame.top);
    LineTo(frame.right, frame.bottom);
    LineTo(frame.left, frame.bottom);
    ClosePoly();
    PaintPoly(triangle);
    KillPoly(triangle);
    ClosePicture();
    return pic;
}

int main(void)
{
    GWorldPtr gw = qd_world(200, 120, 32), small = qd_world(8, 8, 32);
    if (!gw || !small) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    unsigned char listing_a6[120];
    memcpy(listing_a6, listing_a5, sizeof listing_a6);
    static const unsigned char a6_head[] = {0x00, 0x02, 0x00, 0x02, 0x00, 0x6E, 0x00, 0xAA, 0x00, 0x11, 0x02, 0xFF,
                                            0x0C, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02,
                                            0x00, 0x00, 0x00, 0xAA, 0x00, 0x00, 0x00, 0x6E, 0x00, 0x00, 0x00, 0x00,
                                            0x00, 0x00};
    memcpy(listing_a6 + 2, a6_head, sizeof a6_head);
    PicHandle a5 = listing_a4(1);
    compare("OpenCPicture: Listing A-5", a5, listing_a5);
    PicHandle a6 = listing_a4(0);
    compare("OpenPicture: Listing A-6", a6, listing_a6);
    Rect pb = {0, 0, 0, 0};
    if (qd_valid(a6)) {
        QDGetPictureBounds(a6, &pb);
        printf("QDGetPictureBounds %d %d %d %d\n", pb.top, pb.left, pb.bottom, pb.right);
        PictInfo info;
        memset(&info, 0, sizeof info);
        OSErr err = GetPictInfo(a6, &info, 0, 0, systemMethod, 0);
        printf("GetPictInfo %d rects %ld ovals %ld polys %ld hRes %08lx source %d %d %d %d\n", err,
               (long)info.rectCount, (long)info.ovalCount, (long)info.polyCount, (unsigned long)info.hRes,
               info.sourceRect.top, info.sourceRect.left, info.sourceRect.bottom, info.sourceRect.right);
    }

    SetGWorld(small, NULL);
    Rect all = {0, 0, 8, 8}, frame = {0, 0, 4, 4}, inner = {1, 1, 3, 3};
    ClipRect(&all);
    qd_fill(small, 0xFFFFFF);
    PicHandle pic = OpenPicture(&frame);
    PaintRect(&inner);
    Handle data = NewHandle(3);
    memcpy(*data, "abc", 3);
    PicComment(100, 3, data);
    PicComment(130, 0, NULL);
    ClosePicture();
    qd_rows("not drawn while recording", small, 0, 1, 4, 1);
    if (qd_valid(pic)) {
        const unsigned char *b = (const unsigned char *)*pic;
        long n = GetHandleSize((Handle)pic);
        int paint = -1, longc = -1, shortc = -1;
        for (long k = 10; k + 1 < n; k += 2) {
            unsigned op = b[k] << 8 | b[k + 1];
            if (op == 0x0031 && paint < 0) paint = (int)k;
            if (op == 0x00A1 && longc < 0 && k + 8 < n && b[k + 2] == 0 && b[k + 3] == 100) longc = (int)k;
            if (op == 0x00A0 && shortc < 0 && k + 3 < n && b[k + 2] == 0 && b[k + 3] == 130) shortc = (int)k;
        }
        printf("paintRect %d", paint >= 0);
        if (paint >= 0) printf(" rect %d %d %d %d", b[paint + 3], b[paint + 5], b[paint + 7], b[paint + 9]);
        printf(" long comment %d", longc >= 0);
        if (longc >= 0) printf(" size %d data %c%c%c", b[longc + 5], b[longc + 6], b[longc + 7], b[longc + 8]);
        printf(" short comment %d end %02x%02x\n", shortc >= 0, b[n - 2], b[n - 1]);
        qd_fill(small, 0xFF0000);
        DrawPicture(pic, &frame);
        qd_rows("drawn over red", small, 0, 0, 5, 5);
        qd_fill(small, 0xFFFFFF);
        DrawPicture(pic, &all);
        qd_rows("drawn at twice the size", small, 0, 0, 8, 8);
        KillPicture(pic);
    }

    static const unsigned char built[] = {0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x11,
                                          0x02, 0xFF, 0x0C, 0x00, 0xFF, 0xFE, 0x00, 0x00, 0x00, 0x48, 0x00, 0x00,
                                          0x00, 0x48, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04,
                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x0A, 0x00, 0x00, 0x00, 0x00,
                                          0x00, 0x04, 0x00, 0x04, 0x00, 0x31, 0x00, 0x01, 0x00, 0x01, 0x00, 0x03,
                                          0x00, 0x03, 0x00, 0xFF};
    Handle handmade = NULL;
    PtrToHand(built, &handmade, sizeof built);
    qd_fill(small, 0xFF0000);
    DrawPicture((PicHandle)handmade, &frame);
    qd_rows("hand-made picture over red", small, 0, 0, 4, 4);

    /* the clip region is in the classic region format: rows of y, the x where the inside toggles, 0x7fff */
    static const unsigned char clipped[] = {
        0x00, 0x5A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x11, 0x02, 0xFF, 0x0C, 0x00, 0xFF, 0xFE,
        0x00, 0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x02, 0x7F, 0xFF, 0x00, 0x02, 0x00, 0x00, 0x00, 0x04, 0x7F, 0xFF, 0x00, 0x04, 0x00, 0x02,
        0x00, 0x04, 0x7F, 0xFF, 0x7F, 0xFF, 0x00, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0xFF};
    PtrToHand(clipped, &handmade, sizeof clipped);
    qd_fill(small, 0xFF0000);
    DrawPicture((PicHandle)handmade, &frame);
    qd_rows("two-part clip over red", small, 0, 0, 4, 4);

    static unsigned char file[512 + 64];
    memset(file, 0, sizeof file);
    static const unsigned char tiny_pict[] = {0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x08, 0x00, 0x11,
                                              0x02, 0xFF, 0x0C, 0x00, 0xFF, 0xFE, 0x00, 0x00, 0x00, 0x90, 0x00, 0x00,
                                              0x00, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x10,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x0A, 0x00, 0x00, 0x00, 0x00,
                                              0x00, 0x08, 0x00, 0x10, 0x00, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08,
                                              0x00, 0x10, 0x00, 0xFF};
    memcpy(file + 512, tiny_pict, sizeof tiny_pict);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, file, 512 + sizeof tiny_pict, NULL);
    QDPictRef qpict = QDPictCreateWithProvider(provider);
    printf("QDPictCreateWithProvider at 512 %d\n", qpict != NULL);
    if (qpict) {
        CGRect bounds = QDPictGetBounds(qpict);
        float xres = 0, yres = 0;
        QDPictGetResolution(qpict, &xres, &yres);
        printf("QDPictGetBounds %g %g %g %g resolution %g %g\n", bounds.origin.x, bounds.origin.y, bounds.size.width,
               bounds.size.height, xres, yres);
        static unsigned char pixels[4 * 4 * 2];
        memset(pixels, 0xFF, sizeof pixels);
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(pixels, 4, 2, 8, 16, rgb, kCGImageAlphaPremultipliedLast);
        OSStatus st = QDPictDrawToCGContext(ctx, CGRectMake(0, 0, 4, 2), qpict);
        printf("QDPictDrawToCGContext %ld top-left %02x%02x%02x bottom-right %02x%02x%02x\n", (long)st, pixels[0],
               pixels[1], pixels[2], pixels[28], pixels[29], pixels[30]);
        CGContextRelease(ctx);
        CGColorSpaceRelease(rgb);
        QDPictRetain(qpict);
        QDPictRelease(qpict);
        QDPictRelease(qpict);
    }
    CGDataProviderRelease(provider);
    return 0;
}
