// sdk: 10.6
// Components registered from a resource file, their public resources, their aliases and the calls every component answers

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { kType = 'S32r', kSub = 'subt', kMaker = 'S32 ' };

static int seen[20];

__attribute__((visibility("default"))) pascal ComponentResult TestComponentEntry(ComponentParameters *p, Handle storage)
{
    if (p->what < 0 && p->what > -20) seen[-p->what]++;
    switch (p->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
    case kComponentTargetSelect:
        return noErr;
    case kComponentRegisterSelect: return 0;
    case kComponentUnregisterSelect: return 7;
    case kComponentVersionSelect: return 0x00030001;
    case kComponentCanDoSelect: return (short)p->params[0] == 5;
    case kComponentGetPublicResourceSelect: return 11;
    case kComponentGetMPWorkFunctionSelect: return 12;
    case 5: return 55;
    }
    return badComponentSelector;
}

static unsigned char bytes[400];
static int length;

static void put16(int v)
{
    bytes[length++] = (unsigned char)(v >> 8);
    bytes[length++] = (unsigned char)v;
}

static void put32(unsigned v)
{
    put16((int)(v >> 16));
    put16((int)(v & 0xffff));
}

static void add(OSType type, short id, const void *data, int size)
{
    Handle h = NULL;
    PtrToHand(data, &h, size);
    AddResource(h, type, id, (ConstStr255Param) "");
    if (ResError()) printf("add %d\n", ResError());
}

static void add_thng(short id, OSType sub, unsigned flags, short map)
{
    length = 0;
    put32(kType), put32(sub), put32(kMaker), put32(flags), put32(0);
    put32(0), put16(0);
    put32('STR '), put16(200);
    put32('STR '), put16(201);
    put32(0), put16(0);
    put32(0x00020001), put32(componentHasMultiplePlatforms), put16(0);
    put32(1);
    put32(flags), put32('dlle'), put16(210), put16(platformIA32NativeEntryPoint);
    if (map) put32('thnr'), put16(map);
    add('thng', id, bytes, length);
}

static void describe(const char *what, Component c)
{
    ComponentDescription d = {0};
    Handle name = NewHandle(0), info = NewHandle(0);
    OSErr e = c ? GetComponentInfo(c, &d, name, info, NULL) : -1;
    printf("%s: %d", what, e);
    if (!e) {
        printf(" type %d sub %.4s flags %x", d.componentType == kType, (char *)&(UInt32){CFSwapInt32HostToBig(d.componentSubType)}, (unsigned)d.componentFlags);
        printf(" name %.*s info %.*s", GetHandleSize(name) ? **name : 0, *name + 1, GetHandleSize(info) ? **info : 0, *info + 1);
    }
    printf("\n");
}

