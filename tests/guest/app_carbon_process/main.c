// sdk: 10.6
// The Process Manager as a program sees it: its own process, the list of processes, its name and
// where it is, hiding, showing and coming to the front with the events that go with them, the
// Notification Manager, and leaving through ExitToShell. Expected results are those of Mac OS X
// 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <unistd.h>
#include "../carbon_ui_check.h"

extern OSErr CPSGetCurrentProcess(ProcessSerialNumber *psn);
extern OSErr CPSEnableForegroundOperation(ProcessSerialNumber *psn, UInt32 a, UInt32 b, UInt32 c, UInt32 d);
extern OSErr CPSSetFrontProcess(ProcessSerialNumber *psn);

static ProcessSerialNumber mine;
static const ProcessSerialNumber bad = {0, 0x7ffffff0}, none = {0, kNoProcess};

static const char *whose(const ProcessSerialNumber *psn)
{
    Boolean same = false;
    return SameProcess(psn, &mine, &same) == noErr && same ? "mine" : "other";
}

static OSStatus record(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    ProcessSerialNumber psn = {0, 0};
    OSStatus err = GetEventParameter(event, kEventParamProcessID, typeProcessSerialNumber, NULL, sizeof(psn), NULL, &psn);
    printf(" [%u%s%s]", (unsigned)GetEventKind(event), err ? "" : " ", err ? "" : whose(&psn));
    return eventNotHandledErr;
}

static void state(const char *label)
{
    ProcessSerialNumber front = {0, 0};
    pump_events(0.5);
    OSErr err = GetFrontProcess(&front);
    printf("\n%s: visible %d, front %d %s\n", label, IsProcessVisible(&mine), err, whose(&front));
}

static void last_part(const char *label, OSStatus err, const FSRef *ref)
{
    UInt8 path[1024] = "";
    if (err == noErr) FSRefMakePath(ref, path, sizeof(path));
    const char *slash = strrchr((const char *)path, '/');
    printf("%s %d %s\n", label, (int)err, slash ? slash + 1 : "-");
}

static void identity(void)
{
    ProcessSerialNumber current = {0, kCurrentProcess}, psn = {5, 5};
    Boolean same = 9;
    pid_t pid = -7;
    printf("current %d", GetCurrentProcess(&mine));
    printf(", the same as the constant %d %d", SameProcess(&mine, &current, &same), same);
    printf(", as no process %d %d", SameProcess(&mine, &none, &same), same);
    printf(", nowhere %d %d\n", GetCurrentProcess(NULL), SameProcess(NULL, &mine, &same));
    printf("pid %d %d", (int)GetProcessPID(&mine, &pid), pid == getpid());
    pid = -7;
    printf(", of an unknown process %d %d", (int)GetProcessPID(&bad, &pid), (int)pid);
    printf(", of no process %d %d\n", (int)GetProcessPID(&none, &pid), (int)pid);
    printf("for the pid %d %s", (int)GetProcessForPID(getpid(), &psn), whose(&psn));
    psn.highLongOfPSN = psn.lowLongOfPSN = 5;
    printf(", for another %d %u %u\n", (int)GetProcessForPID(99998, &psn), (unsigned)psn.highLongOfPSN, (unsigned)psn.lowLongOfPSN);

    int found = 0, count = 0, known = 0;
    OSErr err;
    psn = none;
    while ((err = GetNextProcess(&psn)) == noErr && count < 1000) {
        ProcessInfoRec info;
        memset(&info, 0, sizeof(info));
        info.processInfoLength = sizeof(info);
        ++count;
        known += GetProcessInformation(&psn, &info) == noErr;
        found += SameProcess(&psn, &mine, &same) == noErr && same;
    }
    printf("processes found %d, mine %d times, all known %d, at the end %d %u %u\n", count > 0, found, known == count, err,
           (unsigned)psn.highLongOfPSN, (unsigned)psn.lowLongOfPSN);
    psn = bad;
    printf("after an unknown process %d\n", GetNextProcess(&psn));
}

