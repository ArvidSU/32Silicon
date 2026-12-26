// sdk: 10.6
// Picture utilities, pictures read through procedures, the standard bottlenecks for pictures, and screen buffers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"

static char stream[8192];
static long written, taken;
static pascal void put(const void *data, short count)
{
    if (written + count <= (long)sizeof(stream)) memcpy(stream + written, data, count);
    written += count;
}
static pascal void get(void *data, short count)
{
    memcpy(data, stream + taken, count);
    taken += count;
}

static void info(const char *label, const PictInfo *p)
{
    printf("%s version %d", label, p->version);
    printf(" resolution %ld %ld", (long)(p->hRes >> 16), (long)(p->vRes >> 16));
    printf(" source %d %d %d %d", p->sourceRect.top, p->sourceRect.left, p->sourceRect.bottom, p->sourceRect.right);
    printf(" text %ld bitmap %ld pixmap %ld", (long)p->textCount, (long)p->bitMapCount, (long)p->pixMapCount);
    printf(" lines %ld ovals %ld arcs %ld polys %ld regions %ld", (long)p->lineCount, (long)p->ovalCount, (long)p->arcCount, (long)p->polyCount, (long)p->regionCount);
    printf(" comments %ld unique comments %ld fonts %ld\n", (long)p->commentCount, (long)p->uniqueComments, (long)p->uniqueFonts);
}

