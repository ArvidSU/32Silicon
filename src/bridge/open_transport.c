#include "bridge.h"

#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

int s32_network_disabled(void);
int s32_host_resolvable(const char *host);
int s32_ot_dotted_host(const char *text, uint32_t *host);

#define UNIX_ERROR(e) (-3199 - (e))

enum {
    OT_OK = 0,
    OT_BAD_ADDRESS = -3150,
    OT_BAD_OPTION = -3151,
    OT_ACCESS = -3152,
    OT_OUT_OF_STATE = -3155,
    OT_BAD_SEQUENCE = -3156,
    OT_LOOK = -3158,
    OT_BAD_DATA = -3159,
    OT_OVERFLOW = -3160,
    OT_FLOW = -3161,
    OT_NO_DATA = -3162,
    OT_NO_DISCONNECT = -3163,
    OT_BAD_FLAG = -3165,
    OT_NO_RELEASE = -3166,
    OT_NOT_SUPPORTED = -3167,
    OT_BAD_STRUCTURE = -3169,
    OT_BAD_NAME = -3170,
    OT_BAD_QUEUE = -3171,
    OT_BAD_REFERENCE = UNIX_ERROR(9),
    OT_NOT_FOUND = UNIX_ERROR(2),
    OT_NO_MEMORY = UNIX_ERROR(12),
    OT_INVALID = UNIX_ERROR(22),
};

enum { UNBOUND = 1, IDLE, CONNECTING, INCOMING, CONNECTED, CLOSED_OUT, CLOSED_IN };

enum {
    T_LISTEN = 1, T_CONNECT = 2, T_DATA = 4, T_EXDATA = 8, T_DISCONNECT = 0x10, T_ORDREL = 0x80, T_GODATA = 0x100, T_PASSCON = 0x1000,
    T_BINDCOMPLETE = 0x20000001, T_UNBINDCOMPLETE, T_ACCEPTCOMPLETE, T_REPLYCOMPLETE, T_DISCONNECTCOMPLETE, T_OPTMGMTCOMPLETE,
    T_OPENCOMPLETE, T_GETPROTADDRCOMPLETE, T_RESOLVEADDRCOMPLETE, T_GETINFOCOMPLETE,
    T_MEMORYRELEASED = 0x2000000c, SYNC_IDLE = 0x20000011,
    T_STRINGTOADDRESS = 0x10000001, T_ADDRESSTONAME, T_SYSINFO, T_MAILEXCHANGE, T_QUERY,
};

enum { TCP = 1, UDP = 2, SERVICES = 4, ANY = 7 };
enum { MORE = 1, EXPEDITED = 2 };
enum { ADDRESS = 16, OPTIONS_SIZE = 512, DATAGRAM = 65508 };
enum { IS_OTDATA = 0xfffffffeu, IS_OTBUFFER = 0xfffffffdu };

struct event {
    uint32_t code, cookie;
    int32_t result;
};

struct caller {
    struct caller *next;
    int fd;
    uint32_t sequence;
};

struct setting {
    int level, name;
    socklen_t size;
    uint8_t value[8];
};

struct provider {
    struct provider *next;
    uint32_t ref, context;
    int references, kind, fd, state;
    int asynchronous, blocking, acking, idle_events, closed;
    int connecting, want_caller, want_data, want_space, ended;
    uint32_t notifier, argument;
    int entered, running;
    pthread_t runner;
    uint32_t look;
    struct event *events;
    size_t event_count, event_room;
    int waits, cancel, reason;
    char urgent;
    struct sockaddr_in asked;
    uint32_t queue, sequence, callers;
    struct caller *caller;
    struct setting settings[16];
    int setting_count;
    uint8_t *datagram;
    size_t datagram_at, datagram_size;
    int datagram_first;
    struct sockaddr_in datagram_from;
};

