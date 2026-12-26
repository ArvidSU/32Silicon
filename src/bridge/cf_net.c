#include "cf.h"
#include "cfm.h"
#include "longtail.h"
#include "window.h"
#include "../log.h"
#include "../record.h"

#include <CoreServices/CoreServices.h>
#include <SystemConfiguration/DHCPClientPreferences.h>
#include <SystemConfiguration/SCDynamicStoreCopyDHCPInfo.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#define W(v) ((uint32_t)(uintptr_t)(v))
#define ALLOC(i) cf_allocator_in(A(c, i))

static void *obj(struct gcall *c, unsigned i)
{
    const void *o = CFA(c, i);
    if (!o && A(c, i)) s32_warn("%s: argument %u (0x%08x) is not a CoreFoundation object", bridge_current_name(c), i, A(c, i));
    return (void *)(uintptr_t)o;
}

struct client {
    uint32_t callback;
    uint32_t context[5];
    int references;
};

static const void *client_retain(const void *info)
{
    struct client *k = (struct client *)info;
    if (__atomic_add_fetch(&k->references, 1, __ATOMIC_ACQ_REL) == 1 && k->context[2]) {
        const uint32_t args[] = {k->context[1]};
        k->context[1] = (uint32_t)cpu_call(k->context[2], args, 1);
    }
    return info;
}

static void client_release(const void *info)
{
    struct client *k = (struct client *)info;
    if (__atomic_sub_fetch(&k->references, 1, __ATOMIC_ACQ_REL) > 0) return;
    if (k->context[3]) {
        const uint32_t args[] = {k->context[1]};
        cpu_call(k->context[3], args, 1);
    }
    free(k);
}

static CFStringRef client_describe(const void *info)
{
    const struct client *k = info;
    const uint32_t args[] = {k->context[1]};
    return s32_cf_from_guest((uint32_t)cpu_call(k->context[4], args, 1));
}

static struct client *client_new(uint32_t callback, uint32_t context)
{
    struct client *k = calloc(1, sizeof(*k));
    if (!k) s32_fatal("out of memory in the CFNetwork bridge");
    k->callback = callback;
    if (context)
        for (int i = 0; i < 5; ++i) k->context[i] = gr32(context + 4 * (uint32_t)i);
    return k;
}

static void client_done(struct client *k)
{
    if (!__atomic_load_n(&k->references, __ATOMIC_ACQUIRE)) free(k);
}

static CFStreamClientContext host_context(struct client *k)
{
    return (CFStreamClientContext){0, k, (void *(*)(void *))client_retain, (void (*)(void *))client_release,
                                   k->context[4] ? (CFStringRef(*)(void *))client_describe : NULL};
}

static uint32_t guest_error(const CFStreamError *e, uint32_t *scratch)
{
    if (!e) return 0;
    *scratch = gcalloc(1, 8);
    gw32(*scratch, (uint32_t)(int32_t)e->domain);
    gw32(*scratch + 4, (uint32_t)e->error);
    return *scratch;
}

static void error_back(uint32_t scratch, CFStreamError *e)
{
    if (!scratch) return;
    if (e) {
        e->domain = (int32_t)gr32(scratch);
        e->error = (SInt32)gr32(scratch + 4);
    }
    gfree(scratch);
}

static void host_client(CFHostRef host, CFHostInfoType type, const CFStreamError *error, void *info)
{
    struct client *k = info;
    uint32_t e = 0;
    const uint32_t args[] = {s32_cf_to_guest(host), (uint32_t)type, guest_error(error, &e), k->context[1]};
    cpu_call(k->callback, args, 4);
    error_back(e, NULL);
}

BRIDGE(b_CFHostSetClient)
{
    CFHostRef host = obj(c, 0);
    if (!host) {
        RBOOL(c, 0);
        return;
    }
    if (!A(c, 1)) {
        RBOOL(c, CFHostSetClient(host, NULL, NULL));
        return;
    }
    struct client *k = client_new(A(c, 1), A(c, 2));
    CFStreamClientContext cx = host_context(k);
    Boolean ok = CFHostSetClient(host, host_client, (CFHostClientContext *)&cx);
    client_done(k);
    RBOOL(c, ok);
}

static void service_client(CFNetServiceRef service, CFStreamError *error, void *info)
{
    struct client *k = info;
    uint32_t e = 0;
    const uint32_t args[] = {s32_cf_to_guest(service), guest_error(error, &e), k->context[1]};
    cpu_call(k->callback, args, 3);
    error_back(e, error);
}

BRIDGE(b_CFNetServiceSetClient)
{
    CFNetServiceRef service = obj(c, 0);
    if (!service) {
        RBOOL(c, 0);
        return;
    }
    if (!A(c, 1)) {
        RBOOL(c, CFNetServiceSetClient(service, NULL, NULL));
        return;
    }
    struct client *k = client_new(A(c, 1), A(c, 2));
    CFStreamClientContext cx = host_context(k);
    Boolean ok = CFNetServiceSetClient(service, service_client, (CFNetServiceClientContext *)&cx);
    client_done(k);
    RBOOL(c, ok);
}

