/* Bonjour: dns_sd.h, its TXT records, and the message-port interface it replaced in 10.3 */
#include "bridge.h"
#include "handles.h"
#include "../log.h"

#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <dns_sd.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

enum { SERVICE_MAGIC = 0x646e7373, RECORD_MAGIC = 0x646e7372, OLD_MAGIC = 0x646e736f, KNOWN_FLAGS = 0x7ffff };

int s32_network_disabled(void);
void *s32_dispatch_queue_host(uint32_t guest);

struct record {
    uint32_t magic, guest, function, context;
    DNSRecordRef host;
    struct service *service;
    struct record *next;
};

struct service {
    uint32_t magic, guest, function, context;
    DNSServiceRef host;
    struct service *connection;
    struct service *next;
    struct record *records;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct service *services;

static void *object(uint32_t handle, uint32_t magic)
{
    uint32_t *p = handle && handle_is(handle) ? handle_host(handle) : NULL;
    return p && *p == magic ? p : NULL;
}

static struct service *service_at(uint32_t handle) { return object(handle, SERVICE_MAGIC); }
static DNSServiceRef host_of(const struct service *s) { return s ? s->host : NULL; }

/* without a network a service stays on this Mac */
static uint32_t interface_for(uint32_t index) { return s32_network_disabled() ? kDNSServiceInterfaceIndexLocalOnly : index; }

static struct service *begin(struct gcall *c, uint32_t function, uint32_t context)
{
    struct service *s = calloc(1, sizeof(*s));
    s->magic = SERVICE_MAGIC;
    s->function = function;
    s->context = context;
    if (A(c, 1) & kDNSServiceFlagsShareConnection) {
        s->connection = service_at(gr32(A(c, 0)));
        s->host = host_of(s->connection);
    }
    s->guest = handle_for_opaque(s);
    return s;
}

static void begun(struct gcall *c, struct service *s, DNSServiceErrorType error)
{
    if (error) {
        handle_drop(s->guest);
        free(s);
        gw32(A(c, 0), 0);
    } else {
        pthread_mutex_lock(&lock);
        s->next = services;
        services = s;
        pthread_mutex_unlock(&lock);
        gw32(A(c, 0), s->guest);
    }
    R32(c, (uint32_t)error);
}

struct texts {
    uint32_t copies[4], count;
};

static uint32_t text(struct texts *t, const char *s) { return s ? t->copies[t->count++] = gstrdup(s) : 0; }

static uint32_t data(struct texts *t, const void *p, size_t size) { return p && size ? t->copies[t->count++] = gmemdup(p, size) : 0; }

static void call(uint32_t function, const uint32_t *args, unsigned count, struct texts *t)
{
    if (function) cpu_call(function, args, count);
    for (uint32_t k = 0; k < t->count; ++k) gfree(t->copies[k]);
}

static void domain_found(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *domain, void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, text(&t, domain), s->context};
    call(s->function, args, 6, &t);
}

BRIDGE(b_DNSServiceEnumerateDomains)
{
    struct service *s = begin(c, A(c, 3), A(c, 4));
    begun(c, s, DNSServiceEnumerateDomains(&s->host, A(c, 1), interface_for(A(c, 2)), domain_found, s));
}

static void registered(DNSServiceRef ref, DNSServiceFlags flags, DNSServiceErrorType error, const char *name, const char *type, const char *domain,
                       void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, (uint32_t)error, text(&t, name), text(&t, type), text(&t, domain), s->context};
    call(s->function, args, 7, &t);
}

BRIDGE(b_DNSServiceRegister)
{
    struct service *s = begin(c, A(c, 10), A(c, 11));
    begun(c, s, DNSServiceRegister(&s->host, A(c, 1), interface_for(A(c, 2)), AS(c, 3), AS(c, 4), AS(c, 5), AS(c, 6), (uint16_t)A(c, 7),
                                   (uint16_t)A(c, 8), AP(c, 9), s->function ? registered : NULL, s));
}

