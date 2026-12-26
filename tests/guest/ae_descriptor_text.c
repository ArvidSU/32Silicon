// sdk: 10.6
// Apple event descriptors printed as text.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void show(const char *l, const AEDesc *d)
{
    Handle h = 0;
    int e = AEPrintDescToHandle(d, &h);
    printf("%s %d ", l, e);
    if (h)
        printf("%.*s", (int)GetHandleSize(h), *h);
    printf("\n");
}

int main(void)
{
    setbuf(stdout, 0);
    AEAddressDesc a;
    AECreateDesc('sign', &(int){'abcd'}, 4, &a);
    AppleEvent e;
    AECreateAppleEvent('aevt', 'odoc', &a, 7, 9, &e);
    AEPutParamPtr(&e, '----', 'TEXT', "p", 1);
    static const DescType at[] = {'cons', 'abcd', 'csig', 'tran', 'retr', 'frob', 'xxxx'};
    for (int i = 0; i < 7; i++) {
        int r = AEPutAttributePtr(&e, at[i], 'long', &(int){0x10000}, 4);
        printf("%.4s %d ", (char *)&at[i], r);
        show("event", &e);
    }
    AEDesc x;
    FSRef f;
    FSPathMakeRef((UInt8 *)"/usr", &f, 0);
    AECreateDesc('fsrf', &f, 80, &x);
    show("fsref", &x);
    FSSpec s;
    FSGetCatalogInfo(&f, 0, 0, 0, &s, 0);
    AECreateDesc('fss ', &s, 70, &x);
    show("fsspec", &x);
    AliasHandle al;
    FSNewAlias(0, &f, &al);
    AECreateDesc('alis', *al, GetHandleSize((Handle)al), &x);
    Handle h = 0;
    AEPrintDescToHandle(&x, &h);
    printf("alias %.12s\n", h ? *h : "none");
    FSPathMakeRef((UInt8 *)"/bin/ls", &f, 0);
    AECreateDesc('fsrf', &f, 80, &x);
    show("fsref file", &x);
    AECreateDesc('fsrf', "abc", 3, &x);
    show("bad fsref", &x);
    AEDesc l, o;
    AECreateList(0, 0, 0, &o);
    AEPutPtr(&o, 0, 'keyw', &(int){'none'}, 4);
    AEPutPtr(&o, 0, 'keyw', &(int){'----'}, 4);
    AECreateAppleEvent('aevt', 'odoc', &a, 7, 9, &e);
    AEPutAttributeDesc(&e, 'optk', &o);
    show("no params", &e);
    AEPutParamPtr(&e, '----', 'TEXT', "p", 1);
    show("optional", &e);
    AECreateList(0, 0, 0, &l);
    AEPutDesc(&l, 0, &e);
    show("list of event", &l);
    Size n = AESizeOfFlattenedDesc(&e);
    printf("flat %d\n", (int)n);
    return 0;
}