struct task {
    struct task *next;
    uint32_t ref, context, function, argument;
    int is_timer, due;
    uint64_t deadline;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t idle = PTHREAD_COND_INITIALIZER;
static struct provider *providers;
static struct task *tasks;
static uint32_t contexts[64];
static int application_open, queue_fd = -1;

static uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

static int context_open(uint32_t context)
{
    if (!context) return application_open;
    for (int k = 0; k < 64; ++k)
        if (contexts[k] == context) return 1;
    return 0;
}

/* providers */

static struct provider *find(uint32_t ref)
{
    if (!ref) return NULL;
    struct provider *p = providers;
    while (p && p->ref != ref) p = p->next;
    return p;
}

static struct provider *take(uint32_t ref, int kinds)
{
    pthread_mutex_lock(&lock);
    struct provider *p = find(ref);
    if (p && (p->kind & kinds)) {
        p->references++;
        return p;
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

static void release(struct provider *p)
{
    if (--p->references) return;
    if (p->fd >= 0) close(p->fd);
    for (struct caller *k = p->caller, *next; k; k = next) {
        next = k->next;
        close(k->fd);
        free(k);
    }
    free(p->events);
    free(p->datagram);
    gfree(p->ref);
    free(p);
}

static void give(struct provider *p)
{
    release(p);
    pthread_mutex_unlock(&lock);
}

static void wake(void)
{
    struct kevent e;
    if (queue_fd < 0) return;
    EV_SET(&e, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
    kevent(queue_fd, &e, 1, NULL, 0, NULL);
}

static void push_event(struct provider *p, uint32_t code, int32_t result, uint32_t cookie)
{
    if (!p->notifier || p->closed) return;
    if (p->event_count == p->event_room) {
        size_t room = p->event_room ? p->event_room * 2 : 8;
        struct event *grown = realloc(p->events, room * sizeof(*grown));
        if (!grown) return;
        p->events = grown;
        p->event_room = room;
    }
    p->events[p->event_count++] = (struct event){code, cookie, result};
}

/* A notifier never runs twice at once: what comes in meanwhile waits, and whoever runs it delivers that too. */
static void drain(struct provider *p)
{
    if (p->running || p->entered) return;
    p->references++;
    while (p->event_count && p->notifier && !p->entered) {
        struct event e = p->events[0];
        memmove(p->events, p->events + 1, --p->event_count * sizeof(e));
        uint32_t function = p->notifier, argument = p->argument;
        p->running = 1;
        p->runner = pthread_self();
        pthread_mutex_unlock(&lock);
        cpu_call(function, (uint32_t[]){argument, e.code, (uint32_t)e.result, e.cookie}, 4);
        pthread_mutex_lock(&lock);
        p->running = 0;
        pthread_cond_broadcast(&idle);
    }
    release(p);
}

static void wait_for_notifier(struct provider *p)
{
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME, &limit);
    limit.tv_sec += 2;
    while (p->running && !pthread_equal(p->runner, pthread_self()))
        if (pthread_cond_timedwait(&idle, &lock, &limit) == ETIMEDOUT) break;
}

static void drop_events(struct provider *p, uint32_t code)
{
    size_t kept = 0;
    for (size_t k = 0; k < p->event_count; ++k)
        if (p->events[k].code != code) p->events[kept++] = p->events[k];
    p->event_count = kept;
}

static void happened(struct provider *p, uint32_t code)
{
    if (p->look & code) return;
    p->look |= code;
    push_event(p, code, 0, 0);
    if (p->event_count) wake();
}

static void disconnected(struct provider *p, int reason)
{
    p->reason = bridge_errno_to_guest(reason);
    p->connecting = p->want_data = p->want_space = 0;
    happened(p, T_DISCONNECT);
}

/* sockets */

static int open_socket(struct provider *p)
{
    int one = 1;
    int fd = socket(AF_INET, p->kind == UDP ? SOCK_DGRAM : SOCK_STREAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    return fd;
}

static void use_socket(struct provider *p, int fd)
{
    if (p->fd >= 0) close(p->fd);
    p->fd = fd;
    p->ended = 0;
    for (int k = 0; k < p->setting_count; ++k)
        setsockopt(fd, p->settings[k].level, p->settings[k].name, p->settings[k].value, p->settings[k].size);
}

static void *loop(void *unused);

static void start_loop(void)
{
    pthread_t thread;
    struct kevent e;
    if (queue_fd >= 0 || (queue_fd = kqueue()) < 0) return;
    fcntl(queue_fd, F_SETFD, FD_CLOEXEC);
    EV_SET(&e, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
    kevent(queue_fd, &e, 1, NULL, 0, NULL);
    if (!pthread_create(&thread, NULL, loop, NULL)) pthread_detach(thread);
}

static void watch(struct provider *p)
{
    if (!p->notifier) return;
    start_loop();
    if (p->fd < 0) return;
    struct kevent e[3];
    void *ref = (void *)(uintptr_t)p->ref;
    EV_SET(&e[0], p->fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, ref);
    EV_SET(&e[1], p->fd, EVFILT_WRITE, EV_ADD | EV_CLEAR, 0, 0, ref);
    EV_SET(&e[2], p->fd, EVFILT_EXCEPT, EV_ADD | EV_CLEAR, NOTE_OOB, 0, ref);
    for (int k = 0; k < (p->kind == TCP ? 3 : 2); ++k) kevent(queue_fd, &e[k], 1, NULL, 0, NULL);
}

static int bind_socket(int fd, struct sockaddr_in a)
{
    uint32_t host = ntohl(a.sin_addr.s_addr);
    if (s32_network_disabled()) {
        if (host == INADDR_ANY) a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        else if (host >> 24 != 127) return errno = EADDRNOTAVAIL, -1;
    }
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    return bind(fd, (struct sockaddr *)&a, sizeof(a));
}

static int may_reach(const struct sockaddr_in *a)
{
    return !s32_network_disabled() || ntohl(a->sin_addr.s_addr) >> 24 == 127;
}

static void start_listening(struct provider *p)
{
    listen(p->fd, (int)p->queue);
    p->want_caller = 1;
}

/* a connection is over: the endpoint keeps its address, which takes a new socket */
static void back_to_idle(struct provider *p)
{
    int one = 1, fd = open_socket(p);
    if (p->fd >= 0) close(p->fd);
    p->fd = -1;
    p->state = IDLE;
    p->look = 0;
    p->connecting = p->want_data = p->want_space = 0;
    drop_events(p, T_DATA);
    drop_events(p, T_ORDREL);
    drop_events(p, T_DISCONNECT);
    if (fd < 0) return;
    use_socket(p, fd);
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind_socket(fd, p->asked)) {
        struct sockaddr_in other = p->asked;
        other.sin_port = 0;
        bind_socket(fd, other);
    }
    if (p->queue) start_listening(p);
    watch(p);
}

static void connected(struct provider *p)
{
    p->state = CONNECTED;
    p->connecting = p->want_space = 0;
    p->look = 0;
    p->want_data = 1;
}

static int ready(int fd, short events)
{
    struct pollfd f = {fd, events, 0};
    return poll(&f, 1, 0) > 0;
}

static int socket_error(int fd)
{
    int e = 0;
    socklen_t n = sizeof(e);
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n);
    return e;
}

/* looks at the socket and records what OTLook and the notifier have to say about it */
static void check(struct provider *p)
{
    char byte;
    if (p->fd < 0 || p->closed) return;
    if (p->kind == UDP) {
        if (p->state != IDLE || !p->want_data) return;
        if (recv(p->fd, &byte, 1, MSG_PEEK) >= 0) {
            p->want_data = 0;
            happened(p, T_DATA);
        }
    } else if (p->state == CONNECTING) {
        if (!p->connecting || !ready(p->fd, POLLOUT)) return;
        int e = socket_error(p->fd);
        p->connecting = 0;
        if (e) disconnected(p, e);
        else happened(p, T_CONNECT);
        return;
    } else if (p->state == IDLE || p->state == INCOMING) {
        if (!p->queue || !p->want_caller || p->callers >= p->queue || !ready(p->fd, POLLIN)) return;
        p->want_caller = 0;
        p->state = INCOMING;
        happened(p, T_LISTEN);
    } else if (p->state >= CONNECTED && !(p->look & T_DISCONNECT)) {
        int e = socket_error(p->fd);
        if (e) {
            disconnected(p, e);
            return;
        }
        if (p->state != CLOSED_IN) {
            if (!(p->look & T_EXDATA) && recv(p->fd, &p->urgent, 1, MSG_OOB) == 1) happened(p, T_EXDATA);
            if (!(p->look & (T_DATA | T_ORDREL))) {
                ssize_t n = recv(p->fd, &byte, 1, MSG_PEEK);
                if (n < 0 && errno != EAGAIN) {
                    disconnected(p, errno);
                    return;
                }
                if (!n || (n > 0 && p->want_data)) {
                    p->want_data = 0;
                    happened(p, n ? T_DATA : T_ORDREL);
                }
            }
        }
    }
    if (p->want_space && ready(p->fd, POLLOUT)) {
        p->want_space = 0;
        happened(p, T_GODATA);
    }
}

/* waits a moment inside a synchronous call; anything but 0 ends the call */
static int wait_a_moment(struct provider *p, short events)
{
    struct pollfd f = {p->fd, events, 0};
    if (p->closed) return OT_BAD_REFERENCE;
    p->waits++;
    pthread_mutex_unlock(&lock);
    poll(&f, 1, p->idle_events ? 10 : 50);
    pthread_mutex_lock(&lock);
    p->waits--;
    if (p->idle_events && p->notifier && !p->entered) {
        push_event(p, SYNC_IDLE, 0, 0);
        drain(p);
    }
    if (p->closed) return OT_BAD_REFERENCE;
    int result = p->cancel;
    p->cancel = 0;
    return result;
}

/* the thread that notifiers and tasks run on */

static uint64_t run_tasks(void)
{
    uint64_t next = 0;
    int again = 1;
    while (again) {
        again = 0;
        next = 0;
        for (struct task *t = tasks; t; t = t->next) {
            if (t->is_timer && t->deadline && t->deadline <= now()) {
                t->deadline = 0;
                t->due = 1;
            }
            if (t->due) {
                uint32_t function = t->function, argument = t->argument;
                t->due--;
                pthread_mutex_unlock(&lock);
                cpu_call(function, &argument, 1);
                pthread_mutex_lock(&lock);
                again = 1;
                break;
            }
            if (t->deadline && (!next || t->deadline < next)) next = t->deadline;
        }
    }
    return next;
}

static void *loop(void *unused)
{
    (void)unused;
    pthread_setname_np("Open Transport");
    pthread_mutex_lock(&lock);
    for (;;) {
        uint64_t next = run_tasks(), t = now();
        for (struct provider *p = providers; p;) {
            if (p->event_count && !p->running && !p->entered) {
                drain(p);
                p = providers;
            } else {
                p = p->next;
            }
        }
        struct kevent e[32];
        struct timespec limit = {0, 0};
        if (next > t) limit = (struct timespec){(time_t)((next - t) / 1000000000), (long)((next - t) % 1000000000)};
        pthread_mutex_unlock(&lock);
        int n = kevent(queue_fd, NULL, 0, e, 32, next ? &limit : NULL);
        pthread_mutex_lock(&lock);
        for (int k = 0; k < n; ++k) {
            if (e[k].filter == EVFILT_USER) continue;
            struct provider *p = find((uint32_t)(uintptr_t)e[k].udata);
            if (!p) continue;
            if (e[k].filter == EVFILT_READ && (e[k].flags & EV_EOF)) p->ended = 1;
            check(p);
        }
    }
    return NULL;
}

/* addresses */

static int address_from_name(const char *text, struct sockaddr_in *out)
{
    char host[256];
    unsigned port = 0;
    const char *colon = strrchr(text, ':');
    size_t n = colon ? (size_t)(colon - text) : strlen(text);
    if (n >= sizeof(host)) return OT_BAD_NAME;
    memcpy(host, text, n);
    host[n] = 0;
    if (colon) port = (unsigned)strtoul(colon + 1, NULL, 10);
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *found = NULL;
    if (!n || !s32_host_resolvable(host) || getaddrinfo(host, NULL, &hints, &found) || !found) return OT_BAD_NAME;
    *out = *(struct sockaddr_in *)found->ai_addr;
    out->sin_port = htons((uint16_t)port);
    freeaddrinfo(found);
    return OT_OK;
}

static int is_name(uint32_t netbuf) { return gr32(netbuf + 4) > 2 && gr32(netbuf + 8) && gr16(gr32(netbuf + 8)) == 42; }

static void name_text(uint32_t netbuf, char text[256])
{
    uint32_t n = gr32(netbuf + 4) - 2;
    if (n > 255) n = 255;
    memcpy(text, gp(gr32(netbuf + 8) + 2), n);
    text[n] = 0;
}

static int address_in(uint32_t netbuf, struct sockaddr_in *out)
{
    uint32_t length = gr32(netbuf + 4), a = gr32(netbuf + 8);
    memset(out, 0, sizeof(*out));
    if (is_name(netbuf)) {
        char text[256];
        name_text(netbuf, text);
        pthread_mutex_unlock(&lock);
        int e = address_from_name(text, out);
        pthread_mutex_lock(&lock);
        return e;
    }
    if (length < 8 || !a) return UNIX_ERROR(49);
    out->sin_len = sizeof(*out);
    out->sin_family = AF_INET;
    out->sin_port = htons(gr16(a + 2));
    out->sin_addr.s_addr = htonl(gr32(a + 4));
    return OT_OK;
}

/* where an endpoint is bound; without a network every address is really the loopback one */
static void bound_address(struct provider *p, struct sockaddr_in *a)
{
    socklen_t n = sizeof(*a);
    getsockname(p->fd, (struct sockaddr *)a, &n);
    if (p->state < CONNECTED && !p->asked.sin_addr.s_addr) a->sin_addr.s_addr = 0;
}

static int too_small(uint32_t netbuf) { return gr32(netbuf) && gr32(netbuf) < ADDRESS; }

static int address_out(uint32_t netbuf, const struct sockaddr_in *in)
{
    if (too_small(netbuf)) return OT_OVERFLOW;
    if (!in || !gr32(netbuf) || !gr32(netbuf + 8)) {
        gw32(netbuf + 4, 0);
        return OT_OK;
    }
    uint32_t a = gr32(netbuf + 8);
    gw16(a, AF_INET);
    gw16(a + 2, ntohs(in->sin_port));
    gw32(a + 4, ntohl(in->sin_addr.s_addr));
    memset(gp(a + 8), 0, 8);
    gw32(netbuf + 4, ADDRESS);
    return OT_OK;
}

static int call_out(uint32_t call, const struct sockaddr_in *from, uint32_t sequence)
{
    int e = address_out(call, from);
    if (e) return e;
    gw32(call + 16, 0);
    gw32(call + 28, 0);
    gw32(call + 36, sequence);
    return OT_OK;
}

static void answer(struct gcall *c, int32_t result) { R32(c, (uint32_t)result); }

/* the end of a call that a notifier hears about when the endpoint is asynchronous */
static void finish(struct gcall *c, struct provider *p, uint32_t code, int32_t result, uint32_t cookie)
{
    if (p->asynchronous && p->notifier) {
        push_event(p, code, result, cookie);
        drain(p);
        result = OT_OK;
    }
    answer(c, result);
    give(p);
}

static void stop(struct gcall *c, struct provider *p, int32_t result)
{
    answer(c, result);
    give(p);
}

#define TAKE(kinds) \
    struct provider *p = take(A(c, 0), kinds); \
    if (!p) { \
        answer(c, OT_BAD_REFERENCE); \
        return; \
    }
#define ONLY(wanted) \
    if (!(p->kind & (wanted))) { \
        stop(c, p, OT_NOT_SUPPORTED); \
        return; \
    }
#define NEED(condition, error) \
    if (!(condition)) { \
        stop(c, p, error); \
        return; \
    }

/* starting and stopping */

BRIDGE(b_InitOpenTransportInContext)
{
    uint32_t flags = A(c, 0), out = A(c, 1);
    int e = OT_OK;
    pthread_mutex_lock(&lock);
    if (flags == 1) {
        if (application_open) e = OT_INVALID;
        else application_open = 1;
        if (!e && out) gw32(out, 0);
    } else if (flags > 2 || !out) {
        e = OT_INVALID;
    }
    if (!e && out) {
        e = OT_NO_MEMORY;
        for (int k = 0; k < 64 && e; ++k) {
            if (contexts[k]) continue;
            contexts[k] = gcalloc(1, 16);
            if (flags == 1) gw32(contexts[k], 1);
            gw32(out, contexts[k]);
            e = OT_OK;
        }
    }
    pthread_mutex_unlock(&lock);
    answer(c, e);
}

static void close_provider(struct provider *p)
{
    p->closed = 1;
    p->event_count = 0;
    wait_for_notifier(p);
    struct provider **at = &providers;
    while (*at && *at != p) at = &(*at)->next;
    if (*at) {
        *at = p->next;
        if (p->fd >= 0) close(p->fd);
        p->fd = -1;
        release(p);
    }
}

BRIDGE(b_CloseOpenTransportInContext)
{
    uint32_t context = A(c, 0);
    pthread_mutex_lock(&lock);
    if (context_open(context)) {
        int application = !context || gr32(context) == 1;
        for (int k = 0; k < 64; ++k) {
            if (!contexts[k] || (contexts[k] != context && !(application && gr32(contexts[k]) == 1))) continue;
            for (struct provider *p = providers; p; p = p->next)
                if (p->context == contexts[k]) p->context = context;
            for (struct task *t = tasks; t; t = t->next)
                if (t->context == contexts[k]) t->context = context;
            if (contexts[k] != context) gfree(contexts[k]);
            contexts[k] = 0;
        }
        for (struct provider *p = providers; p;) {
            if (p->context == context || (application && !p->context)) {
                p->references++;
                close_provider(p);
                release(p);
                p = providers;
            } else {
                p = p->next;
            }
        }
        for (struct task **t = &tasks; *t;) {
            struct task *k = *t;
            if (k->context == context || (application && !k->context)) {
                *t = k->next;
                gfree(k->ref);
                free(k);
            } else {
                t = &k->next;
            }
        }
        if (application) application_open = 0;
        if (context) gfree(context);
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_unsupported) { answer(c, OT_NOT_SUPPORTED); }
BRIDGE(b_bad_reference) { answer(c, OT_BAD_REFERENCE); }
BRIDGE(b_OTCanMakeSyncCall) { R32(c, 1); }

BRIDGE(b_OTAllocMemInContext) { R32(c, context_open(A(c, 1)) ? gmalloc(A(c, 0)) : 0); }
BRIDGE(b_OTFreeMem) { gfree(A(c, 0)); }

/* configurations: a guest block with a mark and the kind of provider */
enum { MARK = 0x4f544366, RAW_IP = 8 };

BRIDGE(b_OTCreateConfiguration)
{
    const char *path = AS(c, 0);
    int kind = !strcmp(path, "tcp") ? TCP : !strcmp(path, "udp") ? UDP : !strcmp(path, "dnr") ? SERVICES : !strcmp(path, "rawip") ? RAW_IP : 0;
    if (!kind) {
        R32(c, 0xffffffffu);
        return;
    }
    uint32_t made = gcalloc(1, 16);
    gw32(made, MARK);
    gw32(made + 4, (uint32_t)kind);
    R32(c, made);
}
static int is_configuration(uint32_t g) { return g && g < 0xfffffff0u && gr32(g) == MARK; }
BRIDGE(b_OTCloneConfiguration)
{
    if (is_configuration(A(c, 0))) R32(c, gmemdup(gp(A(c, 0)), 16));
    else R32(c, A(c, 0));
}
BRIDGE(b_OTDestroyConfiguration)
{
    if (!is_configuration(A(c, 0))) return;
    gw32(A(c, 0), 0);
    gfree(A(c, 0));
}

/* opening uses the configuration up */
static int configured(uint32_t g)
{
    if (g == 0xfffffffdu) return SERVICES;
    if (!is_configuration(g)) return 0;
    int kind = (int)gr32(g + 4);
    gw32(g, 0);
    gfree(g);
    return kind;
}

static struct provider *open_provider(uint32_t configuration, int kinds, uint32_t context, int *error)
{
    int kind = configured(configuration);
    *error = OT_INVALID;
    if (!context_open(context)) return NULL;
    *error = !configuration ? OT_NO_MEMORY : kind == RAW_IP ? UNIX_ERROR(EPERM) : OT_BAD_NAME;
    if (!(kind & kinds)) return NULL;
    struct provider *p = calloc(1, sizeof(*p));
    p->ref = gcalloc(1, 32);
    p->context = context;
    p->references = 1;
    p->kind = kind;
    p->state = UNBOUND;
    p->fd = -1;
    if (kind != SERVICES && (p->fd = open_socket(p)) < 0) {
        *error = UNIX_ERROR(bridge_errno_to_guest(errno));
        release(p);
        return NULL;
    }
    p->next = providers;
    providers = p;
    *error = OT_OK;
    return p;
}

static void write_info(struct provider *p, uint32_t info)
{
    static const uint32_t tcp[8] = {ADDRESS, OPTIONS_SIZE, 0, (uint32_t)-1, (uint32_t)-2, (uint32_t)-2, 2, 0x40000002};
    static const uint32_t udp[8] = {ADDRESS, OPTIONS_SIZE, DATAGRAM, (uint32_t)-2, (uint32_t)-2, (uint32_t)-2, 3, 0x40000003};
    if (info) memcpy(gp(info), p->kind == TCP ? tcp : udp, 32);
}

static void open_now(struct gcall *c, int kinds, uint32_t info, uint32_t error, uint32_t context)
{
    int e;
    pthread_mutex_lock(&lock);
    struct provider *p = open_provider(A(c, 0), kinds, context, &e);
    if (p) write_info(p, info);
    if (error) gw32(error, (uint32_t)e);
    R32(c, p ? p->ref : 0);
    pthread_mutex_unlock(&lock);
}

static void open_later(struct gcall *c, int kinds, uint32_t info, uint32_t notifier, uint32_t argument, uint32_t context)
{
    int e;
    pthread_mutex_lock(&lock);
    struct provider *p = open_provider(A(c, 0), kinds, context, &e);
    if (p) {
        p->references++;
        write_info(p, info);
        p->asynchronous = 1;
        p->notifier = notifier;
        p->argument = argument;
        watch(p);
        push_event(p, T_OPENCOMPLETE, OT_OK, p->ref);
        drain(p);
        release(p);
    }
    answer(c, e);
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_OTOpenEndpointInContext) { open_now(c, TCP | UDP, A(c, 2), A(c, 3), A(c, 4)); }
BRIDGE(b_OTAsyncOpenEndpointInContext) { open_later(c, TCP | UDP, A(c, 2), A(c, 3), A(c, 4), A(c, 5)); }
BRIDGE(b_OTOpenInternetServicesInContext) { open_now(c, SERVICES, 0, A(c, 2), A(c, 3)); }
BRIDGE(b_OTAsyncOpenInternetServicesInContext) { open_later(c, SERVICES, 0, A(c, 2), A(c, 3), A(c, 4)); }
BRIDGE(b_OTOpenMapperInContext)
{
    configured(A(c, 0));
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)OT_BAD_NAME);
    R32(c, 0);
}
BRIDGE(b_OTAsyncOpenMapperInContext)
{
    configured(A(c, 0));
    answer(c, OT_BAD_NAME);
}
BRIDGE(b_OTOpenAppleTalkServicesInContext)
{
    configured(A(c, 0));
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)OT_NOT_SUPPORTED);
    R32(c, 0);
}
BRIDGE(b_OTAsyncOpenAppleTalkServicesInContext)
{
    configured(A(c, 0));
    answer(c, OT_NOT_SUPPORTED);
}

