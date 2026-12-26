// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static void show(const char *label, const Rect *r)
{
    printf("%s %d %d %d %d\n", label, r->top, r->left, r->bottom, r->right);
}

int main(void)
{
    Rect a, b, c;
    SetRect(&a, 10, 20, 110, 70);
    show("set", &a);
    OffsetRect(&a, 5, -5);
    show("offset", &a);
    SetRect(&b, 50, 30, 200, 100);
    printf("sect %d ", SectRect(&a, &b, &c));
    show("->", &c);
    UnionRect(&a, &b, &c);
    show("union", &c);
    SetRect(&b, 300, 300, 400, 400);
    printf("disjoint sect %d ", SectRect(&a, &b, &c));
    show("->", &c);
    Point inside = {30, 60}, edge = {65, 115};
    printf("point in %d, on the bottom right edge %d\n", PtInRect(inside, &a), PtInRect(edge, &a));
    InsetRect(&a, 10, 10);
    show("inset", &a);
    printf("equal %d, empty %d\n", EqualRect(&a, &a), EmptyRect(&a));
    SetRect(&b, 10, 10, 10, 50);
    printf("zero width empty %d\n", EmptyRect(&b));
    printf("pascal bool size %d, Point size %d, enum noErr %d paramErr %d\n", (int)sizeof(Boolean), (int)sizeof(Point),
           noErr, paramErr);
    return 0;
}