static struct record *new_record(struct service *s, uint32_t function, uint32_t context)
{
    struct record *r = calloc(1, sizeof(*r));
    r->magic = RECORD_MAGIC;
    r->service = s;
    r->function = function;
    r->context = context;
    r->guest = handle_for_opaque(r);
    return r;
}

static void free_record(struct record *r)
{
    handle_drop(r->guest);
    r->magic = 0;
    free(r);
}

static void record_added(struct gcall *c, struct record *r, DNSServiceErrorType error)
{
    if (error) {
        free_record(r);
    } else {
        pthread_mutex_lock(&lock);
        r->next = r->service->records;
        r->service->records = r;
        pthread_mutex_unlock(&lock);
        gw32(A(c, 1), r->guest);
    }
    R32(c, (uint32_t)error);
}

BRIDGE(b_DNSServiceAddRecord)
{
    struct service *s = service_at(A(c, 0));
    if (!s || !A(c, 1)) {
        R32(c, (uint32_t)kDNSServiceErr_BadParam);
        return;
    }
    struct record *r = new_record(s, 0, 0);
    record_added(c, r, DNSServiceAddRecord(s->host, &r->host, A(c, 2), (uint16_t)A(c, 3), (uint16_t)A(c, 4), AP(c, 5), A(c, 6)));
}

static void record_registered(DNSServiceRef ref, DNSRecordRef record, DNSServiceFlags flags, DNSServiceErrorType error, void *cx)
{
    struct record *r = cx;
    const uint32_t args[] = {r->service->guest, r->guest, flags & KNOWN_FLAGS, (uint32_t)error, r->context};
    if (r->function) cpu_call(r->function, args, 5);
}

BRIDGE(b_DNSServiceRegisterRecord)
{
    struct service *s = service_at(A(c, 0));
    if (!s || !A(c, 1) || !A(c, 10)) {
        R32(c, (uint32_t)kDNSServiceErr_BadParam);
        return;
    }
    struct record *r = new_record(s, A(c, 10), A(c, 11));
    record_added(c, r, DNSServiceRegisterRecord(s->host, &r->host, A(c, 2), interface_for(A(c, 3)), AS(c, 4), (uint16_t)A(c, 5), (uint16_t)A(c, 6),
                                                (uint16_t)A(c, 7), AP(c, 8), A(c, 9), record_registered, r));
}

BRIDGE(b_DNSServiceUpdateRecord)
{
    struct service *s = service_at(A(c, 0));
    struct record *r = object(A(c, 1), RECORD_MAGIC);
    if (!s || (A(c, 1) && !r)) {
        R32(c, (uint32_t)kDNSServiceErr_BadReference);
        return;
    }
    R32(c, (uint32_t)DNSServiceUpdateRecord(s->host, r ? r->host : NULL, A(c, 2), (uint16_t)A(c, 3), AP(c, 4), A(c, 5)));
}

BRIDGE(b_DNSServiceRemoveRecord)
{
    struct service *s = service_at(A(c, 0));
    struct record *r = object(A(c, 1), RECORD_MAGIC);
    if (!s || !r) {
        R32(c, (uint32_t)kDNSServiceErr_BadParam);
        return;
    }
    DNSServiceErrorType error = DNSServiceRemoveRecord(s->host, r->host, A(c, 2));
    if (!error) {
        pthread_mutex_lock(&lock);
        struct record **link = &r->service->records;
        while (*link && *link != r) link = &(*link)->next;
        if (*link) *link = r->next;
        pthread_mutex_unlock(&lock);
        free_record(r);
    }
    R32(c, (uint32_t)error);
}

static void browsed(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *name, const char *type,
                    const char *domain, void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, text(&t, name), text(&t, type), text(&t, domain), s->context};
    call(s->function, args, 8, &t);
}

