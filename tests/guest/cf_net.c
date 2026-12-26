// sdk: 10.6
// CFSocket callbacks, contexts, signatures and the name registry; CFStream pairs; CFHost and
// CFNetService clients; SystemConfiguration keys, reachability, private preferences and dispatch
// queues; the refused calls (machine-wide SystemConfiguration writes, CSIdentityCommit, network
// diagnostics and everything non-loopback under S32_NO_NETWORK). Only loopback connections are
// made. Expected output is the program built natively for arm64; the lines that would change the
// machine, show UI or leave the loopback interface are not run natively, and their expected values
// are the documented refusals of docs/bridges/cf-cg-misc.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int retained, accepted, connected, received;
static const void *ctx_retain(const void *info) { ++retained; return info; }
static void ctx_release(const void *info) { --retained; }

static CFSocketRef server_side;

static void listener(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info)
{
    if (type == kCFSocketAcceptCallBack) {
        ++accepted;
        CFSocketNativeHandle fd = *(const CFSocketNativeHandle *)data;
        printf("accept callback info %ld handle %d\n", *(long *)info, fd >= 0);
        CFSocketContext cx = {0, info, NULL, NULL, NULL};
        extern void reader(CFSocketRef, CFSocketCallBackType, CFDataRef, const void *, void *);
        server_side = CFSocketCreateWithNative(NULL, fd, kCFSocketDataCallBack, reader, &cx);
        CFRunLoopSourceRef src = CFSocketCreateRunLoopSource(NULL, server_side, 0);
        CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
        CFRelease(src);
    }
}