BRIDGE(b_OTCloseProvider)
{
    TAKE(ANY);
    close_provider(p);
    stop(c, p, OT_OK);
}

/* modes */

BRIDGE(b_OTIoctl)
{
    TAKE(ANY);
    stop(c, p, OT_INVALID);
}
static void set_mode(struct gcall *c, size_t offset, int value)
{
    TAKE(ANY);
    *(int *)((char *)p + offset) = value;
    stop(c, p, OT_OK);
}
static void get_mode(struct gcall *c, size_t offset, int flip)
{
    struct provider *p = take(A(c, 0), ANY);
    R32(c, 0);
    if (!p) return;
    R32(c, *(int *)((char *)p + offset) != flip);
    give(p);
}
BRIDGE(b_OTSetAsynchronous) { set_mode(c, offsetof(struct provider, asynchronous), 1); }
BRIDGE(b_OTSetSynchronous) { set_mode(c, offsetof(struct provider, asynchronous), 0); }
BRIDGE(b_OTIsSynchronous) { get_mode(c, offsetof(struct provider, asynchronous), 1); }
BRIDGE(b_OTSetBlocking) { set_mode(c, offsetof(struct provider, blocking), 1); }
BRIDGE(b_OTSetNonBlocking) { set_mode(c, offsetof(struct provider, blocking), 0); }
BRIDGE(b_OTIsBlocking) { get_mode(c, offsetof(struct provider, blocking), 0); }
BRIDGE(b_OTIsAckingSends) { get_mode(c, offsetof(struct provider, acking), 0); }
BRIDGE(b_OTDontAckSends) { set_mode(c, offsetof(struct provider, acking), 0); }
BRIDGE(b_OTUseSyncIdleEvents) { set_mode(c, offsetof(struct provider, idle_events), (A(c, 1) & 0xff) != 0); }
BRIDGE(b_OTAckSends)
{
    TAKE(ANY);
    NEED(p->notifier, OT_ACCESS);
    p->acking = 1;
    stop(c, p, OT_OK);
}
BRIDGE(b_OTCancelSynchronousCalls)
{
    TAKE(ANY);
    if (p->waits) p->cancel = (int32_t)A(c, 1) ? (int32_t)A(c, 1) : OT_LOOK;
    stop(c, p, OT_OK);
}

BRIDGE(b_OTInstallNotifier)
{
    TAKE(ANY);
    NEED(!p->notifier, OT_ACCESS);
    NEED(A(c, 1), OT_INVALID);
    p->notifier = A(c, 1);
    p->argument = A(c, 2);
    for (uint32_t code = 1; code <= T_GODATA; code <<= 1)
        if (p->look & code) push_event(p, code, 0, 0);
    watch(p);
    if (p->event_count) wake();
    stop(c, p, OT_OK);
}
BRIDGE(b_OTRemoveNotifier)
{
    struct provider *p = take(A(c, 0), ANY);
    if (!p) return;
    p->notifier = 0;
    p->event_count = 0;
    p->acking = 0;
    wait_for_notifier(p);
    give(p);
}
BRIDGE(b_OTEnterNotifier)
{
    struct provider *p = take(A(c, 0), ANY);
    R32(c, 0);
    if (!p) return;
    if (!p->entered) {
        p->entered = 1;
        wait_for_notifier(p);
        R32(c, 1);
    }
    give(p);
}
BRIDGE(b_OTLeaveNotifier)
{
    struct provider *p = take(A(c, 0), ANY);
    if (!p) return;
    p->entered = 0;
    drain(p);
    give(p);
}

/* what an endpoint is and does */

BRIDGE(b_OTGetEndpointInfo)
{
    TAKE(TCP | UDP);
    write_info(p, A(c, 1));
    finish(c, p, T_GETINFOCOMPLETE, OT_OK, A(c, 1));
}
BRIDGE(b_OTGetEndpointState)
{
    TAKE(TCP | UDP);
    if (p->kind == TCP && p->state <= INCOMING) check(p);
    stop(c, p, p->state);
}
BRIDGE(b_OTLook)
{
    static const uint32_t order[] = {T_DISCONNECT, T_LISTEN, T_CONNECT, T_EXDATA, T_DATA, T_ORDREL, T_GODATA};
    struct provider *p = take(A(c, 0), TCP | UDP);
    R32(c, 0);
    if (!p) return;
    check(p);
    for (int k = 0; k < 7; ++k) {
        if (!(p->look & order[k])) continue;
        R32(c, order[k]);
        break;
    }
    give(p);
}