static void browser_client(CFNetServiceBrowserRef browser, CFOptionFlags flags, CFTypeRef found, CFStreamError *error, void *info)
{
    struct client *k = info;
    uint32_t e = 0;
    const uint32_t args[] = {s32_cf_to_guest(browser), (uint32_t)flags, s32_cf_to_guest(found), guest_error(error, &e),
                             k->context[1]};
    cpu_call(k->callback, args, 5);
    error_back(e, error);
}

BRIDGE(b_CFNetServiceBrowserCreate)
{
    if (!A(c, 1)) {
        R32(c, 0);
        return;
    }
    struct client *k = client_new(A(c, 1), A(c, 2));
    CFStreamClientContext cx = host_context(k);
    CFNetServiceBrowserRef browser = CFNetServiceBrowserCreate(ALLOC(0), browser_client, (CFNetServiceClientContext *)&cx);
    client_done(k);
    RGIVE(c, browser);
}

static void monitor_client(CFNetServiceMonitorRef monitor, CFNetServiceRef service, CFNetServiceMonitorType type,
                           CFDataRef data, CFStreamError *error, void *info)
{
    struct client *k = info;
    uint32_t e = 0;
    const uint32_t args[] = {s32_cf_to_guest(monitor), s32_cf_to_guest(service), (uint32_t)type, s32_cf_to_guest(data),
                             guest_error(error, &e), k->context[1]};
    cpu_call(k->callback, args, 6);
    error_back(e, error);
}

BRIDGE(b_CFNetServiceMonitorCreate)
{
    CFNetServiceRef service = obj(c, 1);
    if (!service || !A(c, 2)) {
        R32(c, 0);
        return;
    }
    struct client *k = client_new(A(c, 2), A(c, 3));
    CFStreamClientContext cx = host_context(k);
    CFNetServiceMonitorRef monitor = CFNetServiceMonitorCreate(ALLOC(0), service, monitor_client, (CFNetServiceClientContext *)&cx);
    client_done(k);
    RGIVE(c, monitor);
}

BRIDGE(b_CFNetDiagnosticDiagnoseProblemInteractively)
{
    CFNetDiagnosticRef details = A(c, 0) && handle_is(A(c, 0)) ? handle_host(A(c, 0)) : NULL;
    if (s32_headless()) {
        s32_record_alert("Network Diagnostics", "");
        s32_warn("CFNetDiagnosticDiagnoseProblemInteractively: headless, the diagnostics window is not shown");
        R32(c, kCFNetDiagnosticNoErr);
        return;
    }
    R32(c, details ? (uint32_t)CFNetDiagnosticDiagnoseProblemInteractively(details) : (uint32_t)kCFNetDiagnosticErr);
}

struct sock {
    uint32_t callout;
    uint32_t context[5];
    int references;
    CFSocketRef socket;
    struct sock *next;
};

static struct sock *sockets;
static pthread_mutex_t sock_lock = PTHREAD_MUTEX_INITIALIZER;

static const void *sock_retain(const void *info)
{
    struct sock *r = (struct sock *)info;
    if (__atomic_add_fetch(&r->references, 1, __ATOMIC_ACQ_REL) == 1 && r->context[2]) {
        const uint32_t args[] = {r->context[1]};
        r->context[1] = (uint32_t)cpu_call(r->context[2], args, 1);
    }
    return info;
}

static void sock_release(const void *info)
{
    struct sock *r = (struct sock *)info;
    if (__atomic_sub_fetch(&r->references, 1, __ATOMIC_ACQ_REL) > 0) return;
    if (r->context[3]) {
        const uint32_t args[] = {r->context[1]};
        cpu_call(r->context[3], args, 1);
    }
    pthread_mutex_lock(&sock_lock);
    for (struct sock **link = &sockets; *link; link = &(*link)->next)
        if (*link == r) {
            *link = r->next;
            break;
        }
    pthread_mutex_unlock(&sock_lock);
    free(r);
}

static CFStringRef sock_describe(const void *info)
{
    const struct sock *r = info;
    const uint32_t args[] = {r->context[1]};
    return s32_cf_from_guest((uint32_t)cpu_call(r->context[4], args, 1));
}

static void sock_callout(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info)
{
    struct sock *r = info;
    if (!r->callout) return;
    uint32_t value = 0, scratch = 0;
    if (type == kCFSocketDataCallBack) {
        value = s32_cf_to_guest(data);
    } else if ((type == kCFSocketAcceptCallBack || type == kCFSocketConnectCallBack) && data) {
        scratch = value = gcalloc(1, 4);
        gw32(scratch, *(const uint32_t *)data);
    }
    const uint32_t args[] = {s32_cf_to_guest(s), (uint32_t)type, s32_cf_to_guest(address), value, r->context[1]};
    cpu_call(r->callout, args, 5);
    if (scratch) gfree(scratch);
}

static struct sock *sock_of(CFSocketRef s)
{
    pthread_mutex_lock(&sock_lock);
    struct sock *r = sockets;
    while (r && r->socket != s) r = r->next;
    pthread_mutex_unlock(&sock_lock);
    return r;
}

static struct sock *sock_new(uint32_t callout, uint32_t context, CFSocketContext *cx)
{
    struct sock *r = calloc(1, sizeof(*r));
    r->callout = callout;
    if (context)
        for (int k = 0; k < 5; ++k) r->context[k] = gr32(context + 4 * (uint32_t)k);
    *cx = (CFSocketContext){0, r, sock_retain, sock_release, r->context[4] ? sock_describe : NULL};
    return r;
}

