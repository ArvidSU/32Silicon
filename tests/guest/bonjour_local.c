// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <DNSServiceDiscovery/DNSServiceDiscovery.h>
#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <dns_sd.h>
#include <mach/mach.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

enum { LOCAL = kDNSServiceInterfaceIndexLocalOnly };
static int events, context;
static DNSServiceRef expected;
static char name[64], full[kDNSServiceMaxDomainName];
static char host[256];

static void pump(DNSServiceRef ref, int wanted, double seconds)
{
    events = 0;
    for (int k = 0; k < 20 && events < wanted; ++k) {
        fd_set set;
        FD_ZERO(&set);
        int fd = DNSServiceRefSockFD(ref);
        FD_SET(fd, &set);
        struct timeval wait = {0, (int)(seconds * 50000)};
        if (select(fd + 1, &set, 0, 0, &wait) <= 0) continue;
        int r = DNSServiceProcessResult(ref);
        if (r) printf("  process %d\n", r);
    }
    if (events < wanted) printf("  only %d of %d\n", events, wanted);
}

static const char *tail(const char *s) { return s && !strncmp(s, name, strlen(name)) ? "NAME" : s ? s : "(null)"; }

static void registered(DNSServiceRef ref, DNSServiceFlags flags, DNSServiceErrorType e, const char *n, const char *t, const char *d, void *cx)
{
    ++events;
    printf("  registered %d %d flags %x error %d %s %s %s\n", ref == expected, cx == &context, (int)flags, (int)e, tail(n), t, d);
}

static void browsed(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType e, const char *n, const char *t, const char *d,
                    void *cx)
{
    if (strncmp(n, name, strlen(name))) return;
    ++events;
    printf("  browsed %d %d flags %x interface %d error %d %s%s %s %s\n", ref == expected, cx == &context, (int)flags, (int)interface, (int)e, tail(n),
           n + strlen(name), t, d);
}

static void resolved(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType e, const char *f, const char *target,
                     uint16_t port, uint16_t length, const unsigned char *txt, void *cx)
{
    ++events;
    strlcpy(host, target, sizeof(host));
    strlcpy(full, f, sizeof(full));
    printf("  resolved %d %d flags %x interface %d error %d %s%s target %d port %d txt %d %.*s\n", ref == expected, cx == &context, (int)flags,
           (int)interface, (int)e, tail(f), f + strlen(name), target[0] != 0, ntohs(port), length, length ? 5 : 0, txt + 1);
}

static void queried(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType e, const char *f, uint16_t t, uint16_t cl,
                    uint16_t length, const void *data, uint32_t ttl, void *cx)
{
    ++events;
    printf("  queried %d %d flags %x interface %d error %d %s type %d class %d ttl %d data %d %.*s\n", ref == expected, cx == &context, (int)flags,
           (int)interface, (int)e, tail(f), t, cl, ttl > 0, length, length ? 5 : 0, (const char *)data + 1);
}

static void addressed(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType e, const char *f, uint16_t t, uint16_t cl,
                      uint16_t length, const void *data, uint32_t ttl, void *cx)
{
    const unsigned char *b = data;
    ++events;
    printf("  address %d %d flags %x interface %d error %d type %d ttl %d data %d %d.%d.%d.%d\n", ref == expected, cx == &context, (int)flags,
           (int)interface, (int)e, t, (int)ttl, length, b[0], b[1], b[2], b[3]);
}

static void record(DNSServiceRef ref, DNSRecordRef r, DNSServiceFlags flags, DNSServiceErrorType e, void *cx)
{
    ++events;
    printf("  record %d %d %d flags %x error %d\n", ref == expected, r != 0, cx == &context, (int)flags, (int)e);
}

static dispatch_semaphore_t arrived;

static void later(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType e, const char *n, const char *t, const char *d,
                  void *cx)
{
    if (strncmp(n, name, strlen(name))) return;
    printf("  on a queue %d flags %x interface %d %s\n", cx == &context, (int)flags, (int)interface, t);
    dispatch_semaphore_signal(arrived);
}