BRIDGE(b_DNSServiceBrowse)
{
    struct service *s = begin(c, A(c, 5), A(c, 6));
    begun(c, s, DNSServiceBrowse(&s->host, A(c, 1), interface_for(A(c, 2)), AS(c, 3), AS(c, 4), s->function ? browsed : NULL, s));
}

static void resolved(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *full, const char *target,
                     uint16_t port, uint16_t length, const unsigned char *txt, void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, text(&t, full), text(&t, target), port, length, data(&t, txt, length),
                             s->context};
    call(s->function, args, 10, &t);
}

BRIDGE(b_DNSServiceResolve)
{
    struct service *s = begin(c, A(c, 6), A(c, 7));
    begun(c, s, DNSServiceResolve(&s->host, A(c, 1), interface_for(A(c, 2)), AS(c, 3), AS(c, 4), AS(c, 5), s->function ? resolved : NULL, s));
}

static void queried(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *full, uint16_t type,
                    uint16_t class, uint16_t length, const void *bytes, uint32_t ttl, void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, text(&t, full), type, class, length, data(&t, bytes, length), ttl, s->context};
    call(s->function, args, 11, &t);
}

BRIDGE(b_DNSServiceQueryRecord)
{
    struct service *s = begin(c, A(c, 6), A(c, 7));
    begun(c, s, DNSServiceQueryRecord(&s->host, A(c, 1), interface_for(A(c, 2)), AS(c, 3), (uint16_t)A(c, 4), (uint16_t)A(c, 5),
                                      s->function ? queried : NULL, s));
}

static void address_found(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *name,
                          const struct sockaddr *address, uint32_t ttl, void *cx)
{
    struct service *s = cx;
    struct texts t = {.count = 0};
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, text(&t, name), data(&t, address, address ? address->sa_len : 0), ttl,
                             s->context};
    call(s->function, args, 8, &t);
}

BRIDGE(b_DNSServiceGetAddrInfo)
{
    struct service *s = begin(c, A(c, 5), A(c, 6));
    begun(c, s, DNSServiceGetAddrInfo(&s->host, A(c, 1), interface_for(A(c, 2)), A(c, 3), AS(c, 4), s->function ? address_found : NULL, s));
}

static void mapped(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, uint32_t address, uint32_t protocol,
                   uint16_t inside, uint16_t outside, uint32_t ttl, void *cx)
{
    struct service *s = cx;
    const uint32_t args[] = {s->guest, flags & KNOWN_FLAGS, interface, (uint32_t)error, address, protocol, inside, outside, ttl, s->context};
    if (s->function) cpu_call(s->function, args, 10);
}

BRIDGE(b_DNSServiceNATPortMappingCreate)
{
    struct service *s = begin(c, A(c, 7), A(c, 8));
    begun(c, s, s32_network_disabled() ? kDNSServiceErr_NATPortMappingDisabled
                                       : DNSServiceNATPortMappingCreate(&s->host, A(c, 1), A(c, 2), A(c, 3), (uint16_t)A(c, 4), (uint16_t)A(c, 5),
                                                                        A(c, 6), s->function ? mapped : NULL, s));
}

BRIDGE(b_DNSServiceCreateConnection)
{
    struct service *s = calloc(1, sizeof(*s));
    s->magic = SERVICE_MAGIC;
    s->guest = handle_for_opaque(s);
    begun(c, s, DNSServiceCreateConnection(&s->host));
}

BRIDGE(b_DNSServiceRefDeallocate)
{
    struct service *s = service_at(A(c, 0));
    if (!s) return;
    DNSServiceRefDeallocate(s->host);
    pthread_mutex_lock(&lock);
    struct service *gone = NULL;
    for (struct service **link = &services; *link;) {
        struct service *k = *link;
        if (k != s && k->connection != s) {
            link = &k->next;
            continue;
        }
        *link = k->next;
        k->next = gone;
        gone = k;
    }
    pthread_mutex_unlock(&lock);
    while (gone) {
        struct service *k = gone;
        gone = k->next;
        for (struct record *r = k->records, *next; r; r = next) {
            next = r->next;
            free_record(r);
        }
        handle_drop(k->guest);
        k->magic = 0;
        free(k);
    }
}

