// sdk: 10.6
// Handles and pointers: what each Memory Manager call returns and leaves in MemError.
#pragma clang diagnostic ignored "-Wpointer-sign"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define P(what, x)                                                                                                     \
    do {                                                                                                               \
        LMSetMemErr(77);                                                                                               \
        long v_ = (long)(x);                                                                                           \
        printf("%s %ld err %d\n", what, v_, MemError());                                                               \
    } while (0)
#define V(what, x)                                                                                                     \
    do {                                                                                                               \
        LMSetMemErr(77);                                                                                               \
        x;                                                                                                             \
        printf("%s err %d\n", what, MemError());                                                                       \
    } while (0)

int main(void)
{
    Handle h = NewHandle(10);
    Ptr p = NewPtr(10);
    char buf[64];
    P("newhandle", NewHandle(10) != 0);
    P("newhandle 0", NewHandle(0) != 0);
    P("newhandle -1", NewHandle(-1) != 0);
    P("newhandleclear", **NewHandleClear(4));
    P("newemptyhandle", *NewEmptyHandle() == 0);
    P("newptr", NewPtr(4) != 0);
    P("newptr 0", NewPtr(0) != 0);
    P("newptr -1", NewPtr(-1) != 0);
    P("newptrclear", *NewPtrClear(4));
    P("newptr huge", NewPtr(0x7fffffff) != 0);
    P("newhandle huge", NewHandle(0x7fffffff) != 0);
    P("size", GetHandleSize(h));
    P("ptr size", GetPtrSize(p));
    P("ptr size nil", GetPtrSize(0));
    P("size of 0", GetHandleSize(NewHandle(0)));
    P("ptr size 0", GetPtrSize(NewPtr(0)));
    P("ptr size 100", GetPtrSize(NewPtr(100)));
    P("ptr size 5", GetPtrSize(NewPtr(5)));
    V("sethandlesize", SetHandleSize(h, 20));
    P("size", GetHandleSize(h));
    V("sethandlesize nil", SetHandleSize(0, 20));
    V("sethandlesize -1", SetHandleSize(h, -1));
    P("size", GetHandleSize(h));
    V("sethandlesize 0", SetHandleSize(h, 0));
    P("size", GetHandleSize(h));
    P("ptr nonnull", *h != 0);
    V("grow", SetHandleSize(h, 16));
    V("setptrsize grow", SetPtrSize(p, 20));
    P("ptr size", GetPtrSize(p));
    V("setptrsize shrink", SetPtrSize(p, 4));
    P("ptr size", GetPtrSize(p));
    V("setptrsize nil", SetPtrSize(0, 4));
    V("setptrsize big", SetPtrSize(p, 100000));
    P("ptr size", GetPtrSize(p));
    HLock(h);
    V("locked resize small", SetHandleSize(h, 8));
    P("size", GetHandleSize(h));
    V("locked resize big", SetHandleSize(h, 100000));
    P("size", GetHandleSize(h));
    HUnlock(h);
    Handle e = NewEmptyHandle();
    P("empty size", GetHandleSize(e));
    V("empty setsize", SetHandleSize(e, 8));
    P("now size", GetHandleSize(e));
    V("emptyhandle", EmptyHandle(e));
    P("is empty", *e == 0);
    V("emptyhandle again", EmptyHandle(e));
    V("emptyhandle nil", EmptyHandle(0));
    HLock(h);
    V("emptyhandle locked", EmptyHandle(h));
    P("emptied", *h == 0);
    HUnlock(h);
    V("realloc", ReallocateHandle(h, 12));
    P("size", GetHandleSize(h));
    V("realloc again", ReallocateHandle(h, 24));
    P("size", GetHandleSize(h));
    V("realloc nil", ReallocateHandle(0, 24));
    HLock(h);
    V("realloc locked", ReallocateHandle(h, 30));
    P("size", GetHandleSize(h));
    HUnlock(h);
    memcpy(buf, "abcdefghij", 10);
    Handle q = 0;
    P("ptrtohand", PtrToHand(buf, &q, 5));
    P("size", GetHandleSize(q));
    P("ptrandhand", PtrAndHand(buf + 5, q, 3));
    printf("%.8s\n", *q);
    P("ptrandhand nil", PtrAndHand(buf, 0, 3));
    P("ptrtoxhand", PtrToXHand(buf, q, 2));
    P("size", GetHandleSize(q));
    P("ptrtoxhand nil", PtrToXHand(buf, 0, 2));
    Handle r = 0;
    P("ptrtohand 0", PtrToHand(buf, &r, 0));
    P("got", r != 0);
    P("ptrtohand nil", PtrToHand(0, &r, 0));
    P("handandhand", HandAndHand(q, h));
    P("size", GetHandleSize(h));
    P("handandhand nil", HandAndHand(0, h));
    P("handandhand nil2", HandAndHand(h, 0));
    r = q;
    P("handtohand", HandToHand(&r));
    P("differs", r != q);
    P("size", GetHandleSize(r));
    r = 0;
    P("handtohand nil", HandToHand(&r));
    r = NewEmptyHandle();
    P("handtohand empty", HandToHand(&r));
    P("ptrtohand neg", PtrToHand(buf, &r, -1));
    P("ptrandhand 0", PtrAndHand(buf, q, 0));
    V("munger", Munger(q, 0, "a", 1, "XYZ", 3));
    printf("%.*s\n", (int)GetHandleSize(q), *q);
    P("munger find", Munger(q, 0, "Z", 1, 0, 0));
    P("munger miss", Munger(q, 0, "w", 1, "q", 1));
    P("munger delete", Munger(q, 0, "XY", 2, buf, 0));
    P("size", GetHandleSize(q));
    P("munger insert", Munger(q, 1, 0, 0, "--", 2));
    printf("%.*s\n", (int)GetHandleSize(q), *q);
    P("munger replace all", Munger(q, 1, 0, -1, "!", 1));
    printf("%.*s\n", (int)GetHandleSize(q), *q);
    P("munger past", Munger(q, 99, "!", 1, "?", 1));
    P("munger neg", Munger(q, -1, "!", 1, "?", 1));
    P("munger partial", (memcpy(*q, "ab", 2), Munger(q, 0, "bc", 2, "Z", 1)));
    printf("%.*s\n", (int)GetHandleSize(q), *q);
    P("recover", RecoverHandle(*q) == q);
    P("recover nil", RecoverHandle(0) == 0);
    P("recover bogus", RecoverHandle(buf) == 0);
    P("ishandlevalid", IsHandleValid(q));
    P("nil valid", IsHandleValid(0));
    P("bogus valid", IsHandleValid((Handle)buf));
    P("ptr valid", IsPointerValid(p));
    P("nil ptr valid", IsPointerValid(0));
    P("bogus ptr", IsPointerValid(buf));
    char *m = malloc(40);
    P("malloc valid", IsPointerValid(m));
    V("disposeptr malloc", DisposePtr(m));
    V("disposeptr nil", DisposePtr(0));
    DisposeHandle(q);
    P("disposed size", GetHandleSize(q));
    P("disposed state", HGetState(q));
    V("disposed lock", HLock(q));
    h = NewHandle(4);
    V("hsetrbit", HSetRBit(h));
    P("state", HGetState(h));
    V("hclrrbit", HClrRBit(h));
    P("state", HGetState(h));
    V("hsetstate ff", HSetState(h, 0xff));
    P("state", HGetState(h) & 0xff);
    HSetState(h, 0);
    V("bogus lock", HLock((Handle)buf));
    char *a = NewPtr(3);
    P("align 16", ((long)a & 15) == 0);
    Handle z = NewHandle(3);
    P("handle align", ((long)*z & 15) == 0);
    P("memerr after success", (GetHandleSize(0), NewPtr(3) != 0));
    long tot, con;
    P("freemem", FreeMem());
    P("maxblock", MaxBlock());
    P("compact", CompactMem(100));
    P("compact max", CompactMem(0x7fffffff));
    PurgeSpace(&tot, &con);
    printf("purge %ld %ld\n", tot, con);
    P("tempfree", TempFreeMem());
    Size g = 5;
    P("maxmem", MaxMem(&g));
    printf("grow %ld\n", g);
    P("stackspace", StackSpace() > 1000);
    LMSetMemErr(5);
    printf("memerr %d %d\n", MemError(), MemError());
    BlockMove(buf, buf + 1, 5);
    printf("after blockmove %d\n", MemError());
    BlockZero(buf, 4);
    BlockMoveData(buf, buf + 8, 4);
    printf("%d\n", buf[8]);
    return 0;
}
