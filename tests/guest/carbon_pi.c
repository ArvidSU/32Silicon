// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static double area(double r) { return pi * r * r; }

int main(void)
{
    const double_t *where = &pi;
    printf("%.17g %.17g %d\n", pi, area(2), *where == pi);
    printf("%.6f %.6f\n", sin(pi / 6), cos(pi));
    return 0;
}