static void old_browsed(DNSServiceBrowserReplyResultType result, const char *n, const char *t, const char *d, DNSServiceDiscoveryReplyFlags flags,
                        void *cx)
{
    if (strncmp(n, name, strlen(name))) return;
    ++events;
    printf("  old browse %d %s %s %s flags %d context %d\n", result, tail(n), t, d, flags, cx == &context);
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void old_resolved(struct sockaddr *interface, struct sockaddr *at, const char *txt, DNSServiceDiscoveryReplyFlags flags, void *cx)
{
    if (events++) return;
    printf("  interface %d txt ", interface != 0);
    for (; *txt; ++txt) printf(*txt < 32 ? "<%d>" : "%c", *txt);
    printf("\n  old resolve %d port %d context %d\n", at->sa_family == AF_INET || at->sa_family == AF_INET6,
           ntohs(((struct sockaddr_in *)at)->sin_port), cx == &context);
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void message(CFMachPortRef port, void *m, CFIndex size, void *info) { DNSServiceDiscovery_handleReply(m); }

static void old_pump(dns_service_discovery_ref ref)
{
    CFMachPortRef port = CFMachPortCreateWithPort(0, DNSServiceDiscoveryMachPort(ref), message, 0, 0);
    CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(0, port, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    events = 0;
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5, false);
    if (!events) printf("  nothing\n");
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    CFRelease(port);
}

int main(void)
{
    snprintf(name, sizeof(name), "s32-%d-%d", getpid(), (int)time(0) % 100000);
    DNSServiceRef server = 0, client = 0, shared = 0;
    DNSRecordRef extra = 0;

    int r = DNSServiceRegister(&server, 0, LOCAL, name, "_s32test._tcp", 0, 0, htons(4711), 12, "\5a=one\5b=two", registered, &context);
    expected = server;
    printf("register %d %d socket %d\n", r, server != 0, DNSServiceRefSockFD(server) > 2);
    pump(server, 1, 2);
    r = DNSServiceBrowse(&client, 0, LOCAL, "_s32test._tcp", 0, browsed, &context);
    expected = client;
    printf("browse %d\n", r);
    pump(client, 1, 2);
    DNSServiceRefDeallocate(client);
    r = DNSServiceResolve(&client, 0, LOCAL, name, "_s32test._tcp", "local.", resolved, &context);
    expected = client;
    printf("resolve %d\n", r);
    pump(client, 1, 2);
    DNSServiceRefDeallocate(client);

    r = DNSServiceQueryRecord(&client, 0, LOCAL, full, kDNSServiceType_TXT, kDNSServiceClass_IN, queried, &context);
    expected = client;
    printf("query text %d\n", r);
    pump(client, 1, 2);
    DNSServiceRefDeallocate(client);

    printf("connection %d\n", DNSServiceCreateConnection(&shared));
    expected = shared;
    static const unsigned char loop[4] = {127, 1, 2, 3};
    char target[64];
    snprintf(target, sizeof(target), "s32-%d.local.", getpid());
    r = DNSServiceRegisterRecord(shared, &extra, kDNSServiceFlagsUnique, LOCAL, target, kDNSServiceType_A, kDNSServiceClass_IN, 4, loop, 120, record,
                                 &context);
    printf("register record %d %d\n", r, extra != 0);
    pump(shared, 1, 2);
    r = DNSServiceQueryRecord(&client, 0, LOCAL, target, kDNSServiceType_A, kDNSServiceClass_IN, addressed, &context);
    expected = client;
    printf("query address %d\n", r);
    pump(client, 1, 2);
    static const unsigned char other[4] = {127, 4, 5, 6};
    printf("change %d\n", DNSServiceUpdateRecord(shared, extra, 0, 4, other, 60));
    printf("remove %d\n", DNSServiceRemoveRecord(shared, extra, 0));
    DNSServiceRefDeallocate(client);
    DNSServiceRef part = shared;
    r = DNSServiceBrowse(&part, kDNSServiceFlagsShareConnection, LOCAL, "_s32test._tcp", 0, browsed, &context);
    expected = part;
    printf("shared browse %d %d socket %d\n", r, part != shared, DNSServiceRefSockFD(part));
    pump(shared, 1, 2);
    DNSServiceRefDeallocate(part);
    DNSServiceRefDeallocate(shared);

    arrived = dispatch_semaphore_create(0);
    r = DNSServiceBrowse(&client, 0, LOCAL, "_s32test._tcp", 0, later, &context);
    printf("browse %d", r);
    printf(" on a queue %d\n", DNSServiceSetDispatchQueue(client, dispatch_get_global_queue(0, 0)));
    printf("waited %d\n", (int)dispatch_semaphore_wait(arrived, dispatch_time(DISPATCH_TIME_NOW, 3000000000ll)));
    usleep(50000);
    DNSServiceRefDeallocate(client);

    dns_service_discovery_ref old = DNSServiceBrowserCreate("_s32test._tcp", "", old_browsed, &context);
    printf("old browser %d port %d\n", old != 0, old && DNSServiceDiscoveryMachPort(old) != 0);
    if (old) old_pump(old);
    if (old) DNSServiceDiscoveryDeallocate(old);
    old = DNSServiceResolverResolve(name, "_s32test._tcp", "local.", old_resolved, &context);
    printf("old resolver %d\n", old != 0);
    if (old) old_pump(old);
    if (old) DNSServiceDiscoveryDeallocate(old);

    client = 0;
    r = DNSServiceBrowse(&client, 0, LOCAL, "wrong", 0, browsed, &context);
    printf("wrong type %d %d\n", r, client != 0);
    r = DNSServiceRegister(&client, 0, LOCAL, name, "_s32test._tcp", 0, 0, 0, 0, 0, 0, 0);
    printf("no callback %d %d\n", r, client != 0);
    if (!r) DNSServiceRefDeallocate(client);
    DNSServiceRefDeallocate(server);
    printf("socket %d process %d\n", DNSServiceRefSockFD(0), DNSServiceProcessResult(0));
    return 0;
}