BRIDGE(b_DNSServiceRefSockFD) { R32(c, service_at(A(c, 0)) ? (uint32_t)DNSServiceRefSockFD(service_at(A(c, 0))->host) : (uint32_t)-1); }

BRIDGE(b_DNSServiceProcessResult)
{
    struct service *s = service_at(A(c, 0));
    R32(c, (uint32_t)(s ? DNSServiceProcessResult(s->host) : kDNSServiceErr_BadParam));
}

BRIDGE(b_DNSServiceSetDispatchQueue)
{
    struct service *s = service_at(A(c, 0));
    R32(c, (uint32_t)(s ? DNSServiceSetDispatchQueue(s->host, s32_dispatch_queue_host(A(c, 1))) : kDNSServiceErr_BadParam));
}

BRIDGE(b_DNSServiceGetProperty) { R32(c, (uint32_t)DNSServiceGetProperty(AS(c, 0), AP(c, 1), AP(c, 2))); }
BRIDGE(b_DNSServiceConstructFullName) { R32(c, (uint32_t)DNSServiceConstructFullName(AP(c, 0), AS(c, 1), AS(c, 2), AS(c, 3))); }

BRIDGE(b_DNSServiceReconfirmRecord)
{
    R32(c, (uint32_t)DNSServiceReconfirmRecord(A(c, 0), interface_for(A(c, 1)), AS(c, 2), (uint16_t)A(c, 3), (uint16_t)A(c, 4), (uint16_t)A(c, 5), AP(c, 6)));
}

/* a TXTRecordRef: the buffer, its size, the bytes used, and whether the buffer came from malloc */
enum { T_BUFFER = 0, T_SIZE = 4, T_USED = 6, T_OWNED = 8 };

BRIDGE(b_TXTRecordCreate)
{
    uint32_t t = A(c, 0);
    gw32(t + T_BUFFER, A(c, 2));
    gw16(t + T_SIZE, A(c, 2) ? (uint16_t)A(c, 1) : 0);
    gw16(t + T_USED, 0);
    gw16(t + T_OWNED, 0);
}

BRIDGE(b_TXTRecordDeallocate)
{
    if (gr16(A(c, 0) + T_OWNED)) gfree(gr32(A(c, 0)));
}

BRIDGE(b_TXTRecordGetLength) { R32(c, gr16(A(c, 0) + T_USED)); }
BRIDGE(b_TXTRecordGetBytesPtr) { R32(c, gr32(A(c, 0))); }

static DNSServiceErrorType remove_item(uint32_t t, const char *key)
{
    uint8_t *bytes = gp(gr32(t + T_BUFFER));
    uint16_t used = gr16(t + T_USED);
    size_t length = strlen(key);
    for (uint32_t at = 0; at < used; at += 1u + bytes[at]) {
        uint32_t size = bytes[at], next = at + 1 + size;
        if (next > used) break;
        if (size < length || strncasecmp((char *)bytes + at + 1, key, length) || (size > length && bytes[at + 1 + length] != '=')) continue;
        memmove(bytes + at, bytes + next, used - next);
        gw16(t + T_USED, (uint16_t)(used - size - 1));
        return kDNSServiceErr_NoError;
    }
    return kDNSServiceErr_NoSuchKey;
}

BRIDGE(b_TXTRecordRemoveValue) { R32(c, (uint32_t)remove_item(A(c, 0), AS(c, 1))); }