BRIDGE(b_OTBind)
{
    uint32_t request = A(c, 1), reply = A(c, 2);
    int e = OT_OK;
    TAKE(TCP | UDP);
    NEED(p->state == UNBOUND, OT_OUT_OF_STATE);
    struct sockaddr_in a = {.sin_len = sizeof(a), .sin_family = AF_INET};
    if (request && gr32(request + 4)) e = address_in(request, &a);
    if (!e && reply && too_small(reply)) e = OT_OVERFLOW;
    if (!e && p->fd < 0) e = OT_NO_MEMORY;
    if (!e && bind_socket(p->fd, a)) e = UNIX_ERROR(bridge_errno_to_guest(errno));
    if (!e) {
        p->asked = a;
        p->state = IDLE;
        p->queue = request && p->kind == TCP ? gr32(request + 12) : 0;
        if (p->queue) start_listening(p);
        else p->want_data = p->kind == UDP;
        bound_address(p, &a);
        if (reply) {
            address_out(reply, &a);
            gw32(reply + 12, p->queue);
        }
        watch(p);
    }
    finish(c, p, T_BINDCOMPLETE, e, reply);
}

BRIDGE(b_OTUnbind)
{
    TAKE(TCP | UDP);
    NEED(p->state == IDLE, OT_OUT_OF_STATE);
    int fd = open_socket(p);
    p->state = UNBOUND;
    p->look = p->queue = 0;
    p->want_caller = p->want_data = p->want_space = 0;
    p->datagram_at = p->datagram_size = 0;
    if (fd >= 0) {
        use_socket(p, fd);
        watch(p);
    }
    finish(c, p, T_UNBINDCOMPLETE, OT_OK, 0);
}

BRIDGE(b_OTGetProtAddress)
{
    uint32_t bound = A(c, 1), peer = A(c, 2);
    TAKE(TCP | UDP);
    NEED(p->state != UNBOUND, OT_OUT_OF_STATE);
    int e = OT_OK;
    struct sockaddr_in a = {0};
    socklen_t n = sizeof(a);
    if (bound) {
        bound_address(p, &a);
        e = address_out(bound, &a);
    }
    if (peer && !e) e = address_out(peer, p->state < CONNECTED || getpeername(p->fd, (struct sockaddr *)&a, &n) ? NULL : &a);
    finish(c, p, T_GETPROTADDRCOMPLETE, e, peer ? peer : bound);
}

BRIDGE(b_OTResolveAddress)
{
    uint32_t request = A(c, 1), reply = A(c, 2);
    TAKE(TCP | UDP);
    NEED(request && reply, OT_INVALID);
    struct sockaddr_in a;
    if (p->asynchronous && p->notifier && is_name(request)) {
        char *text = malloc(256);
        name_text(request, text);
        if (gmem_share_hook) gmem_share_hook();
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
            struct sockaddr_in found;
            int e = address_from_name(text, &found);
            free(text);
            pthread_mutex_lock(&lock);
            if (!e) e = address_out(reply, &found);
            push_event(p, T_RESOLVEADDRCOMPLETE, e, reply);
            wake();
            give(p);
        });
        answer(c, OT_OK);
        pthread_mutex_unlock(&lock);
        return;
    }
    int e = address_in(request, &a);
    if (!e) e = address_out(reply, &a);
    finish(c, p, T_RESOLVEADDRCOMPLETE, e, reply);
}

/* connections */

static int start_connecting(struct provider *p, struct sockaddr_in a)
{
    if (!may_reach(&a)) return UNIX_ERROR(bridge_errno_to_guest(EACCES));
    if (p->fd < 0) return OT_NO_MEMORY;
    for (int tries = 0;; ++tries) {
        if (!connect(p->fd, (struct sockaddr *)&a, sizeof(a)) || errno == EINPROGRESS) break;
        int e = errno;
        if (e == EADDRINUSE && !tries) {
            struct sockaddr_in asked = p->asked;
            p->asked.sin_port = 0;
            back_to_idle(p);
            p->asked = asked;
            continue;
        }
        if (e != ECONNREFUSED && e != ENETUNREACH && e != EHOSTUNREACH && e != ENETDOWN && e != EHOSTDOWN)
            return UNIX_ERROR(bridge_errno_to_guest(e));
        p->state = CONNECTING;
        disconnected(p, e);
        return OT_OK;
    }
    p->state = CONNECTING;
    p->connecting = 1;
    return OT_OK;
}

static int take_connection(struct provider *p, uint32_t call)
{
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    if (p->look & T_DISCONNECT) return OT_LOOK;
    if (!(p->look & T_CONNECT)) return OT_NO_DATA;
    if (call) {
        int e = call_out(call, getpeername(p->fd, (struct sockaddr *)&a, &n) ? NULL : &a, 0);
        if (e) return e;
    }
    connected(p);
    return OT_OK;
}

static int await_connection(struct provider *p, uint32_t call)
{
    int e;
    for (;;) {
        if (p->state != CONNECTING) return OT_OUT_OF_STATE;
        check(p);
        if ((e = take_connection(p, call)) != OT_NO_DATA) return e;
        if ((e = wait_a_moment(p, POLLOUT))) break;
    }
    if (!p->closed) back_to_idle(p);
    return e;
}

BRIDGE(b_OTConnect)
{
    uint32_t call = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state == IDLE, OT_OUT_OF_STATE);
    NEED(call, OT_INVALID);
    struct sockaddr_in a;
    if (p->asynchronous && is_name(call)) {
        char *text = malloc(256);
        name_text(call, text);
        p->state = CONNECTING;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
            struct sockaddr_in found;
            int e = address_from_name(text, &found);
            free(text);
            pthread_mutex_lock(&lock);
            if (p->state == CONNECTING && !p->closed) {
                if (e || start_connecting(p, found)) disconnected(p, EHOSTUNREACH);
                else check(p);
            }
            give(p);
        });
        answer(c, OT_NO_DATA);
        pthread_mutex_unlock(&lock);
        return;
    }
    int e = address_in(call, &a);
    if (!e) e = p->state == IDLE ? start_connecting(p, a) : OT_OUT_OF_STATE;
    if (!e && p->asynchronous) {
        check(p);
        e = OT_NO_DATA;
    } else if (!e) {
        e = await_connection(p, A(c, 2));
        drain(p);
    }
    stop(c, p, e);
}

BRIDGE(b_OTRcvConnect)
{
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state == CONNECTING, OT_OUT_OF_STATE);
    check(p);
    int e = take_connection(p, A(c, 1));
    if (e == OT_NO_DATA && p->blocking && !p->asynchronous) e = await_connection(p, A(c, 1));
    if (!e) {
        drop_events(p, T_CONNECT);
        check(p);
    }
    stop(c, p, e);
}

BRIDGE(b_OTListen)
{
    uint32_t call = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(call, OT_INVALID);
    NEED(p->state == IDLE || p->state == INCOMING, OT_OUT_OF_STATE);
    NEED(p->queue, OT_BAD_QUEUE);
    NEED(!too_small(call), OT_OVERFLOW);
    int e = OT_NO_DATA;
    while (p->callers < p->queue) {
        struct sockaddr_in from;
        socklen_t n = sizeof(from);
        int fd = accept(p->fd, (struct sockaddr *)&from, &n);
        if (fd >= 0) {
            struct caller *k = calloc(1, sizeof(*k));
            k->fd = fd;
            k->sequence = ++p->sequence;
            k->next = p->caller;
            p->caller = k;
            p->callers++;
            p->state = INCOMING;
            e = call_out(call, &from, k->sequence);
            break;
        }
        if (errno != EAGAIN && errno != ECONNABORTED && errno != EINTR) {
            e = UNIX_ERROR(bridge_errno_to_guest(errno));
            break;
        }
        if (!p->blocking || p->asynchronous) break;
        if ((e = wait_a_moment(p, POLLIN))) break;
        e = OT_NO_DATA;
        if (p->state != IDLE && p->state != INCOMING) break;
    }
    p->look &= ~(uint32_t)T_LISTEN;
    p->want_caller = 1;
    if (p->state == INCOMING && !p->callers) p->state = IDLE;
    if (!e) check(p);
    stop(c, p, e);
}

/* the socket of the caller with this sequence number, or -1 */
static int take_caller(struct provider *p, uint32_t sequence)
{
    for (struct caller **at = &p->caller; *at; at = &(*at)->next) {
        struct caller *k = *at;
        if (k->sequence != sequence) continue;
        int fd = k->fd;
        *at = k->next;
        free(k);
        if (!--p->callers) p->state = IDLE;
        return fd;
    }
    return -1;
}

BRIDGE(b_OTAccept)
{
    uint32_t call = A(c, 2);
    int one = 1;
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(call, OT_INVALID);
    NEED(p->state == INCOMING, OT_OUT_OF_STATE);
    struct provider *worker = find(A(c, 1));
    NEED(worker && worker->kind == TCP, OT_BAD_REFERENCE);
    NEED(worker == p || worker->state == UNBOUND || worker->state == IDLE, OT_OUT_OF_STATE);
    int fd = take_caller(p, gr32(call + 36));
    if (fd < 0) {
        finish(c, p, T_ACCEPTCOMPLETE, OT_BAD_SEQUENCE, A(c, 1));
        answer(c, OT_BAD_SEQUENCE);
        return;
    }
    worker->references++;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    if (worker != p && worker->state == UNBOUND) worker->asked = p->asked;
    use_socket(worker, fd);
    connected(worker);
    push_event(worker, T_PASSCON, OT_OK, worker->ref);
    if (p->asynchronous && p->notifier) {
        push_event(p, T_ACCEPTCOMPLETE, OT_OK, p->ref);
        drain(p);
    }
    drain(worker);
    if (worker->event_count) wake();
    watch(worker);
    release(worker);
    check(p);
    stop(c, p, OT_OK);
}

