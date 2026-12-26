// sdk: 10.6
// Several resource files open at once, and which one is current.
#pragma clang diagnostic ignored "-Wpointer-sign"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static long dirid(const char *p)
{
    FSRef r;
    FSCatalogInfo i;
    if (FSPathMakeRef((void *)p, &r, 0))
        return 0;
    FSGetCatalogInfo(&r, kFSCatInfoNodeID, &i, 0, 0, 0);
    return i.nodeID;
}

static short ref;

static void seterr(void)
{
    Handle x = NewHandle(1);
    GetResAttrs(x);
}

#define E(x)                                                                                                           \
    do {                                                                                                               \
        SetResLoad(true);                                                                                              \
        UseResFile(ref);                                                                                               \
        seterr();                                                                                                      \
        int b = ResError();                                                                                            \
        x;                                                                                                             \
        printf(" -> %d (before %d)\n", ResError(), b);                                                                 \
    } while (0)

int main(void)
{
    char p[1024];
    snprintf(p, 1024, "%s/as", getenv("TMPDIR"));
    mkdir(p, 0755);
    long dir = dirid(p);
    FSSpec s, t;
    FSMakeFSSpec(-100, dir, "\005f.rsr", &s);
    FSMakeFSSpec(-100, dir, "\005g.rsr", &t);
    FSpCreateResFile(&s, 'a', 'b', 0);
    ref = FSpOpenResFile(&s, 3);
    printf("cur %d\n", CurResFile() == ref);
    for (int i = 0; i < 3; i++) {
        Handle h = NewHandle(10);
        for (int k = 0; k < 10; k++)
            (*h)[k] = k + 16 * i;
        AddResource(h, 'GOOD', 128 + i, "\004name");
    }
    Handle h;
    ResType ty;
    UpdateResFile(ref);
    printf("attrs: file %x", GetResFileAttrs(ref));
    h = NewHandle(4);
    AddResource(h, 'NEWW', 1, 0);
    printf(" after add %x", GetResFileAttrs(ref));
    UpdateResFile(ref);
    printf(" after update %x", GetResFileAttrs(ref));
    ChangedResource(h);
    printf(" changed %x", GetResFileAttrs(ref));
    UpdateResFile(ref);
    RemoveResource(h);
    printf(" removed %x\n", GetResFileAttrs(ref));
    CloseResFile(ref);
    int per[4] = {0, 1, 2, 3};
    for (int a = 0; a < 4; a++)
        for (int b = 0; b < 4; b++) {
            short x = FSpOpenResFile(&s, per[a]);
            int e = ResError();
            short y = FSpOpenResFile(&s, per[b]);
            int e2 = ResError();
            printf("perm %d attrs %x then %d: %d %d same %d attrs %x cur is second %d count %d %d\n", per[a],
                   GetResFileAttrs(x), per[b], e, e2, x == y, y > 0 ? GetResFileAttrs(y) : 0, CurResFile() == y,
                   Count1Resources('GOOD'), CountResources('GOOD'));
            if (y != x && y > 0)
                CloseResFile(y);
            if (x > 0)
                CloseResFile(x);
        }
    FSpCreateResFile(&t, 'a', 'b', 0);
    short x = FSpOpenResFile(&s, 1), y = FSpOpenResFile(&t, 3);
    printf("two open cur is second %d", CurResFile() == y);
    UseResFile(x);
    CloseResFile(y);
    printf(" close other cur %d", CurResFile() == x);
    y = FSpOpenResFile(&t, 3);
    CloseResFile(y);
    printf(" close current goes below %d", CurResFile() == x);
    y = FSpOpenResFile(&t, 3);
    FSpOpenResFile(&s, 1);
    printf(" reopen below: cur is x %d", CurResFile() == x);
    printf(" chain goes %d", CountResources('GOOD'));
    UseResFile(y);
    printf(" from y %d\n", CountResources('GOOD'));
    short rf;
    printf("open rf while res open %d", FSpOpenRF(&t, 3, &rf));
    printf(" ro %d\n", FSpOpenRF(&t, 1, &rf));
    FSClose(rf);
    CloseResFile(y);
    CloseResFile(x);
    printf("closed: cur %d", CurResFile() > 0);
    FSpOpenRF(&t, 3, &rf);
    y = FSpOpenResFile(&t, 3);
    printf(" open res while rf open %d %d", y > 0, ResError());
    y = FSpOpenResFile(&t, 1);
    printf(" ro %d %d\n", y > 0, ResError());
    FSClose(rf);
    if (y > 0)
        CloseResFile(y);
    FSpSetFLock(&s);
    x = FSpOpenResFile(&s, 3);
    printf("locked rw %d %d", x > 0, ResError());
    x = FSpOpenResFile(&s, 0);
    printf(" cur perm %d %d attrs %x\n", x > 0, ResError(), GetResFileAttrs(x));
    CloseResFile(x);
    FSpRstFLock(&s);
    x = FSpOpenResFile(&s, 3);
    h = NewHandle(4);
    memset(*h, 1, 4);
    AddResource(h, 'ORDR', 5, 0);
    h = NewHandle(4);
    memset(*h, 2, 4);
    AddResource(h, 'ORDR', 3, 0);
    h = NewHandle(4);
    memset(*h, 3, 4);
    AddResource(h, 'ORDR', 9, 0);
    h = NewHandle(4);
    AddResource(h, 'AAAA', 9, 0);
    printf("order");
    for (int i = 1; i < 4; i++) {
        h = Get1IndResource('ORDR', i);
        printf(" %d", **h);
    }
    printf(" types");
    for (int i = 1; i <= Count1Types() && i < 6; i++) {
        Get1IndType(&ty, i);
        printf(" %c%c%c%c", (int)(ty >> 24), (int)(ty >> 16) & 255, (int)(ty >> 8) & 255, (int)ty & 255);
    }
    CloseResFile(x);
    x = FSpOpenResFile(&s, 1);
    printf(" reopened");
    for (int i = 1; i < 4; i++) {
        h = Get1IndResource('ORDR', i);
        printf(" %d", **h);
    }
    printf(" types");
    for (int i = 1; i <= Count1Types() && i < 6; i++) {
        Get1IndType(&ty, i);
        printf(" %c%c%c%c", (int)(ty >> 24), (int)(ty >> 16) & 255, (int)(ty >> 8) & 255, (int)ty & 255);
    }
    printf("\n");
    CloseResFile(x);
    Handle own = NewHandle(3);
    x = FSpOpenResFile(&s, 3);
    AddResource(own, 'OWNH', 1, 0);
    CloseResFile(x);
    printf("handle of closed file: size %ld memerr %d\n", GetHandleSize(own), MemError());
    return 0;
}
