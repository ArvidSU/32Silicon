// sdk: 10.6
#include "cf_show.h"

#include <CoreFoundation/CFPlugInCOM.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static CFRunLoopRef loop;

static void seen(CFRunLoopObserverRef observer, CFRunLoopActivity activity, void *info) { ++*(int *)info; }
static void fired(CFRunLoopTimerRef timer, void *info) { ++*(int *)info; }
static void performed(void *info) { ++*(int *)info; }

static void observers(void)
{
    loop = CFRunLoopGetCurrent();
    int count = 0;
    CFRunLoopObserverContext context = {0, &count, NULL, NULL, NULL}, back = {0};
    CFRunLoopObserverRef o = CFRunLoopObserverCreate(NULL, kCFRunLoopEntry | kCFRunLoopExit, true, 7, seen, &context);
    CFRunLoopObserverGetContext(o, &back);
    printf("observer order %ld activities %lx repeats %d info same %d valid %d", (long)CFRunLoopObserverGetOrder(o), (unsigned long)CFRunLoopObserverGetActivities(o),
           CFRunLoopObserverDoesRepeat(o), back.info == &count, CFRunLoopObserverIsValid(o));
    printf(" in loop %d", CFRunLoopContainsObserver(loop, o, kCFRunLoopDefaultMode));
    CFRunLoopAddObserver(loop, o, kCFRunLoopDefaultMode);
    printf(" added %d other mode %d", CFRunLoopContainsObserver(loop, o, kCFRunLoopDefaultMode), CFRunLoopContainsObserver(loop, o, CFSTR("other")));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
    printf(" ran %d", count);
    CFRunLoopObserverInvalidate(o);
    printf(" invalidated: valid %d in loop %d\n", CFRunLoopObserverIsValid(o), CFRunLoopContainsObserver(loop, o, kCFRunLoopDefaultMode));
    o = CFRunLoopObserverCreate(NULL, kCFRunLoopEntry, false, -3, seen, &context);
    printf("once: repeats %d order %ld\n", CFRunLoopObserverDoesRepeat(o), (long)CFRunLoopObserverGetOrder(o));
}

static CFStringRef inside;
static Boolean waiting;
static void look(CFRunLoopTimerRef timer, void *info)
{
    inside = CFRunLoopCopyCurrentMode(loop);
    waiting = CFRunLoopIsWaiting(loop);
    CFRunLoopStop(loop);
}

static void timers(void)
{
    int count = 0;
    CFRunLoopTimerContext context = {0, &count, NULL, NULL, NULL};
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, 5000000000.0, 2.5, 0, 9, fired, &context);
    printf("timer order %ld next %.0f interval %g repeats %d", (long)CFRunLoopTimerGetOrder(t), CFRunLoopTimerGetNextFireDate(t), CFRunLoopTimerGetInterval(t), CFRunLoopTimerDoesRepeat(t));
    CFRunLoopTimerSetNextFireDate(t, 6000000000.0);
    printf(" moved %.0f\n", CFRunLoopTimerGetNextFireDate(t));
    CFRunLoopSourceContext source = {0, &count, NULL, NULL, NULL, NULL, NULL, NULL, NULL, performed};
    CFRunLoopSourceRef s = CFRunLoopSourceCreate(NULL, 11, &source);
    printf("source order %ld\n", (long)CFRunLoopSourceGetOrder(s));
    CFStringRef mode = CFSTR("s32 mode");
    CFRunLoopAddCommonMode(loop, mode);
    CFRunLoopAddTimer(loop, t, kCFRunLoopCommonModes);
    printf("common timer in own mode %d", CFRunLoopContainsTimer(loop, t, mode));
    CFArrayRef modes = CFRunLoopCopyAllModes(loop);
    printf(" modes list it %d default %d", CFArrayContainsValue(modes, CFRangeMake(0, CFArrayGetCount(modes)), mode), CFArrayContainsValue(modes, CFRangeMake(0, CFArrayGetCount(modes)), kCFRunLoopDefaultMode));
    printf(" now in mode %s", show(CFRunLoopCopyCurrentMode(loop)));
    CFRunLoopTimerRef soon = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, look, NULL);
    CFRunLoopAddTimer(loop, soon, mode);
    CFRunLoopRunInMode(mode, 5, false);
    printf(" while running %s waiting %d after %d\n", show(inside), waiting, CFRunLoopIsWaiting(loop));
}

