// sdk: 10.6
// The rest of the Memory Manager (MacMemory.h) and the handle-state and MemError rules
// the existing calls must follow. Expected results come from the MacOSX10.6.sdk
// MacMemory.h header comments (Mac OS X behaviour: sizing calls return a large value and
// set grow to 0, TopMem and TempTopMem return NULL, GZSaveHnd returns NULL, the virtual
// memory calls return noErr, HGetState reports the locked 0x80, purgeable 0x40 and
// resource 0x20 bits as HLock and friends change them, MemError resets to noErr after it
// is read while LMGetMemErr does not, TempNewHandle reports its result in resultCode),
// the Carbon Memory Manager Reference (IsHeapValid "always returns true"), and Inside
// Macintosh: Memory (GetHandleSize returns 0 with nilHandleErr for a NIL master pointer;
// StackSpace is the unused space on the current stack). See docs/specs/carbon-core.md,
// Phase 1 and Corrections.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) static long nested_stack_space(int depth)
{
    volatile char buffer[8192];
    for (int k = 0; k < (int)sizeof(buffer); k += 1024) buffer[k] = (char)depth;
    long space = StackSpace();
    return space + buffer[depth * 1024] - depth;
}

static long grow_calls;

static long grow_zone(Size needed)
{
    (void)needed;
    ++grow_calls;
    return 0;
}

static int purge_calls;

static void purge_proc(Handle h)
{
    (void)h;
    ++purge_calls;
}

static int user_calls;
static void *user_param;

static void user_proc(void *parameter)
{
    ++user_calls;
    user_param = parameter;
}