int main(void)
{
    char path[600];
    FSRef folder, ref;
    HFSUniStr255 name = {8, {'c', 'o', 'm', 'p', '.', 'r', 's', 'c'}};
    snprintf(path, sizeof(path), "%s/component-%d", getenv("TMPDIR"), (int)getpid());
    mkdir(path, 0700);
    FSPathMakeRef((UInt8 *)path, &folder, NULL);
    printf("make %d", (int)FSCreateResourceFile(&folder, name.length, name.unicode, 0, NULL, 0, NULL, &ref, NULL));
    ResFileRefNum file = -1;
    printf(" open %d\n", (int)FSOpenResourceFile(&ref, 0, NULL, fsRdWrPerm, &file));
    UseResFile(file);
    add_thng(128, kSub, 0, 128);
    add_thng(129, 'sub2', 0, 0);
    add('STR ', 200, "\004Name", 5);
    add('STR ', 201, "\004Info", 5);
    add('dlle', 210, "TestComponentEntry", 19);
    length = 0;
    put32('pub1'), put16(1), put16(0), put32('data'), put16(300), put16(0);
    put32('pub2'), put16(2), put16(0), put32('data'), put16(301), put16(1);
    put32('STR#'), put16(3), put16(0), put32('STR#'), put16(302), put16(0);
    add('thnr', 128, bytes, length);
    add('data', 300, "public", 6);
    add('data', 301, "called", 6);
    add('STR#', 302, "\000\002\003One\003Two", 10);
    UpdateResFile(file);

    long before = CountComponents(&(ComponentDescription){kType, 0, 0, 0, 0});
    long registered = RegisterComponentResourceFile(file, 0);
    printf("register the file %ld, %ld more\n", registered, CountComponents(&(ComponentDescription){kType, 0, 0, 0, 0}) - before);
    ComponentDescription want = {kType, kSub, 0, 0, 0};
    Component c = FindNextComponent(NULL, &want);
    describe("found", c);
    if (!c) {
        Handle one = Get1Resource('thng', 128);
        c = RegisterComponentResource((ComponentResourceHandle)one, 0);
        describe("from the resource", c);
    }
    if (c) {
        ResFileRefNum again = -1;
        printf("open its file %d", OpenAComponentResFile(c, &again));
        printf(" some file %d", again > 0);
        ResFileRefNum other = OpenComponentResFile(c);
        printf(" %d close %d %d\n", other > 0, CloseComponentResFile(again), CloseComponentResFile(other));
        Handle h = (Handle)1;
        OSErr e = GetComponentPublicResource(c, 'pub1', 1, &h);
        printf("public resource %d %.*s\n", e, !e && h ? (int)GetHandleSize(h) : 0, !e && h ? *h : "");
        h = (Handle)1;
        e = GetComponentPublicResource(c, 'pub1', 9, &h);
        printf("no such id %d nothing %d\n", e, h == NULL);
        h = (Handle)1;
        e = GetComponentPublicResource(c, 'pub2', 2, &h);
        printf("asked for %d %d\n", e, seen[-kComponentGetPublicResourceSelect]);
        Str255 text = "\001?";
        e = GetComponentPublicIndString(c, text, 3, 2);
        printf("string 2 %d %.*s", e, text[0], text + 1);
        text[0] = 1, text[1] = '?';
        e = GetComponentPublicIndString(c, text, 3, 5);
        printf(" string 5 %d %.*s", e, text[0], text + 1);
        printf(" no list %d\n", GetComponentPublicIndString(c, text, 9, 1));
        printf("alias of itself %d nothing %d none %d\n", ResolveComponentAlias(c) == c, ResolveComponentAlias(c) == NULL, ResolveComponentAlias(NULL) == NULL);
        ComponentInstance ci = NULL;
        printf("open %d", OpenAComponent(c, &ci));
        printf(" instance %d\n", ci != NULL);
        printf("call %d", (int)CallComponentVersion(ci));
        printf(" can do %d %d\n", (int)CallComponentCanDo(ci, 5), (int)CallComponentCanDo(ci, 6));
        if (ci) CloseComponent(ci);
    }
    ComponentDescription nothing = {'zzzq', 0, 0, 0, 0};
    printf("none %d %d\n", OpenAComponentResFile(NULL, &file), OpenComponentResFile(NULL));
    (void)nothing;

    ComponentDescription mine = {'S32q', 'mine', kMaker, 0, 0};
    Component own = RegisterComponent(&mine, NewComponentRoutineUPP(TestComponentEntry), 0, NULL, NULL, NULL);
    memset(seen, 0, sizeof(seen));
    ComponentInstance ci = OpenComponent(own);
    printf("own open %d calls %d\n", ci != NULL, seen[1]);
    printf("version %x", (int)CallComponentVersion(ci));
    printf(" register %d", (int)CallComponentRegister(ci));
    printf(" unregister %d", (int)CallComponentUnregister(ci));
    printf(" target %d", (int)CallComponentTarget(ci, ci));
    printf(" open %d", (int)CallComponentOpen(ci, ci));
    printf(" close %d\n", (int)CallComponentClose(ci, ci));
    Handle h = NULL;
    printf("public %d", (int)CallComponentGetPublicResource(ci, 'pub1', 1, &h));
    ComponentMPWorkFunctionUPP work = NULL;
    void *refcon = NULL;
    printf(" work function %d\n", (int)CallComponentGetMPWorkFunction(ci, &work, &refcon));
    printf("messages");
    for (int i = 1; i < 11; i++) printf(" %d", seen[i]);
    printf("\n");
    printf("public of an own component %d", GetComponentPublicResource(own, 'pub1', 1, &h));
    ResFileRefNum refnum = 9;
    printf(" file %d", OpenAComponentResFile(own, &refnum));
    printf(" %d\n", OpenComponentResFile(own));
    printf("alias %d nothing %d\n", ResolveComponentAlias(own) == own, ResolveComponentAlias(own) == NULL);
    printf("close %d\n", CloseComponent(ci));
    printf("thread mode %d", (int)CSGetComponentsThreadMode());
    CSSetComponentsThreadMode(kCSAcceptThreadSafeComponentsOnlyMode);
    printf(" %d", (int)CSGetComponentsThreadMode());
    CSSetComponentsThreadMode(kCSAcceptAllComponentsMode);
    printf(" %d\n", (int)CSGetComponentsThreadMode());
    printf("no file %d\n", (int)RegisterComponentFileRef(&folder, 0));
    printf("register by reference %d\n", (int)RegisterComponentFileRef(&ref, 0));
    CloseResFile(file);
    FSDeleteObject(&ref);
    rmdir(path);
    return 0;
}
