// sdk: 10.6
// Asynchronous file calls and their completion routines.
#pragma clang diagnostic ignored "-Wpointer-sign"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
static volatile int completions;
static pthread_t main_thread;
static volatile int on_main, seen_result;
static pthread_t first;
static int same = 1;

static void done(ParmBlkPtr pb)
{
    on_main = pthread_equal(pthread_self(), main_thread);
    seen_result = pb->ioParam.ioResult;
    if (!completions)
        first = pthread_self();
    else
        same &= pthread_equal(first, pthread_self());
    ++completions;
}

static void wait_for(void *p)
{
    ParmBlkPtr pb = p;
    int n = 0;
    while (pb->ioParam.ioResult == 1 && ++n < 2000)
        usleep(1000);
    n = 0;
    while (!completions && ++n < 200)
        usleep(1000);
}

#define T(call, pb)                                                                                                    \
    do {                                                                                                               \
        completions = 0;                                                                                               \
        ((ParmBlkPtr) & pb)->ioParam.ioCompletion = (IOCompletionUPP)done;                                             \
        OSErr e = call(&pb);                                                                                           \
        wait_for(&pb);                                                                                                 \
        printf(#call " returns %d result %d completions %d on main %d saw %d same thread %d\n", e,                     \
               ((ParmBlkPtr) & pb)->ioParam.ioResult, completions, on_main, seen_result, same);                        \
    } while (0)
#define V(call, pb)                                                                                                    \
    do {                                                                                                               \
        completions = 0;                                                                                               \
        ((ParmBlkPtr) & pb)->ioParam.ioCompletion = (IOCompletionUPP)done;                                             \
        OSErr e = 0;                                                                                                   \
        call(&pb);                                                                                                     \
        wait_for(&pb);                                                                                                 \
        printf(#call " returns %d result %d completions %d on main %d saw %d same thread %d\n", e,                     \
               ((ParmBlkPtr) & pb)->ioParam.ioResult, completions, on_main, seen_result, same);                        \
    } while (0)

static long dirid(const char *p)
{
    FSRef r;
    FSCatalogInfo i;
    FSPathMakeRef((void *)p, &r, 0);
    FSGetCatalogInfo(&r, kFSCatInfoNodeID, &i, 0, 0, 0);
    return i.nodeID;
}

static int order[64], norder;

static void chain(ParmBlkPtr pb)
{
    order[norder++] = pb->ioParam.ioMisc ? 1 : 0;
}