BRIDGE(b_OTSndDisconnect)
{
    uint32_t call = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state >= CONNECTING, OT_OUT_OF_STATE);
    int e = OT_OK;
    if (p->state == INCOMING) {
        int fd = call ? take_caller(p, gr32(call + 36)) : p->caller ? take_caller(p, p->caller->sequence) : -1;
        if (fd >= 0) close(fd);
        else e = OT_BAD_SEQUENCE;
        check(p);
    } else {
        struct linger now_please = {1, 0};
        if (p->fd >= 0) setsockopt(p->fd, SOL_SOCKET, SO_LINGER, &now_please, sizeof(now_please));
        back_to_idle(p);
    }
    finish(c, p, T_DISCONNECTCOMPLETE, e, call);
}

BRIDGE(b_OTRcvDisconnect)
{
    uint32_t out = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state >= CONNECTING, OT_OUT_OF_STATE);
    check(p);
    NEED(p->look & T_DISCONNECT, OT_NO_DISCONNECT);
    if (out) {
        gw32(out + 4, 0);
        gw32(out + 12, (uint32_t)p->reason);
        gw32(out + 16, 0);
    }
    back_to_idle(p);
    stop(c, p, OT_OK);
}

BRIDGE(b_OTSndOrderlyDisconnect)
{
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state == CONNECTED || p->state == CLOSED_IN, OT_OUT_OF_STATE);
    shutdown(p->fd, SHUT_WR);
    p->want_space = 0;
    p->look &= ~(uint32_t)T_GODATA;
    if (p->state == CONNECTED) p->state = CLOSED_OUT;
    else back_to_idle(p);
    stop(c, p, OT_OK);
}

BRIDGE(b_OTRcvOrderlyDisconnect)
{
    char byte;
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state == CONNECTED || p->state == CLOSED_OUT, OT_OUT_OF_STATE);
    NEED(!(p->look & T_DISCONNECT), OT_LOOK);
    NEED((p->look & T_ORDREL) || recv(p->fd, &byte, 1, MSG_PEEK) == 0, OT_NO_RELEASE);
    drop_events(p, T_ORDREL);
    p->look &= ~(uint32_t)(T_ORDREL | T_DATA);
    p->want_data = 0;
    if (p->state == CONNECTED) p->state = CLOSED_IN;
    else back_to_idle(p);
    stop(c, p, OT_OK);
}

/* data */

/* the bytes to send: in one piece, or as a chain of OTData {next, data, length} */
static const uint8_t *gather(uint32_t buffer, uint32_t *length, uint8_t **owned)
{
    *owned = NULL;
    if (*length != IS_OTDATA) return gp(buffer);
    size_t total = 0;
    for (uint32_t d = buffer; d; d = gr32(d)) total += gr32(d + 8);
    uint8_t *at = *owned = malloc(total + 1);
    for (uint32_t d = buffer; d; d = gr32(d)) {
        memcpy(at, gp(gr32(d + 4)), gr32(d + 8));
        at += gr32(d + 8);
    }
    *length = (uint32_t)total;
    return *owned;
}

static void released(struct provider *p, int32_t sent, uint32_t buffer)
{
    if (!p->acking || sent < 0) return;
    push_event(p, T_MEMORYRELEASED, sent, buffer);
    drain(p);
}

BRIDGE(b_OTSnd)
{
    uint32_t length = A(c, 2), sent = 0;
    uint8_t *owned;
    TAKE(TCP | UDP);
    ONLY(TCP);
    NEED(p->state == CONNECTED || p->state == CLOSED_IN, OT_OUT_OF_STATE);
    NEED(!(p->look & T_DISCONNECT), OT_LOOK);
    const uint8_t *bytes = gather(A(c, 1), &length, &owned);
    int32_t result = length ? OT_OK : OT_BAD_DATA;
    p->look &= ~(uint32_t)T_GODATA;
    while (sent < length) {
        ssize_t n = send(p->fd, bytes + sent, length - sent, A(c, 3) & EXPEDITED ? MSG_OOB : 0);
        if (n >= 0) {
            sent += (uint32_t)n;
            continue;
        }
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != ENOBUFS) {
            disconnected(p, errno);
            result = OT_LOOK;
            break;
        }
        if (!p->blocking) {
            p->want_space = 1;
            result = OT_FLOW;
            break;
        }
        if ((result = wait_a_moment(p, POLLOUT))) break;
        if (p->state != CONNECTED && p->state != CLOSED_IN) {
            result = OT_LOOK;
            break;
        }
    }
    free(owned);
    if (sent) result = (int32_t)sent;
    released(p, result, A(c, 1));
    stop(c, p, result);
}

static uint32_t new_buffer(uint32_t size)
{
    uint32_t b = gcalloc(1, 28 + size);
    gw32(b + 12, b + 28);
    gw32(b + 16, size);
    return b;
}

BRIDGE(b_OTRcv)
{
    uint32_t out = A(c, 1), room = A(c, 2), flags = 0, buffer = 0;
    TAKE(TCP | UDP);
    ONLY(TCP);
    int32_t result;
    for (;;) {
        if (p->state != CONNECTED && p->state != CLOSED_OUT) {
            result = OT_OUT_OF_STATE;
            break;
        }
        if (p->look & T_DISCONNECT) {
            result = OT_LOOK;
            break;
        }
        uint8_t *to = gp(out);
        if (room == IS_OTBUFFER) {
            int waiting = 0;
            ioctl(p->fd, FIONREAD, &waiting);
            uint32_t size = waiting > 0 ? (uint32_t)waiting : 1;
            if (buffer) gfree(buffer);
            buffer = new_buffer(size);
            to = gp(buffer + 28);
        }
        size_t size = buffer ? gr32(buffer + 16) : room;
        if (!size) {
            result = 0;
            break;
        }
        if (p->look & T_EXDATA) {
            p->look &= ~(uint32_t)T_EXDATA;
            *to = (uint8_t)p->urgent;
            flags = EXPEDITED;
            result = 1;
            break;
        }
        ssize_t n = recv(p->fd, to, size, 0);
        if (n > 0) {
            p->look &= ~(uint32_t)T_DATA;
            result = (int32_t)n;
            if (p->ended) check(p);
            break;
        }
        if (n < 0 && errno == EINTR) continue;
        if (!n) {
            p->want_data = 0;
            p->look &= ~(uint32_t)T_DATA;
            happened(p, T_ORDREL);
            result = OT_LOOK;
            break;
        }
        if (errno != EAGAIN) {
            disconnected(p, errno);
            result = OT_LOOK;
            break;
        }
        p->look &= ~(uint32_t)T_DATA;
        p->want_data = 1;
        result = OT_NO_DATA;
        if (!p->blocking || (result = wait_a_moment(p, POLLIN))) break;
    }
    if (buffer && result <= 0) {
        gfree(buffer);
    } else if (buffer) {
        gw32(buffer + 16, (uint32_t)result);
        gw32(out, buffer);
    }
    if (A(c, 3) && result >= 0) gw32(A(c, 3), flags);
    stop(c, p, result);
}

static int next_datagram(struct provider *p)
{
    if (p->datagram_size > p->datagram_at || (p->datagram_first && p->datagram)) return 1;
    if (!p->datagram) p->datagram = malloc(65536);
    socklen_t n = sizeof(p->datagram_from);
    ssize_t got = recvfrom(p->fd, p->datagram, 65536, 0, (struct sockaddr *)&p->datagram_from, &n);
    if (got < 0) {
        p->want_data = 1;
        return 0;
    }
    p->datagram_at = 0;
    p->datagram_size = (size_t)got;
    p->datagram_first = 1;
    return 1;
}

BRIDGE(b_OTCountDataBytes)
{
    TAKE(TCP | UDP);
    int count = 0;
    if (p->kind == UDP) {
        NEED(p->state == IDLE, OT_OUT_OF_STATE);
        if (next_datagram(p)) count = (int)(p->datagram_size - p->datagram_at);
    } else {
        NEED(p->state == CONNECTED || p->state == CLOSED_OUT, OT_OUT_OF_STATE);
        ioctl(p->fd, FIONREAD, &count);
        if (!count) {
            p->look &= ~(uint32_t)T_DATA;
            if (!(p->look & (T_ORDREL | T_DISCONNECT))) p->want_data = 1;
            check(p);
            NEED(!(p->look & (T_ORDREL | T_DISCONNECT)), OT_LOOK);
        }
    }
    if (count && A(c, 1)) gw32(A(c, 1), (uint32_t)count);
    stop(c, p, count ? OT_OK : OT_NO_DATA);
}

BRIDGE(b_OTRcvUData)
{
    uint32_t u = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(UDP);
    NEED(p->state == IDLE, OT_OUT_OF_STATE);
    NEED(u, OT_INVALID);
    p->look &= ~(uint32_t)T_DATA;
    int e = OT_OK;
    while (!next_datagram(p)) {
        e = OT_NO_DATA;
        if (!p->blocking || (e = wait_a_moment(p, POLLIN))) break;
    }
    NEED(!e, e);
    NEED(!p->datagram_first || !too_small(u), OT_OVERFLOW);
    uint32_t size = (uint32_t)(p->datagram_size - p->datagram_at), room = gr32(u + 24);
    if (room == IS_OTBUFFER) {
        uint32_t b = new_buffer(size);
        memcpy(gp(b + 28), p->datagram + p->datagram_at, size);
        gw32(gr32(u + 32), b);
    } else {
        if (size > room) size = room;
        memcpy(gp(gr32(u + 32)), p->datagram + p->datagram_at, size);
    }
    address_out(u, p->datagram_first ? &p->datagram_from : NULL);
    gw32(u + 16, 0);
    gw32(u + 28, size);
    p->datagram_first = 0;
    p->datagram_at += size;
    if (A(c, 2)) gw32(A(c, 2), p->datagram_at < p->datagram_size ? MORE : 0);
    stop(c, p, OT_OK);
}

BRIDGE(b_OTRcvUDErr)
{
    uint32_t out = A(c, 1);
    TAKE(TCP | UDP);
    ONLY(UDP);
    if (out) {
        gw32(out + 4, 0);
        gw32(out + 16, 0);
        gw32(out + 24, 0);
    }
    stop(c, p, OT_OK);
}

BRIDGE(b_OTSndUData)
{
    uint32_t u = A(c, 1);
    uint8_t *owned;
    TAKE(TCP | UDP);
    ONLY(UDP);
    NEED(p->state == IDLE, OT_OUT_OF_STATE);
    NEED(u, OT_INVALID);
    struct sockaddr_in to;
    int e = address_in(u, &to);
    if (!e && !may_reach(&to)) e = UNIX_ERROR(bridge_errno_to_guest(EACCES));
    NEED(!e, e);
    uint32_t length = gr32(u + 28);
    const uint8_t *bytes = gather(gr32(u + 32), &length, &owned);
    p->look &= ~(uint32_t)T_GODATA;
    while (sendto(p->fd, bytes, length, 0, (struct sockaddr *)&to, sizeof(to)) < 0) {
        if (errno == EINTR) continue;
        e = errno == EAGAIN || errno == ENOBUFS ? OT_FLOW : UNIX_ERROR(bridge_errno_to_guest(errno));
        if (e != OT_FLOW) break;
        if (!p->blocking) {
            p->want_space = 1;
            break;
        }
        if ((e = wait_a_moment(p, POLLOUT))) break;
    }
    free(owned);
    released(p, e ? e : (int32_t)length, gr32(u + 32));
    stop(c, p, e);
}

