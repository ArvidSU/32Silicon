// sdk: 10.6
// The low-memory accessors (LowMem.h). Expected results come from the MacOSX10.6.sdk
// LowMem.h declarations (types, Str31/Str15 string globals), Inside Macintosh: Memory
// (CurStackBase is the base of the stack; MemTop follows TopMem, which the 10.6
// MacMemory.h says "always returns NULL"), Inside Macintosh: Operating System Utilities
// ("You can access the global variable randSeed through the system global variable
// RndSeed"), Inside Macintosh: Text, ch. 4 ("The GetSysFont function returns the current
// value of the global variable SysFontFam", GetAppFont that of ApFontID, and GetDefFontSize
// "the current value of the global variable SysFontSize if that value is not 0"), the Carbon
// Specification's "Low Memory Accessors" ("think of them as information") and Mac OS X 10.7,
// where a global nobody has set reads as all ones and the application's name cannot be set.
// See docs/specs/carbon-core.md, "Low memory".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, ConstStringPtr s)
{
    if (!s) {
        printf("%s NULL\n", label);
        return;
    }
    printf("%s %.*s\n", label, s[0], (const char *)s + 1);
}

static int same_pascal(ConstStringPtr a, ConstStringPtr b)
{
    return a && b && a[0] == b[0] && !memcmp(a + 1, b + 1, a[0]);
}

static void trivial(void) {}