BRIDGE(b_TXTRecordSetValue)
{
    uint32_t t = A(c, 0), value = A(c, 3), length = value ? (uint8_t)A(c, 2) : 0;
    const char *key = AS(c, 1);
    size_t name = strlen(key), size = name + (value ? 1 + length : 0);
    int valid = name && size < 255;
    for (const char *k = key; *k; ++k) valid &= *k >= 32 && *k <= 126 && *k != '=';
    if (!valid) {
        R32(c, (uint32_t)kDNSServiceErr_Invalid);
        return;
    }
    remove_item(t, key);
    uint32_t used = gr16(t + T_USED), needed = used + 1 + (uint32_t)size;
    if (needed > gr16(t + T_SIZE)) {
        if (needed > 0xffff) {
            R32(c, (uint32_t)kDNSServiceErr_Invalid);
            return;
        }
        uint32_t grown = gmalloc(needed);
        if (used) memcpy(g2h(grown), g2h(gr32(t)), used);
        if (gr16(t + T_OWNED)) gfree(gr32(t));
        gw32(t + T_BUFFER, grown);
        gw16(t + T_SIZE, (uint16_t)needed);
        gw16(t + T_OWNED, 1);
    }
    uint8_t *item = (uint8_t *)g2h(gr32(t)) + used;
    *item++ = (uint8_t)size;
    memcpy(item, key, name);
    if (value) {
        item[name] = '=';
        memcpy(item + name + 1, g2h(value), length);
    }
    gw16(t + T_USED, (uint16_t)needed);
    R32(c, kDNSServiceErr_NoError);
}

BRIDGE(b_TXTRecordContainsKey) { R32(c, (uint32_t)TXTRecordContainsKey((uint16_t)A(c, 0), AP(c, 1), AS(c, 2))); }
BRIDGE(b_TXTRecordGetCount) { R32(c, TXTRecordGetCount((uint16_t)A(c, 0), AP(c, 1))); }
BRIDGE(b_TXTRecordGetValuePtr) { R32(c, h2g(TXTRecordGetValuePtr((uint16_t)A(c, 0), AP(c, 1), AS(c, 2), AP(c, 3)))); }

BRIDGE(b_TXTRecordGetItemAtIndex)
{
    const void *value = NULL;
    DNSServiceErrorType error = TXTRecordGetItemAtIndex((uint16_t)A(c, 0), AP(c, 1), (uint16_t)A(c, 2), (uint16_t)A(c, 3), AP(c, 4), AP(c, 5), &value);
    if (!error) gw32(A(c, 6), h2g(value));
    R32(c, (uint32_t)error);
}

/* DNSServiceDiscovery.h: every reply is a message to a port the program watches, and handleReply makes the callback */
struct old {
    uint32_t magic, guest, function, context;
    DNSServiceRef host, lookup;
    dispatch_queue_t queue;
    mach_port_t port;
    uint16_t service_port;
    char *txt;
    DNSRecordRef records[64];
    uint32_t record_count;
    struct old *next;
};

struct reply {
    uint32_t id;
    struct old *from;
    uint32_t count, args[6];
    struct texts texts;
    struct reply *next;
};

static struct old *olds;
static struct reply *replies;

static void send_reply(struct old *o, struct reply *r)
{
    static uint32_t last;
    struct {
        mach_msg_header_t header;
        uint32_t id;
    } m = {.header = {.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0), .msgh_size = sizeof(m), .msgh_remote_port = o->port}};
    pthread_mutex_lock(&lock);
    r->from = o;
    r->id = m.id = ++last;
    r->next = replies;
    replies = r;
    pthread_mutex_unlock(&lock);
    if (mach_msg(&m.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(m), 0, 0, 5000, 0)) s32_warn("a Bonjour reply was not read in time");
}

static void free_reply(struct reply *r)
{
    for (uint32_t k = 0; k < r->texts.count; ++k) gfree(r->texts.copies[k]);
    free(r);
}

