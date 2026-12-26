// sdk: 10.6
// Opening a file twice with every pair of permissions, and opening locked and read-only files.
#pragma clang diagnostic ignored "-Wpointer-sign"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

static long dirid(const char *p)
{
    FSRef r;
    FSCatalogInfo i;
    FSPathMakeRef((void *)p, &r, 0);
    FSGetCatalogInfo(&r, kFSCatInfoNodeID, &i, 0, 0, 0);
    return i.nodeID;
}

static FSRef fr;
static FSSpec s;
static HFSUniStr255 df, rf;

static int op(int how, int perm, short *ref)
{
    *ref = -1;
    switch (how) {
    case 0:
        return FSpOpenDF(&s, perm, ref);
    case 1:
        return FSOpenFork(&fr, df.length, df.unicode, perm, ref);
    case 2:
        return FSpOpenRF(&s, perm, ref);
    default:
        return FSOpenFork(&fr, rf.length, rf.unicode, perm, ref);
    }
}

static int canw(short r)
{
    long n = 1;
    return FSWrite(r, &n, "x");
}

static int canr(short r)
{
    long n = 1;
    char c;
    SetFPos(r, 1, 0);
    return FSRead(r, &n, &c);
}

int main(void)
{
    char p[1024], q[1024];
    snprintf(p, 1024, "%s/as", getenv("TMPDIR"));
    mkdir(p, 0755);
    long dir = dirid(p);
    snprintf(q, 1024, "%s/f.bin", p);
    FSMakeFSSpec(-100, dir, "\005f.bin", &s);
    FSpCreate(&s, 'abcd', 'efgh', 0);
    FSpMakeFSRef(&s, &fr);
    FSGetDataForkName(&df);
    FSGetResourceForkName(&rf);
    short a, b;
    int e, e2;
    e = op(0, 3, &a);
    canw(a);
    FSClose(a);
    for (int how = 0; how < 2; how++)
        for (int x = 0; x <= 4; x++) {
            e = op(how, x, &a);
            printf("how %d perm %d: %d write %d read %d eof %d", how, x, e, canw(a), canr(a), SetEOF(a, 2));
            FSClose(a);
            printf("\n");
        }
    for (int how = 0; how < 4; how++)
        for (int x = 0; x <= 4; x++)
            for (int y = 0; y <= 4; y++) {
                e = op(how, x, &a);
                e2 = op(how, y, &b);
                printf("%d: %d then %d: %d %d same %d", how, x, y, e, e2, a == b);
                if (b == -1)
                    printf(" untouched");
                else if (!e2)
                    printf(" write %d read %d", canw(b), canr(b));
                FSClose(a);
                if (a != b)
                    FSClose(b);
                printf("\n");
            }
    e = op(0, 3, &a);
    e2 = op(2, 3, &b);
    printf("data then resource %d %d\n", e, e2);
    FSClose(a);
    FSClose(b);
    for (int x = 0; x <= 0x33; x++)
        if ((x & 0xcc) == 0 || x == 0x04 || x == 0x08 || x == 0x40) {
            for (int y = 0; y <= 0x33; y += 1)
                if ((y & 0xcc) == 0) {
                    e = op(0, x, &a);
                    e2 = op(0, y, &b);
                    if (y == 0)
                        printf("\ndeny %02x (%d):", x, e);
                    printf(" %02x=%d", y, e2);
                    FSClose(a);
                    if (b != a && !e2)
                        FSClose(b);
                }
        }
    printf("\n");
    e = op(0, 3, &a);
    int fd = open(q, O_RDWR);
    printf("posix open while open %d; stdio", fd >= 0);
    FILE *f = fopen(q, "r+");
    printf(" %d\n", f != 0);
    if (f)
        fclose(f);
    FSClose(a);
    for (int x = 0; x <= 4; x++) {
        e = op(0, x, &a);
        printf("with posix fd open, perm %d: %d\n", x, e);
        if (!e)
            FSClose(a);
    }
    close(fd);
    FSpSetFLock(&s);
    for (int how = 0; how < 4; how++)
        for (int x = 0; x <= 4; x++) {
            e = op(how, x, &a);
            printf("locked how %d perm %d: %d untouched %d write %d\n", how, x, e, a == -1, e ? 0 : canw(a));
            if (!e)
                FSClose(a);
        }
    FSpRstFLock(&s);
    chmod(q, 0444);
    for (int how = 0; how < 4; how += 2)
        for (int x = 0; x <= 4; x++) {
            e = op(how, x, &a);
            printf("read-only mode how %d perm %d: %d write %d\n", how, x, e, e ? 0 : canw(a));
            if (!e)
                FSClose(a);
        }
    chmod(q, 0000);
    for (int how = 0; how < 4; how += 2)
        for (int x = 0; x <= 4; x++) {
            e = op(how, x, &a);
            printf("no-access mode how %d perm %d: %d\n", how, x, e);
            if (!e)
                FSClose(a);
        }
    chmod(q, 0644);
    e = op(0, 3, &a);
    printf("delete open %d", FSpDelete(&s));
    printf(" rename open %d", FSpRename(&s, "\005g.bin"));
    FSpRename(&s, "\005f.bin");
    FSSpec g;
    FSMakeFSSpec(-100, dir, "\005g.bin", &g);
    FSpRename(&g, "\005f.bin");
    printf(" FSDeleteObject %d", FSDeleteObject(&fr));
    FSClose(a);
    printf(" lock & delete %d", (FSpSetFLock(&s), FSpDelete(&s)));
    printf(" lock & rename %d\n", FSpRename(&s, "\005g.bin"));
    FSpRstFLock(&s);
    e = op(0, 1, &a);
    printf("delete open for reading %d\n", FSpDelete(&s));
    FSClose(a);
    FSMakeFSSpec(-100, dir, "\004none", &s);
    for (int x = 0; x <= 3; x++)
        printf("missing %d %d\n", op(0, x, &a), op(2, x, &b));
    s.parID = 0x7ffffff0;
    printf("missing dir %d\n", op(0, 1, &a));
    FSMakeFSSpec(-100, dirid(getenv("TMPDIR")), "\002as", &s);
    printf("open a folder %d rf %d\n", op(0, 1, &a), op(2, 1, &a));
    return 0;
}