int main(void)
{
    const long large = FreeMem();
    Size grow = 123;
    Size max = MaxMem(&grow);
    printf("sizes: large %d, maxmem same %d grow %d, maxblock same %d, compact same %d\n", large >= 0x01000000,
           max == large, (int)grow, MaxBlock() == large, CompactMem(1000) == large);
    long total = 0, contig = 0;
    PurgeSpace(&total, &contig);
    printf("purge space same %d %d, total same %d, contiguous same %d\n", total == large, contig == large,
           PurgeSpaceTotal() == large, PurgeSpaceContiguous() == large);
    grow = 123;
    Size temp_max = TempMaxMem(&grow);
    printf("temp: free same %d, max same %d grow %d, top %p, top mem %p\n", TempFreeMem() == large, temp_max == large,
           (int)grow, TempTopMem(), TopMem());

    PurgeMem(1000);
    printf("purge mem %d\n", MemError());
    ReserveMem(1000);
    printf("reserve mem %d\n", MemError());
    MoreMasters();
    printf("more masters %d\n", MemError());
    MoreMasterPointers(64);
    printf("more master pointers %d\n", MemError());
    printf("check all heaps %d\n", CheckAllHeaps());

    long outer = StackSpace();
    long inner = nested_stack_space(1);
    printf("stack space positive %d, deeper call has at least 8 KB less %d\n", outer > 0, outer - inner >= 8192);

    printf("grow zone initially %s\n", GetGrowZone() ? "set" : "NULL");
    GrowZoneUPP gz = (NewGrowZoneUPP)(grow_zone);
    SetGrowZone(gz);
    printf("grow zone kept %d, save handle %p\n", GetGrowZone() == gz, GZSaveHnd());
    long grown = (InvokeGrowZoneUPP)(10, gz);
    printf("invoke grow zone %ld calls %ld\n", grown, grow_calls);
    SetGrowZone(NULL);
    (DisposeGrowZoneUPP)(gz);
    printf("grow zone cleared %d\n", GetGrowZone() == NULL);
    PurgeUPP purge = (NewPurgeUPP)(purge_proc);
    UserFnUPP user = (NewUserFnUPP)(user_proc);
    printf("upps are the procs %d %d\n", purge == purge_proc, user == user_proc);
    (InvokePurgeUPP)(NULL, purge);
    (InvokeUserFnUPP)((void *)0x55, user);
    printf("invoked purge %d user %d %p\n", purge_calls, user_calls, user_param);
    (DisposePurgeUPP)(purge);
    (DisposeUserFnUPP)(user);

    char block[64];
    printf("vm calls %d %d %d %d %d %d\n", HoldMemory(block, sizeof(block)), UnholdMemory(block, sizeof(block)),
           MakeMemoryResident(block, sizeof(block)), MakeMemoryNonResident(block, sizeof(block)),
           FlushMemory(block, sizeof(block)), ReleaseMemoryData(block, sizeof(block)));

    Handle h = NewHandle(16);
    printf("new handle state %d\n", (int)HGetState(h));
    HLock(h);
    printf("locked state 0x%02x err %d\n", (UInt8)HGetState(h), LMGetMemErr());
    HPurge(h);
    printf("locked purgeable 0x%02x\n", (UInt8)HGetState(h));
    HUnlock(h);
    printf("purgeable 0x%02x\n", (UInt8)HGetState(h));
    HNoPurge(h);
    printf("plain 0x%02x\n", (UInt8)HGetState(h));
    HSetState(h, (SInt8)0x80);
    printf("set state locked 0x%02x\n", (UInt8)HGetState(h));
    HSetState(h, 0);
    HLockHi(h);
    OSErr lock_high = MemError();
    printf("lock high 0x%02x err %d\n", (UInt8)HGetState(h), lock_high);
    HUnlock(h);
    MoveHHi(h);
    OSErr move_high = MemError();
    printf("move high err %d state 0x%02x\n", move_high, (UInt8)HGetState(h));

    OSErr result = 1;
    TempHLock(h, &result);
    printf("temp lock %d state 0x%02x\n", result, (UInt8)HGetState(h));
    result = 1;
    TempHUnlock(h, &result);
    printf("temp unlock %d state 0x%02x\n", result, (UInt8)HGetState(h));
    result = 1;
    TempDisposeHandle(h, &result);
    printf("temp dispose %d\n", result);

    result = 1;
    Handle t = TempNewHandle(0, &result);
    printf("temp new handle 0: %d %s size %d\n", result, t ? "handle" : "NULL", t ? (int)GetHandleSize(t) : -1);
    if (t) DisposeHandle(t);
    result = 1;
    t = TempNewHandle(-1, &result);
    printf("temp new handle -1: %s result nonzero %d\n", t ? "handle" : "NULL", result != noErr);

    GetHandleSize(NULL);
    OSErr first = MemError();
    OSErr second = MemError();
    printf("memerror after bad call %d, then %d\n", first, second);
    GetHandleSize(NULL);
    SInt16 peek1 = LMGetMemErr();
    SInt16 peek2 = LMGetMemErr();
    printf("lmgetmemerr keeps it %d %d, memerror %d\n", peek1, peek2, MemError());
    LMSetMemErr(memFullErr);
    printf("lmsetmemerr -> memerror %d\n", MemError());

    Handle e = NewHandle(8);
    EmptyHandle(e);
    long empty_size = GetHandleSize(e);
    printf("empty handle size %ld err %d\n", empty_size, MemError());
    DisposeHandle(e);
    printf("dispose err %d\n", MemError());
    GetHandleSize(NULL);
    DisposeHandle(NULL);
    printf("dispose NULL err %d\n", MemError());
    SInt8 null_state = HGetState(NULL);
    printf("hgetstate NULL %d err %d\n", (int)null_state, MemError());
    HLock(NULL);
    printf("hlock NULL err %d\n", MemError());

    THz appl = LMGetApplZone(), sys = LMGetSysZone();
    printf("zones set %d %d\n", appl != NULL, sys != NULL);
    LMSetApplZone((THz)block);
    printf("appl zone stored %d\n", LMGetApplZone() == (THz)block);
    LMSetApplZone(appl);
    LMSetSysZone((THz)block);
    printf("sys zone stored %d\n", LMGetSysZone() == (THz)block);
    LMSetSysZone(sys);
    return 0;
}
