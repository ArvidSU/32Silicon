// sdk: 10.6
// The Code Fragment Manager (CodeFragments.h), the rest of the Component Manager,
// Multiprocessing Services, OSUtils and the Notification Manager UPPs.
// Expected results come from: Inside Macintosh: PowerPC System Software and Mac OS
// Runtime Architectures (the CFM result codes; errMessage names the fragment that could
// not be loaded; a connection ID that names nothing is cfragConnectionIDErr), the Carbon
// Code Fragment Manager Reference (kCompiledCFragArch is 'none' on Intel; the index of
// GetIndSymbol is zero-based; ConvertBundlePreLocator turns a kCFBundlePreCFragLocator
// into a kCFBundleCFragLocator); Inside Macintosh: More Macintosh Toolbox chapter 6
// "Component Manager" (a target request returns the targeted instance's result, or
// badComponentSelector; GetComponentIconSuite returns NIL when there is no icon family;
// invalidComponentID); the MacOSX10.6.sdk Components.h comment on RegisterComponentFile;
// Inside Macintosh: Processes chapter 6 "Deferred Task Manager" (qType must be dtQType,
// else vTypErr; a task is removed from the queue before it runs); the OSUtils.h comments
// (GetSysPPtr "always returns NULL on Mac OS X", InitUtil is not necessary, WriteParam
// "no longer does anything"); MakeDataExecutable and MPDataToCode tell the processor that
// memory holds code; and the Multiprocessing error values in MacErrors.h
// (kMPInsufficientResourcesErr -29298, kMPInvalidIDErr -29299).
// See docs/specs/carbon-core.md, Phase 4 and Corrections.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void show_name(const char *label, ConstStr255Param s)
{
    printf("%s %.*s\n", label, s[0], (const char *)s + 1);
}

static ComponentInstance target_seen;
static int target_calls;

static ComponentResult targetable(ComponentParameters *params, Handle storage)
{
    (void)storage;
    switch (params->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
        return noErr;
    case kComponentCanDoSelect:
        return params->params[0] == (long)kComponentTargetSelect;
    case kComponentVersionSelect:
        return 0x00010000;
    case kComponentTargetSelect:
        ++target_calls;
        target_seen = (ComponentInstance)params->params[0];
        return 1234;
    default:
        return badComponentSelector;
    }
}

static ComponentResult untargetable(ComponentParameters *params, Handle storage)
{
    (void)storage;
    if (params->what == kComponentOpenSelect || params->what == kComponentCloseSelect) return noErr;
    return badComponentSelector;
}

static long task_param;
static int task_runs;
static DeferredTask *running_task;
static int linked_while_running;

static void deferred(long param)
{
    ++task_runs;
    task_param = param;
    linked_while_running = running_task && running_task->qLink != NULL;
}

static int note_calls;
static NMRecPtr note_seen;

static void note_proc(NMRecPtr rec)
{
    ++note_calls;
    note_seen = rec;
}

typedef int (*code_fn)(void);

