// sdk: 10.6
// The current resource file as files open and close.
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

static short ref[4];
static int sys;

static void idx(const char *w)
{
    printf("%s:", w);
    for (int i = 1; i <= CountResources('GOOD'); i++) {
        Handle h = GetIndResource('GOOD', i);
        printf(" %d", h ? **h : -1);
    }
    printf(" | one:");
    for (int i = 1; i <= Count1Resources('GOOD'); i++) {
        Handle h = Get1IndResource('GOOD', i);
        printf(" %d", h ? **h : -1);
    }
    Handle h = GetResource('GOOD', 128);
    printf(" | id128 %d", h ? **h : -1);
    h = GetResource('GOOD', 129);
    printf(" id129 %d", h ? **h : -1);
    h = GetNamedResource('GOOD', "\001a");
    printf(" named %d", h ? **h : -1);
    printf(" types %d one %d", CountTypes() - sys, Count1Types());
    printf(" unique %d\n", 0);
}

int main(void)
{
    char p[1024];
    snprintf(p, 1024, "%s/as", getenv("TMPDIR"));
    mkdir(p, 0755);
    long dir = dirid(p);
    FSSpec s[4];
    sys = CountTypes();
    for (int f = 0; f < 3; f++) {
        Str255 n = "\002fx";
        n[2] = 'a' + f;
        FSMakeFSSpec(-100, dir, n, &s[f]);
        FSpCreateResFile(&s[f], 'a', 'b', 0);
        ref[f] = FSpOpenResFile(&s[f], 3);
        for (int i = 0; i < 2; i++) {
            Handle h = NewHandle(1);
            **h = 10 * f + i;
            AddResource(h, 'GOOD', 128 + f * i, f == 1 ? "\001b" : "\001a");
        }
        Handle h = NewHandle(1);
        AddResource(h, f == 1 ? 'BBBB' : 'AAAA', f, 0);
    }
    idx("top");
    UseResFile(ref[1]);
    idx("middle");
    UseResFile(ref[0]);
    idx("bottom");
    short t;
    GetTopResourceFile(&t);
    printf("top is %d", t == ref[2] ? 2 : t == ref[1] ? 1 : t == ref[0] ? 0 : -1);
    for (int i = 0; i < 4; i++) {
        int e = GetNextResourceFile(t, &t);
        printf(" next %d is %d", e, t == ref[2] ? 2 : t == ref[1] ? 1 : t == ref[0] ? 0 : -1);
    }
    printf("\n");
    CloseResFile(ref[1]);
    idx("middle closed");
    printf("cur %d\n", CurResFile() == ref[0]);
    CloseResFile(ref[0]);
    printf("cur after closing current bottom: is 2 %d\n", CurResFile() == ref[2]);
    idx("only 2");

    return 0;
}
