// sdk: 10.6
// A digit typed into a date field: it joins the last digit already there when the result is in
// range, else it starts the field again.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
static TogglePB pb;

static void tog(int y, int mo, int d, int h, int mi, int s, short f, int start, short ch)
{
    LongDateRec x;
    memset(&x, 0, sizeof(x));
    x.ld.year = y;
    x.ld.month = mo;
    x.ld.day = d;
    x.ld.hour = h;
    x.ld.minute = mi;
    x.ld.second = s;
    x.list[f] = start;
    LongDateTime t;
    LongDateToSeconds(&x, &t);
    int r = ToggleDate(&t, f, 0, ch, &pb);
    memset(&x, 0, sizeof(x));
    LongSecondsToDate(&t, &x);
    printf(" %d'%c'=%d:%d", start, ch, r, x.list[f]);
}

int main(void)
{
    setbuf(stdout, 0);
    memset(&pb, 0, sizeof(pb));
    pb.togFlags = dateStdMask;
    pb.amChars = 'AM  ';
    pb.pmChars = 'PM  ';
    int st[7][8] = {{0},
                    {2, 1999, 2010, 2001, 2000, 1904, 19, 999},
                    {1, 2, 3, 9, 10, 11, 12, 1},
                    {1, 2, 3, 4, 10, 20, 29, 31},
                    {0, 1, 2, 3, 10, 12, 20, 23},
                    {0, 1, 5, 6, 10, 50, 59, 30},
                    {0, 1, 5, 6, 10, 50, 59, 30}};
    for (int f = 1; f <= 6; f++)
        for (int k = 0; k < 8; k++) {
            printf("f%d", f);
            for (int c = '0'; c <= '9'; c++)
                tog(1999, 1, 1, 1, 1, 1, f, st[f][k], c);
            printf("\n");
        }
    for (int fl = 0; fl < 4; fl++) {
        pb.togFlags = dateStdMask | (fl & 1 ? 1 << 30 : 0) | (fl & 2 ? 1 << 29 : 0);
        for (int k = 0; k < 8; k++) {
            printf("fl%d", fl);
            for (int c = '0'; c <= '9'; c++)
                tog(1999, 1, 1, 1, 1, 1, 4, st[4][k], c);
            printf("\n");
        }
    }
    return 0;
}