int main(void)
{
    main_thread = pthread_self();
    char p[1024];
    snprintf(p, 1024, "%s/as", getenv("TMPDIR"));
    mkdir(p, 0755);
    long dir = dirid(p);
    FSSpec s;
    FSMakeFSSpec(-100, dir, "\005f.bin", &s);
    FSpCreate(&s, 'abcd', 'efgh', 0);
    HParamBlockRec h;
    memset(&h, 0, sizeof h);
    h.fileParam.ioVRefNum = -100;
    h.fileParam.ioDirID = dir;
    h.fileParam.ioNamePtr = s.name;
    h.ioParam.ioPermssn = 3;
    T(PBHOpenDFAsync, h);
    short ref = h.ioParam.ioRefNum;
    static char buf[4000000];
    ParamBlockRec io;
    memset(&io, 0, sizeof io);
    io.ioParam.ioRefNum = ref;
    io.ioParam.ioBuffer = buf;
    io.ioParam.ioReqCount = sizeof buf;
    io.ioParam.ioPosMode = 1;
    T(PBWriteAsync, io);
    T(PBReadAsync, io);
    io.ioParam.ioReqCount = 1000;
    T(PBReadAsync, io);
    io.ioParam.ioPosOffset = 3999500;
    T(PBReadAsync, io);
    printf("act %d pos %d\n", (int)io.ioParam.ioActCount, (int)io.ioParam.ioPosOffset);
    io.ioParam.ioRefNum = 31000;
    T(PBReadAsync, io);
    io.ioParam.ioRefNum = ref;
    T(PBGetEOFAsync, io);
    T(PBFlushFileAsync, io);
    io.ioParam.ioReqCount = 100;
    T(PBAllocateAsync, io);
    T(PBAllocContigAsync, io);
    T(PBSetEOFAsync, io);
    T(PBGetFPosAsync, io);
    T(PBSetFPosAsync, io);
    io.ioParam.ioPosOffset = 0;
    T(PBLockRangeAsync, io);
    T(PBUnlockRangeAsync, io);
    CInfoPBRec ci;
    memset(&ci, 0, sizeof ci);
    ci.hFileInfo.ioVRefNum = -100;
    ci.hFileInfo.ioDirID = dir;
    ci.hFileInfo.ioNamePtr = s.name;
    T(PBGetCatInfoAsync, ci);
    ci.hFileInfo.ioNamePtr = (StringPtr) "\004nope";
    ci.hFileInfo.ioDirID = dir;
    T(PBGetCatInfoAsync, ci);
    HParamBlockRec v;
    GetVolParmsInfoBuffer vp;
    memset(&v, 0, sizeof v);
    v.ioParam.ioVRefNum = -100;
    v.ioParam.ioBuffer = (Ptr)&vp;
    v.ioParam.ioReqCount = sizeof vp;
    T(PBHGetVolParmsAsync, v);
    memset(&v, 0, sizeof v);
    v.volumeParam.ioVRefNum = -100;
    T(PBHGetVInfoAsync, v);
    v.volumeParam.ioVRefNum = -7;
    T(PBHGetVInfoAsync, v);
    memset(&io, 0, sizeof io);
    io.volumeParam.ioVRefNum = -100;
    T(PBFlushVolAsync, io);
    WDPBRec wd;
    memset(&wd, 0, sizeof wd);
    wd.ioVRefNum = -100;
    wd.ioWDDirID = dir;
    T(PBHSetVolAsync, wd);
    memset(&wd, 0, sizeof wd);
    T(PBHGetVolAsync, wd);
    FSRef fr;
    FSpMakeFSRef(&s, &fr);
    FSRefParam rp;
    FSCatalogInfo info;
    memset(&rp, 0, sizeof rp);
    rp.ref = &fr;
    rp.whichInfo = kFSCatInfoNodeID;
    rp.catInfo = &info;
    V(PBGetCatalogInfoAsync, rp);
    HFSUniStr255 df;
    FSGetDataForkName(&df);
    FSForkIOParam fk;
    memset(&fk, 0, sizeof fk);
    fk.ref = &fr;
    fk.forkNameLength = df.length;
    fk.forkName = df.unicode;
    fk.permissions = 1;
    V(PBOpenForkAsync, fk);
    fk.buffer = buf;
    fk.requestCount = 100;
    fk.positionMode = 1;
    V(PBReadForkAsync, fk);
    V(PBGetForkSizeAsync, fk);
    V(PBCloseForkAsync, fk);
    fk.forkRefNum = 31000;
    V(PBCloseForkAsync, fk);
    ParamBlockRec a[8];
    for (int i = 0; i < 8; i++) {
        memset(&a[i], 0, sizeof a[i]);
        a[i].ioParam.ioRefNum = ref;
        a[i].ioParam.ioBuffer = buf + i * 400000;
        a[i].ioParam.ioReqCount = i & 1 ? 10 : 400000;
        a[i].ioParam.ioPosMode = 1;
        a[i].ioParam.ioCompletion = (IOCompletionUPP)chain;
        a[i].ioParam.ioMisc = (Ptr)(long)(i & 1);
    }
    for (int i = 0; i < 8; i++)
        PBReadAsync(&a[i]);
    int left = 0;
    for (int i = 0; i < 8; i++)
        left += a[i].ioParam.ioResult == 1;
    printf("some still running %d\n", left > 0);
    for (int i = 0; i < 2000 && norder < 8; i++)
        usleep(1000);
    printf("order");
    for (int i = 0; i < norder; i++)
        printf(" %d", order[i]);
    printf("\n");
    T(PBCloseAsync, io);
    memset(&io, 0, sizeof io);
    io.ioParam.ioRefNum = ref;
    T(PBCloseAsync, io);
    memset(&h, 0, sizeof h);
    h.fileParam.ioVRefNum = -100;
    h.fileParam.ioDirID = dir;
    h.fileParam.ioNamePtr = s.name;
    T(PBHDeleteAsync, h);
    T(PBHDeleteAsync, h);
    return 0;
}