BRIDGE(b_DNSServiceDiscovery_handleReply)
{
    uint32_t id = A(c, 0) ? gr32(A(c, 0) + (uint32_t)sizeof(mach_msg_header_t)) : 0;
    pthread_mutex_lock(&lock);
    struct reply **link = &replies;
    while (*link && (*link)->id != id) link = &(*link)->next;
    struct reply *r = *link;
    if (r) *link = r->next;
    uint32_t function = r ? r->from->function : 0;
    pthread_mutex_unlock(&lock);
    if (function) cpu_call(function, r->args, r->count);
    if (r) free_reply(r);
}

static uint32_t more(DNSServiceFlags flags) { return flags & kDNSServiceFlagsMoreComing ? 1 : 0; }

static void old_registered(DNSServiceRef ref, DNSServiceFlags flags, DNSServiceErrorType error, const char *name, const char *type,
                           const char *domain, void *cx)
{
    struct old *o = cx;
    struct reply *r = calloc(1, sizeof(*r));
    r->count = 2;
    r->args[0] = (uint32_t)error;
    r->args[1] = o->context;
    send_reply(o, r);
}

static void old_domain(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *domain, void *cx)
{
    struct old *o = cx;
    struct reply *r = calloc(1, sizeof(*r));
    r->count = 4;
    r->args[0] = !(flags & kDNSServiceFlagsAdd) ? 2 : flags & kDNSServiceFlagsDefault ? 1 : 0;
    r->args[1] = text(&r->texts, domain);
    r->args[2] = more(flags);
    r->args[3] = o->context;
    send_reply(o, r);
}

static void old_browsed(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *name, const char *type,
                        const char *domain, void *cx)
{
    struct old *o = cx;
    struct reply *r = calloc(1, sizeof(*r));
    r->count = 6;
    r->args[0] = flags & kDNSServiceFlagsAdd ? 0 : 1;
    r->args[1] = text(&r->texts, name);
    r->args[2] = text(&r->texts, type);
    r->args[3] = text(&r->texts, domain);
    r->args[4] = more(flags);
    r->args[5] = o->context;
    send_reply(o, r);
}

static void old_address(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *name,
                        const struct sockaddr *address, uint32_t ttl, void *cx)
{
    struct old *o = cx;
    if (error || !address || !(flags & kDNSServiceFlagsAdd)) return;
    struct sockaddr_storage at = {0}, from = {.ss_len = address->sa_len, .ss_family = address->sa_family};
    memcpy(&at, address, address->sa_len);
    ((struct sockaddr_in *)&at)->sin_port = o->service_port;
    if (address->sa_family == AF_INET6) ((struct sockaddr_in6 *)&from)->sin6_scope_id = interface;
    struct reply *r = calloc(1, sizeof(*r));
    r->count = 5;
    r->args[0] = data(&r->texts, &from, address->sa_len);
    r->args[1] = data(&r->texts, &at, address->sa_len);
    r->args[2] = text(&r->texts, o->txt ? o->txt : "");
    r->args[3] = more(flags);
    r->args[4] = o->context;
    send_reply(o, r);
}

static void old_resolved(DNSServiceRef ref, DNSServiceFlags flags, uint32_t interface, DNSServiceErrorType error, const char *full,
                         const char *target, uint16_t port, uint16_t length, const unsigned char *txt, void *cx)
{
    struct old *o = cx;
    if (error || o->lookup) return;
    char *joined = calloc(1, length + 1u), *out = joined;
    for (uint32_t at = 0; at < length && at + 1 + txt[at] <= length; at += 1u + txt[at]) {
        if (out != joined) *out++ = 1;
        memcpy(out, txt + at + 1, txt[at]);
        out += txt[at];
    }
    free(o->txt);
    o->txt = joined;
    o->service_port = port;
    if (s32_network_disabled()) {
        struct sockaddr_in here = {.sin_len = sizeof(here), .sin_family = AF_INET, .sin_addr = {htonl(INADDR_LOOPBACK)}};
        old_address(ref, kDNSServiceFlagsAdd, interface, 0, target, (struct sockaddr *)&here, 0, o);
    } else if (!DNSServiceGetAddrInfo(&o->lookup, 0, interface, 0, target, old_address, o)) {
        DNSServiceSetDispatchQueue(o->lookup, o->queue);
    }
}

