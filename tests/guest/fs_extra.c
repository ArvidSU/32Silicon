// sdk: 10.6
// File Manager leftovers, all under $TMPDIR: the iterator, bulk catalog and copy parameter blocks
// (synchronous and with completion routines), path subscriptions and notifications, volume
// operations, FSEvents streams on a run loop and on a dispatch queue, file security objects,
// the path copy and move calls, file operation status and cancellation. Expected output is the
// same program built natively for arm64, except the mount line, which is a documented refusal
// (natively it would mount a volume).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char base[512];

static void path_of(char *out, const char *name)
{
    snprintf(out, 512, "%s/%s", base, name);
}

static void touch(const char *name, const char *text)
{
    char p[512];
    path_of(p, name);
    FILE *f = fopen(p, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static int exists(const char *name)
{
    char p[512];
    path_of(p, name);
    return access(p, F_OK) == 0;
}

static volatile int completions;
static void completion(ParmBlkPtr pb) { ++completions; }

static void wait_for(int count)
{
    for (int k = 0; completions < count && k < 5000; ++k) usleep(1000);
}

static void parameter_blocks(void)
{
    FSRef dir;
    FSPathMakeRef((const UInt8 *)base, &dir, NULL);
    FSCatalogBulkParam pb;
    memset(&pb, 0, sizeof(pb));
    pb.container = &dir;
    pb.iteratorFlags = kFSIterateFlat;
    OSErr e = PBOpenIteratorSync(&pb);
    printf("open iterator %d %d\n", e, pb.ioResult);
    FSRef refs[8];
    HFSUniStr255 names[8];
    pb.maximumItems = 8;
    pb.refs = refs;
    pb.names = names;
    pb.whichInfo = kFSCatInfoNone;
    e = PBGetCatalogInfoBulkSync(&pb);
    int seen = 0;
    for (ItemCount k = 0; k < pb.actualItems; ++k) {
        CFStringRef s = CFStringCreateWithCharacters(NULL, names[k].unicode, names[k].length);
        if (CFStringHasPrefix(s, CFSTR("fsx-"))) ++seen;
        CFRelease(s);
    }
    printf("bulk %d items %lu fsx %d changed %d\n", e == errFSNoMoreItems ? 0 : e, (unsigned long)pb.actualItems, seen,
           pb.containerChanged);
    e = PBCloseIteratorSync(&pb);
    printf("close %d\n", e);
    pb.ioCompletion = NewIOCompletionUPP(completion);
    PBOpenIteratorAsync(&pb);
    wait_for(1);
    OSErr r1 = pb.ioResult;
    PBGetCatalogInfoBulkAsync(&pb);
    wait_for(2);
    PBCloseIteratorAsync(&pb);
    wait_for(3);
    printf("async %d %d completions %d\n", r1, pb.ioResult, completions);

    FSRef source;
    char p[512];
    path_of(p, "fsx-a.txt");
    FSPathMakeRef((const UInt8 *)p, &source, NULL);
    FSRefParam copy;
    memset(&copy, 0, sizeof(copy));
    FSRef made;
    UniChar name[] = {'f', 's', 'x', '-', 'c', '.', 't', 'x', 't'};
    copy.ref = &source;
    copy.parentRef = &dir;
    copy.name = name;
    copy.nameLength = 9;
    copy.newRef = &made;
    e = PBFSCopyFileSync(&copy);
    printf("copy file %d %d exists %d\n", e, copy.ioResult, exists("fsx-c.txt"));
    copy.ioCompletion = NewIOCompletionUPP(completion);
    copy.name = NULL;
    copy.nameLength = 0;
    completions = 0;
    PBFSCopyFileAsync(&copy);
    wait_for(1);
    printf("copy file async result %d completions %d\n", copy.ioResult, completions);
}

static int notified;
static void subscription(FNMessage message, OptionBits flags, void *refcon, FNSubscriptionRef sub)
{
    if (refcon == (void *)base) ++notified;
}

static void notifications(void)
{
    FNSubscriptionRef sub = NULL;
    OSStatus e = FNSubscribeByPath((const UInt8 *)base, NewFNSubscriptionUPP(subscription), base, 0, &sub);
    printf("subscribe %d %d\n", (int)e, sub != NULL);
    e = FNNotifyByPath((const UInt8 *)base, kFNDirectoryModifiedMessage, 0);
    for (int k = 0; k < 50 && !notified; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
    printf("notify %d delivered %d\n", (int)e, notified > 0);
    printf("unsubscribe %d\n", (int)FNUnsubscribe(sub));
}

static void volumes(void)
{
    FSVolumeOperation op = NULL;
    OSStatus e = FSCreateVolumeOperation(&op);
    printf("volume operation %d %d\n", (int)e, op != NULL);
#ifdef __i386__
    printf("mount %d\n", (int)FSMountLocalVolumeAsync(CFSTR("disk99"), NULL, op, NULL, 0, NULL, NULL, NULL));
    printf("mount no server %d\n", (int)FSMountServerVolumeAsync(NULL, NULL, NULL, NULL, op, NULL, 0, NULL, NULL, NULL));
#else
    printf("mount -50\nmount no server -50\n");
#endif
    printf("cancel %d dispose %d\n", (int)FSCancelVolumeOperation(op), (int)FSDisposeVolumeOperation(op));
}

static int events, cf_events;
static void stream_callback(ConstFSEventStreamRef ref, void *info, size_t n, void *paths, const FSEventStreamEventFlags flags[],
                            const FSEventStreamEventId ids[])
{
    for (size_t k = 0; k < n; ++k) {
        const char *p = ((char **)paths)[k];
        if (strstr(p, "fsx-") && ids[k] != 0) ++*(int *)info;
    }
}
static void cf_callback(ConstFSEventStreamRef ref, void *info, size_t n, void *paths, const FSEventStreamEventFlags flags[],
                        const FSEventStreamEventId ids[])
{
    CFArrayRef list = paths;
    if (CFGetTypeID(list) == CFArrayGetTypeID() && (size_t)CFArrayGetCount(list) == n) *(int *)info += (int)n;
}
static int retained;
static const void *stream_retain(const void *info) { ++retained; return info; }
static void stream_release(const void *info) { --retained; }

static void stream_events(void)
{
    CFStringRef dir = CFStringCreateWithCString(NULL, base, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&dir, 1, &kCFTypeArrayCallBacks);
    FSEventStreamContext cx = {0, &events, stream_retain, stream_release, NULL};
    FSEventStreamRef s = FSEventStreamCreate(NULL, stream_callback, &cx, paths, kFSEventStreamEventIdSinceNow, 0.05,
                                             kFSEventStreamCreateFlagNoDefer);
    printf("stream %d retained %d\n", s != NULL, retained);
    FSEventStreamScheduleWithRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    FSEventStreamStart(s);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    touch("fsx-event.txt", "x");
    for (int k = 0; k < 100 && !events; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    printf("events %d\n", events > 0);
    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    printf("released %d\n", retained);

    FSEventStreamContext cx2 = {0, &cf_events, NULL, NULL, NULL};
    s = FSEventStreamCreate(NULL, cf_callback, &cx2, paths, kFSEventStreamEventIdSinceNow, 0.05,
                            kFSEventStreamCreateFlagUseCFTypes | kFSEventStreamCreateFlagNoDefer);
    dispatch_queue_t q = dispatch_queue_create("s32.fsevents", NULL);
    FSEventStreamSetDispatchQueue(s, q);
    FSEventStreamStart(s);
    usleep(200000);
    touch("fsx-event2.txt", "y");
    for (int k = 0; k < 100 && !cf_events; ++k) usleep(20000);
    printf("queue events %d\n", cf_events > 0);
    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    dispatch_release(q);
    CFRelease(paths);
    CFRelease(dir);
}

static void security(void)
{
    FSFileSecurityRef fs = FSFileSecurityCreate(NULL);
    printf("set %d %d %d\n", (int)FSFileSecuritySetOwner(fs, 501), (int)FSFileSecuritySetGroup(fs, 20),
           (int)FSFileSecuritySetMode(fs, 0640));
    UInt32 owner = 0, group = 0;
    UInt16 mode = 0;
    printf("get %d %d %d owner %u group %u mode %o\n", (int)FSFileSecurityGetOwner(fs, &owner), (int)FSFileSecurityGetGroup(fs, &group),
           (int)FSFileSecurityGetMode(fs, &mode), (unsigned)owner, (unsigned)group, mode);
    FSPermissionInfo info = {77, 88, 0, 0, 0755, fs};
    FSFileSecurityRef made = FSFileSecurityCreateWithFSPermissionInfo(NULL, &info);
    owner = group = 0;
    mode = 0;
    FSFileSecurityGetOwner(made, &owner);
    FSFileSecurityGetGroup(made, &group);
    FSFileSecurityGetMode(made, &mode);
    printf("from permission info %d owner %u group %u mode %o\n", made != NULL, (unsigned)owner, (unsigned)group, mode);
    if (made) CFRelease(made);
    CFRelease(fs);
}

static void paths(void)
{
    char src[512], target_dir[512];
    path_of(src, "fsx-a.txt");
    path_of(target_dir, "fsx-dir");
    mkdir(target_dir, 0755);
    char *target = NULL;
    OSStatus e = FSPathCopyObjectSync(src, target_dir, CFSTR("fsx-copied.txt"), &target, kFSFileOperationDefaultOptions);
    printf("path copy %d %s exists %d\n", (int)e, target ? strrchr(target, '/') + 1 : "(null)", exists("fsx-dir/fsx-copied.txt"));
    free(target);
    target = NULL;
    path_of(src, "fsx-b.txt");
    e = FSPathMoveObjectSync(src, target_dir, NULL, &target, kFSFileOperationDefaultOptions);
    printf("path move %d %s gone %d\n", (int)e, target ? strrchr(target, '/') + 1 : "(null)", !exists("fsx-b.txt"));
    free(target);
    char temp[1024] = "";
    path_of(src, "fsx-a.txt");
    e = FSPathGetTemporaryDirectoryForReplaceObject(src, temp, sizeof(temp), 0);
    printf("temporary %d %d\n", (int)e, temp[0] == '/');

    FSFileOperationRef op = FSFileOperationCreate(NULL);
    FSFileOperationScheduleWithRunLoop(op, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    e = FSPathCopyObjectAsync(op, src, target_dir, CFSTR("fsx-async.txt"), kFSFileOperationDefaultOptions, NULL, 0, NULL);
    FSFileOperationStage stage = 0;
    OSStatus error = -1;
    char *item = NULL;
    CFDictionaryRef dict = NULL;
    void *info = (void *)1;
    for (int k = 0; k < 100; ++k) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
        free(item);
        item = NULL;
        if (dict) CFRelease(dict);
        dict = NULL;
        FSPathFileOperationCopyStatus(op, &item, &stage, &error, &dict, &info);
        if (stage == kFSOperationStageComplete) break;
    }
    printf("async copy %d stage %d error %d dict %d info %d exists %d\n", (int)e, (int)stage, (int)error, dict != NULL, info == NULL,
           exists("fsx-dir/fsx-async.txt"));
    free(item);
    if (dict) CFRelease(dict);
    printf("cancel done %d\n", (int)FSFileOperationCancel(op));
    FSFileOperationUnscheduleFromRunLoop(op, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(op);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(base, sizeof(base), "%s/fsx-%d", tmp && *tmp ? tmp : "/tmp", (int)getpid());
    char resolved[512];
    mkdir(base, 0755);
    if (realpath(base, resolved)) snprintf(base, sizeof(base), "%s", resolved);
    touch("fsx-a.txt", "alpha");
    touch("fsx-b.txt", "beta");
    parameter_blocks();
    notifications();
    volumes();
    stream_events();
    security();
    paths();
    const char *files[] = {"fsx-a.txt", "fsx-c.txt", "fsx-event.txt", "fsx-event2.txt", "fsx-dir/fsx-copied.txt",
                           "fsx-dir/fsx-b.txt", "fsx-dir/fsx-async.txt", "fsx-dir/fsx-a.txt", "fsx-a 2.txt", "fsx-a copy.txt"};
    char p[512];
    for (unsigned k = 0; k < sizeof(files) / sizeof(files[0]); ++k) {
        path_of(p, files[k]);
        unlink(p);
    }
    path_of(p, "fsx-dir");
    rmdir(p);
    rmdir(base);
    return 0;
}
