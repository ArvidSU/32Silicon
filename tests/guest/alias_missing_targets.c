// sdk: 10.6
// Aliases to files that are gone.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

int main(void)
{
    setbuf(stdout, 0);
    char p[1024];
    snprintf(p, 1024, "%s/al2", getenv("TMPDIR"));
    mkdir(p, 0755);
    FSRef d, t, l, r;
    FSPathMakeRef((UInt8 *)p, &d, NULL);
    UniChar u[8] = {'t', 'g'};
    FSCreateFileUnicode(&d, 2, u, 0, NULL, &t, NULL);
    FSRef gone = t;
    AliasHandle a = 0, k = 0;
    int e;
    FSNewAlias(&d, &t, &k);
    FSSpec sp;
    FSGetCatalogInfo(&t, 0, NULL, NULL, &sp, NULL);
    FSDeleteObject(&t);
    a = (void *)7;
    e = FSNewAlias(NULL, &gone, &a);
    printf("gone alias %d null %d same %d\n", e, a == NULL, a == (void *)7);
    a = (void *)7;
    e = FSNewAlias(&d, &gone, &a);
    printf("gone alias based %d null %d\n", e, a == NULL);
    a = (void *)7;
    e = FSNewAliasMinimal(&gone, &a);
    printf("gone minimal %d null %d\n", e, a == NULL);
    a = (void *)7;
    e = NewAlias(NULL, &sp, &a);
    printf("gone spec %d null %d\n", e, a == NULL);
    a = (void *)7;
    e = NewAliasMinimal(&sp, &a);
    printf("gone spec minimal %d null %d\n", e, a == NULL);
    a = (void *)7;
    e = FSNewAlias(&gone, &d, &a);
    printf("base gone %d null %d\n", e, a == NULL);
    HFSUniStr255 f;
    FSGetResourceForkName(&f);
    FSCatalogInfo ci;
    memset(&ci, 0, sizeof ci);
    ((FileInfo *)ci.finderInfo)->finderFlags = kIsAlias;
    UniChar n[4] = {'l', 'k'};
    FSCreateResourceFile(&d, 2, n, kFSCatInfoFinderInfo, &ci, f.length, f.unicode, &l, NULL);
    int rf = FSOpenResFile(&l, fsRdWrPerm);
    AddResource((Handle)k, 'alis', 0, "\001a");
    CloseResFile(rf);
    Boolean x = 9, y = 9;
    r = l;
    e = FSResolveAliasFile(&r, true, &x, &y);
    printf("target gone %d folder %d aliased %d same %d\n", e, x, y, FSCompareFSRefs(&r, &l));
    x = y = 9;
    r = gone;
    e = FSResolveAliasFile(&r, true, &x, &y);
    printf("gone %d folder %d aliased %d\n", e, x, y);
    FSSpec ls;
    FSGetCatalogInfo(&l, 0, NULL, NULL, &ls, NULL);
    x = y = 9;
    e = ResolveAliasFile(&ls, true, &x, &y);
    printf("spec target gone %d folder %d aliased %d %.*s\n", e, x, y, ls.name[0], ls.name + 1);
    x = y = 9;
    e = ResolveAliasFile(&sp, true, &x, &y);
    printf("spec gone %d folder %d aliased %d\n", e, x, y);
    x = y = 9;
    r = l;
    e = FSResolveAliasFileWithMountFlags(&r, true, &x, &y, kResolveAliasFileNoUI);
    printf("flags %d folder %d aliased %d\n", e, x, y);
    x = 9;
    Boolean z = 9;
    e = FSIsAliasFile(&l, &x, &z);
    printf("is alias %d %d %d\n", e, x, z);
    x = z = 9;
    e = FSIsAliasFile(&gone, &x, &z);
    printf("is alias gone %d %d %d\n", e, x, z);
    x = z = 9;
    e = FSIsAliasFile(&d, &x, &z);
    printf("is alias dir %d %d %d\n", e, x, z);
    /* self loop */
    rf = FSOpenResFile(&d, fsRdPerm);
    printf("dir res %d %d\n", rf, ResError());
    rf = FSOpenResFile(&d, fsRdWrPerm);
    printf("dir res rw %d %d\n", rf, ResError());
    FSSpec ds;
    FSGetCatalogInfo(&d, 0, NULL, NULL, &ds, NULL);
    rf = FSpOpenResFile(&ds, fsRdPerm);
    printf("dir spec %d %d\n", rf, ResError());
    SInt16 q = 5;
    e = FSOpenResourceFile(&d, f.length, f.unicode, fsRdPerm, &q);
    printf("dir resfile %d %d\n", e, ResError());
    e = FSOpenResourceFile(&d, 0, NULL, fsRdPerm, &q);
    printf("dir data resfile %d %d\n", e, ResError());
    FSDeleteObject(&l);
    return 0;
}