static void information(void)
{
    CFStringRef name = NULL;
    OSStatus err = CopyProcessName(&mine, &name);
    printf("name %d", (int)err);
    ui_cfstring("", name);
    name = NULL;
    printf("name of an unknown process %d %d\n", (int)CopyProcessName(&bad, &name), name != NULL);
    FSRef ref;
    err = GetProcessBundleLocation(&mine, &ref);
    last_part("bundle", err, &ref);
    err = GetProcessBundleLocation(&bad, &ref);
    last_part("bundle of an unknown process", err, &ref);

    ProcessInfoRec info;
    Str255 title = "";
    FSSpec spec;
    memset(&info, 0, sizeof(info));
    memset(&spec, 0, sizeof(spec));
    info.processInfoLength = sizeof(info);
    info.processName = title;
    info.processAppSpec = &spec;
    err = GetProcessInformation(&mine, &info);
    printf("information %d %s, name %.*s, type %x signature %x mode %x\n", (int)err, whose(&info.processNumber), title[0],
           title + 1, (unsigned)info.processType, (unsigned)info.processSignature, (unsigned)info.processMode);
    printf("size %u free %u, launched %d, launcher given %d\n", (unsigned)info.processSize, (unsigned)info.processFreeMem,
           info.processLaunchDate != 0, info.processLauncher.lowLongOfPSN != 0 || info.processLauncher.highLongOfPSN != 0);
    err = FSpMakeFSRef(&spec, &ref);
    last_part("file", err, &ref);
    if (err == noErr) {
        FSRef parent;
        err = FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, NULL, &parent);
        last_part("in", err, &parent);
    }
    printf("information about an unknown process %d\n", (int)GetProcessInformation(&bad, &info));
}

static void front(void)
{
    static const EventTypeSpec types[] = {
        {kEventClassApplication, kEventAppActivated},     {kEventClassApplication, kEventAppDeactivated},
        {kEventClassApplication, kEventAppFrontSwitched}, {kEventClassApplication, kEventAppHidden},
        {kEventClassApplication, kEventAppShown}};
    WindowRef window = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    ShowWindow(window);
    SelectWindow(window);
    pump_events(0.3);
    SetFrontProcess(&mine);
    pump_events(0.3);
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(record), 5, types, NULL, NULL);
    state("at first");
    printf("hide %d", ShowHideProcess(&mine, false));
    state("hidden");
    printf("show %d", ShowHideProcess(&mine, true));
    state("shown");
    printf("set front %d", SetFrontProcess(&mine));
    state("in front");
    printf("hide %d", ShowHideProcess(&mine, false));
    state("hidden");
    printf("set front %d", SetFrontProcess(&mine));
    state("in front");
    HICommand hide = {0, kHICommandHide};
    printf("hide command %d", (int)ProcessHICommand(&hide));
    state("hidden");
    ProcessSerialNumber psn = {0, 0};
    printf("cps current %d %s", CPSGetCurrentProcess(&psn), whose(&psn));
    printf(", foreground %d", CPSEnableForegroundOperation(&psn, 3, 0x3c, 0x2c, 0x1103));
    printf(", set front %d", CPSSetFrontProcess(&psn));
    state("in front");
    printf("unknown process: set front %d, show %d, visible %d, wake up %d\n", SetFrontProcess(&bad), ShowHideProcess(&bad, true),
           IsProcessVisible(&bad), WakeUpProcess(&bad));
    printf("transform an unknown process %d, none %d, into an unknown type %d\n",
           (int)TransformProcessType(&bad, kProcessTransformToForegroundApplication),
           (int)TransformProcessType(NULL, kProcessTransformToForegroundApplication), (int)TransformProcessType(&mine, 77));
}

int main(void)
{
    ui_settle();
    identity();
    information();
    front();
    NMRec note;
    memset(&note, 0, sizeof(note));
    note.qType = nmType;
    note.nmMark = 1;
    printf("notification %d, removed %d", NMInstall(&note), NMRemove(&note));
    note.qType = 3;
    printf(", of an unknown type %d %d\n", NMInstall(&note), NMRemove(&note));
    printf("leaving");
    ExitToShell();
    printf(", still here\n");
    return 1;
}