static int bytes_read;
static void socket_ready(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info)
{
    if (type == kCFSocketDataCallBack) bytes_read += CFDataGetLength(data);
    else if (type == kCFSocketAcceptCallBack) {
        CFSocketNativeHandle accepted = *(const CFSocketNativeHandle *)data;
        const struct sockaddr_in *from = (const struct sockaddr_in *)CFDataGetBytePtr(address);
        printf("accepted %d from %s\n", accepted >= 0, inet_ntoa(from->sin_addr));
        write(accepted, "hello", 5);
        *(int *)info = accepted;
    }
}

static void spin(int *done, int until)
{
    for (int k = 0; k < 200 && *done < until; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
}

static void sockets(void)
{
    struct sockaddr_in a = {sizeof(a), AF_INET, 0, {htonl(INADDR_LOOPBACK)}};
    CFDataRef any = CFDataCreate(NULL, (const UInt8 *)&a, sizeof(a));
    int accepted = -1;
    CFSocketContext context = {0, &accepted, NULL, NULL, NULL};
    CFSocketSignature signature = {PF_INET, SOCK_STREAM, IPPROTO_TCP, any};
    CFSocketRef server = CFSocketCreateWithSocketSignature(NULL, &signature, kCFSocketAcceptCallBack, socket_ready, &context);
    printf("server %d flags %lx", server != NULL, (unsigned long)CFSocketGetSocketFlags(server));
    printf(" peer %s", show(CFSocketCopyPeerAddress(server)));
    CFSocketSetSocketFlags(server, kCFSocketCloseOnInvalidate);
    printf(" set %lx\n", (unsigned long)CFSocketGetSocketFlags(server));
    CFRunLoopAddSource(loop, CFSocketCreateRunLoopSource(NULL, server, 0), kCFRunLoopDefaultMode);
    CFDataRef where = CFSocketCopyAddress(server);
    CFSocketRef client = CFSocketCreate(NULL, PF_INET, SOCK_STREAM, IPPROTO_TCP, kCFSocketDataCallBack, socket_ready, &context);
    CFSocketError error = CFSocketConnectToAddress(client, where, 5);
    CFDataRef peer = CFSocketCopyPeerAddress(client);
    printf("connected %ld peer is server %d\n", (long)error, peer && !memcmp(CFDataGetBytePtr(peer) + 2, CFDataGetBytePtr(where) + 2, 6));
    CFRunLoopAddSource(loop, CFSocketCreateRunLoopSource(NULL, client, 0), kCFRunLoopDefaultMode);
    spin(&bytes_read, 5);
    printf("client read %d", bytes_read);
    CFSocketDisableCallBacks(client, kCFSocketDataCallBack);
    usleep(20000);
    write(accepted, "again", 5);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" disabled %d", bytes_read);
    CFSocketEnableCallBacks(client, kCFSocketDataCallBack);
    spin(&bytes_read, 10);
    printf(" enabled %d\n", bytes_read);
    CFSocketInvalidate(client);
    CFSocketInvalidate(server);
    CFSocketSetDefaultNameRegistryPortNumber(4321);
    printf("name registry port %d", CFSocketGetDefaultNameRegistryPortNumber());
    CFSocketSignature nothing = {-1, -1, -1, NULL};
    CFDataRef from = NULL;
    printf(" registered nowhere %ld %ld\n", (long)CFSocketRegisterSocketSignature(NULL, 0, CFSTR("s32"), &signature),
           (long)CFSocketCopyRegisteredSocketSignature(NULL, 0, CFSTR("s32"), &nothing, &from));
    printf("unregister %ld\n", (long)CFSocketUnregister(NULL, 0, CFSTR("s32")));
}

static CFDataRef answer(CFMessagePortRef port, SInt32 id, CFDataRef data, void *info)
{
    printf("message %ld %s info %s\n", (long)id, show(data), (const char *)info);
    ++bytes_read;
    return id == 5 ? NULL : CFDataCreate(NULL, (const UInt8 *)"reply", 5);
}

