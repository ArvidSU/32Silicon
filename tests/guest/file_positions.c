// sdk: 10.6
// Where the classic and parameter block calls leave a file's mark.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
static short f;

static void reset(void)
{
    SetEOF(f, 0);
    long n = 10;
    SetFPos(f, fsFromStart, 0);
    FSWrite(f, &n, "0123456789");
    SetFPos(f, fsFromStart, 6);
}

static void st(void)
{
    long p = -1, e = -1;
    GetFPos(f, &p);
    GetEOF(f, &e);
    printf(" pos %ld eof %ld", p, e);
}

int main(void)
{
    setbuf(stdout, 0);
    FSSpec s;
    short v;
    long d;
    FSRef r;
    FSPathMakeRef((UInt8 *)getenv("TMPDIR"), &r, NULL);
    FSCatalogInfo ci;
    FSGetCatalogInfo(&r, kFSCatInfoNodeID | kFSCatInfoVolume, &ci, NULL, NULL, NULL);
    v = ci.volume;
    d = ci.nodeID;
    FSMakeFSSpec(v, d, "\006pos.me", &s);
    FSpCreate(&s, 'ttxt', 'TEXT', 0);
    FSpOpenDF(&s, fsRdWrPerm, &f);

    struct {
        int m;
        long o;
    } io[] = {{0, 3}, {1, 20}, {1, 8}, {1, -1}, {3, -20}, {3, 6}, {3, 2}, {2, -2}, {2, -1}};

    for (int k = 0; k < 9; k++) {
        ParamBlockRec pb;
        char b[20];
        for (int w = 0; w < 2; w++) {
            reset();
            memset(&pb, 0, sizeof pb);
            pb.ioParam.ioRefNum = f;
            pb.ioParam.ioPosMode = io[k].m;
            pb.ioParam.ioPosOffset = io[k].o;
            pb.ioParam.ioBuffer = b;
            pb.ioParam.ioReqCount = 3;
            pb.ioParam.ioActCount = 0;
            int e = w ? PBWriteSync(&pb) : PBReadSync(&pb);
            printf("%s m%d %ld: %d act %ld off %ld", w ? "  write" : "read", io[k].m, io[k].o, e, pb.ioParam.ioActCount,
                   pb.ioParam.ioPosOffset);
            st();
        }
        printf("\n");
        reset();
        memset(&pb, 0, sizeof pb);
        pb.ioParam.ioRefNum = f;
        pb.ioParam.ioPosMode = io[k].m;
        pb.ioParam.ioPosOffset = io[k].o;
        int e = PBSetFPosSync(&pb);
        printf("   setfpos %d off %ld", e, pb.ioParam.ioPosOffset);
        st();
        printf("\n");
        FSForkIOParam fp;
        for (int w = 0; w < 2; w++) {
            reset();
            memset(&fp, 0, sizeof fp);
            fp.forkRefNum = f;
            fp.positionMode = io[k].m;
            fp.positionOffset = io[k].o;
            fp.buffer = b;
            fp.requestCount = 3;
            fp.actualCount = 77;
            int e = w ? PBWriteForkSync(&fp) : PBReadForkSync(&fp);
            printf("   %s fork: %d act %ld off %lld", w ? "  write" : "read", e, fp.actualCount, fp.positionOffset);
            st();
        }
        printf("\n");
    }
    reset();
    long n;
    char b[30];
    printf("eof 3: %d", SetEOF(f, 3));
    st();
    printf(" neg: %d", SetEOF(f, -1));
    st();
    printf(" grow %d", SetEOF(f, 12));
    st();
    printf("\n");
    reset();
    n = 20;
    int e = FSRead(f, &n, b);
    printf("read 20: %d %ld", e, n);
    st();
    n = 2;
    e = FSRead(f, &n, b);
    printf(" again %d %ld", e, n);
    st();
    n = 0;
    e = FSRead(f, &n, b);
    printf(" zero %d %ld", e, n);
    st();
    n = -1;
    e = FSRead(f, &n, b);
    printf(" neg %d %ld", e, n);
    st();
    n = -1;
    e = FSWrite(f, &n, b);
    printf(" neg write %d %ld", e, n);
    st();
    printf("\n");
    ParamBlockRec pb;
    reset();
    SetFPos(f, 1, 0);
    n = 4;
    FSWrite(f, &n, "ab\rc");
    SetFPos(f, 1, 0);
    memset(&pb, 0, sizeof pb);
    pb.ioParam.ioRefNum = f;
    pb.ioParam.ioPosMode = (13 << 8) | 0x80;
    pb.ioParam.ioBuffer = b;
    pb.ioParam.ioReqCount = 20;
    e = PBReadSync(&pb);
    printf("newline %d act %ld off %ld\n", e, pb.ioParam.ioActCount, pb.ioParam.ioPosOffset);
    e = PBReadSync(&pb);
    printf("newline %d act %ld off %ld\n", e, pb.ioParam.ioActCount, pb.ioParam.ioPosOffset);
    pb.ioParam.ioPosMode = fsFromStart | noCacheMask;
    pb.ioParam.ioPosOffset = 2;
    pb.ioParam.ioReqCount = 3;
    e = PBReadSync(&pb);
    printf("nocache %d act %ld off %ld\n", e, pb.ioParam.ioActCount, pb.ioParam.ioPosOffset);
    pb.ioParam.ioPosMode = fsFromStart | rdVerifyMask;
    pb.ioParam.ioPosOffset = 2;
    pb.ioParam.ioReqCount = 3;
    e = PBReadSync(&pb);
    printf("verify %d act %ld off %ld\n", e, pb.ioParam.ioActCount, pb.ioParam.ioPosOffset);
    pb.ioParam.ioMisc = (Ptr)5;
    e = PBSetEOFSync(&pb);
    printf("pb eof %d", e);
    st();
    pb.ioParam.ioMisc = 0;
    e = PBGetEOFSync(&pb);
    printf(" get %d %ld", e, (long)pb.ioParam.ioMisc);
    pb.ioParam.ioPosOffset = 9;
    pb.ioParam.ioReqCount = 8;
    e = PBGetFPosSync(&pb);
    printf(" fpos %d %ld req %ld act %ld mode %x\n", e, pb.ioParam.ioPosOffset, pb.ioParam.ioReqCount,
           pb.ioParam.ioActCount, pb.ioParam.ioPosMode);
    FSClose(f);
    FSpOpenDF(&s, fsRdPerm, &f);
    n = 2;
    printf("ro write %d %ld", FSWrite(f, &n, "ab"), n);
    printf(" eof %d alloc", SetEOF(f, 2));
    n = 100;
    printf(" %d %ld", Allocate(f, &n), n);
    st();
    printf("\n");
    return 0;
}
