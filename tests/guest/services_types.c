// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void string(const char *name, OSStatus err, CFStringRef s)
{
    char text[512] = "none";
    if (s)
        CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s %d %s\n", name, (int)err, text);
}

static void types(void)
{
    CFDictionaryRef d = UTTypeCopyDeclaration(CFSTR("public.png"));
    string("png is", 0, d ? CFDictionaryGetValue(d, kUTTypeIdentifierKey) : NULL);
    printf("png conforms %d unknown %d bundle %d %d\n", d && CFDictionaryGetValue(d, kUTTypeConformsToKey) != NULL,
           UTTypeCopyDeclaration(CFSTR("no.such.type")) == NULL, UTTypeCopyDeclaringBundleURL(CFSTR("public.png")) != NULL,
           UTTypeCopyDeclaringBundleURL(CFSTR("no.such.type")) != NULL);
    CFArrayRef all = UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension, CFSTR("txt"), NULL);
    printf("txt has plain text %d", all && CFArrayContainsValue(all, CFRangeMake(0, CFArrayGetCount(all)), CFSTR("public.plain-text")));
    all = UTTypeCreateAllIdentifiersForTag(kUTTagClassFilenameExtension, CFSTR("txt"), kUTTypeImage);
    printf(" as an image %d %d\n", all != NULL, all ? (int)CFArrayGetCount(all) : 0);
}

static void launching(void)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/note.txt", getenv("TMPDIR"));
    FILE *f = fopen(path, "w");
    fputs("x", f);
    fclose(f);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (UInt8 *)path, strlen(path), false);
    FSRef ref, app;
    CFURLGetFSRef(url, &ref);
    CFStringRef s = NULL;
    printf("kind of the file %d", (int)LSCopyKindStringForURL(url, &s));
    printf(" %d", s != NULL);
    s = NULL;
    printf(" of a type %d", (int)LSCopyKindStringForTypeInfo(kLSUnknownType, kLSUnknownCreator, CFSTR("txt"), &s));
    printf(" %d", s != NULL);
    s = NULL;
    printf(" of a mime type %d", (int)LSCopyKindStringForMIMEType(CFSTR("text/plain"), &s));
    printf(" %d\n", s != NULL);
    LSItemInfoRecord info;
    memset(&info, 0, sizeof(info));
    printf("info %d", (int)LSCopyItemInfoForRef(&ref, kLSRequestAllInfo, &info));
    string(" extension", 0, info.extension);
    printf("flags %x\n", (unsigned)info.flags & 0x100FFF);
    CFURLRef found = NULL;
    printf("application %d", (int)LSGetApplicationForItem(&ref, kLSRolesAll, &app, &found));
    printf(" %d mime %d", found != NULL, (int)LSCopyApplicationForMIMEType(CFSTR("text/html"), kLSRolesAll, &found));
    printf(" unknown mime %d", (int)LSCopyApplicationForMIMEType(CFSTR("no/such"), kLSRolesAll, &found));
    CFArrayRef list = LSCopyApplicationURLsForURL(url, kLSRolesAll);
    printf(" several %d\n", list && CFArrayGetCount(list) > 0);
    s = LSCopyDefaultHandlerForURLScheme(CFSTR("http"));
    printf("http %d", s != NULL);
    printf(" nonsense %d", LSCopyDefaultHandlerForURLScheme(CFSTR("nonsense-scheme")) != NULL);
    list = LSCopyAllHandlersForURLScheme(CFSTR("http"));
    printf(" all %d", list && CFArrayGetCount(list) > 0);
    printf(" nonsense %d\n", LSCopyAllHandlersForURLScheme(CFSTR("nonsense-scheme")) != NULL);
    list = LSCopyAllRoleHandlersForContentType(CFSTR("public.plain-text"), kLSRolesAll);
    printf("text %d default %d nonsense %d options %d\n", list && CFArrayGetCount(list) > 0,
           LSCopyDefaultRoleHandlerForContentType(CFSTR("no.such.type"), kLSRolesAll) != NULL,
           LSCopyAllRoleHandlersForContentType(CFSTR("no.such.type"), kLSRolesAll) != NULL, (int)LSGetHandlerOptionsForContentType(CFSTR("public.plain-text")));
    FSRef text_edit;
    Boolean accepts = 9;
    FSPathMakeRef((const UInt8 *)"/Applications/TextEdit.app", &text_edit, NULL);
    CFURLRef editor = found = CFURLCreateFromFSRef(NULL, &app);
    printf("accepts %d", (int)LSCanRefAcceptItem(&ref, &app, kLSRolesAll, kLSAcceptDefault, &accepts));
    printf(" %d", accepts);
    accepts = 9;
    printf(" url %d", (int)LSCanURLAcceptURL(url, editor, kLSRolesAll, kLSAcceptDefault, &accepts));
    printf(" %d\n", accepts);
    printf("hide the extension %d", (int)LSSetExtensionHiddenForURL(url, true));
    memset(&info, 0, sizeof(info));
    LSCopyItemInfoForRef(&ref, kLSRequestAllInfo, &info);
    printf(" hidden %d\n", (info.flags & kLSItemInfoExtensionIsHidden) != 0);
}