static void invalid(CFMessagePortRef port, void *info) { printf("invalidated %s\n", (const char *)info); }

static void ports(void)
{
    char text[60];
    snprintf(text, sizeof(text), "org.s32.port.%d", getpid());
    CFStringRef name = str(text);
    CFMessagePortContext context = {0, (void *)"mine", NULL, NULL, NULL};
    Boolean freed = 9;
    printf("no such port %d\n", CFMessagePortCreateRemote(NULL, CFSTR("org.s32.none")) != NULL);
    CFMessagePortRef local = CFMessagePortCreateLocal(NULL, name, answer, &context, &freed);
    printf("local %d name same %d remote %d valid %d free info %d\n", local != NULL, CFEqual(CFMessagePortGetName(local), name), CFMessagePortIsRemote(local), CFMessagePortIsValid(local), freed);
    CFRunLoopAddSource(loop, CFMessagePortCreateRunLoopSource(NULL, local, 0), kCFRunLoopDefaultMode);
    CFMessagePortRef remote = CFMessagePortCreateRemote(NULL, name);
    printf("remote %d is %d same object %d name %d\n", remote != NULL, CFMessagePortIsRemote(remote), remote == local, CFEqual(CFMessagePortGetName(remote), name));
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"abc", 3), reply = (CFDataRef)-1;
    SInt32 status = CFMessagePortSendRequest(remote, 42, data, 2, 0, NULL, NULL);
    bytes_read = 0;
    spin(&bytes_read, 1);
    printf("one way %ld handled %d\n", (long)status, bytes_read);
    status = CFMessagePortSendRequest(remote, 43, data, 2, 2, kCFRunLoopDefaultMode, &reply);
    printf("with reply %ld %s\n", (long)status, show(reply));
    reply = (CFDataRef)-1;
    status = CFMessagePortSendRequest(remote, 5, NULL, 2, 2, kCFRunLoopDefaultMode, &reply);
    printf("empty reply %ld %s\n", (long)status, reply == (CFDataRef)-1 ? "untouched" : show(reply));
    CFMessagePortSetInvalidationCallBack(local, invalid);
    CFMessagePortRef unnamed = CFMessagePortCreateLocal(NULL, NULL, answer, &context, NULL);
    printf("unnamed %d %s", unnamed != NULL, show(CFMessagePortGetName(unnamed)));
    CFStringRef later = CFStringCreateWithFormat(NULL, NULL, CFSTR("org.s32.later.%d"), getpid());
    Boolean named = CFMessagePortSetName(unnamed, later);
    printf(" named %d %d reachable %d\n", named, CFEqual(CFMessagePortGetName(unnamed), later), CFMessagePortCreateRemote(NULL, later) != NULL);
    CFMessagePortInvalidate(local);
    printf("after: valid %d\n", CFMessagePortIsValid(local));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("remote valid %d sending %ld\n", CFMessagePortIsValid(remote), (long)CFMessagePortSendRequest(remote, 1, data, 0.2, 0, NULL, NULL));
}

static void machs(void)
{
    CFMachPortRef p = CFMachPortCreate(NULL, NULL, NULL, NULL);
    printf("mach port %d valid %d", p != NULL, CFMachPortIsValid(p));
    CFMachPortInvalidate(p);
    printf(" after %d\n", CFMachPortIsValid(p));
    int fds[2];
    pipe(fds);
    CFFileDescriptorRef f = CFFileDescriptorCreate(NULL, fds[0], true, (CFFileDescriptorCallBack)performed, NULL);
    CFFileDescriptorEnableCallBacks(f, kCFFileDescriptorReadCallBack);
    CFFileDescriptorDisableCallBacks(f, kCFFileDescriptorReadCallBack);
    printf("descriptor valid %d same %d", CFFileDescriptorIsValid(f), CFFileDescriptorGetNativeDescriptor(f) == fds[0]);
    CFFileDescriptorInvalidate(f);
    printf(" after %d closed %d\n", CFFileDescriptorIsValid(f), fcntl(fds[0], F_GETFD) < 0);
}

static void noted(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef info)
{
    printf("note %s to %ld object %s info %s\n", show(name), (long)observer, show(object), show(info));
    ++bytes_read;
}

