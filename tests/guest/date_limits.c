// sdk: 10.6
// Dates past 2040 wrap at 32 bits, and ValidDate names the last field that changes when the
// date is normalised.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void show(const char *l, UInt32 s)
{
    DateTimeRec d;
    memset(&d, 0, sizeof(d));
    SecondsToDate(s, &d);
    printf("%s %u = %d-%d-%d %d:%d:%d dow %d\n", l, (unsigned)s, d.year, d.month, d.day, d.hour, d.minute, d.second,
           d.dayOfWeek);
}

int main(void)
{
    setbuf(stdout, 0);
    short ys[] = {1904, 1905, 1950, 2000, 2039, 2040, 2041, 2045, 2076};
    for (int i = 0; i < 9; i++) {
        DateTimeRec d = {ys[i], 1, 1, 0, 0, 0, 0};
        unsigned long s = 77;
        DateToSeconds(&d, &s);
        char b[32];
        sprintf(b, "y%d", ys[i]);
        show(b, s);
        DateTimeRec e = {ys[i], 7, 4, 12, 30, 5, 0};
        s = 77;
        DateToSeconds(&e, &s);
        show(b, s);
    }
    LongDateRec ld;
    LongDateTime fixed;
    int hs[] = {-1, 0, 12, 23, 24, 25, 30};
    int ms[] = {-1, 0, 59, 60, 70};
    long masks[] = {dateStdMask,
                    dateStdMask & ~minuteMask,
                    dateStdMask & ~hourMask,
                    dateStdMask & ~(minuteMask | hourMask),
                    yearMask,
                    monthMask,
                    dayMask,
                    hourMask,
                    minuteMask,
                    0,
                    0x7f,
                    0x1ff,
                    0xffff};
    for (int m = 0; m < 13; m++) {
        printf("mask %lx:", masks[m]);
        for (int h = 0; h < 7; h++)
            for (int k = 0; k < 5; k++) {
                memset(&ld, 0, sizeof(ld));
                ld.ld.year = 1999;
                ld.ld.month = 4;
                ld.ld.day = 30;
                ld.ld.hour = hs[h];
                ld.ld.minute = ms[k];
                int r = ValidDate(&ld, masks[m], &fixed);
                printf(" %d", r);
            }
        printf("\n");
    }
    int mo[] = {-1, 0, 1, 2, 4, 12, 13};
    int dd[] = {-1, 0, 1, 28, 29, 30, 31, 32};
    for (int m = 0; m < 13; m++) {
        printf("mdmask %lx:", masks[m]);
        for (int h = 0; h < 7; h++)
            for (int k = 0; k < 8; k++) {
                memset(&ld, 0, sizeof(ld));
                ld.ld.year = 1999;
                ld.ld.month = mo[h];
                ld.ld.day = dd[k];
                int r = ValidDate(&ld, masks[m], &fixed);
                printf(" %d", r);
            }
        printf("\n");
    }
    return 0;
}