static uint32_t sock_adopt(struct sock *r, CFSocketRef s)
{
    if (!s || !__atomic_load_n(&r->references, __ATOMIC_ACQUIRE) || sock_of(s)) {
        if (!__atomic_load_n(&r->references, __ATOMIC_ACQUIRE)) free(r);
        return cf_give(s);
    }
    r->socket = s;
    pthread_mutex_lock(&sock_lock);
    r->next = sockets;
    sockets = r;
    pthread_mutex_unlock(&sock_lock);
    return cf_give(s);
}

static int signature_in(uint32_t g, CFSocketSignature *out)
{
    if (!g) return 0;
    out->protocolFamily = (SInt32)gr32(g);
    out->socketType = (SInt32)gr32(g + 4);
    out->protocol = (SInt32)gr32(g + 8);
    out->address = s32_cf_from_guest(gr32(g + 12));
    return 1;
}

static void signature_out(const CFSocketSignature *s, uint32_t g)
{
    if (!g) return;
    gw32(g, (uint32_t)s->protocolFamily);
    gw32(g + 4, (uint32_t)s->socketType);
    gw32(g + 8, (uint32_t)s->protocol);
    gw32(g + 12, cf_give(s->address));
}

static int address_refused(CFDataRef address)
{
    if (!s32_network_disabled() || !address) return 0;
    return !s32_sockaddr_is_loopback((const struct sockaddr *)CFDataGetBytePtr(address), (socklen_t)CFDataGetLength(address));
}

static int signature_refused(const CFSocketSignature *s)
{
    if (!s32_network_disabled()) return 0;
    if (!s->address) return 0;
    return address_refused(s->address);
}

BRIDGE(b_CFSocketCreate)
{
    CFSocketContext cx;
    struct sock *r = sock_new(A(c, 5), A(c, 6), &cx);
    CFSocketRef s = CFSocketCreate(ALLOC(0), (SInt32)A(c, 1), (SInt32)A(c, 2), (SInt32)A(c, 3), A(c, 4), sock_callout, &cx);
    R32(c, sock_adopt(r, s));
}

BRIDGE(b_CFSocketCreateWithNative)
{
    CFSocketContext cx;
    struct sock *r = sock_new(A(c, 3), A(c, 4), &cx);
    CFSocketRef s = CFSocketCreateWithNative(ALLOC(0), (CFSocketNativeHandle)A(c, 1), A(c, 2), sock_callout, &cx);
    R32(c, sock_adopt(r, s));
}

BRIDGE(b_CFSocketCreateWithSocketSignature)
{
    CFSocketSignature sig;
    if (!signature_in(A(c, 1), &sig)) {
        R32(c, 0);
        return;
    }
    CFSocketContext cx;
    struct sock *r = sock_new(A(c, 3), A(c, 4), &cx);
    CFSocketRef s = CFSocketCreateWithSocketSignature(ALLOC(0), &sig, A(c, 2), sock_callout, &cx);
    R32(c, sock_adopt(r, s));
}

BRIDGE(b_CFSocketCreateConnectedToSocketSignature)
{
    CFSocketSignature sig;
    if (!signature_in(A(c, 1), &sig) || signature_refused(&sig)) {
        if (A(c, 1)) s32_warn("CFSocketCreateConnectedToSocketSignature: the network is off (S32_NO_NETWORK)");
        R32(c, 0);
        return;
    }
    CFSocketContext cx;
    struct sock *r = sock_new(A(c, 3), A(c, 4), &cx);
    CFSocketRef s = CFSocketCreateConnectedToSocketSignature(ALLOC(0), &sig, A(c, 2), sock_callout, &cx, AD(c, 5));
    R32(c, sock_adopt(r, s));
}

BRIDGE(b_CFSocketGetContext)
{
    struct sock *r = sock_of(obj(c, 0));
    if (!A(c, 1)) return;
    for (int k = 0; k < 5; ++k) gw32(A(c, 1) + 4 * (uint32_t)k, r ? r->context[k] : 0);
    gw32(A(c, 1), 0);
}

