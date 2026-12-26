// sdk: 10.6
// Multiprocessing Services queues and task notification, the Thread Manager's remaining
// calls, the Time Manager, the Collection Manager's handle and flattening calls, partial
// resource access, component resources and the current process. Expected values come from
// Multiprocessing.h ("When the task terminates, the termination parameters and the task's
// result are posted to the notification queue"; kDurationImmediate, kMPTimeoutErr,
// kMPDeletedErr, kMPIterationEndErr), Threads.h (the main thread only: kCurrentThreadID and
// kApplicationThreadID are running, other IDs are threadNotFoundErr), Inside Macintosh: Processes chapter 3
// ("The Time Manager": PrimeTime's positive milliseconds and negative microseconds, the
// task-active bit 15 of qType, RmvTime storing the unused time in tmCount), Collections.h,
// Inside Macintosh: More Macintosh Toolbox chapter 1 (ReadPartialResource,
// WritePartialResource, SetResourceSize, inputOutOfBounds) and Components.h. See
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static OSStatus task_entry(void *parameter) { return (OSStatus)(intptr_t)parameter * 2; }

static volatile int fired;

static void timer_proc(TMTaskPtr task) { fired = 1; }

static char flat[512];
static long flat_size;

static OSErr writer(SInt32 size, void *data, void *refcon)
{
    memcpy(flat + flat_size, data, (size_t)size);
    flat_size += size;
    return noErr;
}

static long read_at;

static OSErr reader(SInt32 size, void *data, void *refcon)
{
    memcpy(data, flat + read_at, (size_t)size);
    read_at += size;
    return noErr;
}

static MPSemaphoreID hold;
static OSStatus held_task(void *p) { return MPWaitOnSemaphore(hold, kDurationForever); }

static OSErr on_exception(Collection c, OSErr status) { return status; }

