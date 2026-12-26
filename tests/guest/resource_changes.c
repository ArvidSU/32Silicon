// sdk: 10.6
// Resources added, changed, removed and written back.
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

#define E(x)                                                                                                           \
    do {                                                                                                               \
        SetResLoad(true);                                                                                              \
        Handle z = GetResource('GOOD', 128);                                                                           \
        (void)z;                                                                                                       \
        UseResFile(ref);                                                                                               \
        x;                                                                                                             \
        printf(" -> %d\n", ResError());                                                                                \
    } while (0)

static void bad(void)
{
    ReleaseResource((Handle)0);
}

int main(void)
{
    char p[1024];
    snprintf(p, 1024, "%s/as", getenv("TMPDIR"));
    mkdir(p, 0755);
    long dir = dirid(p);
    FSSpec s, t;
    FSMakeFSSpec(-100, dir, "\005f.rsr", &s);
    short ref;
    printf("cur res file before %d, err %d\n", CurResFile() > 0, ResError());
    FSpCreateResFile(&s, 'a', 'b', 0);
    printf("create %d", ResError());
    FSpCreateResFile(&s, 'a', 'b', 0);
    printf(" again %d", ResError());
    ref = FSpOpenResFile(&s, 3);
    printf(" open %d %d", ref > 0, ResError());
    printf(" current %d", CurResFile() == ref);
    printf(" again same %d %d", FSpOpenResFile(&s, 3) == ref, ResError());
    short r2 = FSpOpenResFile(&s, 1);
    printf(" read-only same %d %d\n", r2 == ref, ResError());
    if (r2 != ref)
        CloseResFile(r2);
    UseResFile(ref);
    Handle h = NewHandle(10);
    memset(*h, 7, 10);
    AddResource(h, 'GOOD', 128, "\004name");
    printf("add %d attrs %x state %x", ResError(), GetResAttrs(h), HGetState(h));
    WriteResource(h);
    printf(" write %d attrs %x", ResError(), GetResAttrs(h));
    UpdateResFile(ref);
    printf(" update %d\n", ResError());
    Handle g = NewHandle(4);
    AddResource(g, 'GOOD', 129, 0);
    g = NewHandle(4);
    AddResource(g, 'OTHR', -5, "\003abc");
    E(printf("missing type %d", GetResource('none', 1) != 0));
    E(printf("missing id %d", GetResource('GOOD', 1) != 0));
    E(printf("1 missing type %d", Get1Resource('none', 1) != 0));
    E(printf("1 missing id %d", Get1Resource('GOOD', 1) != 0));
    E(printf("named missing %d", GetNamedResource('GOOD', "\001x") != 0));
    E(printf("named missing type %d", GetNamedResource('none', "\001x") != 0));
    E(printf("named case %d", GetNamedResource('GOOD', "\004NAME") != 0));
    E(printf("1 named %d", Get1NamedResource('GOOD', "\004name") != 0));
    E(printf("1 named missing %d", Get1NamedResource('GOOD', "\001q") != 0));
    E(printf("ind 0 %d", GetIndResource('GOOD', 0) != 0));
    E(printf("ind 1 %d", GetIndResource('GOOD', 1) != 0));
    E(printf("ind 3 %d", GetIndResource('GOOD', 3) != 0));
    E(printf("1 ind 3 %d", Get1IndResource('GOOD', 3) != 0));
    E(printf("ind none %d", GetIndResource('none', 1) != 0));
    E(printf("ind -1 %d", Get1IndResource('GOOD', -1) != 0));
    E(printf("count %d", CountResources('GOOD')));
    E(printf("count none %d", CountResources('none')));
    E(printf("count1 %d types %d", Count1Resources('GOOD'), Count1Types()));
    ResType ty = 1;
    E((Get1IndType(&ty, 1), printf("type 1 %.4s", (char *)&ty)));
    E((Get1IndType(&ty, 3), printf("type 3 %x", (int)ty)));
    ty = 1;
    E((Get1IndType(&ty, 0), printf("type 0 %x", (int)ty)));
    h = Get1Resource('GOOD', 128);
    Handle plain = NewHandle(3);
    short id = 99;
    ResType rt = 77;
    Str255 nm = "\001z";
    SetResLoad(true);
    E(ReleaseResource(0); printf("release nil"));
    E(ReleaseResource(plain); printf("release plain"));
    E(DetachResource(0); printf("detach nil"));
    E(DetachResource(plain); printf("detach plain"));
    E(LoadResource(0); printf("load nil"));
    E(LoadResource(plain); printf("load plain"));
    E(GetResInfo(plain, &id, &rt, nm); printf("info plain %d %d %d", id, (int)rt, nm[0]));
    E(GetResInfo(0, &id, &rt, nm); printf("info nil %d", id));
    E(printf("attrs plain %d", GetResAttrs(plain)));
    E(printf("attrs nil %d", GetResAttrs(0)));
    E(SetResAttrs(plain, 1); printf("set attrs plain"));
    E(SetResInfo(plain, 1, 0); printf("set info plain"));
    E(ChangedResource(plain); printf("changed plain"));
    E(ChangedResource(0); printf("changed nil"));
    E(WriteResource(plain); printf("write plain"));
    E(WriteResource(0); printf("write nil"));
    E(RemoveResource(plain); printf("remove plain"));
    E(RemoveResource(0); printf("remove nil"));
    E(printf("home plain %d", HomeResFile(plain)));
    E(printf("home nil %d", HomeResFile(0)));
    E(printf("home real %d", HomeResFile(h) == ref));
    E(printf("size plain %ld max %ld", GetResourceSizeOnDisk(plain), GetMaxResourceSize(plain)));
    E(printf("size nil %ld", GetResourceSizeOnDisk(0)));
    E(printf("size real %ld max %ld", GetResourceSizeOnDisk(h), GetMaxResourceSize(h)));
    E(AddResource(h, 'GOOD', 500, 0); printf("add a resource again"));
    E(AddResource(0, 'GOOD', 500, 0); printf("add nil"));
    E(UseResFile(31000); printf("use bad"));
    E(UpdateResFile(31000); printf("update bad"));
    E(printf("file attrs bad %d", GetResFileAttrs(31000)));
    E(SetResFileAttrs(31000, 0); printf("set file attrs bad"));
    E(CloseResFile(31000); printf("close bad"));
    E(printf("unique %d", UniqueID('GOOD') > 127));
    E(printf("unique1 %d", Unique1ID('none') > 127));
    char buf[20];
    E(ReadPartialResource(h, 2, buf, 4); printf("partial"));
    E(ReadPartialResource(h, 8, buf, 4); printf("partial past"));
    E(ReadPartialResource(plain, 0, buf, 1); printf("partial plain"));
    E(WritePartialResource(h, 8, buf, 4); printf("write partial past"));
    E(SetResourceSize(h, 20); printf("set size %ld disk %ld", GetHandleSize(h), GetResourceSizeOnDisk(h)));
    SetResLoad(false);
    Handle nl = Get1Resource('GOOD', 129);
    printf("noload %d empty %d err %d", nl != 0, nl && !*nl, ResError());
    nl = Get1Resource('OTHR', -5);
    printf(" added one %d empty %d\n", nl != 0, nl && !*nl);
    SetResLoad(true);
    UpdateResFile(ref);
    ReleaseResource(h);
    printf("released %d", ResError());
    SetResLoad(false);
    h = Get1Resource('GOOD', 128);
    printf(" reload empty %d %d size %ld handle size %ld memerr %d", h && !*h, ResError(), GetResourceSizeOnDisk(h),
           GetHandleSize(h), MemError());
    SetResLoad(true);
    LoadResource(h);
    printf(" loaded %d %d state %x\n", *h != 0, ResError(), HGetState(h));
    ChangedResource(h);
    printf("changed attrs %x", GetResAttrs(h));
    ReleaseResource(h);
    printf(" release changed %d", ResError());
    DetachResource(h);
    printf(" detach changed %d", ResError());
    WriteResource(h);
    DetachResource(h);
    printf(" detach %d state %x still there %d home %d %d\n", ResError(), HGetState(h), Get1Resource('GOOD', 128) != h,
           HomeResFile(h), ResError());
    h = Get1Resource('GOOD', 128);
    SetResAttrs(h, resProtected);
    printf("protect %d %x", ResError(), GetResAttrs(h));
    SetResInfo(h, 300, "\001n");
    printf(" set info %d", ResError());
    ChangedResource(h);
    printf(" changed %d", ResError());
    RemoveResource(h);
    printf(" remove %d", ResError());
    SetResAttrs(h, 0);
    RemoveResource(h);
    printf(" remove %d there %d state %x\n", ResError(), Get1Resource('GOOD', 128) != 0, HGetState(h));
    h = Get1Resource('GOOD', 129);
    *(char *)*h = 5;
    SetHandleSize(h, 100);
    printf("grown disk %ld max %ld", GetResourceSizeOnDisk(h), GetMaxResourceSize(h));
    ReleaseResource(h);
    h = Get1Resource('GOOD', 129);
    printf(" after release %ld byte %d\n", GetHandleSize(h), **h);
    Handle d1 = NewHandle(1), d2 = NewHandle(2);
    AddResource(d1, 'DUPL', 1, 0);
    printf("dup %d", ResError());
    AddResource(d2, 'DUPL', 1, 0);
    printf(" %d count %d get first %d second %d\n", ResError(), Count1Resources('DUPL'), Get1Resource('DUPL', 1) == d1,
           Get1Resource('DUPL', 1) == d2);
    SetResLoad(true);
    CloseResFile(ref);
    printf("close %d cur valid %d\n", ResError(), CurResFile() > 0);
    FSMakeFSSpec(-100, dir, "\004none", &t);
    r2 = FSpOpenResFile(&t, 1);
    printf("open missing %d %d", r2, ResError());
    FSpCreate(&t, 'a', 'b', 0);
    r2 = FSpOpenResFile(&t, 1);
    printf(" no fork %d %d", r2, ResError());
    r2 = FSpOpenResFile(&t, 3);
    printf(" rw %d %d", r2, ResError());
    FSpOpenRF(&t, 3, &r2);
    long n = 4;
    FSWrite(r2, &n, "abcd");
    FSClose(r2);
    r2 = FSpOpenResFile(&t, 1);
    printf(" junk %d %d\n", r2, ResError());
    ref = FSpOpenResFile(&s, 1);
    printf("read only: open %d %d", ref > 0, ResError());
    h = Get1IndResource('OTHR', 1);
    printf(" got %d", h != 0);
    ChangedResource(h);
    printf(" changed %d", ResError());
    WriteResource(h);
    printf(" write %d", ResError());
    AddResource(NewHandle(4), 'GOOD', 900, 0);
    printf(" add %d", ResError());
    RemoveResource(h);
    printf(" remove %d", ResError());
    UpdateResFile(ref);
    printf(" update %d attrs %x\n", ResError(), GetResFileAttrs(ref));
    CloseResFile(ref);
    return 0;
}
