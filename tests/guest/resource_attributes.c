// sdk: 10.6
// Resource attributes, names, identifiers and the map as the program changes them.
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
    short ref = FSpOpenResFile(&s, 3);
    for (int i = 0; i < 4; i++) {
        Handle h = NewHandle(10);
        for (int k = 0; k < 10; k++)
            (*h)[k] = k + 16 * i;
        AddResource(h, 'GOOD', 128 + i, "\004name");
    }
    UpdateResFile(ref);
    CloseResFile(ref);
    ref = FSpOpenResFile(&s, 3);
    SetResLoad(false);
    Handle h = Get1Resource('GOOD', 128);
    printf("no load empty %d", !*h);
    SetResLoad(true);
    Handle g = Get1Resource('GOOD', 128);
    printf(" load again same %d empty %d state %x\n", g == h, !*g, HGetState(g));
    EmptyHandle(h);
    printf("emptied %d attrs %x size disk %ld", !*h, GetResAttrs(h), GetResourceSizeOnDisk(h));
    g = Get1Resource('GOOD', 128);
    printf(" get same %d filled %d\n", g == h, *g != 0);
    (*h)[0] = 99;
    g = Get1Resource('GOOD', 128);
    printf("modified in memory kept %d\n", **g);
    ReleaseResource(h);
    g = Get1Resource('GOOD', 128);
    printf("after release %d\n", **g);
    h = g;
    DetachResource(h);
    printf("detach %d state %x size %ld", ResError(), HGetState(h), GetHandleSize(h));
    g = Get1Resource('GOOD', 128);
    printf(" new handle %d", g != h);
    AddResource(h, 'GOOD', 200, 0);
    printf(" add %d %x\n", ResError(), GetResAttrs(h));
    h = Get1Resource('GOOD', 129);
    DisposeHandle(h);
    printf("dispose resource handle memerr %d", MemError());
    g = Get1Resource('GOOD', 129);
    printf(" get again %d err %d\n", g != 0, ResError());
    h = Get1Resource('GOOD', 130);
    HNoPurge(h);
    printf("nopurge state %x", HGetState(h));
    HPurge(h);
    printf(" purge %x", HGetState(h));
    HLock(h);
    printf(" lock %x", HGetState(h));
    HUnlock(h);
    printf(" size set %ld\n", (SetHandleSize(h, 30), GetHandleSize(h)));
    SetResAttrs(h, resPurgeable | resLocked | resPreload);
    printf("attrs %x err %d state %x", GetResAttrs(h), ResError(), HGetState(h));
    ChangedResource(h);
    UpdateResFile(ref);
    ReleaseResource(h);
    h = Get1Resource('GOOD', 130);
    printf(" reloaded attrs %x state %x size %ld\n", GetResAttrs(h), HGetState(h), GetHandleSize(h));
    HandToHand(&h);
    printf("copy is resource %d %d state %x\n", GetResAttrs(h), ResError(), HGetState(h));
    short id;
    ResType ty;
    Str255 nm;
    h = Get1Resource('GOOD', 131);
    GetResInfo(h, &id, &ty, nm);
    printf("info %d %d %d %d\n", id, ty == 'GOOD', nm[0], ResError());
    SetResInfo(h, 300, "\003abc");
    printf("set info %d attrs %x file %x", ResError(), GetResAttrs(h), GetResFileAttrs(ref));
    GetResInfo(h, &id, &ty, nm);
    printf(" %d %d\n", id, nm[0]);
    SetResInfo(h, 0, 0);
    GetResInfo(h, &id, &ty, nm);
    printf("nil name %d %d", id, nm[0]);
    SetResInfo(h, 5, "\000");
    GetResInfo(h, &id, &ty, nm);
    printf(" empty name %d %d\n", id, nm[0]);
    printf("unique %d %d %d\n", Unique1ID('GOOD') > 127, UniqueID('NOPE') > 127, Unique1ID('NOPE') > 127);
    CloseResFile(ref);
    ref = FSpOpenResFile(&s, 1);
    printf("after close count %d", Count1Resources('GOOD'));
    for (int i = 1; i <= Count1Resources('GOOD'); i++) {
        h = Get1IndResource('GOOD', i);
        GetResInfo(h, &id, &ty, nm);
        printf(" %d/%d/%d", id, nm[0], **h);
    }
    printf("\n");
    CloseResFile(ref);
    FSRef r;
    FSpMakeFSRef(&s, &r);
    char q[1024];
    snprintf(q, 1024, "%s/f.rsr", p);
    struct stat st;
    stat(q, &st);
    printf("data fork %d", (int)st.st_size);
    snprintf(q, 1024, "%s/f.rsr/..namedfork/rsrc", p);
    stat(q, &st);
    printf(" rsrc size %d\n", (int)st.st_size);
    unsigned char hd[300];
    FILE *f = fopen(q, "rb");
    fread(hd, 1, 300, f);
    fclose(f);
    printf("header");
    for (int i = 0; i < 20; i++)
        printf(" %02x", hd[i]);
    printf("\n");
    FSpCreateResFile(&t, 'abcd', 'efgh', 0);
    FInfo fi;
    FSpGetFInfo(&t, &fi);
    printf("created %x %x flags %x", (int)fi.fdType, (int)fi.fdCreator, fi.fdFlags);
    snprintf(q, 1024, "%s/g.rsr/..namedfork/rsrc", p);
    stat(q, &st);
    printf(" empty size %d\n", (int)st.st_size);
    f = fopen(q, "rb");
    int n = fread(hd, 1, 300, f);
    fclose(f);
    printf("bytes");
    for (int i = 0; i < n; i++)
        if (hd[i])
            printf(" %d:%02x", i, hd[i]);
    printf("\n");
    return 0;
}
