// sdk: 10.6
// Which pixels QuickDraw picks for polygons, regions made of lines, lines, round rectangles, ovals and arcs: each row as runs of columns.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"
enum { W = 48, H = 40 };
static GWorldPtr gw;
static unsigned seed = 12345;
static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; }
static void clean(void) { Rect all = {0, 0, H, W}; qd_fore(0, 0, 0); qd_back(0xFFFF, 0xFFFF, 0xFFFF); PenNormal(); EraseRect(&all); }
static void runs(void)
{
    for (int y = 0; y < H; ++y) {
        int run = -1, any = 0;
        for (int x = 0; x <= W; ++x) {
            int in = x < W && qd_rgb(gw, x, y) == 0;
            if (in && run < 0) run = x;
            if (!in && run >= 0) { printf("%s%d-%d", any ? "," : "", run, x); any = 1; run = -1; }
        }
        if (any) putchar(' ');
    }
    printf("\n");
}
int main(void)
{
    gw = qd_world(W, H, 32);
    SetGWorld(gw, NULL);
    for (int k = 0; k < 14; ++k) {
        int n = k < 9 ? 3 : 5, pt[5][2];
        for (int j = 0; j < n; ++j) pt[j][0] = rnd(W - 2) + 1, pt[j][1] = rnd(H - 2) + 1;
        PolyHandle poly = OpenPoly();
        MoveTo(pt[0][0], pt[0][1]);
        for (int j = 1; j < n; ++j) LineTo(pt[j][0], pt[j][1]);
        LineTo(pt[0][0], pt[0][1]);
        ClosePoly();
        printf("poly");
        for (int j = 0; j < n; ++j) printf(" %d,%d", pt[j][0], pt[j][1]);
        clean(); PaintPoly(poly); printf(": "); runs();
        printf("frame"); clean(); FramePoly(poly); printf(": "); runs();
        RgnHandle rgn = NewRgn();
        OpenRgn(); MoveTo(pt[0][0], pt[0][1]); for (int j = 1; j < n; ++j) LineTo(pt[j][0], pt[j][1]); LineTo(pt[0][0], pt[0][1]); CloseRgn(rgn);
        printf("region"); clean(); PaintRgn(rgn); printf(": "); runs();
        DisposeRgn(rgn);
        KillPoly(poly);
    }
    for (int k = 0; k < 30; ++k) {
        int h0 = rnd(W - 6), v0 = rnd(H - 6), h1 = rnd(W - 6), v1 = rnd(H - 6), pw = 1 + (k > 14) * rnd(4), ph = 1 + (k > 14) * rnd(4);
        clean(); PenSize(pw, ph); MoveTo(h0, v0); LineTo(h1, v1);
        printf("line %d,%d %d,%d pen %d %d: ", h0, v0, h1, v1, pw, ph); runs();
    }
    for (int k = 0; k < 20; ++k) {
        int w = 1 + rnd(44), h = 1 + rnd(36), ow = rnd(w + 6), oh = rnd(h + 6);
        Rect r = {1, 1, 1 + h, 1 + w};
        printf("rrect %d %d %d %d: ", w, h, ow, oh); clean(); PaintRoundRect(&r, ow, oh); runs();
        printf("frrect: "); clean(); FrameRoundRect(&r, ow, oh); runs();
        printf("oval: "); clean(); PaintOval(&r); runs();
    }
    for (int k = 0; k < 20; ++k) {
        int w = 6 + rnd(38), h = 6 + rnd(30), a = rnd(500) - 100, b = rnd(500) - 200;
        Rect r = {1, 1, 1 + h, 1 + w};
        printf("arc %d %d %d %d: ", w, h, a, b); clean(); PaintArc(&r, a, b); runs();
        printf("farc: "); clean(); FrameArc(&r, a, b); runs();
    }
    return 0;
}
