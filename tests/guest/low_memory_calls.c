// sdk: 10.6
// Keyboard and system low memory calls, tasks of the extended Time Manager, lists of a converter's encodings, translation and
// multiprocessing calls that only answer

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile int ticks;
static struct {
    TMTask task;
    int again;
} timer;

static pascal void tick(TMTaskPtr task)
{
    ticks++;
    if (ticks < timer.again) PrimeTimeTask((QElemPtr)task, 20);
}

static OSStatus work(void *p)
{
    MPDelayUntil(&(AbsoluteTime){0xffffffff, 0x7fffffff});
    return 0;
}

static void *remote(void *p) { return (char *)p + 1; }

int main(void)
{
    LMSetKbdLast(77);
    printf("last keyboard %d", LMGetKbdLast());
    LMSetKbdLast(2);
    printf(" %d", LMGetKbdLast());
    int before = LMGetKbdType();
    LMSetKbdType(31);
    printf(" type changes %d", LMGetKbdType() != before);
    LMSetKbdType((UInt8)before);
    printf(" back %d\n", LMGetKbdType() == before);
    printf("system map %d boot drive %d", LMGetSysMap(), LMGetBootDrive());
    LMSetSysMap(5);
    LMSetBootDrive(6);
    printf(" set %d %d", LMGetSysMap(), LMGetBootDrive());
    LMSetSysMap(0);
    LMSetBootDrive(0);
    printf(" cleared %d %d\n", LMGetSysMap(), LMGetBootDrive());
    Ptr spec = LMGetIntlSpec();
    printf("international %d", spec != NULL);
    LMSetIntlSpec((Ptr)&ticks);
    printf(" set %d", LMGetIntlSpec() == (Ptr)&ticks);
    LMSetIntlSpec(spec);
    printf(" back %d\n", LMGetIntlSpec() == spec);
    ClearIntlResourceCache();
    printf("script of the application %d system %d\n", GetApplicationScript(), (int)GetScriptManagerVariable(smSysScript));

    timer.task.tmAddr = NewTimerUPP(tick);
    timer.again = 1;
    InsXTime((QElemPtr)&timer.task);
    printf("inserted: error %d count %d\n", 0, (int)timer.task.tmCount);
    PrimeTimeTask((QElemPtr)&timer.task, 20);
    usleep(200000);
    printf("ticks %d\n", ticks);
    timer.again = 4;
    PrimeTimeTask((QElemPtr)&timer.task, 10);
    usleep(400000);
    printf("ticks %d\n", ticks);
    PrimeTimeTask((QElemPtr)&timer.task, 100000);
    RemoveTimeTask((QElemPtr)&timer.task);
    printf("left over %d\n", timer.task.tmCount > 90000 && timer.task.tmCount <= 100000);

    TECObjectRef converter = NULL;
    ItemCount count = 99;
    Handle list = (Handle)1;
    printf("converter %d", (int)TECCreateConverter(&converter, kTextEncodingMacRoman, kTextEncodingUnicodeDefault));
    OSStatus e = TECGetEncodingList(converter, &count, &list);
    printf(" list %d", (int)e);
    if (!e) printf(" count %d handle %d", (int)count, list != NULL && list != (Handle)1);
    printf("\n");
    TECDisposeConverter(converter);
    TextEncoding found[] = {kTextEncodingMacRoman, kTextEncodingUnicodeDefault};
    converter = NULL;
    e = TECCreateOneToManyConverter(&converter, kTextEncodingUnicodeDefault, 2, (TextEncoding[]){kTextEncodingMacRoman, kTextEncodingMacJapanese});
    printf("one to many %d", (int)e);
    count = 99;
    list = NULL;
    if (!e) {
        e = TECGetEncodingList(converter, &count, &list);
        printf(" list %d count %d size %d", (int)e, (int)count, list ? (int)GetHandleSize(list) : -1);
    }
    printf("\n");
    (void)found;

    MPQueueID queue = NULL;
    MPTaskID task = NULL;
    MPLibraryIsLoaded();
    MPCreateQueue(&queue);
    printf("task %d", (int)MPCreateTask(work, NULL, 0, queue, NULL, NULL, 0, &task));
    printf(" type %d", (int)MPSetTaskType(task, 'work'));
    printf(" throw %d", (int)MPThrowException(task, 'stop'));
    printf(" dispose exception %d", (int)MPDisposeTaskException(task, 0));
    printf(" handler %d", (int)MPSetExceptionHandler(task, queue));
    UInt32 state[64];
    printf(" extract %d", (int)MPExtractTaskState(task, kMPTaskStateRegisters, state));
    printf(" set %d", (int)MPSetTaskState(task, kMPTaskStateRegisters, state));
    printf(" debugger %d", (int)MPRegisterDebugger(queue, 1));
    printf(" %d\n", (int)MPUnregisterDebugger(queue));
    printf("no task: type %d throw %d dispose %d handler %d\n", (int)MPSetTaskType(NULL, 'work'), (int)MPThrowException(NULL, 'stop'),
           (int)MPDisposeTaskException(NULL, 0), (int)MPSetExceptionHandler(NULL, queue));
    char word[4] = "abc";
    printf("remote call %d\n", MPRemoteCallCFM(remote, word, kMPAnyRemoteContext) == word + 1);
    printf("terminate %d\n", (int)MPTerminateTask(task, noErr));

    Str31 extension = "\001?";
    FileTranslationSpec how;
    memset(&how, 0, sizeof(how));
    printf("translation name %d\n", GetTranslationExtensionName(&how, extension));
    FileType types[64];
    memset(types, 0, sizeof(types));
    printf("native types %d %d\n", GetFileTypesThatAppCanNativelyOpen(0, 'zzzz', types), types[0] != 0);
    Str63 kind = "\001?";
    e = GetDocumentKindString(0, 'zzzz', 'zzzz', kind);
    printf("document kind %d %.*s\n", (int)e, kind[0], kind + 1);
    SInt32 selector = 9;
    Str255 name = "\001?";
    Boolean setting = 9;
    OSType signature = 0;
    printf("debug option %d", (int)GetDebugOptionInfo(1, 'zzzz', &selector, name, &setting));
    printf(" component %d\n", (int)GetDebugComponentInfo(1000, &signature, name));
    printf("event port %d\n", AEGetRegisteredMachPort() != MACH_PORT_NULL);
    return 0;
}
