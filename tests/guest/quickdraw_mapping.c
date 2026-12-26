// sdk: 10.6
// How ScalePt, MapPt, MapRect, MapRgn and MapPoly round, and what they do with empty rectangles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static void map(const char *label, Rect from, Rect to)
{
    static const short values[] = {-31, -7, -2, -1, 0, 1, 2, 3, 5, 8, 13, 50};
    printf("%s (%d %d %d %d) to (%d %d %d %d)\n", label, from.top, from.left, from.bottom, from.right, to.top, to.left, to.bottom, to.right);
    for (unsigned k = 0; k < sizeof(values) / sizeof(values[0]); ++k) {
        short v = values[k];
        Point scaled = {v, v}, mapped = {v, v};
        Rect rect = {v, v, v + 4, v + 6};
        RgnHandle rgn = NewRgn();
        SetRectRgn(rgn, v, v, v + 6, v + 4);
        PolyHandle poly = OpenPoly();
        MoveTo(v, v);
        LineTo(v + 6, v + 4);
        ClosePoly();
        ScalePt(&scaled, &from, &to);
        MapPt(&mapped, &from, &to);
        MapRect(&rect, &from, &to);
        MapRgn(rgn, &from, &to);
        MapPoly(poly, &from, &to);
        Rect box;
        GetRegionBounds(rgn, &box);
        printf("  %d: ScalePt %d %d MapPt %d %d MapRect %d %d %d %d MapRgn %d %d %d %d MapPoly %d %d %d %d\n", v, scaled.v, scaled.h, mapped.v, mapped.h, rect.top, rect.left,
               rect.bottom, rect.right, box.top, box.left, box.bottom, box.right, (*poly)->polyPoints[0].v, (*poly)->polyPoints[0].h, (*poly)->polyPoints[1].v,
               (*poly)->polyPoints[1].h);
        KillPoly(poly);
        DisposeRgn(rgn);
    }
}

int main(void)
{
    map("larger", (Rect){0, 0, 10, 10}, (Rect){0, 0, 25, 33});
    map("smaller", (Rect){0, 0, 10, 10}, (Rect){0, 0, 5, 3});
    map("elsewhere", (Rect){3, -2, 17, 10}, (Rect){-4, 5, 40, 11});
    map("moved only", (Rect){0, 0, 10, 10}, (Rect){7, 9, 17, 19});
    map("one side the same", (Rect){1, 0, 11, 10}, (Rect){0, 0, 10, 15});
    map("to an empty one", (Rect){1, 2, 11, 12}, (Rect){5, 6, 5, 6});
    map("to a flat one", (Rect){1, 2, 11, 12}, (Rect){5, 6, 5, 16});
    map("from an empty one", (Rect){3, 4, 3, 4}, (Rect){0, 0, 10, 10});
    map("from a flat one", (Rect){3, 4, 13, 4}, (Rect){0, 0, 20, 10});
    return 0;
}