int main(void)
{
    CFragConnectionID conn = (CFragConnectionID)1;
    Ptr main_addr = (Ptr)1;
    Str255 err_name;
    err_name[0] = 0;
    OSErr err = GetSharedLibrary("\011CarbonLib", kCompiledCFragArch, kReferenceCFrag, &conn, &main_addr, err_name);
    printf("shared library %d connection %s ", err, conn ? "set" : "NULL");
    show_name("error name", err_name);
    err = GetSharedLibrary("\015OpenGLLibrary", kAnyCFragArch, kFindCFrag, NULL, NULL, NULL);
    printf("NULL outputs %d\n", err);

    char path[1024];
    snprintf(path, sizeof(path), "%s/cc-fragment", getenv("TMPDIR"));
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite("not a fragment", 1, 14, f);
        fclose(f);
    }
    FSRef ref;
    FSSpec spec;
    FSPathMakeRef((const UInt8 *)path, &ref, NULL);
    FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    err_name[0] = 0;
    err = GetDiskFragment(&spec, 0, kCFragGoesToEOF, "\004frag", kPrivateCFragCopy, &conn, &main_addr, err_name);
    printf("disk fragment %d ", err);
    show_name("error name", err_name);
    unsigned char pef[40];
    memset(pef, 0, sizeof(pef));
    memcpy(pef, "Joy!peffpwpc", 12);
    err = GetMemFragment(pef, sizeof(pef), "\003mem", kPrivateCFragCopy, &conn, NULL, err_name);
    printf("powerpc memory fragment %d\n", err);
    err = GetMemFragment((void *)"plain bytes", 11, NULL, kPrivateCFragCopy, &conn, NULL, NULL);
    printf("plain memory %d\n", err);
    FSSpec missing;
    FSMakeFSSpec(spec.vRefNum, spec.parID, "\012no-such-cf", &missing);
    printf("missing file %d\n", GetDiskFragment(&missing, 0, 0, NULL, kReferenceCFrag, &conn, NULL, NULL));

    CFragConnectionID bogus = (CFragConnectionID)0x1234;
    long symbols = 99;
    Ptr address = (Ptr)1;
    CFragSymbolClass symbol_class = 99;
    err = CountSymbols(bogus, &symbols);
    printf("count symbols %d %ld\n", err, symbols);
    printf("find symbol %d\n", FindSymbol(bogus, "\004main", &address, &symbol_class));
    printf("indexed symbol %d\n", GetIndSymbol(bogus, 0, err_name, &address, &symbol_class));
    printf("close %d\n", CloseConnection(&bogus));
    CFragSystem7Locator locator;
    memset(&locator, 0, sizeof(locator));
    locator.where = kCFBundlePreCFragLocator;
    locator.u.inBundle.offset = 16;
    locator.u.inBundle.length = 32;
    err = ConvertBundlePreLocator(&locator);
    printf("convert %d where %d offset %u length %u\n", err, (int)locator.where, (unsigned)locator.u.inBundle.offset,
           (unsigned)locator.u.inBundle.length);
    locator.where = kDataForkCFragLocator;
    printf("convert a disk locator %d\n", ConvertBundlePreLocator(&locator));

    ComponentDescription desc = {'S32t', 'targ', 'S32c', 0, 0};
    Component targetable_c = RegisterComponent(&desc, NewComponentRoutineUPP(targetable), 0, NULL, NULL, NULL);
    desc.componentSubType = 'none';
    Component plain_c = RegisterComponent(&desc, NewComponentRoutineUPP(untargetable), 0, NULL, NULL, NULL);
    ComponentInstance a = OpenComponent(targetable_c), b = OpenComponent(plain_c);
    printf("components %d %d\n", a != NULL, b != NULL);
    ComponentResult result = ComponentSetTarget(a, b);
    printf("set target %ld calls %d target ok %d\n", (long)result, target_calls, target_seen == b);
    printf("set target on a component without it 0x%lx\n", (long)ComponentSetTarget(b, a));
    Handle suite = (Handle)1;
    err = GetComponentIconSuite(targetable_c, &suite);
    printf("icon suite %d %s\n", err, suite ? "set" : "NULL");
    printf("icon suite of a bad component %d\n", GetComponentIconSuite((Component)0x1234, &suite));
    CloseComponent(a);
    CloseComponent(b);
    UnregisterComponent(targetable_c);
    UnregisterComponent(plain_c);
    printf("register missing file %d\n", RegisterComponentFile(&missing, 0));
    FSSpec res_spec;
    FSMakeFSSpec(spec.vRefNum, spec.parID, "\010cc-comps", &res_spec);
    FSpDelete(&res_spec);
    FSpCreateResFile(&res_spec, 'S32c', 'thng', smSystemScript);
    printf("register a file without components %d\n", RegisterComponentFile(&res_spec, 0));
    ComponentDescription wanted = {'S32t', 0, 0, 0, 0};
    printf("register entries %d\n", RegisterComponentFileEntries(&res_spec, 0, &wanted, 1));

    MPSemaphoreID sem = NULL;
    MPCreateSemaphore(1, 1, &sem);
    printf("signal a full semaphore %d\n", (int)MPSignalSemaphore(sem));
    MPDeleteSemaphore(sem);
    printf("delete a bad semaphore %d\n", (int)MPDeleteSemaphore((MPSemaphoreID)0x1234));
    printf("enter a bad critical region %d\n", (int)MPEnterCriticalRegion((MPCriticalRegionID)0x1234, kDurationImmediate));

    unsigned char *code = malloc(16);
    memcpy(code, "\xb8\x2a\x00\x00\x00\xc3", 6);
    MakeDataExecutable(code, 6);
    printf("generated code returns %d\n", ((code_fn)code)());
    code[1] = 0x2b;
    MPDataToCode(code, 6);
    printf("rewritten code returns %d\n", ((code_fn)code)());
    free(code);

    DeferredTask task;
    memset(&task, 0, sizeof(task));
    task.qType = dtQType;
    task.dtAddr = (DeferredTaskUPP)deferred;
    task.dtParam = 77;
    running_task = &task;
    err = DTInstall(&task);
    for (int k = 0; k < 500 && !task_runs; ++k) usleep(1000);
    printf("deferred task %d runs %d param %ld unlinked while running %d\n", err, task_runs, task_param,
           !linked_while_running);
    printf("uninstall a task that already ran %d\n", DTUninstall(&task));
    task.qType = 3;
    err = DTInstall(&task);
    for (int k = 0; k < 500 && task_runs < 2; ++k) usleep(1000);
    printf("another queue type %d runs %d\n", err, task_runs);
    printf("sys param %p, init util %d, write param %d\n", GetSysPPtr(), InitUtil(), WriteParam());
    MachineLocation where;
    memset(&where, 0, sizeof(where));
    WriteLocation(&where);
    printf("write location returns\n");

    NMUPP nm = (NewNMUPP)(note_proc);
    NMRec rec;
    memset(&rec, 0, sizeof(rec));
    (InvokeNMUPP)(&rec, nm);
    (DisposeNMUPP)(nm);
    printf("nm upp %d %d\n", note_calls, note_seen == &rec);
    return 0;
}