/* options */

enum { T_NEGOTIATE = 4, T_CHECK = 8, T_DEFAULT = 0x10, T_CURRENT = 0x80 };
enum { SUCCESS = 0x20, FAILURE = 0x40, PARTIAL = 0x100, READ_ONLY = 0x200, UNSUPPORTED = 0x400 };
enum { LEVEL_IP = 0, LEVEL_TCP = 6, LEVEL_UDP = 0x11, LEVEL_ANY = 0xffff };

static const struct option {
    uint32_t level, name;
    int size, socket_level, socket_name, kinds, constant;
    uint32_t initial;
} known_options[] = {
    {LEVEL_TCP, 0x08, 8, SOL_SOCKET, SO_KEEPALIVE, TCP, 0, 0},
    {LEVEL_TCP, 0x01, 4, IPPROTO_TCP, TCP_NODELAY, TCP, 0, 0},
    {LEVEL_TCP, 0x02, 4, IPPROTO_TCP, TCP_MAXSEG, TCP, 0, 512},
    {LEVEL_TCP, 0x14, 4, SOL_SOCKET, SO_OOBINLINE, TCP, 1, 0},
    {LEVEL_TCP, 0x10, 4, 0, 0, TCP, 1, 10000},
    {LEVEL_TCP, 0x11, 4, 0, 0, TCP, 1, 120000},
    {LEVEL_TCP, 0x12, 4, 0, 0, TCP, 1, 10000},
    {LEVEL_TCP, 0x13, 4, 0, 0, TCP, 1, 240000},
    {LEVEL_TCP, 0x15, 4, 0, 0, TCP, 1, 1},
    {LEVEL_IP, 0x10, 4, SOL_SOCKET, SO_DONTROUTE, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x20, 4, SOL_SOCKET, SO_BROADCAST, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x04, 4, SOL_SOCKET, SO_REUSEADDR, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x200, 4, SOL_SOCKET, SO_REUSEPORT, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x02, 1, IPPROTO_IP, IP_TOS, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x03, 1, IPPROTO_IP, IP_TTL, TCP | UDP, 0, 64},
    {LEVEL_IP, 0x1007, 4, IPPROTO_IP, IP_RECVDSTADDR, TCP | UDP, 0, 0},
    {LEVEL_IP, 0x1010, 4, IPPROTO_IP, IP_MULTICAST_IF, UDP, 0, 0},
    {LEVEL_IP, 0x1011, 1, IPPROTO_IP, IP_MULTICAST_TTL, UDP, 0, 1},
    {LEVEL_IP, 0x1012, 1, IPPROTO_IP, IP_MULTICAST_LOOP, UDP, 0, 1},
    {LEVEL_IP, 0x1013, 8, IPPROTO_IP, IP_ADD_MEMBERSHIP, UDP, 0, 0},
    {LEVEL_IP, 0x1014, 8, IPPROTO_IP, IP_DROP_MEMBERSHIP, UDP, 0, 0},
    {LEVEL_ANY, 0x80, 8, SOL_SOCKET, SO_LINGER, TCP | UDP, 0, 0},
    {LEVEL_ANY, 0x01, 4, SOL_SOCKET, SO_DEBUG, TCP | UDP, 0, 0},
    {LEVEL_ANY, 0x1001, 4, SOL_SOCKET, SO_SNDBUF, TCP | UDP, 0, 32768},
    {LEVEL_ANY, 0x1002, 4, SOL_SOCKET, SO_RCVBUF, TCP | UDP, 0, 32768},
    {LEVEL_ANY, 0x1003, 4, SOL_SOCKET, SO_SNDLOWAT, TCP | UDP, 0, 2048},
    {LEVEL_ANY, 0x1004, 4, SOL_SOCKET, SO_RCVLOWAT, TCP | UDP, 0, 1},
    {LEVEL_UDP, 0x600, 4, 0, 0, TCP | UDP, 1, 1},
    {LEVEL_UDP, 0x02, 1, 0, 0, TCP | UDP, 1, 1},
};
enum { OPTION_COUNT = sizeof(known_options) / sizeof(known_options[0]) };

static int option_get(struct provider *p, const struct option *o, uint32_t value[2])
{
    value[0] = o->initial;
    value[1] = 0;
    if (o->constant || (o->name == 0x1013 && o->level == LEVEL_IP) || (o->name == 0x1014 && o->level == LEVEL_IP)) return 0;
    if (o->size == 8 && o->level == LEVEL_ANY) {
        struct linger l = {0, 0};
        socklen_t n = sizeof(l);
        if (getsockopt(p->fd, o->socket_level, o->socket_name, &l, &n)) return errno;
        value[0] = l.l_onoff != 0;
        value[1] = (uint32_t)l.l_linger;
        return 0;
    }
    int v = 0;
    socklen_t n = sizeof(v);
    if (o->socket_name == IP_MULTICAST_TTL || o->socket_name == IP_MULTICAST_LOOP) n = o->socket_level == IPPROTO_IP ? 1 : n;
    if (getsockopt(p->fd, o->socket_level, o->socket_name, &v, &n)) return errno;
    if (o->socket_name == IP_MULTICAST_IF && o->socket_level == IPPROTO_IP) v = (int)ntohl((uint32_t)v);
    else if (o->level == LEVEL_IP && o->size == 4) v = v != 0;
    else if (o->level == LEVEL_TCP && o->name != 2) v = v != 0;
    value[0] = (uint32_t)v;
    return 0;
}

static int option_set(struct provider *p, const struct option *o, const uint32_t value[2])
{
    struct setting s = {o->socket_level, o->socket_name, 4, {0}};
    uint32_t v = value[0];
    if (o->level == LEVEL_IP && (o->name == 0x1013 || o->name == 0x1014)) {
        uint32_t group[2] = {htonl(value[0]), htonl(value[1])};
        memcpy(s.value, group, s.size = 8);
    } else if (o->level == LEVEL_ANY && o->size == 8) {
        struct linger l = {value[0] != 0, (int)value[1]};
        memcpy(s.value, &l, s.size = sizeof(l));
    } else {
        if (o->level == LEVEL_IP && o->name == 0x1010) v = htonl(v);
        if (o->level == LEVEL_IP && (o->name == 0x1011 || o->name == 0x1012)) s.size = 1;
        memcpy(s.value, &v, 4);
    }
    if (setsockopt(p->fd, s.level, s.name, s.value, s.size)) return errno;
    if (o->level == LEVEL_TCP && o->name == 8 && value[0] && value[1]) {
        int seconds = (int)value[1] * 60;
        setsockopt(p->fd, IPPROTO_TCP, TCP_KEEPALIVE, &seconds, sizeof(seconds));
    }
    int k = 0;
    while (k < p->setting_count && (p->settings[k].level != s.level || p->settings[k].name != s.name)) ++k;
    if (k < 16) {
        p->settings[k] = s;
        if (k == p->setting_count) p->setting_count++;
    }
    return 0;
}

static uint32_t worse(uint32_t a, uint32_t b)
{
    static const uint32_t order[] = {0, SUCCESS, PARTIAL, READ_ONLY, UNSUPPORTED, FAILURE};
    int x = 0, y = 0;
    while (order[x] != a) ++x;
    while (order[y] != b) ++y;
    return x > y ? a : b;
}

static uint32_t put_option(uint8_t *out, uint32_t level, uint32_t name, uint32_t status, const void *value, uint32_t size)
{
    uint32_t header[4] = {16 + size, level, name, status};
    memset(out, 0, 16 + ((size + 3) & ~3u));
    memcpy(out, header, 16);
    memcpy(out + 16, value, size);
    return 16 + size;
}

/* one option of the request; its answer goes to out, which gets its length back */
static int one_option(struct provider *p, const uint8_t *in, uint32_t action, uint32_t first_level, uint8_t *out, uint32_t *status, uint32_t *size)
{
    uint32_t header[4], value[2] = {0, 0}, now_set[2];
    memcpy(header, in, 16);
    uint32_t given = header[0] - 16;
    memcpy(value, in + 16, given < 8 ? given : 8);
    const struct option *o = NULL;
    for (int k = 0; k < OPTION_COUNT; ++k)
        if (known_options[k].level == header[1] && known_options[k].name == header[2]) o = &known_options[k];
    int known_level = header[1] == LEVEL_IP || header[1] == LEVEL_TCP || header[1] == LEVEL_UDP || header[1] == LEVEL_ANY, e = 0;
    const void *back = in + 16;
    uint32_t back_size = given;
    *status = SUCCESS;
    if (!known_level) {
        *status = UNSUPPORTED;
        e = OT_BAD_OPTION;
    } else if (header[1] != first_level) {
        *status = FAILURE;
        e = OT_BAD_OPTION;
    } else if (!o) {
        *status = UNSUPPORTED;
    } else if (!(o->kinds & p->kind)) {
        e = UNIX_ERROR(45);
    } else if (action == T_CURRENT || action == T_DEFAULT) {
        int host = 0;
        if (action == T_CURRENT) host = option_get(p, o, now_set);
        else now_set[0] = o->initial, now_set[1] = 0;
        if (host) e = UNIX_ERROR(bridge_errno_to_guest(host));
        else back = now_set, back_size = given && given < (uint32_t)o->size ? given : (uint32_t)o->size;
    } else if (o->constant || (o->level == LEVEL_TCP && o->name == 2)) {
        *status = READ_ONLY;
        option_get(p, o, now_set);
        back = now_set;
        back_size = given < (uint32_t)o->size ? given : (uint32_t)o->size;
    } else if (given < (uint32_t)(o->size == 8 && o->level == LEVEL_TCP ? 4 : o->size)) {
        *status = FAILURE;
        e = OT_BAD_OPTION;
    } else if (action == T_NEGOTIATE) {
        int host = option_set(p, o, value);
        if (host) {
            *status = FAILURE;
            e = UNIX_ERROR(bridge_errno_to_guest(host));
        }
    }
    *size = put_option(out, header[1], header[2], *status, back, back_size > 64 ? 64 : back_size);
    return e;
}