int main(void)
{
    GWorldPtr gw = qd_world(32, 24, 32);
    SetGWorld(gw, NULL);
    qd_fill(gw, 0xFFFFFF);
    Rect r = {2, 2, 12, 20}, frame = {0, 0, 24, 32};
    PicHandle picture = OpenPicture(&frame);
    ClipRect(&frame);
    qd_fore(0xFFFF, 0, 0);
    PaintRect(&r);
    qd_fore(0, 0, 0xFFFF);
    FrameOval(&r);
    MoveTo(1, 20);
    LineTo(30, 20);
    LineTo(30, 1);
    PaintRoundRect(&r, 4, 4);
    PaintArc(&r, 0, 90);
    PicComment(100, 0, NULL);
    PicComment(100, 0, NULL);
    TextFont(kFontIDGeneva);
    MoveTo(4, 10);
    DrawString("\pHi");
    ClosePicture();
    printf("picture %d frame %d %d\n", QDError(), (*picture)->picFrame.bottom, (*picture)->picFrame.right);

    PictInfo facts;
    memset(&facts, 0x55, sizeof(facts));
    printf("GetPictInfo %d", GetPictInfo(picture, &facts, returnColorTable | recordComments | recordFontInfo, 8, systemMethod, 0));
    printf(" colour table %d palette %d\n", facts.theColorTable != NULL, facts.thePalette == NULL);
    info("picture", &facts);
    if (facts.commentHandle) printf("comment %d count %d\n", (*facts.commentHandle)->ID, (*facts.commentHandle)->count);
    if (facts.fontHandle) printf("font %d\n", (*facts.fontHandle)->pictFontID == kFontIDGeneva);

    qd_fill(gw, 0xFFFFFF);
    DrawPicture(picture, &frame);
    memset(&facts, 0, sizeof(facts));
    printf("GetPixMapInfo %d", GetPixMapInfo(GetGWorldPixMap(gw), &facts, returnColorTable, 4, popularMethod, 0));
    printf(" depth %d colour table %d\n", facts.depth, facts.theColorTable != NULL);
    info("pixel map", &facts);

    PictInfoID id = 0;
    printf("NewPictInfo %d", NewPictInfo(&id, returnPalette, 16, medianMethod, 0));
    printf(" RecordPictInfo %d", RecordPictInfo(id, picture));
    printf(" RecordPixMapInfo %d", RecordPixMapInfo(id, GetGWorldPixMap(gw)));
    memset(&facts, 0, sizeof(facts));
    printf(" RetrievePictInfo %d", RetrievePictInfo(id, &facts, 16));
    printf(" DisposePictInfo %d\n", DisposePictInfo(id));
    printf("palette %d table %d\n", facts.thePalette != NULL, facts.theColorTable == NULL);
    info("both", &facts);

    CQDProcs procs;
    SetStdCProcs(&procs);
    procs.putPicProc = NewQDPutPicUPP(put);
    SetPortGrafProcs(gw, &procs);
    PicHandle spooled = OpenPicture(&frame);
    qd_fore(0, 0xFFFF, 0);
    PaintRect(&r);
    ClosePicture();
    SetPortGrafProcs(gw, NULL);
    printf("spooled through a procedure: bytes %d even %d handle %d ends with ff %d\n", written > 20, written % 2 == 0, (int)GetHandleSize((Handle)spooled), (unsigned char)stream[written - 1] == 0xFF);
    qd_fill(gw, 0xFFFFFF);
    procs.putPicProc = NewQDPutPicUPP(StdPutPic);
    procs.getPicProc = NewQDGetPicUPP(get);
    SetPortGrafProcs(gw, &procs);
    DrawPicture(spooled, &frame);
    SetPortGrafProcs(gw, NULL);
    printf("read back %d of the bytes, green %06lx outside %06lx\n", taken == written, qd_rgb(gw, 5, 5), qd_rgb(gw, 25, 20));
    KillPicture(spooled);

    printf("GetPicture of a missing one %d error %d\n", GetPicture(4242) != NULL, ResError());
    printf("GetPixPat of a missing one %d", GetPixPat(4242) != NULL);
    printf(" GetPattern %d", GetPattern(4242) != NULL);
    Pattern pattern = {{1, 2, 3, 4, 5, 6, 7, 8}};
    GetIndPattern(&pattern, 4242, 1);
    printf(" GetIndPattern leaves %d %d\n", pattern.pat[0], pattern.pat[7]);
    printf("system patterns");
    for (int k = 0; k < 40; ++k) {
        memset(&pattern, 0x99, sizeof(pattern));
        GetIndPattern(&pattern, sysPatListID, k);
        printf(" %02x%02x%02x%02x%02x%02x%02x%02x", pattern.pat[0], pattern.pat[1], pattern.pat[2], pattern.pat[3], pattern.pat[4], pattern.pat[5], pattern.pat[6], pattern.pat[7]);
    }
    printf("\n");
    printf("GetNewPalette %d\n", GetNewPalette(4242) != NULL);

    PixMapHandle buffer = NULL;
    GDHandle device = NULL;
    Rect global = {40, 40, 60, 80};
    printf("NewScreenBuffer %d", NewScreenBuffer(&global, false, &device, &buffer));
    if (buffer) printf(" bounds %d %d depth %d device %d", (*buffer)->bounds.bottom - (*buffer)->bounds.top, (*buffer)->bounds.right - (*buffer)->bounds.left, (*buffer)->pixelSize, device != NULL);
    if (buffer) DisposeScreenBuffer(buffer);
    buffer = NULL;
    printf(" NewTempScreenBuffer %d", NewTempScreenBuffer(&global, true, &device, &buffer));
    if (buffer) DisposeScreenBuffer(buffer);
    printf("\n");

    static unsigned char pixels[8 * 32];
    GWorldPtr own = NULL;
    Rect small = {0, 0, 8, 8};
    printf("NewGWorldFromPtr %d", (int)NewGWorldFromPtr(&own, k32ARGBPixelFormat, &small, NULL, NULL, 0, (Ptr)pixels, 32));
    SetGWorld(own, NULL);
    qd_fore(0xFFFF, 0, 0xFFFF);
    PaintRect(&small);
    PixMapHandle map = GetGWorldPixMap(own);
    printf(" pixel %02x%02x%02x%02x base is ours %d row bytes %d lock %d\n", pixels[36], pixels[37], pixels[38], pixels[39], GetPixBaseAddr(map) == (Ptr)pixels, (int)GetPixRowBytes(map), LockPixels(map));
    GWorldFlags state = GetPixelsState(map);
    UnlockPixels(map);
    SetPixelsState(map, state);
    printf("pixels state %lx after %lx\n", (unsigned long)state & 0xFFF7, (unsigned long)GetPixelsState(map) & 0xFFF7);
    SetGWorld(gw, NULL);
    DisposeGWorld(own);

    CGrafPtr port = CreateNewPortForCGDisplayID((UInt32)CGMainDisplayID());
    printf("CreateNewPortForCGDisplayID %d", port != NULL);
    if (port) {
        Rect bounds;
        GetPortBounds(port, &bounds);
        printf(" covers the display %d display %d", bounds.right - bounds.left == (int)CGDisplayPixelsWide(CGMainDisplayID()), QDGetCGDirectDisplayID(GetMainDevice()) == CGMainDisplayID());
        DisposePort(port);
    }
    printf("\n");
    KillPicture(picture);
    DisposeGWorld(gw);
    return 0;
}
