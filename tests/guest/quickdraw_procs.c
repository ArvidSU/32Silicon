// sdk: 10.6
/* QuickDraw phase 5: the grafProcs bottlenecks and cursors. docs/specs/quickdraw.md, "Phase 5".
   Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 3 "Customizing QuickDraw's Low-Level
     Routines" and "Customizing QuickDraw Operations" (FrameRect, PaintRect, EraseRect,
     InvertRect and FillRect all call the port's rectProc with the verbs frame, paint, erase,
     invert and fill; lines go to lineProc with the new point; ovals, rounded rectangles and
     regions to their procs), SetStdProcs/SetStdCProcs (fill every field with the standard
     routine), StdRect and the other Std routines do the drawing; ch. 4 "Customizing Color
     QuickDraw Operations"; ch. 7 DrawPicture (comments go to the commentProc).
   - ch. 8 GetCCursor (NIL when the 'crsr' resource is missing).
   - QuickdrawAPI.h: GetPortGrafProcs/SetPortGrafProcs, Get/SetPortCustomXFerProc,
     QDGetCursorNameForSystemCursor (NULL when the ID is out of range), QDSetCursorScale ("must
     be at least 0.5"), QDGetCursorScale, QDIsNamedPixMapCursorRegistered. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static int draw_rects = 1;

static pascal void my_rect(GrafVerb verb, const Rect *r)
{
    printf("rectProc verb %d %d %d %d %d\n", verb, r->top, r->left, r->bottom, r->right);
    if (draw_rects) StdRect(verb, r);
}

static pascal void my_line(Point p)
{
    printf("lineProc %d,%d\n", p.h, p.v);
    StdLine(p);
}

static pascal void my_oval(GrafVerb verb, const Rect *r)
{
    printf("ovalProc verb %d %d %d %d %d\n", verb, r->top, r->left, r->bottom, r->right);
    StdOval(verb, r);
}

static pascal void my_rrect(GrafVerb verb, const Rect *r, short w, short h)
{
    printf("rRectProc verb %d oval %d %d\n", verb, w, h);
    StdRRect(verb, r, w, h);
}

static pascal void my_rgn(GrafVerb verb, RgnHandle rgn)
{
    Rect b = {0, 0, 0, 0};
    GetRegionBounds(rgn, &b);
    printf("rgnProc verb %d bbox %d %d %d %d\n", verb, b.top, b.left, b.bottom, b.right);
    StdRgn(verb, rgn);
}

static pascal void my_bits(const BitMap *src, const Rect *sr, const Rect *dr, short mode, RgnHandle mask)
{
    printf("bitsProc src %d %d %d %d dst %d %d %d %d mode %d mask %d\n", sr->top, sr->left, sr->bottom, sr->right,
           dr->top, dr->left, dr->bottom, dr->right, mode, mask != NULL);
    StdBits(src, sr, dr, mode, mask);
}

static pascal void my_comment(short kind, short size, Handle data)
{
    printf("commentProc kind %d size %d data %d\n", kind, size, data != NULL);
    StdComment(kind, size, data);
}

static pascal void my_xfer(CustomXFerRecPtr info) { (void)info; }

int main(void)
{
    GWorldPtr gw = qd_world(8, 8, 32), other = qd_world(4, 4, 32);
    if (!gw || !other) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    Rect all = {0, 0, 8, 8}, r = {1, 1, 3, 4};
    EraseRect(&all);
    CQDProcs procs;
    memset(&procs, 0, sizeof procs);
    SetStdCProcs(&procs);
    void **field = (void **)&procs;
    int set = 0;
    for (int k = 0; k < 14; ++k) set += field[k] != NULL;
    QDProcs basic;
    memset(&basic, 0, sizeof basic);
    SetStdProcs(&basic);
    void **bfield = (void **)&basic;
    int bset = 0;
    for (int k = 0; k < 13; ++k) bset += bfield[k] != NULL;
    printf("SetStdCProcs fields %d SetStdProcs fields %d\n", set, bset);
    printf("no procs before %d\n", GetPortGrafProcs(gw) == NULL);
    procs.rectProc = NewQDRectUPP(my_rect);
    procs.lineProc = NewQDLineUPP(my_line);
    procs.ovalProc = NewQDOvalUPP(my_oval);
    procs.rRectProc = NewQDRRectUPP(my_rrect);
    procs.rgnProc = NewQDRgnUPP(my_rgn);
    procs.bitsProc = NewQDBitsUPP(my_bits);
    procs.commentProc = NewQDCommentUPP(my_comment);
    SetPortGrafProcs(gw, &procs);
    printf("installed %d\n", GetPortGrafProcs(gw) == &procs);
    FrameRect(&r);
    PaintRect(&r);
    EraseRect(&r);
    InvertRect(&r);
    Pattern black;
    FillRect(&r, GetQDGlobalsBlack(&black));
    printf("drawn through StdRect %c\n", qd_char(qd_rgb(gw, 1, 1)));
    MoveTo(1, 6);
    LineTo(5, 6);
    FrameOval(&r);
    PaintRoundRect(&r, 4, 6);
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, 2, 2, 5, 5);
    PaintRgn(rgn);
    Rect s = {0, 0, 2, 2}, d = {5, 5, 7, 7};
    CopyBits(GetPortBitMapForCopyBits(other), GetPortBitMapForCopyBits(gw), &s, &d, srcCopy, NULL);
    PicHandle pic = OpenPicture(&all);
    Handle data = NewHandle(3);
    PicComment(100, 3, data);
    ClosePicture();
    if (pic) {
        DrawPicture(pic, &all);
        KillPicture(pic);
    }
    draw_rects = 0;
    EraseRect(&r);
    printf("a rectProc that does not call StdRect leaves %c\n", qd_char(qd_rgb(gw, 1, 1)));
    SetPortGrafProcs(gw, NULL);

    CustomXFerProcPtr got = NULL;
    UInt32 flags = 9, refCon = 9;
    OSErr err = GetPortCustomXFerProc(gw, &got, &flags, &refCon);
    printf("custom xfer initially %d null %d\n", err, got == NULL);
    SetPortCustomXFerProc(gw, my_xfer, 0, 7);
    err = GetPortCustomXFerProc(gw, &got, &flags, &refCon);
    printf("custom xfer set %d same %d flags %lu refCon %lu\n", err, got == my_xfer, (unsigned long)flags,
           (unsigned long)refCon);
    SetPortCustomXFerProc(gw, NULL, 0, 0);

    Cursor arrow;
    memset(&arrow, 0, sizeof arrow);
    GetQDGlobalsArrow(&arrow);
    int bits = 0;
    for (int k = 0; k < 16; ++k) bits |= arrow.data[k] | arrow.mask[k];
    printf("arrow has bits %d\n", bits != 0);
    Cursor mine;
    memset(&mine, 0, sizeof mine);
    mine.data[0] = 0x8000;
    mine.mask[0] = 0xC000;
    mine.hotSpot.h = 3;
    mine.hotSpot.v = 2;
    SetQDGlobalsArrow(&mine);
    memset(&arrow, 0, sizeof arrow);
    GetQDGlobalsArrow(&arrow);
    printf("SetQDGlobalsArrow %04x %04x hot %d,%d\n", (unsigned short)arrow.data[0], (unsigned short)arrow.mask[0],
           arrow.hotSpot.h, arrow.hotSpot.v);
    printf("system cursor name %d out of range null %d\n", QDGetCursorNameForSystemCursor(kQDXArrowCursor) != NULL,
           QDGetCursorNameForSystemCursor(kQDXNumberOfSystemCursors) == NULL);
    float scale = 0;
    printf("cursor scale set %ld", (long)QDSetCursorScale(2.0f));
    QDGetCursorScale(&scale);
    printf(" got %g too small rejected %d\n", scale, QDSetCursorScale(0.25f) != noErr);
    QDSetCursorScale(1.0f);
    printf("named cursor registered %d\n", QDIsNamedPixMapCursorRegistered("s32-test-cursor"));
    printf("GetCCursor missing null %d\n", GetCCursor(9999) == NULL);
    AllocCursor();
    QDDisplayWaitCursor(false);
    printf("done\n");
    return 0;
}