BRIDGE(b_OTOptionManagement)
{
    uint32_t request = A(c, 1), reply = A(c, 2);
    TAKE(TCP | UDP);
    NEED(request && p->fd >= 0, OT_INVALID);
    uint32_t length = gr32(request + 4), action = gr32(request + 12), at = 0, used = 0, overall = 0, first = 0;
    const uint8_t *in = gp(gr32(request + 8));
    int e = action == T_NEGOTIATE || action == T_CHECK || action == T_DEFAULT || action == T_CURRENT ? OT_OK : OT_BAD_FLAG;
    static uint8_t out[8192];
    while (!e && at + 16 <= length && used < sizeof(out) - 1024) {
        uint32_t header[4], status, size = 0;
        memcpy(header, in + at, 16);
        if (header[0] < 16 || at + header[0] > length) {
            e = OT_BAD_OPTION;
            break;
        }
        if (!at) first = header[1];
        used = (used + 3) & ~3u;
        if (!header[2]) {
            for (int k = 0; k < OPTION_COUNT; ++k) {
                const struct option *o = &known_options[k];
                uint32_t value[2];
                if (o->level != header[1] || !(o->kinds & p->kind) || o->name == 0x1013 || o->name == 0x1014) continue;
                if (action == T_CURRENT ? option_get(p, o, value) : (value[0] = o->initial, value[1] = 0, 0)) continue;
                used = (used + 3) & ~3u;
                used += put_option(out + used, o->level, o->name, SUCCESS, value, (uint32_t)o->size);
            }
            overall = worse(overall, SUCCESS);
        } else {
            int bad = one_option(p, in + at, action, first, out + used, &status, &size);
            if (bad) e = bad;
            used += size;
            overall = worse(overall, status);
        }
        at += (header[0] + 3) & ~3u;
    }
    if (reply) {
        gw32(reply + 12, overall);
        gw32(reply + 4, used);
        if (used > gr32(reply)) e = e ? e : OT_OVERFLOW;
        else memcpy(gp(gr32(reply + 8)), out, used);
    }
    finish(c, p, T_OPTMGMTCOMPLETE, e, reply);
}

/* structures for the calls above: how many netbufs they start with and how long they are */
static const struct { uint8_t netbufs, size; } structures[] = {{0, 0}, {1, 16}, {1, 16}, {3, 40}, {1, 20}, {3, 36}, {2, 28}, {0, 32}};

BRIDGE(b_OTAllocInContext)
{
    uint32_t type = A(c, 1), fields = A(c, 2), made = 0;
    int e = OT_INVALID;
    struct provider *p = take(A(c, 0), TCP | UDP);
    if (p) {
        e = OT_BAD_STRUCTURE;
        if (type && type < sizeof(structures) / sizeof(structures[0])) {
            made = gcalloc(1, structures[type].size);
            for (uint32_t k = 0; k < structures[type].netbufs; ++k) {
                uint32_t kind = type == 2 ? 1 : type == 4 ? 2 : k, udata = p->kind == UDP && type == 5 ? DATAGRAM : 0;
                uint32_t size = kind == 0 ? ADDRESS : kind == 1 ? OPTIONS_SIZE : udata;
                if (!(fields & 1u << kind) || !size) continue;
                gw32(made + 12 * k, size);
                gw32(made + 12 * k + 8, gcalloc(1, size));
            }
            e = OT_OK;
        }
        give(p);
    }
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)e);
    R32(c, made);
}
BRIDGE(b_OTFree)
{
    uint32_t g = A(c, 0), type = A(c, 1);
    if (!type || type >= sizeof(structures) / sizeof(structures[0])) {
        answer(c, OT_BAD_STRUCTURE);
        return;
    }
    for (uint32_t k = 0; g && k < structures[type].netbufs; ++k)
        if (gr32(g + 12 * k + 8)) gfree(gr32(g + 12 * k + 8));
    if (g) gfree(g);
    answer(c, OT_OK);
}

/* tasks */

static void make_task(struct gcall *c, int is_timer)
{
    pthread_mutex_lock(&lock);
    R32(c, 0);
    if (context_open(A(c, 2)) && A(c, 0)) {
        struct task *t = calloc(1, sizeof(*t));
        *t = (struct task){tasks, gcalloc(1, 16), A(c, 2), A(c, 0), A(c, 1), is_timer, 0, 0};
        tasks = t;
        R32(c, t->ref);
    }
    pthread_mutex_unlock(&lock);
}
BRIDGE(b_OTCreateTimerTaskInContext) { make_task(c, 1); }
BRIDGE(b_OTCreateDeferredTaskInContext) { make_task(c, 0); }

static struct task **find_task(uint32_t ref)
{
    struct task **t = &tasks;
    while (*t && (*t)->ref != ref) t = &(*t)->next;
    return t;
}

static void change_task(struct gcall *c, void (^change)(struct task *t))
{
    pthread_mutex_lock(&lock);
    struct task *t = *find_task(A(c, 0));
    R32(c, 0);
    if (t) {
        R32(c, 1);
        change(t);
        start_loop();
        wake();
    }
    pthread_mutex_unlock(&lock);
}
BRIDGE(b_OTScheduleTimerTask)
{
    change_task(c, ^(struct task *t) { t->deadline = now() + (uint64_t)A(c, 1) * 1000000; });
}
BRIDGE(b_OTScheduleDeferredTask)
{
    change_task(c, ^(struct task *t) { t->due++; });
}
BRIDGE(b_OTCancelTimerTask)
{
    change_task(c, ^(struct task *t) {
        R32(c, t->deadline || t->due);
        t->deadline = 0;
        t->due = 0;
    });
}
static void destroy_task(struct gcall *c)
{
    pthread_mutex_lock(&lock);
    struct task **at = find_task(A(c, 0)), *t = *at;
    if (t) {
        *at = t->next;
        gfree(t->ref);
        free(t);
    }
    answer(c, t ? OT_OK : OT_INVALID);
    pthread_mutex_unlock(&lock);
}
BRIDGE(b_OTDestroyTimerTask) { destroy_task(c); }
BRIDGE(b_OTDestroyDeferredTask) { destroy_task(c); }

/* names and interfaces */

static int find_host(const char *name, uint32_t info)
{
    uint32_t host;
    memset(gp(info), 0, 256 + 40);
    if (s32_ot_dotted_host(name, &host)) {
        strcpy(gp(info), name);
        gw32(info + 256, host);
        return OT_OK;
    }
    if (strspn(name, "0123456789.") == strlen(name)) return OT_BAD_ADDRESS;
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM, .ai_flags = AI_CANONNAME}, *found = NULL;
    if (!s32_host_resolvable(name) || getaddrinfo(name, NULL, &hints, &found) || !found) return OT_BAD_NAME;
    snprintf(gp(info), 256, "%s", found->ai_canonname ? found->ai_canonname : name);
    int k = 0;
    for (struct addrinfo *a = found; a && k < 10; a = a->ai_next, ++k)
        gw32(info + 256 + 4 * (uint32_t)k, ntohl(((struct sockaddr_in *)a->ai_addr)->sin_addr.s_addr));
    freeaddrinfo(found);
    return OT_OK;
}

static int name_of(uint32_t host, uint32_t out)
{
    char name[256];
    struct sockaddr_in a = {.sin_len = sizeof(a), .sin_family = AF_INET, .sin_addr.s_addr = htonl(host)};
    if (!may_reach(&a) || getnameinfo((struct sockaddr *)&a, sizeof(a), name, sizeof(name), NULL, 0, NI_NAMEREQD)) return OT_BAD_NAME;
    strcpy(gp(out), name);
    return OT_OK;
}

static void look_up(struct gcall *c, uint32_t code, uint32_t cookie, int (^work)(void))
{
    TAKE(SERVICES);
    int later = p->asynchronous && p->notifier;
    pthread_mutex_unlock(&lock);
    if (later) {
        if (gmem_share_hook) gmem_share_hook();
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
            int e = work();
            pthread_mutex_lock(&lock);
            push_event(p, code, e, cookie);
            wake();
            give(p);
        });
        answer(c, OT_OK);
        return;
    }
    int e = work();
    pthread_mutex_lock(&lock);
    stop(c, p, e);
}

BRIDGE(b_OTInetStringToAddress)
{
    uint32_t info = A(c, 2);
    char *name = strdup(A(c, 1) ? AS(c, 1) : "");
    look_up(c, T_STRINGTOADDRESS, info, ^{
        int e = find_host(name, info);
        free(name);
        return e;
    });
}
BRIDGE(b_OTInetAddressToName)
{
    uint32_t host = A(c, 1), out = A(c, 2);
    look_up(c, T_ADDRESSTONAME, out, ^{ return name_of(host, out); });
}
BRIDGE(b_OTInetSysInfo) { look_up(c, T_SYSINFO, A(c, 2), ^{ return (int)OT_BAD_NAME; }); }
BRIDGE(b_OTInetMailExchange) { look_up(c, T_MAILEXCHANGE, A(c, 3), ^{ return (int)OT_BAD_NAME; }); }
BRIDGE(b_OTInetQuery) { look_up(c, T_QUERY, A(c, 4), ^{ return (int)OT_BAD_NAME; }); }

struct interface {
    char name[IFNAMSIZ];
    uint32_t address, mask, broadcast, mtu;
    uint8_t hardware[6];
    uint16_t hardware_size;
};

static int store_text(const char *key, const char *entry, int listed, char *out, size_t size)
{
    CFStringRef k = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8), e = CFStringCreateWithCString(NULL, entry, kCFStringEncodingUTF8);
    CFDictionaryRef d = SCDynamicStoreCopyValue(NULL, k);
    CFTypeRef v = d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(d, e) : NULL;
    if (listed && v) v = CFGetTypeID(v) == CFArrayGetTypeID() && CFArrayGetCount(v) ? CFArrayGetValueAtIndex(v, 0) : NULL;
    out[0] = 0;
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) CFStringGetCString(v, out, (CFIndex)size, kCFStringEncodingUTF8);
    if (d) CFRelease(d);
    CFRelease(k);
    CFRelease(e);
    return out[0] != 0;
}

static uint32_t store_host(const char *key, const char *entry, int listed)
{
    char text[64];
    uint32_t host = 0;
    if (store_text(key, entry, listed, text, sizeof(text))) s32_ot_dotted_host(text, &host);
    return host;
}