static struct old *old_begin(uint32_t function, uint32_t context)
{
    struct old *o = calloc(1, sizeof(*o));
    o->magic = OLD_MAGIC;
    o->function = function;
    o->context = context;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &o->port);
    o->queue = dispatch_queue_create("32silicon.bonjour", NULL);
    return o;
}

static void old_begun(struct gcall *c, struct old *o, DNSServiceErrorType error)
{
    if (error) {
        mach_port_mod_refs(mach_task_self(), o->port, MACH_PORT_RIGHT_RECEIVE, -1);
        dispatch_release(o->queue);
        free(o);
        R32(c, 0);
        return;
    }
    o->guest = handle_for_opaque(o);
    pthread_mutex_lock(&lock);
    o->next = olds;
    olds = o;
    pthread_mutex_unlock(&lock);
    DNSServiceSetDispatchQueue(o->host, o->queue);
    R32(c, o->guest);
}

BRIDGE(b_DNSServiceRegistrationCreate)
{
    uint8_t txt[2048];
    size_t length = 0;
    for (const char *p = AS(c, 4); p && *p;) {
        size_t n = strcspn(p, "\1");
        if (n > 255 || length + 1 + n > sizeof(txt)) break;
        txt[length++] = (uint8_t)n;
        memcpy(txt + length, p, n);
        length += n;
        p += n + (p[n] != 0);
    }
    struct old *o = old_begin(A(c, 5), A(c, 6));
    old_begun(c, o, DNSServiceRegister(&o->host, 0, interface_for(0), AS(c, 0), AS(c, 1), AS(c, 2), NULL, (uint16_t)A(c, 3), (uint16_t)length, txt,
                                       old_registered, o));
}

BRIDGE(b_DNSServiceBrowserCreate)
{
    struct old *o = old_begin(A(c, 2), A(c, 3));
    old_begun(c, o, DNSServiceBrowse(&o->host, 0, interface_for(0), AS(c, 0), AS(c, 1), old_browsed, o));
}

BRIDGE(b_DNSServiceResolverResolve)
{
    struct old *o = old_begin(A(c, 3), A(c, 4));
    old_begun(c, o, DNSServiceResolve(&o->host, 0, interface_for(0), AS(c, 0), AS(c, 1), AS(c, 2), old_resolved, o));
}

BRIDGE(b_DNSServiceDomainEnumerationCreate)
{
    struct old *o = old_begin(A(c, 1), A(c, 2));
    DNSServiceFlags which = A(c, 0) ? kDNSServiceFlagsRegistrationDomains : kDNSServiceFlagsBrowseDomains;
    old_begun(c, o, DNSServiceEnumerateDomains(&o->host, which, interface_for(0), old_domain, o));
}

static struct old *old_at(uint32_t handle) { return object(handle, OLD_MAGIC); }

BRIDGE(b_DNSServiceDiscoveryMachPort) { R32(c, old_at(A(c, 0)) ? old_at(A(c, 0))->port : 0); }

BRIDGE(b_DNSServiceDiscoveryDeallocate)
{
    struct old *o = old_at(A(c, 0));
    if (!o) return;
    DNSServiceRef host = o->host;
    dispatch_sync(o->queue, ^{
        DNSServiceRefDeallocate(host);
        if (o->lookup) DNSServiceRefDeallocate(o->lookup);
    });
    dispatch_sync(o->queue, ^{});
    pthread_mutex_lock(&lock);
    for (struct old **link = &olds; *link; link = &(*link)->next) {
        if (*link != o) continue;
        *link = o->next;
        break;
    }
    struct reply *stale = NULL;
    for (struct reply **link = &replies; *link;) {
        struct reply *r = *link;
        if (r->from != o) {
            link = &r->next;
            continue;
        }
        *link = r->next;
        r->next = stale;
        stale = r;
    }
    pthread_mutex_unlock(&lock);
    for (struct reply *next; stale; stale = next) {
        next = stale->next;
        free_reply(stale);
    }
    handle_drop(o->guest);
    mach_port_mod_refs(mach_task_self(), o->port, MACH_PORT_RIGHT_RECEIVE, -1);
    dispatch_release(o->queue);
    o->magic = 0;
    free(o->txt);
    free(o);
}