int main(void)
{
    StringPtr name = LMGetCurApName();
    ProcessSerialNumber psn = {0, kCurrentProcess};
    ProcessInfoRec info;
    Str255 process_name;
    memset(&info, 0, sizeof(info));
    info.processInfoLength = sizeof(info);
    info.processName = process_name;
    GetProcessInformation(&psn, &info);
    printf("cur ap name matches the process name %d, at most 31 %d, starts carbon_core_lowmem %d\n",
           same_pascal(name, process_name), name ? name[0] <= 31 : 0,
           name && name[0] >= 18 && !memcmp(name + 1, "carbon_core_lowmem", 18));
    LMSetCurApName("\013Renamed App");
    printf("the name stays after a set %d\n", same_pascal(LMGetCurApName(), process_name));
    printf("same buffer %d\n", LMGetCurApName() == name);

    printf("cur ap refnum is the startup resource file %d\n", LMGetCurApRefNum() == CurResFile());
    LMSetCurApRefNum(123);
    printf("cur ap refnum stored %d\n", LMGetCurApRefNum());

    show("system resource file", LMGetSysResName());
    show("finder", LMGetFinderName());
    LMSetSysResName("\007System2");
    LMSetFinderName("\013Path Finder");
    show("set system", LMGetSysResName());
    show("set finder", LMGetFinderName());

    printf("one one 0x%08x minus one %d\n", (unsigned)LMGetOneOne(), (int)LMGetMinusOne());
    LMSetOneOne(5);
    LMSetMinusOne(6);
    printf("stored %d %d\n", (int)LMGetOneOne(), (int)LMGetMinusOne());

    int local = 0;
    printf("stack base above locals %d\n", (unsigned long)LMGetCurStackBase() > (unsigned long)&local);
    printf("mem top matches TopMem %d, NULL %d\n", LMGetMemTop() == TopMem(), LMGetMemTop() == NULL);
    short sys_fam = LMGetSysFontFam(), app_fam = LMGetApFontID(), sys_size = LMGetSysFontSize();
    printf("system font family is GetSysFont's %d, application font is GetAppFont's %d\n", sys_fam == GetSysFont(),
           app_fam == GetAppFont());
    printf("GetDefFontSize is the system font size %d\n", GetDefFontSize() == (sys_size ? sys_size : 12));
    LMSetSysFontFam(3);
    LMSetApFontID(4);
    LMSetSysFontSize(10);
    printf("set: GetSysFont %d, GetAppFont %d, GetDefFontSize %d\n", GetSysFont(), GetAppFont(), GetDefFontSize());
    LMSetSysFontFam(sys_fam);
    LMSetApFontID(app_fam);
    LMSetSysFontSize(sys_size);

    printf("random seed at startup %d\n", (int)LMGetRndSeed());
    LMSetRndSeed(12345);
    printf("random seed stored %d\n", (int)LMGetRndSeed());

    Ptr scratch = LMGetToolScratch();
    printf("tool scratch %s\n", scratch ? "set" : "NULL");
    LMSetToolScratch("abcdefgh");
    printf("tool scratch holds %.8s, same buffer %d\n", LMGetToolScratch() ? LMGetToolScratch() : "????????",
           LMGetToolScratch() == scratch);

    UniversalProcPtr proc = (UniversalProcPtr)trivial;
    for (short k = 0; k < 8; ++k) LMSetLvl2DT(NULL, k);
    LMSetLvl2DT(proc, 3);
    printf("level 2 vectors %d %d %d, out of range %s\n", LMGetLvl2DT(3) == proc, LMGetLvl2DT(2) == NULL,
           LMGetLvl2DT(7) == NULL, LMGetLvl2DT(8) ? "set" : "NULL");

    printf("at startup:");
    printf(" %d", LMGetBufPtr() == NULL);
    printf(" %d", (int)LMGetBufTgDate());
    printf(" %d", LMGetBufTgFBkNum());
    printf(" %d", LMGetBufTgFFlg());
    printf(" %d", (int)LMGetBufTgFNum());
    printf(" %d", LMGetCPUFlag());
    printf(" %d", LMGetCurPageOption());
    printf(" %d", LMGetCurPitch());
    printf(" %d", (int)LMGetDefltStack());
    printf(" %d", LMGetDiskFormatingHFSDefaults() == NULL);
    printf(" %d", LMGetGZMoveHnd() == NULL);
    printf(" %d", LMGetGZRootHnd() == NULL);
    printf(" %d", LMGetHeapEnd() == NULL);
    printf(" %d", LMGetHighHeapMark() == NULL);
    printf(" %d", LMGetJStash() == NULL);
    printf(" %d", (int)LMGetMinStack());
    printf(" %d", LMGetPrintErr());
    printf(" %d", LMGetSEvtEnb());
    printf(" %d", LMGetScrDmpEnb());
    printf(" %d", LMGetSoundBase() == NULL);
    printf(" %d", LMGetSoundLevel());
    printf(" %d", LMGetSoundPtr() == NULL);
    printf(" %d", LMGetStackLowPoint() == NULL);
    printf(" %d", LMGetToExtFS() == NULL);
    printf("\n");
    printf("speaker volume %d\n", LMGetSdVolume());

    char cell[4];
    LMSetBufPtr(cell);
    LMSetBufTgDate(11);
    LMSetBufTgFBkNum(12);
    LMSetBufTgFFlg(13);
    LMSetBufTgFNum(14);
    LMSetCPUFlag(15);
    LMSetCurPageOption(16);
    LMSetCurPitch(17);
    LMSetCurStackBase(cell);
    LMSetDefltStack(18);
    LMSetDiskFormatingHFSDefaults(cell);
    LMSetGZMoveHnd((Handle)cell);
    LMSetGZRootHnd((Handle)cell);
    LMSetHeapEnd(cell);
    LMSetHighHeapMark(cell);
    LMSetJStash(proc);
    LMSetMemTop(cell);
    LMSetMinStack(19);
    LMSetPrintErr(20);
    LMSetSEvtEnb(21);
    LMSetScrDmpEnb(22);
    LMSetSdVolume(3);
    LMSetSoundBase(cell);
    LMSetSoundLevel(23);
    LMSetSoundPtr(cell);
    LMSetStackLowPoint(cell);
    LMSetToExtFS(proc);
    printf("stored:");
    printf(" %d", LMGetBufPtr() == cell);
    printf(" %d", (int)LMGetBufTgDate());
    printf(" %d", LMGetBufTgFBkNum());
    printf(" %d", LMGetBufTgFFlg());
    printf(" %d", (int)LMGetBufTgFNum());
    printf(" %d", LMGetCPUFlag());
    printf(" %d", LMGetCurPageOption());
    printf(" %d", LMGetCurPitch());
    printf(" %d", LMGetCurStackBase() == cell);
    printf(" %d", (int)LMGetDefltStack());
    printf(" %d", LMGetDiskFormatingHFSDefaults() == cell);
    printf(" %d", LMGetGZMoveHnd() == (Handle)cell);
    printf(" %d", LMGetGZRootHnd() == (Handle)cell);
    printf(" %d", LMGetHeapEnd() == cell);
    printf(" %d", LMGetHighHeapMark() == cell);
    printf(" %d", LMGetJStash() == proc);
    printf(" %d", LMGetMemTop() == cell);
    printf(" %d", (int)LMGetMinStack());
    printf(" %d", LMGetPrintErr());
    printf(" %d", LMGetSEvtEnb());
    printf(" %d", LMGetScrDmpEnb());
    printf(" %d", LMGetSdVolume());
    printf(" %d", LMGetSoundBase() == cell);
    printf(" %d", LMGetSoundLevel());
    printf(" %d", LMGetSoundPtr() == cell);
    printf(" %d", LMGetStackLowPoint() == cell);
    printf(" %d", LMGetToExtFS() == proc);
    printf("\n");
    printf("TopMem still NULL after LMSetMemTop %d, GZSaveHnd still NULL %d\n", TopMem() == NULL, GZSaveHnd() == NULL);
    return 0;
}