/* the interfaces with an address, the one that carries the traffic first */
static int interfaces(struct interface *out, int room)
{
    struct ifaddrs *all, *a;
    char primary[64];
    int n = 0;
    if (getifaddrs(&all)) return 0;
    store_text("State:/Network/Global/IPv4", "PrimaryInterface", 0, primary, sizeof(primary));
    for (int pass = 0; pass < 2; ++pass) {
        for (a = all; a && n < room; a = a->ifa_next) {
            if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || !a->ifa_netmask) continue;
            if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT))) continue;
            if (!strcmp(a->ifa_name, primary) != !pass || (n && !strcmp(out[n - 1].name, a->ifa_name))) continue;
            struct interface *i = &out[n++];
            memset(i, 0, sizeof(*i));
            strlcpy(i->name, a->ifa_name, sizeof(i->name));
            i->address = ntohl(((struct sockaddr_in *)a->ifa_addr)->sin_addr.s_addr);
            i->mask = ntohl(((struct sockaddr_in *)a->ifa_netmask)->sin_addr.s_addr);
            i->broadcast = i->address | ~i->mask;
            for (struct ifaddrs *l = all; l; l = l->ifa_next) {
                if (strcmp(l->ifa_name, i->name) || !l->ifa_addr || l->ifa_addr->sa_family != AF_LINK) continue;
                const struct sockaddr_dl *link = (const struct sockaddr_dl *)l->ifa_addr;
                i->hardware_size = link->sdl_alen > 6 ? 6 : link->sdl_alen;
                memcpy(i->hardware, LLADDR(link), i->hardware_size);
                if (l->ifa_data) i->mtu = ((const struct if_data *)l->ifa_data)->ifi_mtu;
            }
        }
    }
    freeifaddrs(all);
    return n;
}

BRIDGE(b_OTInetGetInterfaceInfo)
{
    struct interface i[16];
    uint32_t out = A(c, 0);
    int n = interfaces(i, 16), k = (int32_t)A(c, 1) < 0 ? 0 : (int)A(c, 1);
    if (k >= n) {
        answer(c, OT_NOT_FOUND);
        return;
    }
    uint32_t router = store_host("State:/Network/Global/IPv4", "Router", 0);
    memset(gp(out), 0, 552);
    gw32(out, i[k].address);
    gw32(out + 4, i[k].mask);
    gw32(out + 8, i[k].broadcast);
    gw32(out + 12, (router & i[k].mask) == (i[k].address & i[k].mask) ? router : 0);
    gw32(out + 16, store_host("State:/Network/Global/DNS", "ServerAddresses", 1));
    gw16(out + 20, 3);
    gw16(out + 22, i[k].hardware_size);
    gw32(out + 24, out + 300);
    memcpy(gp(out + 300), i[k].hardware, 6);
    gw32(out + 28, i[k].mtu);
    char domain[256];
    store_text("State:/Network/Global/DNS", "DomainName", 0, domain, sizeof(domain));
    strcpy(gp(out + 40), domain);
    answer(c, OT_OK);
}
BRIDGE(b_OTInetGetSecondaryAddresses)
{
    struct interface i[16];
    int n = interfaces(i, 16), k = (int32_t)A(c, 2) < 0 ? 0 : (int)A(c, 2);
    if (k < n && A(c, 1)) gw32(A(c, 1), 0);
    answer(c, k < n ? OT_OK : OT_NOT_FOUND);
}

static uint32_t port_ref(int k) { return 0x040a0000u | (uint32_t)k; }

static void write_port(uint32_t out, const struct interface *i, int k)
{
    memset(gp(out), 0, 296);
    gw32(out, port_ref(k));
    gw32(out + 4, 1);
    gw32(out + 12, 3);
    snprintf(gp(out + 24), 36, "%s", i->name);
}
static void find_port(struct gcall *c, int (^wanted)(const struct interface *i, int k))
{
    struct interface i[16];
    int n = interfaces(i, 16);
    R32(c, 0);
    for (int k = 0; k < n; ++k) {
        if (!wanted(&i[k], k)) continue;
        write_port(A(c, 0), &i[k], k);
        R32(c, 1);
        return;
    }
}
BRIDGE(b_OTGetIndexedPort)
{
    find_port(c, ^(const struct interface *i, int k) {
        (void)i;
        return (uint32_t)k == A(c, 1);
    });
}
BRIDGE(b_OTFindPort)
{
    find_port(c, ^(const struct interface *i, int k) {
        (void)k;
        return !strcmp(i->name, AS(c, 1));
    });
}
BRIDGE(b_OTFindPortByRef)
{
    find_port(c, ^(const struct interface *i, int k) {
        (void)i;
        return port_ref(k) == A(c, 1);
    });
}

static const struct bridge_def defs[] = {
    BFN("_InitOpenTransportInContext", b_InitOpenTransportInContext),
    BFN("_CloseOpenTransportInContext", b_CloseOpenTransportInContext),
    BFN("_OTRegisterAsClientInContext", b_unsupported),
    BFN("_OTUnregisterAsClientInContext", b_unsupported),
    BFN("_OTCanMakeSyncCall", b_OTCanMakeSyncCall),
    BFN("_OTAllocMemInContext", b_OTAllocMemInContext),
    BFN("_OTFreeMem", b_OTFreeMem),
    BFN("_OTCreateConfiguration", b_OTCreateConfiguration),
    BFN("_OTCloneConfiguration", b_OTCloneConfiguration),
    BFN("_OTDestroyConfiguration", b_OTDestroyConfiguration),
    BFN("_OTOpenEndpointInContext", b_OTOpenEndpointInContext),
    BFN("_OTAsyncOpenEndpointInContext", b_OTAsyncOpenEndpointInContext),
    BFN("_OTOpenInternetServicesInContext", b_OTOpenInternetServicesInContext),
    BFN("_OTAsyncOpenInternetServicesInContext", b_OTAsyncOpenInternetServicesInContext),
    BFN("_OTOpenMapperInContext", b_OTOpenMapperInContext),
    BFN("_OTAsyncOpenMapperInContext", b_OTAsyncOpenMapperInContext),
    BFN("_OTOpenAppleTalkServicesInContext", b_OTOpenAppleTalkServicesInContext),
    BFN("_OTAsyncOpenAppleTalkServicesInContext", b_OTAsyncOpenAppleTalkServicesInContext),
    BFN("_OTATalkGetInfo", b_unsupported),
    BFN("_OTATalkGetLocalZones", b_unsupported),
    BFN("_OTATalkGetMyZone", b_unsupported),
    BFN("_OTATalkGetZoneList", b_unsupported),
    BFN("_OTRegisterName", b_bad_reference),
    BFN("_OTDeleteName", b_bad_reference),
    BFN("_OTDeleteNameByID", b_bad_reference),
    BFN("_OTLookupName", b_bad_reference),
    BFN("_OTCloseProvider", b_OTCloseProvider),
    BFN("_OTIoctl", b_OTIoctl),
    BFN("_OTSetAsynchronous", b_OTSetAsynchronous),
    BFN("_OTSetSynchronous", b_OTSetSynchronous),
    BFN("_OTIsSynchronous", b_OTIsSynchronous),
    BFN("_OTSetBlocking", b_OTSetBlocking),
    BFN("_OTSetNonBlocking", b_OTSetNonBlocking),
    BFN("_OTIsBlocking", b_OTIsBlocking),
    BFN("_OTAckSends", b_OTAckSends),
    BFN("_OTDontAckSends", b_OTDontAckSends),
    BFN("_OTIsAckingSends", b_OTIsAckingSends),
    BFN("_OTUseSyncIdleEvents", b_OTUseSyncIdleEvents),
    BFN("_OTCancelSynchronousCalls", b_OTCancelSynchronousCalls),
    BFN("_OTInstallNotifier", b_OTInstallNotifier),
    BFN("_OTRemoveNotifier", b_OTRemoveNotifier),
    BFN("_OTEnterNotifier", b_OTEnterNotifier),
    BFN("_OTLeaveNotifier", b_OTLeaveNotifier),
    BFN("_OTGetEndpointInfo", b_OTGetEndpointInfo),
    BFN("_OTGetEndpointState", b_OTGetEndpointState),
    BFN("_OTLook", b_OTLook),
    BFN("_OTBind", b_OTBind),
    BFN("_OTUnbind", b_OTUnbind),
    BFN("_OTGetProtAddress", b_OTGetProtAddress),
    BFN("_OTResolveAddress", b_OTResolveAddress),
    BFN("_OTConnect", b_OTConnect),
    BFN("_OTRcvConnect", b_OTRcvConnect),
    BFN("_OTListen", b_OTListen),
    BFN("_OTAccept", b_OTAccept),
    BFN("_OTSndDisconnect", b_OTSndDisconnect),
    BFN("_OTRcvDisconnect", b_OTRcvDisconnect),
    BFN("_OTSndOrderlyDisconnect", b_OTSndOrderlyDisconnect),
    BFN("_OTRcvOrderlyDisconnect", b_OTRcvOrderlyDisconnect),
    BFN("_OTSnd", b_OTSnd),
    BFN("_OTRcv", b_OTRcv),
    BFN("_OTCountDataBytes", b_OTCountDataBytes),
    BFN("_OTSndUData", b_OTSndUData),
    BFN("_OTRcvUData", b_OTRcvUData),
    BFN("_OTRcvUDErr", b_OTRcvUDErr),
    BFN("_OTOptionManagement", b_OTOptionManagement),
    BFN("_OTAllocInContext", b_OTAllocInContext),
    BFN("_OTFree", b_OTFree),
    BFN("_OTCreateTimerTaskInContext", b_OTCreateTimerTaskInContext),
    BFN("_OTScheduleTimerTask", b_OTScheduleTimerTask),
    BFN("_OTCancelTimerTask", b_OTCancelTimerTask),
    BFN("_OTDestroyTimerTask", b_OTDestroyTimerTask),
    BFN("_OTCreateDeferredTaskInContext", b_OTCreateDeferredTaskInContext),
    BFN("_OTScheduleDeferredTask", b_OTScheduleDeferredTask),
    BFN("_OTDestroyDeferredTask", b_OTDestroyDeferredTask),
    BFN("_OTInetStringToAddress", b_OTInetStringToAddress),
    BFN("_OTInetAddressToName", b_OTInetAddressToName),
    BFN("_OTInetSysInfo", b_OTInetSysInfo),
    BFN("_OTInetMailExchange", b_OTInetMailExchange),
    BFN("_OTInetQuery", b_OTInetQuery),
    BFN("_OTInetGetInterfaceInfo", b_OTInetGetInterfaceInfo),
    BFN("_OTInetGetSecondaryAddresses", b_OTInetGetSecondaryAddresses),
    BFN("_OTGetIndexedPort", b_OTGetIndexedPort),
    BFN("_OTFindPort", b_OTFindPort),
    BFN("_OTFindPortByRef", b_OTFindPortByRef),
};

void bridge_open_transport_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