BRIDGE(b_CFSocketConnectToAddress)
{
    CFSocketRef s = obj(c, 0);
    CFDataRef address = obj(c, 1);
    if (!s || !address) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    if (address_refused(address)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    R32(c, (uint32_t)CFSocketConnectToAddress(s, address, AD(c, 2)));
}

BRIDGE(b_CFSocketSendData)
{
    CFSocketRef s = obj(c, 0);
    CFDataRef address = obj(c, 1), data = obj(c, 2);
    if (!s || !data || address_refused(address)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    R32(c, (uint32_t)CFSocketSendData(s, address, data, AD(c, 3)));
}

static int registry_refused(const CFSocketSignature *server, int given)
{
    return given && signature_refused(server);
}

BRIDGE(b_CFSocketRegisterValue)
{
    CFSocketSignature server;
    int given = signature_in(A(c, 0), &server);
    if (registry_refused(&server, given)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    R32(c, (uint32_t)CFSocketRegisterValue(given ? &server : NULL, AD(c, 1), obj(c, 3), obj(c, 4)));
}

BRIDGE(b_CFSocketCopyRegisteredValue)
{
    CFSocketSignature server;
    int given = signature_in(A(c, 0), &server);
    if (registry_refused(&server, given)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    CFPropertyListRef value = NULL;
    CFDataRef address = NULL;
    CFSocketError e = CFSocketCopyRegisteredValue(given ? &server : NULL, AD(c, 1), obj(c, 3), A(c, 4) ? &value : NULL,
                                                  A(c, 5) ? &address : NULL);
    if (A(c, 4)) gw32(A(c, 4), cf_give(value));
    if (A(c, 5)) gw32(A(c, 5), cf_give(address));
    R32(c, (uint32_t)e);
}

BRIDGE(b_CFSocketRegisterSocketSignature)
{
    CFSocketSignature server, sig;
    int given = signature_in(A(c, 0), &server);
    if (registry_refused(&server, given) || !signature_in(A(c, 4), &sig)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    R32(c, (uint32_t)CFSocketRegisterSocketSignature(given ? &server : NULL, AD(c, 1), obj(c, 3), &sig));
}

BRIDGE(b_CFSocketCopyRegisteredSocketSignature)
{
    CFSocketSignature server, sig = {0};
    int given = signature_in(A(c, 0), &server);
    if (registry_refused(&server, given)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    CFDataRef address = NULL;
    CFSocketError e = CFSocketCopyRegisteredSocketSignature(given ? &server : NULL, AD(c, 1), obj(c, 3), &sig,
                                                            A(c, 5) ? &address : NULL);
    if (e == kCFSocketSuccess) signature_out(&sig, A(c, 4));
    if (A(c, 5)) gw32(A(c, 5), cf_give(address));
    R32(c, (uint32_t)e);
}

BRIDGE(b_CFSocketUnregister)
{
    CFSocketSignature server;
    int given = signature_in(A(c, 0), &server);
    if (registry_refused(&server, given)) {
        R32(c, (uint32_t)kCFSocketError);
        return;
    }
    R32(c, (uint32_t)CFSocketUnregister(given ? &server : NULL, AD(c, 1), obj(c, 3)));
}

static __thread int sc_override;
static __thread int sc_value;
static __thread int sc_snapshot;

static void sc_fail(int status)
{
    sc_snapshot = SCError();
    sc_value = status;
    sc_override = 1;
}

BRIDGE(b_SCError)
{
    int host = SCError();
    if (sc_override && host == sc_snapshot) {
        R32(c, (uint32_t)sc_value);
        return;
    }
    sc_override = 0;
    R32(c, (uint32_t)host);
}

static void refuse(struct gcall *c, const char *why)
{
    s32_debug("%s: refused (%s)", bridge_current_name(c), why);
    sc_fail(kSCStatusAccessError);
    RBOOL(c, 0);
}

BRIDGE(b_SCMachineWide) { refuse(c, "changes machine-wide configuration and needs privileges"); }

BRIDGE(b_SCDynamicStoreKeyCreate)
{
    CFStringRef format = obj(c, 1);
    RGIVE(c, format ? cf_format(format, c->sp + 12, NULL) : NULL);
}

BRIDGE(b_SCDynamicStoreCopyDHCPInfo) { RGIVE(c, SCDynamicStoreCopyDHCPInfo(A(c, 0) ? obj(c, 0) : NULL, A(c, 1) ? obj(c, 1) : NULL)); }

BRIDGE(b_DHCPInfoGetOptionData)
{
    CFDictionaryRef info = obj(c, 0);
    R32(c, info ? s32_cf_to_guest(DHCPInfoGetOptionData(info, (UInt8)A(c, 1))) : 0);
}

BRIDGE(b_DHCPInfoGetLeaseStartTime)
{
    CFDictionaryRef info = obj(c, 0);
    R32(c, info ? s32_cf_to_guest(DHCPInfoGetLeaseStartTime(info)) : 0);
}

BRIDGE(b_DHCPClientPreferencesCopyApplicationOptions)
{
    CFStringRef application = obj(c, 0);
    CFIndex count = 0;
    UInt8 *options = application && A(c, 1) ? DHCPClientPreferencesCopyApplicationOptions(application, &count) : NULL;
    uint32_t copy = options ? gmalloc(count > 0 ? (size_t)count : 1) : 0;
    if (copy) memcpy(g2h(copy), options, (size_t)count);
    free(options);
    if (A(c, 1)) gw32(A(c, 1), copy ? (uint32_t)count : 0);
    R32(c, copy);
}

BRIDGE(b_SCDynamicStoreSetDispatchQueue)
{
    SCDynamicStoreRef store = obj(c, 0);
    RBOOL(c, store && SCDynamicStoreSetDispatchQueue(store, s32_dispatch_queue_host(A(c, 1))));
}

BRIDGE(b_SCNetworkConnectionSetDispatchQueue)
{
    SCNetworkConnectionRef connection = obj(c, 0);
    RBOOL(c, connection && SCNetworkConnectionSetDispatchQueue(connection, s32_dispatch_queue_host(A(c, 1))));
}

BRIDGE(b_SCPreferencesSetDispatchQueue)
{
    SCPreferencesRef prefs = obj(c, 0);
    RBOOL(c, prefs && SCPreferencesSetDispatchQueue(prefs, s32_dispatch_queue_host(A(c, 1))));
}

static char refused_key, private_key, scheduled_key;

static void mark(const void *object, void *key)
{
    if (object) objc_setAssociatedObject((id)(uintptr_t)object, key, (id)(uintptr_t)kCFBooleanTrue, OBJC_ASSOCIATION_ASSIGN);
}

static int marked(const void *object, void *key)
{
    return object && objc_getAssociatedObject((id)(uintptr_t)object, key) != NULL;
}

static int name_refused(const char *name)
{
    if (!s32_network_disabled() || !name) return 0;
    struct in_addr a4;
    struct in6_addr a6;
    if (inet_pton(AF_INET, name, &a4) == 1) return (ntohl(a4.s_addr) >> 24) != 127;
    if (inet_pton(AF_INET6, name, &a6) == 1) return !IN6_IS_ADDR_LOOPBACK(&a6);
    return !s32_host_is_loopback(name);
}

static int sockaddr_refused(uint32_t g)
{
    if (!s32_network_disabled() || !g) return 0;
    const struct sockaddr *a = g2h(g);
    return !s32_sockaddr_is_loopback(a, a->sa_len ? a->sa_len : (socklen_t)sizeof(struct sockaddr_in6));
}

BRIDGE(b_SCNetworkReachabilityCreateWithName)
{
    const char *name = AS(c, 1);
    if (!name) {
        sc_fail(kSCStatusInvalidArgument);
        R32(c, 0);
        return;
    }
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithName(ALLOC(0), name);
    if (r && name_refused(name)) mark(r, &refused_key);
    RGIVE(c, r);
}

BRIDGE(b_SCNetworkReachabilityCreateWithAddress)
{
    if (!A(c, 1)) {
        sc_fail(kSCStatusInvalidArgument);
        R32(c, 0);
        return;
    }
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithAddress(ALLOC(0), AP(c, 1));
    if (r && sockaddr_refused(A(c, 1))) mark(r, &refused_key);
    RGIVE(c, r);
}

BRIDGE(b_SCNetworkReachabilityCreateWithAddressPair)
{
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithAddressPair(ALLOC(0), AP(c, 1), AP(c, 2));
    if (r && sockaddr_refused(A(c, 2))) mark(r, &refused_key);
    RGIVE(c, r);
}

/* Real macOS says "direct" only of another machine, the host also of this one. */
static uint32_t guest_flags(SCNetworkReachabilityFlags flags)
{
    return flags & kSCNetworkReachabilityFlagsIsLocalAddress ? flags & ~(uint32_t)kSCNetworkReachabilityFlagsIsDirect : flags;
}

struct reach_target {
    uint32_t function, info, release;
};

static void reach_changed(SCNetworkReachabilityRef r, SCNetworkReachabilityFlags flags, void *info)
{
    struct reach_target *t = info;
    uint32_t args[3] = {s32_cf_to_guest(r), guest_flags(flags), t->info};
    cpu_call(t->function, args, 3);
}

static void reach_release(const void *info)
{
    struct reach_target *t = (struct reach_target *)info;
    if (t->release) cpu_call(t->release, &t->info, 1);
    free(t);
}

BRIDGE(b_SCNetworkReachabilitySetCallback)
{
    SCNetworkReachabilityRef r = obj(c, 0);
    if (!r) {
        sc_fail(kSCStatusInvalidArgument);
        RBOOL(c, 0);
        return;
    }
    if (!A(c, 1)) {
        RBOOL(c, SCNetworkReachabilitySetCallback(r, NULL, NULL));
        return;
    }
    struct reach_target *t = calloc(1, sizeof(*t));
    t->function = A(c, 1);
    if (A(c, 2)) {
        uint32_t retain = gr32(A(c, 2) + 8);
        t->info = gr32(A(c, 2) + 4);
        t->release = gr32(A(c, 2) + 12);
        if (retain) t->info = cpu_call(retain, &t->info, 1);
    }
    SCNetworkReachabilityContext context = {0, t, NULL, reach_release, NULL};
    Boolean ok = SCNetworkReachabilitySetCallback(r, reach_changed, &context);
    if (!ok) reach_release(t);
    RBOOL(c, ok);
}

BRIDGE(b_SCNetworkReachabilityGetFlags)
{
    SCNetworkReachabilityRef r = obj(c, 0);
    if (!r || !A(c, 1)) {
        sc_fail(kSCStatusInvalidArgument);
        RBOOL(c, 0);
        return;
    }
    if (marked(r, &refused_key)) {
        gw32(A(c, 1), 0);
        RBOOL(c, 1);
        return;
    }
    SCNetworkReachabilityFlags flags = 0;
    Boolean ok = SCNetworkReachabilityGetFlags(r, &flags);
    gw32(A(c, 1), guest_flags(flags));
    RBOOL(c, ok);
}

BRIDGE(b_SCNetworkReachabilityScheduleWithRunLoop)
{
    SCNetworkReachabilityRef r = obj(c, 0);
    if (r && marked(r, &refused_key)) {
        mark(r, &scheduled_key);
        RBOOL(c, 1);
        return;
    }
    if (!r) sc_fail(kSCStatusInvalidArgument);
    RBOOL(c, r && SCNetworkReachabilityScheduleWithRunLoop(r, obj(c, 1), obj(c, 2)));
}

BRIDGE(b_SCNetworkReachabilityUnscheduleFromRunLoop)
{
    SCNetworkReachabilityRef r = obj(c, 0);
    if (r && marked(r, &refused_key)) {
        int scheduled = marked(r, &scheduled_key);
        objc_setAssociatedObject((id)(uintptr_t)r, &scheduled_key, NULL, OBJC_ASSOCIATION_ASSIGN);
        if (!scheduled) sc_fail(kSCStatusInvalidArgument);
        RBOOL(c, scheduled);
        return;
    }
    if (!r) sc_fail(kSCStatusInvalidArgument);
    RBOOL(c, r && SCNetworkReachabilityUnscheduleFromRunLoop(r, obj(c, 1), obj(c, 2)));
}

BRIDGE(b_SCNetworkReachabilitySetDispatchQueue)
{
    SCNetworkReachabilityRef r = obj(c, 0);
    if (r && marked(r, &refused_key)) {
        RBOOL(c, 1);
        return;
    }
    RBOOL(c, r && SCNetworkReachabilitySetDispatchQueue(r, s32_dispatch_queue_host(A(c, 1))));
}

BRIDGE(b_SCNetworkCheckReachabilityByName)
{
    const char *name = AS(c, 0);
    if (!name || !A(c, 1)) {
        RBOOL(c, 0);
        return;
    }
    if (name_refused(name)) {
        gw32(A(c, 1), 0);
        RBOOL(c, 1);
        return;
    }
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithName(NULL, name);
    SCNetworkReachabilityFlags flags = 0;
    Boolean ok = r && SCNetworkReachabilityGetFlags(r, &flags);
    if (r) CFRelease(r);
    gw32(A(c, 1), guest_flags(flags));
    RBOOL(c, ok);
}

BRIDGE(b_SCNetworkCheckReachabilityByAddress)
{
    if (!A(c, 0) || !A(c, 2)) {
        RBOOL(c, 0);
        return;
    }
    if (sockaddr_refused(A(c, 0))) {
        gw32(A(c, 2), 0);
        RBOOL(c, 1);
        return;
    }
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithAddress(NULL, AP(c, 0));
    SCNetworkReachabilityFlags flags = 0;
    Boolean ok = r && SCNetworkReachabilityGetFlags(r, &flags);
    if (r) CFRelease(r);
    gw32(A(c, 2), guest_flags(flags));
    RBOOL(c, ok);
}

BRIDGE(b_SCNetworkConnectionStart)
{
    SCNetworkConnectionRef connection = obj(c, 0);
    if (!connection) {
        RBOOL(c, 0);
        return;
    }
    if (s32_network_disabled()) {
        refuse(c, "the network is off (S32_NO_NETWORK)");
        return;
    }
    RBOOL(c, SCNetworkConnectionStart(connection, obj(c, 1), (Boolean)(A(c, 2) & 0xff)));
}

BRIDGE(b_SCNetworkConnectionStop)
{
    SCNetworkConnectionRef connection = obj(c, 0);
    if (!connection) {
        RBOOL(c, 0);
        return;
    }
    if (s32_network_disabled()) {
        refuse(c, "the network is off (S32_NO_NETWORK)");
        return;
    }
    RBOOL(c, SCNetworkConnectionStop(connection, (Boolean)(A(c, 1) & 0xff)));
}

static int private_file(CFStringRef id)
{
    char path[1024];
    if (!id || !CFStringGetCString(id, path, sizeof(path), kCFStringEncodingUTF8) || path[0] != '/') return 0;
    return strncmp(path, "/Library/Preferences/SystemConfiguration/", 41) != 0;
}

BRIDGE(b_SCPreferencesCreate)
{
    CFStringRef id = obj(c, 2);
    SCPreferencesRef prefs = SCPreferencesCreate(ALLOC(0), obj(c, 1), id);
    if (prefs && private_file(id)) mark(prefs, &private_key);
    RGIVE(c, prefs);
}

BRIDGE(b_SCPreferencesCreateWithAuthorization)
{
    CFStringRef id = obj(c, 2);
    AuthorizationRef auth = A(c, 3) && handle_is(A(c, 3)) ? handle_host(A(c, 3)) : NULL;
    SCPreferencesRef prefs = SCPreferencesCreateWithAuthorization(ALLOC(0), obj(c, 1), id, auth);
    if (prefs && private_file(id)) mark(prefs, &private_key);
    RGIVE(c, prefs);
}

BRIDGE(b_SCPreferencesLock)
{
    SCPreferencesRef prefs = obj(c, 0);
    if (!prefs) {
        RBOOL(c, 0);
        return;
    }
    if (!marked(prefs, &private_key)) {
        refuse(c, "the system configuration preferences need privileges");
        return;
    }
    RBOOL(c, SCPreferencesLock(prefs, (Boolean)(A(c, 1) & 0xff)));
}

BRIDGE(b_SCPreferencesUnlock)
{
    SCPreferencesRef prefs = obj(c, 0);
    if (!prefs) {
        RBOOL(c, 0);
        return;
    }
    if (!marked(prefs, &private_key)) {
        refuse(c, "the system configuration preferences need privileges");
        return;
    }
    RBOOL(c, SCPreferencesUnlock(prefs));
}

BRIDGE(b_SCPreferencesCommitChanges)
{
    SCPreferencesRef prefs = obj(c, 0);
    if (!prefs) {
        RBOOL(c, 0);
        return;
    }
    if (!marked(prefs, &private_key)) {
        refuse(c, "writing the system configuration preferences needs privileges");
        return;
    }
    RBOOL(c, SCPreferencesCommitChanges(prefs));
}

BRIDGE(b_SCPreferencesApplyChanges)
{
    SCPreferencesRef prefs = obj(c, 0);
    if (!prefs) {
        RBOOL(c, 0);
        return;
    }
    if (!marked(prefs, &private_key)) {
        refuse(c, "applying the system configuration changes the machine's network settings");
        return;
    }
    RBOOL(c, SCPreferencesApplyChanges(prefs));
}

BRIDGE(b_SCPreferencesSetComputerName)
{
    SCPreferencesRef prefs = obj(c, 0);
    RBOOL(c, prefs && SCPreferencesSetComputerName(prefs, obj(c, 1), A(c, 2)));
}

BRIDGE(b_SCPreferencesSetLocalHostName)
{
    SCPreferencesRef prefs = obj(c, 0);
    RBOOL(c, prefs && SCPreferencesSetLocalHostName(prefs, obj(c, 1)));
}

static char ws_url_key;

BRIDGE(b_WSMethodInvocationCreate)
{
    CFURLRef url = obj(c, 0);
    WSMethodInvocationRef invocation = url ? WSMethodInvocationCreate(url, obj(c, 1), obj(c, 2)) : NULL;
    if (invocation)
        objc_setAssociatedObject((id)(uintptr_t)invocation, &ws_url_key, (id)(uintptr_t)url, OBJC_ASSOCIATION_RETAIN);
    RGIVE(c, invocation);
}

static int url_refused(CFURLRef url)
{
    if (!s32_network_disabled()) return 0;
    CFStringRef host = url ? CFURLCopyHostName(url) : NULL;
    char text[256] = "";
    if (host) {
        CFStringGetCString(host, text, sizeof(text), kCFStringEncodingUTF8);
        CFRelease(host);
    }
    return !text[0] || name_refused(text);
}

BRIDGE(b_WSMethodInvocationInvoke)
{
    WSMethodInvocationRef invocation = obj(c, 0);
    if (!invocation) {
        R32(c, 0);
        return;
    }
    CFURLRef url = (CFURLRef)objc_getAssociatedObject((id)(uintptr_t)invocation, &ws_url_key);
    if (!url_refused(url)) {
        RGIVE(c, WSMethodInvocationInvoke(invocation));
        return;
    }
    s32_warn("WSMethodInvocationInvoke: the network is off (S32_NO_NETWORK)");
    int32_t domain = kCFStreamErrorDomainPOSIX, error = EACCES, code = errWSTransportError;
    CFNumberRef d = CFNumberCreate(NULL, kCFNumberSInt32Type, &domain);
    CFNumberRef e = CFNumberCreate(NULL, kCFNumberSInt32Type, &error);
    CFNumberRef k = CFNumberCreate(NULL, kCFNumberSInt32Type, &code);
    const void *xk[] = {kWSStreamErrorDomain, kWSStreamErrorError, kWSStreamErrorMessage};
    const void *xv[] = {d, e, CFSTR("Stream Error")};
    CFDictionaryRef extra = CFDictionaryCreate(NULL, xk, xv, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const void *rk[] = {kWSFaultString, kWSFaultCode, kWSFaultExtra, CFSTR("/kWSResultIsFault")};
    const void *rv[] = {kWSNetworkStreamFaultString, k, extra, kCFBooleanTrue};
    CFDictionaryRef result = CFDictionaryCreate(NULL, rk, rv, 4, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(extra);
    CFRelease(d);
    CFRelease(e);
    CFRelease(k);
    RGIVE(c, result);
}

BRIDGE(b_CSIdentityCommit)
{
    s32_debug("CSIdentityCommit: refused (changes the identity database and needs an administrator)");
    if (A(c, 2)) gw32(A(c, 2), cf_give(CFErrorCreate(NULL, kCSIdentityErrorDomain, kCSIdentityPermissionErr, NULL)));
    RBOOL(c, 0);
}

BRIDGE(b_CSIdentityCommitAsynchronously)
{
    s32_debug("CSIdentityCommitAsynchronously: refused (changes the identity database and needs an administrator)");
    RBOOL(c, 0);
}

static const struct bridge_def defs[] = {
    BFN("_CFHostSetClient", b_CFHostSetClient),
    BFN("_CFNetServiceSetClient", b_CFNetServiceSetClient),
    BFN("_CFNetServiceBrowserCreate", b_CFNetServiceBrowserCreate),
    BFN("_CFNetServiceMonitorCreate", b_CFNetServiceMonitorCreate),
    BFN("_CFNetDiagnosticDiagnoseProblemInteractively", b_CFNetDiagnosticDiagnoseProblemInteractively),
    BFN("_CFSocketCreate", b_CFSocketCreate),
    BFN("_CFSocketCreateWithNative", b_CFSocketCreateWithNative),
    BFN("_CFSocketCreateWithSocketSignature", b_CFSocketCreateWithSocketSignature),
    BFN("_CFSocketCreateConnectedToSocketSignature", b_CFSocketCreateConnectedToSocketSignature),
    BFN("_CFSocketGetContext", b_CFSocketGetContext),
    BFN("_CFSocketConnectToAddress", b_CFSocketConnectToAddress),
    BFN("_CFSocketSendData", b_CFSocketSendData),
    BFN("_CFSocketRegisterValue", b_CFSocketRegisterValue),
    BFN("_CFSocketCopyRegisteredValue", b_CFSocketCopyRegisteredValue),
    BFN("_CFSocketRegisterSocketSignature", b_CFSocketRegisterSocketSignature),
    BFN("_CFSocketCopyRegisteredSocketSignature", b_CFSocketCopyRegisteredSocketSignature),
    BFN("_CFSocketUnregister", b_CFSocketUnregister),
    BFN("_SCError", b_SCError),
    BFN("_SCDynamicStoreAddValue", b_SCMachineWide),
    BFN("_SCDynamicStoreSetValue", b_SCMachineWide),
    BFN("_SCDynamicStoreSetMultiple", b_SCMachineWide),
    BFN("_SCDynamicStoreRemoveValue", b_SCMachineWide),
    BFN("_SCDynamicStoreNotifyValue", b_SCMachineWide),
    BFN("_SCNetworkInterfaceSetMTU", b_SCMachineWide),
    BFN("_SCNetworkInterfaceSetMediaOptions", b_SCMachineWide),
    BFN("_SCNetworkInterfaceForceConfigurationRefresh", b_SCMachineWide),
    BFN("_SCNetworkInterfaceRefreshConfiguration", b_SCMachineWide),
    BFN("_SCDynamicStoreKeyCreate", b_SCDynamicStoreKeyCreate),
    BFN("_SCDynamicStoreCopyDHCPInfo", b_SCDynamicStoreCopyDHCPInfo),
    BFN("_DHCPInfoGetOptionData", b_DHCPInfoGetOptionData),
    BFN("_DHCPInfoGetLeaseStartTime", b_DHCPInfoGetLeaseStartTime),
    BFN("_DHCPClientPreferencesCopyApplicationOptions", b_DHCPClientPreferencesCopyApplicationOptions),
    BFN("_DHCPClientPreferencesSetApplicationOptions", b_SCMachineWide),
    BFN("_SCDynamicStoreSetDispatchQueue", b_SCDynamicStoreSetDispatchQueue),
    BFN("_SCNetworkConnectionSetDispatchQueue", b_SCNetworkConnectionSetDispatchQueue),
    BFN("_SCPreferencesSetDispatchQueue", b_SCPreferencesSetDispatchQueue),
    BFN("_SCNetworkReachabilityCreateWithName", b_SCNetworkReachabilityCreateWithName),
    BFN("_SCNetworkReachabilityCreateWithAddress", b_SCNetworkReachabilityCreateWithAddress),
    BFN("_SCNetworkReachabilityCreateWithAddressPair", b_SCNetworkReachabilityCreateWithAddressPair),
    BFN("_SCNetworkReachabilityGetFlags", b_SCNetworkReachabilityGetFlags),
    BFN("_SCNetworkReachabilityScheduleWithRunLoop", b_SCNetworkReachabilityScheduleWithRunLoop),
    BFN("_SCNetworkReachabilityUnscheduleFromRunLoop", b_SCNetworkReachabilityUnscheduleFromRunLoop),
    BFN("_SCNetworkReachabilitySetCallback", b_SCNetworkReachabilitySetCallback),
    BFN("_SCNetworkReachabilitySetDispatchQueue", b_SCNetworkReachabilitySetDispatchQueue),
    BFN("_SCNetworkCheckReachabilityByName", b_SCNetworkCheckReachabilityByName),
    BFN("_SCNetworkCheckReachabilityByAddress", b_SCNetworkCheckReachabilityByAddress),
    BFN("_SCNetworkConnectionStart", b_SCNetworkConnectionStart),
    BFN("_SCNetworkConnectionStop", b_SCNetworkConnectionStop),
    BFN("_SCPreferencesCreate", b_SCPreferencesCreate),
    BFN("_SCPreferencesCreateWithAuthorization", b_SCPreferencesCreateWithAuthorization),
    BFN("_SCPreferencesLock", b_SCPreferencesLock),
    BFN("_SCPreferencesUnlock", b_SCPreferencesUnlock),
    BFN("_SCPreferencesCommitChanges", b_SCPreferencesCommitChanges),
    BFN("_SCPreferencesApplyChanges", b_SCPreferencesApplyChanges),
    BFN("_SCPreferencesSetComputerName", b_SCPreferencesSetComputerName),
    BFN("_SCPreferencesSetLocalHostName", b_SCPreferencesSetLocalHostName),
    BFN("_WSMethodInvocationCreate", b_WSMethodInvocationCreate),
    BFN("_WSMethodInvocationInvoke", b_WSMethodInvocationInvoke),
    BFN("_CSIdentityCommit", b_CSIdentityCommit),
    BFN("_CSIdentityCommitAsynchronously", b_CSIdentityCommitAsynchronously),
};

void cf_net_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