static ComponentResult component(ComponentParameters *p, Handle storage)
{
    switch (p->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect: return noErr;
    default: return badComponentSelector;
    }
}

static void components(void)
{
    ComponentDescription d = {'Tstx', 'subt', 'manu', 0, 0};
    SInt32 seed = GetComponentListModSeed(), of_type = GetComponentTypeModSeed('Tstx');
    Handle name = NewHandle(5);
    memcpy(*name, "\4test", 5);
    ComponentRoutineUPP upp = NewComponentRoutineUPP((ComponentRoutineProcPtr)component);
    Component c = RegisterComponent(&d, upp, 0, name, NULL, NULL), other;
    d.componentSubType = 'oth ';
    other = RegisterComponent(&d, upp, 0, name, NULL, NULL);
    printf("registered %d seed changed %d type seed changed %d\n", c && other, GetComponentListModSeed() != seed, GetComponentTypeModSeed('Tstx') != of_type);
    SetComponentRefcon(c, 1234);
    printf("refcon %ld other %ld\n", GetComponentRefcon(c), GetComponentRefcon(other));
    ComponentInstance i = OpenComponent(c);
    Handle storage = NewHandle(8);
    printf("open %d error %d", i != NULL, GetComponentInstanceError(i));
    SetComponentInstanceError(i, -5);
    printf(" set %d", GetComponentInstanceError(i));
    printf(" then %d", GetComponentInstanceError(i));
    SetComponentInstanceStorage(i, storage);
    printf(" storage %d\n", GetComponentInstanceStorage(i) == storage);
    d.componentSubType = 0;
    printf("first is ours %d", FindNextComponent(NULL, &d) == c);
    printf(" default %d", SetDefaultComponent(other, defaultComponentAnyFlagsAnyManufacturerAnySubType));
    printf(" first is the other %d\n", FindNextComponent(NULL, &d) == other);
    Component hidden = CaptureComponent(other, c);
    printf("captured %d count %ld", hidden != NULL, CountComponents(&d));
    printf(" back %d count %ld\n", UncaptureComponent(other), CountComponents(&d));
    CloseComponent(i);
    printf("unregister %d %d\n", UnregisterComponent(c), UnregisterComponent(other));
}

static volatile int ticks;
static void tick(TMTaskPtr t) { ++ticks; }

static OSStatus worker(void *p)
{
    MPYield();
    return 7;
}

static void tasks(void)
{
    TMTask t;
    memset(&t, 0, sizeof(t));
    t.tmAddr = NewTimerUPP(tick);
    printf("timer %d", InstallXTimeTask((QElemPtr)&t));
    PrimeTimeTask((QElemPtr)&t, 5);
    for (int k = 0; k < 200 && !ticks; ++k)
        usleep(1000);
    printf(" fired %d", ticks);
    printf(" remove %d\n", RemoveTimeTask((QElemPtr)&t));
    MPQueueID queue;
    MPTaskID task;
    MPCreateQueue(&queue);
    printf("task %d", (int)MPCreateTask(worker, NULL, 0, queue, NULL, NULL, 0, &task));
    void *a, *b, *c;
    printf(" done %d", (int)MPWaitOnQueue(queue, &a, &b, &c, 2000));
    printf(" result %d", (int)(long)c);
    MPCpuID cpu = 0;
    printf(" processor %d", (int)MPGetNextCpuID((MPCoherenceID)1, &cpu));
    printf(" %d\n", cpu != 0);
}