BRIDGE(b_DNSServiceRegistrationAddRecord)
{
    struct old *o = old_at(A(c, 0));
    DNSRecordRef record = NULL;
    int added = o && o->record_count < 64 &&
                !DNSServiceAddRecord(o->host, &record, 0, (uint16_t)A(c, 1), (uint16_t)A(c, 2), AP(c, 3), A(c, 4));
    if (added) o->records[o->record_count++] = record;
    R32(c, added ? o->record_count : 0);
}

static DNSRecordRef old_record(const struct old *o, uint32_t reference)
{
    return o && reference && reference <= o->record_count ? o->records[reference - 1] : NULL;
}

BRIDGE(b_DNSServiceRegistrationUpdateRecord)
{
    struct old *o = old_at(A(c, 0));
    DNSRecordRef record = old_record(o, A(c, 1));
    int known = o && (record || !A(c, 1));
    R32(c, (uint32_t)(known ? DNSServiceUpdateRecord(o->host, record, 0, (uint16_t)A(c, 2), AP(c, 3), A(c, 4)) : kDNSServiceErr_BadReference));
}

BRIDGE(b_DNSServiceRegistrationRemoveRecord)
{
    struct old *o = old_at(A(c, 0));
    DNSRecordRef record = old_record(o, A(c, 1));
    DNSServiceErrorType error = record ? DNSServiceRemoveRecord(o->host, record, 0) : kDNSServiceErr_BadReference;
    if (!error) o->records[A(c, 1) - 1] = NULL;
    R32(c, (uint32_t)error);
}

static const struct bridge_def defs[] = {
#define D(name) BFN("_" #name, b_##name)
    D(DNSServiceAddRecord), D(DNSServiceBrowse), D(DNSServiceBrowserCreate), D(DNSServiceConstructFullName), D(DNSServiceCreateConnection),
    D(DNSServiceDiscoveryDeallocate), D(DNSServiceDiscoveryMachPort), D(DNSServiceDiscovery_handleReply), D(DNSServiceDomainEnumerationCreate),
    D(DNSServiceEnumerateDomains), D(DNSServiceGetAddrInfo), D(DNSServiceGetProperty), D(DNSServiceNATPortMappingCreate), D(DNSServiceProcessResult),
    D(DNSServiceQueryRecord), D(DNSServiceReconfirmRecord), D(DNSServiceRefDeallocate), D(DNSServiceRefSockFD), D(DNSServiceRegister),
    D(DNSServiceRegisterRecord), D(DNSServiceRegistrationAddRecord), D(DNSServiceRegistrationCreate), D(DNSServiceRegistrationRemoveRecord),
    D(DNSServiceRegistrationUpdateRecord), D(DNSServiceRemoveRecord), D(DNSServiceResolve), D(DNSServiceResolverResolve),
    D(DNSServiceSetDispatchQueue), D(DNSServiceUpdateRecord), D(TXTRecordContainsKey), D(TXTRecordCreate), D(TXTRecordDeallocate),
    D(TXTRecordGetBytesPtr), D(TXTRecordGetCount), D(TXTRecordGetItemAtIndex), D(TXTRecordGetLength), D(TXTRecordGetValuePtr),
    D(TXTRecordRemoveValue), D(TXTRecordSetValue),
};

void bridge_bonjour_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
