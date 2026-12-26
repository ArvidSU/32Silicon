// sdk: 10.6
// StringToDate and StringToTime on whole, partial and invalid strings: the status bits, the
// length used and the fields written. Dates in digits have the same day and month so that the
// answer does not depend on the region.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
static TogglePB pb;
static DateCacheRecord cache;

static void tog(LongDateTime t, short f, short d, short ch)
{
    LongDateTime o = t;
    int r = ToggleDate(&t, f, d, ch, &pb);
    printf("%d'%c' -> %d %lld\n", f, ch, r, (long long)(t - o));
}

static void sd(const char *s)
{
    LongDateRec p;
    SInt32 used;
    int st;
    if (!strchr(s, ':') || strchr(s, '/')) {
        memset(&p, 0x55, sizeof(p));
        used = -1;
        st = StringToDate((Ptr)s, strlen(s), &cache, &used, &p);
        printf("date '%s' %x used %d:", s, st & 0xffff, (int)used);
        for (int k = 0; k < 14; k++)
            printf(" %d", p.list[k]);
        printf("\n");
    }
    memset(&p, 0x55, sizeof(p));
    used = -1;
    st = StringToTime((Ptr)s, strlen(s), &cache, &used, &p);
    printf("time '%s' %x used %d:", s, st & 0xffff, (int)used);
    for (int k = 0; k < 14; k++)
        printf(" %d", p.list[k]);
    printf("\n");
}

int main(void)
{
    setbuf(stdout, 0);
    memset(&pb, 0, sizeof(pb));
    pb.togFlags = dateStdMask;
    pb.amChars = 'AM  ';
    pb.pmChars = 'PM  ';
    char c[] = "0a1Pp Am9";
    for (int k = 0; k < 9; k++) {
        tog(3028100370LL, 10, 0, c[k]);
        tog(3028100370LL + 43200, 10, 0, c[k]);
    }
    pb.amChars = 'am  ';
    pb.pmChars = 'xm  ';
    for (int k = 0; k < 9; k++) {
        tog(3028100370LL, 10, 0, c[k]);
        tog(3028100370LL + 43200, 10, 0, c[k]);
    }
    tog(3028100370LL, 10, 0, 'x');
    tog(3028100370LL, 10, 0, 'X');
    InitDateCache(&cache);
    const char *l[] = {"December 25, 2009",
                       "Friday, December 25, 2009",
                       "Dec 25, 2009",
                       "Fri, Dec 25, 2009",
                       "25 December 2009",
                       "2009 Dec 25",
                       "Dec 2009",
                       "Friday",
                       "2/30/2009",
                       "10:30:15 AM",
                       "10:30",
                       "10:30 pm",
                       "12:05 am",
                       "22:30",
                       "25:30",
                       "10:70",
                       "",
                       "  1/1/2009",
                       "1/1/1",
                       "1/1/50",
                       "1/1/99",
                       "1/1/100",
                       "1-1-2009",
                       "1/1/2009 10:30:15",
                       "1/1/2009  "};
    for (int k = 0; k < sizeof(l) / sizeof(*l); k++)
        sd(l[k]);
    return 0;
}
