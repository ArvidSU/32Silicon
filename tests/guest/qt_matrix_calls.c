// sdk: 10.6
// Matrices by hand: joining, comparing, inverting, skewing and mapping them, and passing points, rectangles and
// regions through them.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>

static void show(const char *what, const MatrixRecord *m)
{
    printf("%s type %d:", what, GetMatrixType(m));
    for (int r = 0; r < 3; ++r) printf(" [%.3f %.3f %.6f]", m->matrix[r][0] / 65536.0, m->matrix[r][1] / 65536.0, m->matrix[r][2] / 1073741824.0);
    printf("\n");
}

static void joining(void)
{
    MatrixRecord a, b, c;
    SetIdentityMatrix(&a);
    TranslateMatrix(&a, 10 << 16, 20 << 16);
    SetIdentityMatrix(&b);
    ScaleMatrix(&b, 2 << 16, 3 << 16, 0, 0);
    CopyMatrix(&b, &c);
    show("copy", &c);
    printf("equal to itself %d to another %d\n", EqualMatrix(&b, &c), EqualMatrix(&a, &b));
    ConcatMatrix(&a, &b);
    show("move then scale", &b);
    ConcatMatrix(&c, &a);
    show("scale then move", &a);
    SetIdentityMatrix(&b);
    RotateMatrix(&b, 30 << 16, 5 << 16, 5 << 16);
    show("rotated", &b);
    SkewMatrix(&b, 1 << 15, 0, 0, 0);
    show("skewed", &b);
    SetIdentityMatrix(&b);
    SkewMatrix(&b, 1 << 16, 1 << 14, 10 << 16, 10 << 16);
    show("skewed about a point", &b);
}

static void inverting(void)
{
    MatrixRecord m, i;
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 2 << 16, 4 << 16, 0, 0);
    TranslateMatrix(&m, 10 << 16, -(20 << 16));
    printf("inverse %d\n", InverseMatrix(&m, &i));
    show("inverse", &i);
    printf("in place %d\n", InverseMatrix(&m, &m));
    show("in place", &m);
    SetIdentityMatrix(&m);
    RotateMatrix(&m, 90 << 16, 0, 0);
    printf("quarter turn %d\n", InverseMatrix(&m, &i));
    show("quarter turn back", &i);
    memset(&m, 0, sizeof m);
    memset(&i, 0x11, sizeof i);
    printf("of nothing %d\n", InverseMatrix(&m, &i));
    SetIdentityMatrix(&m);
    m.matrix[0][0] = 0;
    printf("flat %d\n", InverseMatrix(&m, &i));
    show("flat", &i);
    m.matrix[1][0] = m.matrix[1][1] = 1 << 16;
    printf("without a way back %d\n", InverseMatrix(&m, &i));
    SetIdentityMatrix(&m);
    m.matrix[0][0] = 1;
    printf("tiny %d\n", InverseMatrix(&m, &i));
    show("tiny", &i);
}

static void mapping(void)
{
    MatrixRecord m;
    Rect from = {0, 0, 100, 200}, to = {10, 20, 60, 420}, empty = {5, 5, 5, 5};
    SetIdentityMatrix(&m);
    MapMatrix(&m, &from, &to);
    show("mapped", &m);
    MapMatrix(&m, &from, &to);
    show("mapped again", &m);
    SetIdentityMatrix(&m);
    MapMatrix(&m, &from, &empty);
    show("to an empty rectangle", &m);
    SetIdentityMatrix(&m);
    MapMatrix(&m, &empty, &to);
    show("from an empty rectangle", &m);
    RectMatrix(&m, &empty, &to);
    show("matrix from an empty rectangle", &m);
    RectMatrix(&m, &empty, &empty);
    show("matrix between empty rectangles", &m);
}

static void through(const char *what, const MatrixRecord *m, int region)
{
    Point p[4] = {{0, 0}, {10, 20}, {-7, 33}, {101, 5}};
    OSErr err = TransformPoints(m, p, 4);
    printf("%s points %d:", what, err);
    for (int k = 0; k < 4; ++k) printf(" %d,%d", p[k].h, p[k].v);
    FixedPoint f[2] = {{0x18000, 0x28000}, {100 << 16, -(3 << 16)}};
    err = TransformFixedPoints(m, f, 2);
    printf("\n%s fixed points %d: %.3f,%.3f %.3f,%.3f\n", what, err, f[0].x / 65536.0, f[0].y / 65536.0, f[1].x / 65536.0, f[1].y / 65536.0);
    Rect r = {10, 20, 41, 63};
    FixedPoint c[4];
    memset(c, 0, sizeof c);
    Boolean still = TransformRect(m, &r, c);
    printf("%s rect %d: %d,%d,%d,%d corners", what, still, r.left, r.top, r.right, r.bottom);
    for (int k = 0; k < 4; ++k) printf(" %.2f,%.2f", c[k].x / 65536.0, c[k].y / 65536.0);
    Rect without = {10, 20, 41, 63};
    printf(" without corners %d\n", TransformRect(m, &without, NULL));
    FixedRect fr = {0x8000, 0x8000, 10 << 16, 20 << 16};
    memset(c, 0, sizeof c);
    still = TransformFixedRect(m, &fr, c);
    printf("%s fixed rect %d: %.3f,%.3f,%.3f,%.3f last corner %.3f,%.3f\n", what, still, fr.left / 65536.0, fr.top / 65536.0,
           fr.right / 65536.0, fr.bottom / 65536.0, c[3].x / 65536.0, c[3].y / 65536.0);
    if (!region) return;
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, 0, 0, 20, 10);
    RgnHandle part = NewRgn();
    SetRectRgn(part, 10, 10, 30, 20);
    UnionRgn(rgn, part, rgn);
    err = TransformRgn((MatrixRecordPtr)m, rgn);
    Rect box;
    GetRegionBounds(rgn, &box);
    printf("%s region %d: %d,%d,%d,%d rectangular %d\n", what, err, box.left, box.top, box.right, box.bottom, IsRegionRectangular(rgn));
    for (int v = -20; v < 40; v += 5) {
        for (int h = -30; h < 50; h += 5) {
            Point at = {v, h};
            printf("%c", PtInRgn(at, rgn) ? '#' : '.');
        }
        printf(v % 20 == 15 ? "\n" : " ");
    }
    DisposeRgn(rgn);
    DisposeRgn(part);
}

int main(void)
{
    joining();
    inverting();
    mapping();
    MatrixRecord m;
    SetIdentityMatrix(&m);
    through("identity", &m, 1);
    TranslateMatrix(&m, (5 << 16) + 0x8000, -(7 << 16));
    through("moved", &m, 1);
    ScaleMatrix(&m, 2 << 16, 1 << 15, 0, 0);
    through("scaled", &m, 1);
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, -(1 << 16), 1 << 16, 0, 0);
    through("mirrored", &m, 1);
    SetIdentityMatrix(&m);
    RotateMatrix(&m, 90 << 16, 0, 0);
    through("quarter turn", &m, 1);
    SetIdentityMatrix(&m);
    RotateMatrix(&m, 45 << 16, 0, 0);
    through("eighth turn", &m, 0);
    return 0;
}
