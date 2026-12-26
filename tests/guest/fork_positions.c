// sdk: 10.6
// Where reads, writes and size changes leave a fork's mark, and the names a file cannot have.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

int main(void)
{
    setbuf(stdout, 0);
    char p[1024];
    snprintf(p, 1024, "%s/fp.dat", getenv("TMPDIR"));
    FILE *f = fopen(p, "w");
    fputs("0123456789", f);
    fclose(f);
    FSRef r;
    FSPathMakeRef((UInt8 *)p, &r, NULL);
    HFSUniStr255 d;
    FSGetDataForkName(&d);
    SInt16 fk;
    FSOpenFork(&r, d.length, d.unicode, fsRdWrPerm, &fk);

    struct {
        int m;
        long long o;
    } t[] = {{1, 5},   {1, 10},  {1, 11}, {1, 40}, {1, -1},  {1, 0}, {2, 0}, {2, 1},        {2, -3},
             {2, -11}, {2, -10}, {3, 2},  {3, -4}, {3, 100}, {0, 5}, {4, 0}, {1 | 0x20, 4}, {1, 1LL << 40}};

    for (int k = 0; k < 18; k++) {
        SInt64 q = -1;
        FSSetForkPosition(fk, 1, 6);
        int e = FSSetForkPosition(fk, t[k].m, t[k].o);
        FSGetForkPosition(fk, &q);
        printf("fork m%d %lld: %d %lld", t[k].m, t[k].o, e, q);
        FSSetForkPosition(fk, 1, 6);
        long w = -1;
        e = SetFPos(fk, t[k].m, (long)t[k].o);
        GetFPos(fk, &w);
        printf("   setfpos %d %ld\n", e, w);
    }

    struct {
        int m;
        long long o;
    } s[] = {{1, 20}, {1, 3}, {1, -1}, {2, 5}, {2, -6}, {2, -100}, {3, 3}, {3, -2}, {3, -90}, {0, 0}, {4, 0}, {1, 0}};

    for (int k = 0; k < 12; k++) {
        SInt64 q = -1, z = -1;
        FSSetForkSize(fk, 1, 10);
        FSSetForkPosition(fk, 1, 6);
        int e = FSSetForkSize(fk, s[k].m, s[k].o);
        FSGetForkPosition(fk, &q);
        FSGetForkSize(fk, &z);
        printf("size m%d %lld: %d pos %lld size %lld\n", s[k].m, s[k].o, e, q, z);
    }
    char b[20];
    ByteCount n;
    SInt64 q;
    FSSetForkSize(fk, 1, 10);

    struct {
        int m;
        long long o;
        int c;
    } io[] = {{1, 20, 2}, {1, 8, 5}, {1, -1, 2}, {3, -20, 2}, {3, 6, 2}, {2, 3, 2}, {2, -2, 1}, {2, -3, 1}};

    for (int k = 0; k < 8; k++) {
        FSSetForkPosition(fk, 1, 6);
        n = 99;
        int e = FSReadFork(fk, io[k].m, io[k].o, io[k].c, b, &n);
        FSGetForkPosition(fk, &q);
        printf("read m%d %lld: %d n %d pos %lld", io[k].m, io[k].o, e, e == -40 ? 0 : (int)n, q);
        FSSetForkSize(fk, 1, 10);
        FSSetForkPosition(fk, 1, 6);
        n = 99;
        e = FSWriteFork(fk, io[k].m, io[k].o, io[k].c, "abcde", &n);
        SInt64 z;
        FSGetForkPosition(fk, &q);
        FSGetForkSize(fk, &z);
        printf("  write %d n %d pos %lld size %lld\n", e, (int)n, q, z);
        FSSetForkSize(fk, 1, 10);
    }
    UniChar u[4] = {'a'};
    FSRef dir;
    FSPathMakeRef((UInt8 *)getenv("TMPDIR"), &dir, NULL);
    FSRef o;
    SInt16 rf;
    printf("empty: dir %d file %d make %d rename %d cat? \n",
           FSCreateDirectoryUnicode(&dir, 0, u, 0, NULL, NULL, NULL, NULL),
           FSCreateFileUnicode(&dir, 0, u, 0, NULL, &o, NULL), FSMakeFSRefUnicode(&dir, 0, u, 0, &o),
           FSRenameUnicode(&r, 0, u, 0, NULL));
    printf("nil: dir %d file %d make %d\n", FSCreateDirectoryUnicode(&dir, 1, NULL, 0, NULL, NULL, NULL, NULL),
           FSCreateFileUnicode(&dir, 1, NULL, 0, NULL, &o, NULL), 0);
    UniChar lng[300];
    for (int k = 0; k < 300; k++)
        lng[k] = 'a';
    printf("long: dir %d file %d make %d rename %d\n",
           FSCreateDirectoryUnicode(&dir, 256, lng, 0, NULL, NULL, NULL, NULL),
           FSCreateFileUnicode(&dir, 256, lng, 0, NULL, &o, NULL), FSMakeFSRefUnicode(&dir, 256, lng, 0, &o),
           FSRenameUnicode(&r, 256, lng, 0, NULL));
    return 0;
}