static void notes(void)
{
    CFNotificationCenterRef local = CFNotificationCenterGetLocalCenter(), darwin = CFNotificationCenterGetDarwinNotifyCenter();
    printf("darwin centre %d its type %d not the local %d\n", darwin != NULL, CFGetTypeID(darwin) == CFNotificationCenterGetTypeID(), darwin != local);
    CFNotificationCenterAddObserver(local, (void *)1, noted, CFSTR("a"), NULL, kCFNotificationDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)1, noted, CFSTR("b"), NULL, kCFNotificationDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)2, noted, CFSTR("a"), CFSTR("sender"), kCFNotificationDeliverImmediately);
    const void *key = CFSTR("k"), *value = CFSTR("v");
    CFDictionaryRef info = CFDictionaryCreate(NULL, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNotificationCenterPostNotificationWithOptions(local, CFSTR("b"), CFSTR("sender"), info, kCFNotificationPostToAllSessions);
    CFNotificationCenterPostNotificationWithOptions(local, CFSTR("a"), CFSTR("nobody"), info, 0);
    CFNotificationCenterRemoveEveryObserver(local, (void *)1);
    printf("removed every observer 1\n");
    CFNotificationCenterPostNotificationWithOptions(local, CFSTR("b"), NULL, NULL, 0);
    CFNotificationCenterPostNotificationWithOptions(local, CFSTR("a"), CFSTR("sender"), NULL, 0);
    CFStringRef name = CFStringCreateWithFormat(NULL, NULL, CFSTR("org.s32.%d"), getpid());
    CFNotificationCenterAddObserver(darwin, (void *)3, (CFNotificationCallback)performed, name, NULL, 0);
    CFNotificationCenterRemoveEveryObserver(darwin, (void *)3);
}

static void streams(void)
{
    CFReadStreamRef in = NULL;
    CFWriteStreamRef out = NULL;
    CFStreamCreateBoundPair(NULL, &in, &out, 16);
    printf("pair %d %d open %d %d", in != NULL, out != NULL, CFReadStreamOpen(in), CFWriteStreamOpen(out));
    CFIndex wrote = CFWriteStreamWrite(out, (const UInt8 *)"0123456789abcdefghij", 20);
    printf(" wrote %ld can write %d", (long)wrote, CFWriteStreamCanAcceptBytes(out));
    UInt8 buffer[32] = {0};
    CFIndex read = CFReadStreamRead(in, buffer, 10);
    printf(" read %ld %s", (long)read, buffer);
    CFWriteStreamClose(out);
    read = CFReadStreamRead(in, buffer, 32);
    printf(" rest %ld", (long)read);
    read = CFReadStreamRead(in, buffer, 32);
    printf(" end %ld status %ld\n", (long)read, (long)CFReadStreamGetStatus(in));
    for (int kind = 0; kind < 3; ++kind) {
        for (CFIndex most = 0; most < 5; most += 4) {
            char path[] = "/tmp/s32buffer.XXXXXX";
            CFReadStreamRef s = NULL;
            if (kind == 0) s = CFReadStreamCreateWithBytesNoCopy(NULL, (const UInt8 *)"in memory", 9, kCFAllocatorNull);
            else if (kind == 1) {
                int fd = mkstemp(path);
                write(fd, "in a file", 9);
                close(fd);
                s = CFReadStreamCreateWithFile(NULL, CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false));
            } else {
                CFStreamCreateBoundPair(NULL, &s, &out, 16);
                CFWriteStreamOpen(out);
                CFWriteStreamWrite(out, (const UInt8 *)"in a pair", 9);
                CFWriteStreamClose(out);
            }
            CFReadStreamOpen(s);
            printf("%s at most %ld:", kind == 0 ? "memory" : kind == 1 ? "file" : "pair", (long)most);
            for (int k = 0; k < 4; ++k) {
                CFIndex got = -7;
                const UInt8 *p = CFReadStreamGetBuffer(s, most, &got);
                printf(" %s %ld '%.*s'", p ? "buffer" : "NULL", (long)got, p && got > 0 ? (int)got : 0, p && got > 0 ? (const char *)p : "");
            }
            memset(buffer, 0, sizeof(buffer));
            read = CFReadStreamRead(s, buffer, 20);
            printf(" then read %ld '%s'\n", (long)read, buffer);
            if (kind == 1) unlink(path);
        }
    }
    CFWriteStreamRef bad = CFWriteStreamCreateWithFile(NULL, CFURLCreateWithFileSystemPath(NULL, CFSTR("/no/such/folder/file"), kCFURLPOSIXPathStyle, false));
    Boolean opened = CFWriteStreamOpen(bad);
    CFStreamError error = CFWriteStreamGetError(bad);
    printf("bad path open %d error %ld %ld", opened, (long)error.domain, (long)error.error);
    CFReadStreamRef bad2 = CFReadStreamCreateWithFile(NULL, CFURLCreateWithFileSystemPath(NULL, CFSTR("/no/such/folder/file"), kCFURLPOSIXPathStyle, false));
    opened = CFReadStreamOpen(bad2);
    error = CFReadStreamGetError(bad2);
    printf(" reading %d error %ld %ld\n", opened, (long)error.domain, (long)error.error);
}