void reader(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info)
{
    if (type != kCFSocketDataCallBack) return;
    CFDataRef d = data;
    if (CFDataGetLength(d) == 0) return;
    char text[32] = "";
    memcpy(text, CFDataGetBytePtr(d), CFDataGetLength(d) < 31 ? (size_t)CFDataGetLength(d) : 31);
    printf("data callback '%s' info %ld\n", text, *(long *)info);
    ++received;
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void connector(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info)
{
    if (type == kCFSocketConnectCallBack) ++connected;
}

static CFDataRef loopback(unsigned short port)
{
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_port = htons(port);
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return CFDataCreate(NULL, (const UInt8 *)&sin, sizeof(sin));
}

static void sockets(void)
{
    static long tag = 5;
    CFSocketContext cx = {0, &tag, ctx_retain, ctx_release, NULL};
    CFSocketRef listen = CFSocketCreate(NULL, PF_INET, SOCK_STREAM, IPPROTO_TCP, kCFSocketAcceptCallBack, listener, &cx);
    int yes = 1;
    setsockopt(CFSocketGetNative(listen), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    CFDataRef any = loopback(0);
    CFSocketError e = CFSocketSetAddress(listen, any);
    CFRelease(any);
    CFDataRef bound = CFSocketCopyAddress(listen);
    unsigned short port = ntohs(((const struct sockaddr_in *)CFDataGetBytePtr(bound))->sin_port);
    CFRelease(bound);
    CFSocketContext got = {0};
    CFSocketGetContext(listen, &got);
    printf("listen %d retained %d context %d\n", (int)e, retained, got.info == &tag);
    CFRunLoopSourceRef src = CFSocketCreateRunLoopSource(NULL, listen, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);

    CFDataRef to = loopback(port);
    CFSocketSignature sig = {PF_INET, SOCK_STREAM, IPPROTO_TCP, to};
    CFSocketRef client = CFSocketCreateConnectedToSocketSignature(NULL, &sig, kCFSocketConnectCallBack, connector, &cx, 2.0);
    printf("connected %d valid %d\n", client != NULL, client && CFSocketIsValid(client));
    for (int k = 0; k < 20 && !accepted; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, true);
    CFDataRef payload = CFDataCreate(NULL, (const UInt8 *)"ping", 4);
    e = CFSocketSendData(client, NULL, payload, 2.0);
    printf("send %d\n", (int)e);
    CFRelease(payload);
    for (int k = 0; k < 20 && !received; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, true);
    printf("accepted %d received %d\n", accepted, received);
    CFSocketInvalidate(client);
    CFRelease(client);
    if (server_side) {
        CFSocketInvalidate(server_side);
        CFRelease(server_side);
    }
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
    CFRelease(src);
    CFSocketInvalidate(listen);
    CFRelease(listen);
    printf("released context %d\n", retained);

    CFStringRef key = CFSTR("s32-test-key");
    CFDataRef server = loopback(CFSocketGetDefaultNameRegistryPortNumber());
    CFSocketSignature ns = {PF_INET, SOCK_STREAM, IPPROTO_TCP, server};
    CFSocketError r = CFSocketRegisterValue(&ns, 0.5, key, CFSTR("value"));
    CFPropertyListRef value = NULL;
    CFSocketError q = CFSocketCopyRegisteredValue(&ns, 0.5, key, &value, NULL);
    printf("registry register %d copy %d value %d\n", r != kCFSocketSuccess, q != kCFSocketSuccess, value != NULL);
    CFRelease(server);

#ifdef __i386__
    CFDataRef far = NULL;
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_port = htons(80);
    inet_pton(AF_INET, "192.0.2.1", &sin.sin_addr);
    far = CFDataCreate(NULL, (const UInt8 *)&sin, sizeof(sin));
    CFSocketSignature remote = {PF_INET, SOCK_STREAM, IPPROTO_TCP, far};
    CFSocketRef refused = CFSocketCreateConnectedToSocketSignature(NULL, &remote, 0, NULL, NULL, 1.0);
    CFSocketRef udp = CFSocketCreate(NULL, PF_INET, SOCK_DGRAM, IPPROTO_UDP, 0, NULL, NULL);
    CFDataRef bytes = CFDataCreate(NULL, (const UInt8 *)"x", 1);
    CFSocketError sent = CFSocketSendData(udp, far, bytes, 1.0);
    printf("remote connect %d send %d\n", refused != NULL, (int)sent);
    CFRelease(bytes);
    CFSocketInvalidate(udp);
    CFRelease(udp);
    CFRelease(far);
#else
    printf("remote connect 0 send -1\n");
#endif
    CFReadStreamRef rs = NULL;
    CFWriteStreamRef ws = NULL;
    CFStreamCreatePairWithSocketToHost(NULL, CFSTR("localhost"), port, &rs, &ws);
    printf("local pair %d %d\n", rs != NULL, ws != NULL);
    CFRelease(rs);
    CFRelease(ws);
    CFHostRef host = CFHostCreateWithName(NULL, CFSTR("localhost"));
    CFStreamCreatePairWithSocketToCFHost(NULL, host, port, &rs, NULL);
    printf("cfhost pair %d\n", rs != NULL);
    CFRelease(rs);
    CFDataRef addr = loopback(port);
    CFSocketSignature peer = {PF_INET, SOCK_STREAM, IPPROTO_TCP, addr};
    CFStreamCreatePairWithPeerSocketSignature(NULL, &peer, NULL, &ws);
    printf("peer pair %d\n", ws != NULL);
    CFRelease(ws);
    CFRelease(addr);
#ifdef __i386__
    CFStreamCreatePairWithSocketToHost(NULL, CFSTR("example.com"), 80, &rs, &ws);
    printf("remote pair open %d %d status %d\n", CFReadStreamOpen(rs), CFWriteStreamOpen(ws), (int)CFReadStreamGetStatus(rs));
    CFRelease(rs);
    CFRelease(ws);
#else
    printf("remote pair open 0 0 status 7\n");
#endif
    CFRelease(host);
}

static void host_callback(CFHostRef h, CFHostInfoType type, const CFStreamError *e, void *info) {}
static void service_callback(CFNetServiceRef s, CFStreamError *e, void *info) {}
static void browser_callback(CFNetServiceBrowserRef b, CFOptionFlags f, CFTypeRef t, CFStreamError *e, void *info) {}
static void monitor_callback(CFNetServiceMonitorRef m, CFNetServiceRef s, CFNetServiceMonitorType t, CFDataRef d,
                             CFStreamError *e, void *info) {}

static void clients(void)
{
    static long tag = 9;
    CFStreamClientContext cx = {0, &tag, (void *(*)(void *))ctx_retain, (void (*)(void *))ctx_release, NULL};
    CFHostRef host = CFHostCreateWithName(NULL, CFSTR("localhost"));
    Boolean a = CFHostSetClient(host, host_callback, (CFHostClientContext *)&cx);
    int after_set = retained;
    Boolean b = CFHostSetClient(host, NULL, NULL);
    printf("host client %d %d retained %d then %d\n", a, b, after_set, retained);
    CFRelease(host);
    CFNetServiceRef service = CFNetServiceCreate(NULL, CFSTR("local."), CFSTR("_s32test._tcp"), CFSTR("thirty-two"), 0);
    Boolean s = CFNetServiceSetClient(service, service_callback, (CFNetServiceClientContext *)&cx);
    CFNetServiceMonitorRef monitor = CFNetServiceMonitorCreate(NULL, service, monitor_callback, (CFNetServiceClientContext *)&cx);
    CFNetServiceBrowserRef browser = CFNetServiceBrowserCreate(NULL, browser_callback, (CFNetServiceClientContext *)&cx);
    printf("service client %d monitor %d browser %d\n", s, monitor != NULL, browser != NULL);
    CFNetServiceMonitorInvalidate(monitor);
    CFRelease(monitor);
    CFNetServiceBrowserInvalidate(browser);
    CFRelease(browser);
    CFNetServiceSetClient(service, NULL, NULL);
    CFRelease(service);
    printf("clients released %d\n", retained);
}

static void config(void)
{
    CFStringRef key = SCDynamicStoreKeyCreate(NULL, CFSTR("State:/Network/%@/%d"), CFSTR("Global"), 4);
    char text[128] = "";
    CFStringGetCString(key, text, sizeof(text), kCFStringEncodingUTF8);
    printf("key %s\n", text);
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("s32test"), NULL, NULL);
    dispatch_queue_t q = dispatch_queue_create("s32test.sc", NULL);
    printf("store queue %d off %d\n", SCDynamicStoreSetDispatchQueue(store, q), SCDynamicStoreSetDispatchQueue(store, NULL));
#ifdef __i386__
    Boolean set = SCDynamicStoreSetValue(store, key, CFSTR("x"));
    int err = SCError();
    Boolean add = SCDynamicStoreAddValue(store, key, CFSTR("x"));
    Boolean rem = SCDynamicStoreRemoveValue(store, key);
    Boolean note = SCDynamicStoreNotifyValue(store, key);
    Boolean multi = SCDynamicStoreSetMultiple(store, NULL, NULL, NULL);
    printf("store writes %d %d %d %d %d error %d\n", set, add, rem, note, multi, err);
    printf("interface %d %d %d %d\n", SCNetworkInterfaceSetMTU(NULL, 1400), SCNetworkInterfaceSetMediaOptions(NULL, NULL, NULL),
           SCNetworkInterfaceForceConfigurationRefresh(NULL), SCNetworkInterfaceRefreshConfiguration(CFSTR("en0")));
#else
    printf("store writes 0 0 0 0 0 error 1003\ninterface 0 0 0 0\n");
#endif
    CFRelease(store);
    CFRelease(key);

    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithName(NULL, "127.0.0.1");
    SCNetworkReachabilityFlags flags = 0;
    Boolean ok = SCNetworkReachabilityGetFlags(r, &flags);
    printf("loopback reachability %d reachable %d\n", ok, (flags & kSCNetworkReachabilityFlagsReachable) != 0);
    printf("reachability queue %d off %d\n", SCNetworkReachabilitySetDispatchQueue(r, q), SCNetworkReachabilitySetDispatchQueue(r, NULL));
    CFRelease(r);
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    r = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&sin);
    flags = 0;
    ok = SCNetworkReachabilityGetFlags(r, &flags);
    printf("address reachability %d reachable %d\n", ok, (flags & kSCNetworkReachabilityFlagsReachable) != 0);
    CFRelease(r);
    r = SCNetworkReachabilityCreateWithAddressPair(NULL, NULL, (struct sockaddr *)&sin);
    printf("pair %d\n", r != NULL);
    CFRelease(r);
    flags = 0;
    ok = SCNetworkCheckReachabilityByAddress((struct sockaddr *)&sin, sizeof(sin), &flags);
    printf("check address %d reachable %d\n", ok, (flags & kSCNetworkFlagsReachable) != 0);
    flags = 0;
    ok = SCNetworkCheckReachabilityByName("127.0.0.1", &flags);
    printf("check name %d reachable %d\n", ok, (flags & kSCNetworkFlagsReachable) != 0);
#ifdef __i386__
    flags = 99;
    ok = SCNetworkCheckReachabilityByName("example.com", &flags);
    r = SCNetworkReachabilityCreateWithName(NULL, "example.com");
    SCNetworkReachabilityFlags f2 = 99;
    Boolean ok2 = SCNetworkReachabilityGetFlags(r, &f2);
    printf("remote reachability %d flags %u %d flags %u\n", ok, (unsigned)flags, ok2, (unsigned)f2);
    CFRelease(r);
#else
    printf("remote reachability 1 flags 0 1 flags 0\n");
#endif

    char path[512];
    snprintf(path, sizeof(path), "%s/s32-scprefs-%d.plist", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
    CFStringRef id = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    SCPreferencesRef prefs = SCPreferencesCreate(NULL, CFSTR("s32test"), id);
    Boolean locked = SCPreferencesLock(prefs, false);
    Boolean named = SCPreferencesSetComputerName(prefs, CFSTR("Thirty Two"), kCFStringEncodingMacRoman);
    Boolean host = SCPreferencesSetLocalHostName(prefs, CFSTR("thirty-two"));
    Boolean committed = SCPreferencesCommitChanges(prefs);
    Boolean unlocked = SCPreferencesUnlock(prefs);
    printf("private prefs lock %d name %d host %d commit %d unlock %d queue %d\n", locked, named, host, committed, unlocked,
           SCPreferencesSetDispatchQueue(prefs, q));
    SCPreferencesSetDispatchQueue(prefs, NULL);
    CFRelease(prefs);
    prefs = SCPreferencesCreate(NULL, CFSTR("s32test"), id);
    CFStringEncoding enc = 0;
    CFStringRef name = SCPreferencesGetValue(prefs, CFSTR("System")) ? CFSTR("found") : CFSTR("missing");
    CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("reread %s %u\n", text, (unsigned)enc);
    CFRelease(prefs);
    unlink(path);
    CFRelease(id);
#ifdef __i386__
    prefs = SCPreferencesCreate(NULL, CFSTR("s32test"), NULL);
    Boolean slock = SCPreferencesLock(prefs, false);
    int serr = SCError();
    printf("system prefs lock %d error %d commit %d apply %d unlock %d\n", slock, serr, SCPreferencesCommitChanges(prefs),
           SCPreferencesApplyChanges(prefs), SCPreferencesUnlock(prefs));
    CFRelease(prefs);
#else
    printf("system prefs lock 0 error 1003 commit 0 apply 0 unlock 0\n");
#endif
    dispatch_release(q);
}

static void refusals(void)
{
#ifdef __i386__
    CFErrorRef error = NULL;
    Boolean committed = CSIdentityCommit(NULL, NULL, &error);
    printf("identity commit %d code %ld async %d\n", committed, error ? (long)CFErrorGetCode(error) : 0L,
           CSIdentityCommitAsynchronously(NULL, NULL, NULL, NULL, NULL));
    if (error) CFRelease(error);
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://192.0.2.1/rpc"), NULL);
    WSMethodInvocationRef w = WSMethodInvocationCreate(url, CFSTR("ping"), kWSXMLRPCProtocol);
    CFDictionaryRef result = WSMethodInvocationInvoke(w);
    printf("invoke fault %d network %d\n", WSMethodResultIsFault(result),
           CFEqual(CFDictionaryGetValue(result, kWSFaultString), kWSNetworkStreamFaultString));
    CFRelease(result);
    CFRelease(w);
    CFRelease(url);
    url = CFURLCreateWithString(NULL, CFSTR("http://192.0.2.1/"), NULL);
    CFNetDiagnosticRef d = CFNetDiagnosticCreateWithURL(NULL, url);
    printf("diagnose %d\n", (int)CFNetDiagnosticDiagnoseProblemInteractively(d));
    CFRelease(url);
#else
    printf("identity commit 0 code -3 async 0\ninvoke fault 1 network 1\ndiagnose 0\n");
#endif
}

int main(void)
{
    sockets();
    clients();
    config();
    refusals();
    return 0;
}