int main(void)
{
    MPQueueID q = 0;
    printf("queue %d", (int)MPCreateQueue(&q));
    void *a = NULL, *b = NULL, *c3 = NULL;
    printf(" empty %d", (int)MPWaitOnQueue(q, &a, &b, &c3, kDurationImmediate));
    printf(" notify %d", (int)MPNotifyQueue(q, (void *)1, (void *)2, (void *)3));
    printf(" wait %d %d %d %d", (int)MPWaitOnQueue(q, &a, &b, &c3, kDurationForever), (int)(intptr_t)a, (int)(intptr_t)b,
           (int)(intptr_t)c3);
    printf(" timeout %d reserve %d\n", (int)MPWaitOnQueue(q, &a, &b, &c3, 10 * kDurationMillisecond),
           (int)MPSetQueueReserve(q, 4));
    MPTaskID task = NULL;
    printf("task %d", (int)MPCreateTask(task_entry, (void *)21, 0, q, (void *)7, (void *)8, 0, &task));
    printf(" done %d %d %d %d\n", (int)MPWaitOnQueue(q, &a, &b, &c3, 2000 * kDurationMillisecond), (int)(intptr_t)a,
           (int)(intptr_t)b, (int)(intptr_t)c3);
    MPCreateSemaphore(1, 0, &hold);
    MPCreateTask(held_task, NULL, 0, q, NULL, NULL, 0, &task);
    MPTaskID next = NULL;
    OSStatus found = MPGetNextTaskID(NULL, &next);
    printf("next task %d %d weight %d preemptive %d\n", (int)found, next != NULL, (int)MPSetTaskWeight(task, 100),
           MPTaskIsPreemptive(task));
    MPSignalSemaphore(hold);
    printf("held task %d\n", (int)MPWaitOnQueue(q, &a, &b, &c3, 2000 * kDurationMillisecond));
    printf("delete %d after %d\n", (int)MPDeleteQueue(q), (int)MPNotifyQueue(q, NULL, NULL, NULL));

    SInt16 free_count = -1;
    printf("thread count %d %d\n", (int)GetFreeThreadCount(kCooperativeThread, &free_count), free_count);
    ThreadState state = 9;
    printf("thread state %d %d unknown %d yield %d %d\n", (int)GetThreadState(kCurrentThreadID, &state), state,
           (int)GetThreadState(1234, &state), (int)YieldToThread(kApplicationThreadID), (int)YieldToThread(1234));
    printf("critical %d %d set %d stop %d\n", (int)ThreadBeginCritical(), (int)ThreadEndCritical(),
           (int)SetThreadState(kCurrentThreadID, kRunningThreadState, kNoThreadID),
           (int)SetThreadState(kApplicationThreadID, kStoppedThreadState, kNoThreadID));

    TMTask tm;
    memset(&tm, 0, sizeof(tm));
    tm.tmAddr = NewTimerUPP(timer_proc);
    InsTime((QElemPtr)&tm);
    PrimeTime((QElemPtr)&tm, 20);
    printf("timer active %d\n", (tm.qType & 0x8000) != 0);
    for (int k = 0; k < 200 && !fired; ++k) usleep(5000);
    printf("timer fired %d active %d\n", fired, (tm.qType & 0x8000) != 0);
    fired = 0;
    PrimeTime((QElemPtr)&tm, 5000);
    RmvTime((QElemPtr)&tm);
    printf("removed early fired %d remaining %d\n", fired, tm.tmCount > 4000 && tm.tmCount <= 5000);
    printf("install task %d prime %d remove %d again %d\n", (int)InstallTimeTask((QElemPtr)&tm),
           (int)PrimeTimeTask((QElemPtr)&tm, -1000), (int)RemoveTimeTask((QElemPtr)&tm), (int)RemoveTimeTask((QElemPtr)&tm));

    Collection coll = NewCollection();
    Handle h = NewHandle(5);
    memcpy(*h, "hello", 5);
    printf("add hdl %d", (int)AddCollectionItemHdl(coll, 'abcd', 1, h));
    Handle out = NewHandle(0);
    printf(" get hdl %d %d %.5s", (int)GetCollectionItemHdl(coll, 'abcd', 1, out), (int)GetHandleSize(out), *out);
    memcpy(*h, "HELLO", 5);
    printf(" replace %d", (int)ReplaceIndexedCollectionItemHdl(coll, 1, h));
    printf(" indexed %d %.5s\n", (int)GetIndexedCollectionItemHdl(coll, 1, out), *out);
    AddCollectionItem(coll, 0x6e756d20, 2, 4, &(SInt32){42});
    Handle flat_h = NewHandle(0);
    printf("flatten hdl %d size %d", (int)FlattenCollectionToHdl(coll, flat_h), GetHandleSize(flat_h) > 9);
    Collection copy = NewCollection();
    printf(" unflatten %d items %d\n", (int)UnflattenCollectionFromHdl(copy, flat_h), (int)CountCollectionItems(copy));
    printf("flatten proc %d same %d", (int)FlattenCollection(coll, writer, NULL), flat_size == GetHandleSize(flat_h));
    Collection copy2 = NewCollection();
    printf(" unflatten proc %d items %d\n", (int)UnflattenCollection(copy2, reader, NULL), (int)CountCollectionItems(copy2));
    SetCollectionExceptionProc(coll, on_exception);
    printf("exception proc same %d\n", GetCollectionExceptionProc(coll) == (CollectionExceptionUPP)on_exception);
    printf("missing collection resource %d\n", GetNewCollection(128) == NULL);

    char path[1024];
    snprintf(path, sizeof(path), "%s/partial.rsrc", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    unlink(path);
    FSRef parent, file;
    char dir[1024];
    strcpy(dir, path);
    *strrchr(dir, '/') = 0;
    FSPathMakeRef((const UInt8 *)dir, &parent, NULL);
    HFSUniStr255 name = {12, {'p', 'a', 'r', 't', 'i', 'a', 'l', '.', 'r', 's', 'r', 'c'}};
    FSCreateResourceFile(&parent, name.length, name.unicode, kFSCatInfoNone, NULL, 0, NULL, &file, NULL);
    ResFileRefNum ref = 0;
    FSOpenResourceFile(&file, 0, NULL, fsRdWrPerm, &ref);
    Handle res = NewHandle(10);
    memcpy(*res, "0123456789", 10);
    AddResource(res, 'TEST', 128, (ConstStr255Param) "\0");
    char buf[8] = {0};
    ReadPartialResource(res, 3, buf, 4);
    printf("read partial %d %.4s", (int)ResError(), buf);
    ReadPartialResource(res, 8, buf, 4);
    printf(" past end %d", (int)ResError());
    WritePartialResource(res, 2, "ab", 2);
    printf(" write %d %.10s", (int)ResError(), *res);
    SetResourceSize(res, 4);
    printf(" size %d %d\n", (int)ResError(), (int)GetHandleSize(res));
    CloseResFile(ref);
    unlink(path);

    ComponentDescription cd = {kOSAComponentType, kAppleScriptSubtype, 'appl', 0, 0};
    Component comp = FindNextComponent(NULL, &cd);
    Handle cres = NULL;
    Str255 cstr;
    printf("component resource %d string %d\n", (int)GetComponentResource(comp, 'STR#', 128, &cres),
           (int)GetComponentIndString(comp, cstr, 128, 1));

    ProcessSerialNumber me = {0, kCurrentProcess}, other = {0, 9999};
    CFDictionaryRef info = ProcessInformationCopyDictionary(&me, kProcessDictionaryIncludeAllInformationMask);
    CFNumberRef pid = info ? CFDictionaryGetValue(info, CFSTR("pid")) : NULL;
    long pidv = 0;
    if (pid) CFNumberGetValue(pid, kCFNumberLongType, &pidv);
    printf("process visible %d %d wake %d %d info pid %d other %d\n", IsProcessVisible(&me), IsProcessVisible(&other),
           (int)WakeUpProcess(&me), (int)WakeUpProcess(&other), pidv == getpid(),
           ProcessInformationCopyDictionary(&other, 0) == NULL);
    printf("kill other %d\n", (int)KillProcess(&other));
    return 0;
}