struct thing { const void *table; CFUUIDRef factory; int count; };
static void *factory(CFAllocatorRef allocator, CFUUIDRef type) { printf("factory called\n"); return (void *)"made"; }
static void gone(void *data) { printf("instance gone %s\n", (const char *)data); }
static Boolean interface(CFPlugInInstanceRef instance, CFStringRef name, void **table) { *table = (void *)name; return CFEqual(name, CFSTR("known")); }

static void plug_ins(void)
{
    CFUUIDRef made = CFUUIDCreateFromString(NULL, CFSTR("11111111-2222-3333-4444-555555555555")), type = CFUUIDCreateFromString(NULL, CFSTR("AAAAAAAA-2222-3333-4444-555555555555"));
    printf("factories before %s", show(CFPlugInFindFactoriesForPlugInType(type)));
    Boolean ok = CFPlugInRegisterFactoryFunction(made, factory);
    printf(" registered %d type %d", ok, CFPlugInRegisterPlugInType(made, type));
    printf(" found %ld", (long)CFArrayGetCount(CFPlugInFindFactoriesForPlugInType(type)));
    void *instance = CFPlugInInstanceCreate(NULL, made, type);
    printf("instance %s\n", instance ? (const char *)instance : "none");
    CFPlugInAddInstanceForFactory(made);
    CFPlugInRemoveInstanceForFactory(made);
    CFPlugInInstanceRef old = CFPlugInInstanceCreateWithInstanceDataSize(NULL, 8, gone, CFSTR("11111111-2222-3333-4444-555555555555"), interface);
    strcpy(CFPlugInInstanceGetInstanceData(old), "data");
    void *table = NULL, *unknown = NULL;
    printf("old instance");
    ok = CFPlugInInstanceGetInterfaceFunctionTable(old, CFSTR("known"), &table);
    printf(" interface %d %s", ok, show(table));
    printf(" unknown %d type %d\n", CFPlugInInstanceGetInterfaceFunctionTable(old, CFSTR("x"), &unknown), CFGetTypeID(old) == CFPlugInInstanceGetTypeID());
    CFRelease(old);
    ok = CFPlugInUnregisterPlugInType(made, type);
    CFArrayRef left = CFPlugInFindFactoriesForPlugInType(type);
    printf("type unregistered %d left %ld", ok, left ? (long)CFArrayGetCount(left) : 0L);
    printf(" factory unregistered %d\n", CFPlugInUnregisterFactory(made));
    CFBundleRef bundle = CFBundleGetMainBundle();
    printf("plug-in of the main bundle %d", CFBundleGetPlugIn(bundle) != NULL);
    char root[] = "/tmp/s32plug.XXXXXX", command[300];
    mkdtemp(root);
    snprintf(command, sizeof(command), "mkdir -p %s/A.plugin/Contents/MacOS && printf '<plist version=\"1.0\"><dict><key>CFBundleIdentifier</key><string>org.s32.a</string>"
        "<key>CFPlugInDynamicRegistration</key><string>NO</string><key>CFPlugInFactories</key><dict/><key>CFPlugInTypes</key><dict/></dict></plist>' > %s/A.plugin/Contents/Info.plist", root, root);
    system(command);
    snprintf(command, sizeof(command), "%s/A.plugin", root);
    CFPlugInRef p = CFPlugInCreate(NULL, CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)command, (CFIndex)strlen(command), true));
    printf(" made %d", p != NULL);
    if (p) {
        printf(" bundle %s on demand %d", show(CFBundleGetIdentifier(CFPlugInGetBundle(p))), CFPlugInIsLoadOnDemand(p));
        CFPlugInSetLoadOnDemand(p, true);
        printf(" set %d", CFPlugInIsLoadOnDemand(p));
        CFArrayRef in = CFPlugInFindFactoriesForPlugInTypeInPlugIn(type, p);
        printf(" factories in it %ld by name %d", in ? (long)CFArrayGetCount(in) : 0L, CFPlugInRegisterFactoryFunctionByName(made, p, CFSTR("NoFunction")));
    }
    printf("\n");
    snprintf(command, sizeof(command), "rm -rf %s", root);
    system(command);
}