static void network(void)
{
    struct sockaddr_in in;
    memset(&in, 0, sizeof(in));
    in.sin_len = sizeof(in);
    in.sin_family = AF_INET;
    in.sin_addr.s_addr = htonl(0x7F000001);
    CFDataRef data = CFDataCreate(NULL, (UInt8 *)&in, sizeof(in));
    CFHostRef host = CFHostCreateWithAddress(NULL, data), copy = CFHostCreateCopy(NULL, host);
    Boolean known = 9;
    printf("host %d type %d copy %d", host != NULL, CFGetTypeID(host) == CFHostGetTypeID(), copy != NULL && copy != host);
    CFArrayRef names = CFHostGetNames(host, &known);
    printf(" names %d known %d", names != NULL, known);
    known = 9;
    CFDataRef reach = CFHostGetReachability(host, &known);
    printf(" reach %d known %d\n", reach != NULL, known);
    CFHostScheduleWithRunLoop(host, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostUnscheduleFromRunLoop(host, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostCancelInfoResolution(host, kCFHostNames);
    CFNetServiceRef service = CFNetServiceCreate(NULL, CFSTR("local."), CFSTR("_test._tcp."), CFSTR("name"), 1234);
    CFNetServiceRef same = CFNetServiceCreateCopy(NULL, service);
    printf("service type %d copy %d", CFGetTypeID(service) == CFNetServiceGetTypeID(), same != NULL);
    printf(" port %d information %d", (int)CFNetServiceGetPortNumber(same), CFNetServiceGetProtocolSpecificInformation(service) != NULL);
    CFNetServiceSetProtocolSpecificInformation(service, CFSTR("a=b"));
    CFStringRef about = CFNetServiceGetProtocolSpecificInformation(service);
    printf(" %d\n", about && CFEqual(about, CFSTR("a=b")));
    CFHTTPMessageRef message = CFHTTPMessageCreateEmpty(NULL, true);
    printf("message type %d browser %d monitor %d authentication %d\n", CFGetTypeID(message) == CFHTTPMessageGetTypeID(), CFNetServiceBrowserGetTypeID() != 0,
           CFNetServiceMonitorGetTypeID() != 0, CFHTTPAuthenticationGetTypeID() != 0);
}

static void changed(ConstFSEventStreamRef s, void *info, size_t n, void *paths, const FSEventStreamEventFlags flags[], const FSEventStreamEventId ids[]) {}

static void watching(void)
{
    char path[1024];
    realpath(getenv("TMPDIR"), path);
    CFStringRef s = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&s, 1, &kCFTypeArrayCallBacks);
    FSEventStreamRef stream = FSEventStreamCreate(NULL, changed, NULL, paths, kFSEventStreamEventIdSinceNow, 0.1, 0);
    FSEventStreamRetain(stream);
    CFArrayRef back = FSEventStreamCopyPathsBeingWatched(stream);
    CFStringRef text = FSEventStreamCopyDescription(stream);
    printf("stream %d paths %d device %d described %d\n", stream != NULL, back ? (int)CFArrayGetCount(back) : -1, (int)FSEventStreamGetDeviceBeingWatched(stream), text != NULL);
    FSEventStreamScheduleWithRunLoop(stream, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("start %d", FSEventStreamStart(stream));
    FSEventStreamFlushSync(stream);
    printf(" flush %d", FSEventStreamFlushAsync(stream) != 1);
    printf(" latest %d current %d\n", FSEventStreamGetLatestEventId(stream) != 0, FSEventsGetCurrentEventId() != 0);
    FSEventStreamStop(stream);
    FSEventStreamUnscheduleFromRunLoop(stream, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    FSEventStreamInvalidate(stream);
    FSEventStreamRelease(stream);
    struct stat st;
    stat("/", &st);
    printf("no device %d\n", FSEventsCopyUUIDForDevice(0x7FFFFFF) == NULL);
}

int main(void)
{
    types();
    launching();
    components();
    tasks();
    network();
    watching();
    return 0;
}