static int depth;
static void *xml_create(CFXMLParserRef parser, CFXMLNodeRef node, void *info)
{
    printf("%*s%ld '%s' line %ld", depth * 2, "", (long)CFXMLNodeGetTypeCode(node), show(CFXMLNodeGetString(node)), (long)CFXMLParserGetLineNumber(parser));
    printf(" parser status %ld\n", (long)CFXMLParserGetStatusCode(parser));
    if (CFEqual(CFXMLNodeGetString(node), CFSTR("stop"))) CFXMLParserAbort(parser, kCFXMLErrorMalformedStartTag, CFSTR("asked to stop"));
    ++depth;
    return (void *)1;
}
static void xml_child(CFXMLParserRef parser, void *parent, void *child, void *info) {}
static void xml_end(CFXMLParserRef parser, void *node, void *info) { --depth; }
static Boolean xml_error(CFXMLParserRef parser, CFXMLParserStatusCode error, void *info) { printf("error %ld\n", (long)error); return false; }

static void xml(void)
{
    const char *texts[] = {"<?xml version=\"1.0\"?>\n<game>\n<level n=\"1\">one</level>\n</game>", "<game>\n\n<bad></game>", "<game>\n<stop/>\n<more/></game>"};
    for (int k = 0; k < 3; ++k) {
        CFXMLParserCallBacks callbacks = {0, xml_create, xml_child, xml_end, NULL, xml_error};
        CFDataRef data = CFDataCreate(NULL, (const UInt8 *)texts[k], (CFIndex)strlen(texts[k]));
        CFXMLParserRef p = CFXMLParserCreate(NULL, data, NULL, kCFXMLParserSkipWhitespace, kCFXMLNodeCurrentVersion, &callbacks, NULL);
        depth = 0;
        Boolean ok = CFXMLParserParse(p);
        printf("parsed %d status %ld line %ld at %ld source %s", ok, (long)CFXMLParserGetStatusCode(p), (long)CFXMLParserGetLineNumber(p), (long)CFXMLParserGetLocation(p), show(CFXMLParserGetSourceURL(p)));
        printf(" says %s\n", ok ? "nothing" : show(CFXMLParserCopyErrorDescription(p)));
    }
    char path[] = "/tmp/s32xml.XXXXXX";
    int fd = mkstemp(path);
    write(fd, texts[0], strlen(texts[0]));
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFXMLTreeRef tree = CFXMLTreeCreateWithDataFromURL(NULL, url, kCFXMLParserSkipWhitespace, kCFXMLNodeCurrentVersion);
    printf("tree from URL %d children %ld", tree != NULL, tree ? (long)CFTreeGetChildCount(tree) : -1L);
    CFXMLParserCallBacks callbacks = {0, xml_create, xml_child, xml_end, NULL, xml_error};
    CFXMLParserRef p = CFXMLParserCreateWithDataFromURL(NULL, url, kCFXMLParserSkipWhitespace, kCFXMLNodeCurrentVersion, &callbacks, NULL);
    printf(" parser from URL %d source same %d\n", p != NULL, p && CFEqual(CFXMLParserGetSourceURL(p), url));
    unlink(path);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    observers();
    timers();
    sockets();
    ports();
    machs();
    notes();
    streams();
    plug_ins();
    xml();
    return 0;
}
