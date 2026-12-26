#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <netdb.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <rpc/rpc.h>
#include <rpc/pmap_clnt.h>
#include <rpc/pmap_prot.h>
#include <rpc/pmap_rmt.h>

enum { MOST_AUTH = 400, MOST_NAME = 255, MOST_GROUPS = 16, MOST_CLIENT_CREDS = 1024 };

struct opaque_auth _null_auth;
struct rpc_createerr rpc_createerr;
fd_set svc_fdset;

/* a program's own procedures may be called with a third argument that nobody reads */
static bool_t run(xdrproc_t proc, XDR *x, void *value) { return ((bool_t (*)(XDR *, void *, int))proc)(x, value, 0); }

/* messages */

bool_t xdr_opaque_auth(XDR *x, struct opaque_auth *a)
{
    return xdr_enum(x, &a->oa_flavor) && xdr_bytes(x, &a->oa_base, &a->oa_length, MOST_AUTH);
}

bool_t xdr_callhdr(XDR *x, struct rpc_msg *m)
{
    m->rm_direction = CALL;
    m->rm_call.cb_rpcvers = RPC_MSG_VERSION;
    return x->x_op == XDR_ENCODE && xdr_u_long(x, &m->rm_xid) && xdr_enum(x, (enum_t *)&m->rm_direction) && xdr_u_long(x, &m->rm_call.cb_rpcvers) &&
           xdr_u_long(x, &m->rm_call.cb_prog) && xdr_u_long(x, &m->rm_call.cb_vers);
}

bool_t xdr_callmsg(XDR *x, struct rpc_msg *m)
{
    struct call_body *b = &m->rm_call;
    if (x->x_op == XDR_ENCODE && (m->rm_direction != CALL || b->cb_rpcvers != RPC_MSG_VERSION || b->cb_cred.oa_length > MOST_AUTH || b->cb_verf.oa_length > MOST_AUTH)) return FALSE;
    return xdr_u_long(x, &m->rm_xid) && xdr_enum(x, (enum_t *)&m->rm_direction) && m->rm_direction == CALL && xdr_u_long(x, &b->cb_rpcvers) &&
           b->cb_rpcvers == RPC_MSG_VERSION && xdr_u_long(x, &b->cb_prog) && xdr_u_long(x, &b->cb_vers) && xdr_u_long(x, &b->cb_proc) &&
           xdr_opaque_auth(x, &b->cb_cred) && xdr_opaque_auth(x, &b->cb_verf);
}

bool_t xdr_accepted_reply(XDR *x, struct accepted_reply *r)
{
    if (!xdr_opaque_auth(x, &r->ar_verf) || !xdr_enum(x, (enum_t *)&r->ar_stat)) return FALSE;
    if (r->ar_stat == SUCCESS) return run(r->ar_results.proc, x, r->ar_results.where);
    return r->ar_stat != PROG_MISMATCH || (xdr_u_long(x, &r->ar_vers.low) && xdr_u_long(x, &r->ar_vers.high));
}

bool_t xdr_rejected_reply(XDR *x, struct rejected_reply *r)
{
    if (!xdr_enum(x, (enum_t *)&r->rj_stat)) return FALSE;
    if (r->rj_stat == RPC_MISMATCH) return xdr_u_long(x, &r->rj_vers.low) && xdr_u_long(x, &r->rj_vers.high);
    return r->rj_stat == AUTH_ERROR && xdr_enum(x, (enum_t *)&r->rj_why);
}

bool_t xdr_replymsg(XDR *x, struct rpc_msg *m)
{
    if (!xdr_u_long(x, &m->rm_xid) || !xdr_enum(x, (enum_t *)&m->rm_direction) || m->rm_direction != REPLY || !xdr_enum(x, (enum_t *)&m->rm_reply.rp_stat)) return FALSE;
    if (m->rm_reply.rp_stat == MSG_ACCEPTED) return xdr_accepted_reply(x, &m->acpted_rply);
    return m->rm_reply.rp_stat == MSG_DENIED && xdr_rejected_reply(x, &m->rjcted_rply);
}

void _seterr_reply(struct rpc_msg *m, struct rpc_err *e)
{
    static const enum clnt_stat meaning[] = {RPC_SUCCESS, RPC_PROGUNAVAIL, RPC_PROGVERSMISMATCH, RPC_PROCUNAVAIL, RPC_CANTDECODEARGS, RPC_SYSTEMERROR};
    int accepted = m->rm_reply.rp_stat == MSG_ACCEPTED;
    unsigned status = accepted ? (unsigned)m->acpted_rply.ar_stat : (unsigned)m->rjcted_rply.rj_stat;
    if (accepted && status < sizeof(meaning) / sizeof(meaning[0])) {
        e->re_status = meaning[status];
        if (status != PROG_MISMATCH) return;
        e->re_vers.low = m->acpted_rply.ar_vers.low;
        e->re_vers.high = m->acpted_rply.ar_vers.high;
    } else if (m->rm_reply.rp_stat == MSG_DENIED && status == AUTH_ERROR) {
        e->re_status = RPC_AUTHERROR;
        e->re_why = m->rjcted_rply.rj_why;
    } else {
        e->re_status = RPC_FAILED;
        e->re_lb.s1 = m->rm_reply.rp_stat;
        e->re_lb.s2 = (long)status;
    }
}

/* errors in words */

char *clnt_sperrno(enum clnt_stat status)
{
    static const char *const words[] = {
        "RPC: Success", "RPC: Can't encode arguments", "RPC: Can't decode result", "RPC: Unable to send", "RPC: Unable to receive",
        "RPC: Timed out", "RPC: Incompatible versions of RPC", "RPC: Authentication error", "RPC: Program unavailable", "RPC: Program/version mismatch",
        "RPC: Procedure unavailable", "RPC: Server can't decode arguments", "RPC: Remote system error", "RPC: Unknown host", "RPC: Port mapper failure",
        "RPC: Program not registered", "RPC: Failed (unspecified error)", "RPC: Unknown protocol",
    };
    return (char *)((unsigned)status < sizeof(words) / sizeof(words[0]) ? words[status] : "RPC: (unknown error code)");
}

static char said[1024];
static void say(int start, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void say(int start, const char *format, ...)
{
    size_t at = start ? 0 : strlen(said);
    va_list args;
    va_start(args, format);
    vsnprintf(said + at, sizeof(said) - at, format, args);
    va_end(args);
}

char *clnt_sperror(CLIENT *client, char *what)
{
    static const char *const reasons[] = {
        "Authentication OK", "Invalid client credential", "Server rejected credential", "Invalid client verifier", "Server rejected verifier",
        "Client credential too weak", "Invalid server verifier", "Failed (unspecified error)",
    };
    struct rpc_err e;
    memset(&e, 0, sizeof(e));
    clnt_geterr(client, &e);
    say(1, "%s: %s", what, clnt_sperrno(e.re_status));
    if (e.re_status == RPC_CANTSEND || e.re_status == RPC_CANTRECV) say(0, "; errno = %s", strerror(e.re_errno));
    else if (e.re_status == RPC_VERSMISMATCH || e.re_status == RPC_PROGVERSMISMATCH) say(0, "; low version = %lu, high version = %lu", e.re_vers.low, e.re_vers.high);
    else if (e.re_status == RPC_AUTHERROR && (unsigned)e.re_why < 8) say(0, "; why = %s", reasons[e.re_why]);
    else if (e.re_status == RPC_AUTHERROR) say(0, "; why = (unknown authentication error - %d)", (int)e.re_why);
    else if ((unsigned)e.re_status > RPC_UNKNOWNPROTO) say(0, "; s1 = %lu, s2 = %lu", (unsigned long)e.re_lb.s1, (unsigned long)e.re_lb.s2);
    say(0, "\n");
    return said;
}

char *clnt_spcreateerror(char *what)
{
    say(1, "%s: %s", what, clnt_sperrno(rpc_createerr.cf_stat));
    if (rpc_createerr.cf_stat == RPC_PMAPFAILURE) say(0, " - %s", clnt_sperrno(rpc_createerr.cf_error.re_status));
    if (rpc_createerr.cf_stat == RPC_SYSTEMERROR) say(0, " - %s", strerror(rpc_createerr.cf_error.re_errno));
    say(0, "\n");
    return said;
}

void clnt_perror(CLIENT *client, char *what) { fputs(clnt_sperror(client, what), stderr); }
void clnt_perrno(enum clnt_stat status) { fprintf(stderr, "%s\n", clnt_sperrno(status)); }
void clnt_pcreateerror(char *what) { fputs(clnt_spcreateerror(what), stderr); }

static void *creation_failed(enum clnt_stat status, int error)
{
    rpc_createerr.cf_stat = status;
    rpc_createerr.cf_error.re_errno = error;
    return 0;
}

/* who is calling */

bool_t xdr_authunix_parms(XDR *x, struct authunix_parms *p)
{
    return xdr_u_long(x, &p->aup_time) && xdr_string(x, &p->aup_machname, MOST_NAME) && xdr_int(x, &p->aup_uid) && xdr_int(x, &p->aup_gid) &&
           xdr_array(x, (caddr_t *)&p->aup_gids, &p->aup_len, MOST_GROUPS, sizeof(int), (xdrproc_t)xdr_int);
}

static void same_verifier(AUTH *a) {}
static int marshal(AUTH *a, XDR *x) { return xdr_opaque_auth(x, &a->ah_cred) && xdr_opaque_auth(x, &a->ah_verf); }
static int any_verifier(AUTH *a, struct opaque_auth *verifier) { return TRUE; }
static int no_refresh(AUTH *a) { return FALSE; }
static void keep(AUTH *a) {}
static void forget(AUTH *a)
{
    free(a->ah_cred.oa_base);
    free(a);
}
static struct auth_ops none_ops = {(void *)same_verifier, (void *)marshal, (void *)any_verifier, (void *)no_refresh, (void *)keep};
static struct auth_ops unix_ops = {(void *)same_verifier, (void *)marshal, (void *)any_verifier, (void *)no_refresh, (void *)forget};

AUTH *authnone_create(void)
{
    static AUTH none = {.ah_ops = &none_ops};
    return &none;
}

AUTH *authunix_create(char *machine, int uid, int gid, int count, int *groups)
{
    AUTH *a = calloc(1, sizeof(*a));
    char *space = malloc(MOST_AUTH);
    struct authunix_parms p = {(unsigned long)time(0), machine, uid, gid, (unsigned)count, groups};
    XDR x;
    xdrmem_create(&x, space, MOST_AUTH, XDR_ENCODE);
    if (!a || !space || !xdr_authunix_parms(&x, &p)) {
        free(a);
        free(space);
        return 0;
    }
    a->ah_ops = &unix_ops;
    a->ah_cred.oa_flavor = AUTH_UNIX;
    a->ah_cred.oa_base = space;
    a->ah_cred.oa_length = xdr_getpos(&x);
    return a;
}

AUTH *authunix_create_default(void)
{
    char machine[MOST_NAME + 1];
    gid_t groups[NGROUPS_MAX];
    int count = getgroups(NGROUPS_MAX, groups);
    if (gethostname(machine, sizeof(machine))) return 0;
    machine[MOST_NAME] = 0;
    return authunix_create(machine, (int)geteuid(), (int)getegid(), count < 0 ? 0 : count > MOST_GROUPS ? MOST_GROUPS : count, (int *)groups);
}

/* clients: the three kinds differ in how a message leaves and a reply comes in */

struct client {
    CLIENT c;
    int sock, owned, connected;
    struct sockaddr_in server;
    struct rpc_err error;
    struct rpc_msg head;
    struct timeval wait, retry;
    int wait_set;
    XDR stream;
    char *out, *in;
    unsigned out_size, in_size;
};

static unsigned long first_id(void)
{
    struct timeval now;
    gettimeofday(&now, 0);
    return (unsigned long)(getpid() ^ now.tv_sec ^ now.tv_usec);
}

static int64_t micros(struct timeval t) { return (int64_t)t.tv_sec * 1000000 + t.tv_usec; }
static int64_t now_micros(void)
{
    struct timeval now;
    gettimeofday(&now, 0);
    return micros(now);
}

static int readable(int sock, int64_t limit)
{
    int64_t end = now_micros() + limit;
    for (;;) {
        int64_t left = end - now_micros();
        if (left < 0) left = 0;
        struct timeval wait = {(time_t)(left / 1000000), (suseconds_t)(left % 1000000)};
        fd_set set;
        FD_ZERO(&set);
        FD_SET(sock, &set);
        int r = select(sock + 1, &set, 0, 0, &wait);
        if (r >= 0 || errno != EINTR) return r;
    }
}

static enum clnt_stat failed(struct client *k, enum clnt_stat status)
{
    k->error.re_errno = errno;
    return k->error.re_status = status;
}

static bool_t put_call(struct client *k, XDR *x, unsigned long proc, xdrproc_t args, void *value)
{
    AUTH *a = k->c.cl_auth;
    return xdr_callhdr(x, &k->head) && xdr_u_long(x, &proc) && auth_marshall(a, x) && run(args, x, value);
}

/* 1: the reply has been read, whatever it says; 0: it was for another call */
static int get_reply(struct client *k, XDR *x, xdrproc_t results, void *value)
{
    struct rpc_msg m;
    memset(&m, 0, sizeof(m));
    m.acpted_rply.ar_results.where = value;
    m.acpted_rply.ar_results.proc = results ? results : (xdrproc_t)xdr_void;
    unsigned at = xdr_getpos(x);
    bool_t ok = xdr_replymsg(x, &m);
    if (m.rm_xid != k->head.rm_xid) return 0;
    if (!ok) {
        k->error.re_status = RPC_CANTDECODERES;
        return 1;
    }
    _seterr_reply(&m, &k->error);
    if (k->error.re_status == RPC_SUCCESS && !auth_validate(k->c.cl_auth, &m.acpted_rply.ar_verf)) {
        k->error.re_status = RPC_AUTHERROR;
        k->error.re_why = AUTH_INVALIDRESP;
    }
    if (m.rm_reply.rp_stat == MSG_ACCEPTED) free(m.acpted_rply.ar_verf.oa_base);
    return 1;
}

static void client_abort(void) {}
static void client_error(CLIENT *c, struct rpc_err *e) { *e = ((struct client *)c)->error; }
static bool_t client_free_results(CLIENT *c, xdrproc_t proc, void *value)
{
    XDR x;
    memset(&x, 0, sizeof(x));
    x.x_op = XDR_FREE;
    return run(proc, &x, value);
}
static void client_destroy(CLIENT *c)
{
    struct client *k = (struct client *)c;
    if (k->owned) close(k->sock);
    if (k->stream.x_ops) xdr_destroy(&k->stream);
    free(k->out);
    free(k->in);
    free(k);
}
static bool_t client_control(CLIENT *c, int request, char *value)
{
    struct client *k = (struct client *)c;
    int datagrams = k->out != 0;
    if (request == CLSET_TIMEOUT) {
        k->wait = *(struct timeval *)value;
        k->wait_set = 1;
    } else if (request == CLGET_TIMEOUT) *(struct timeval *)value = k->wait;
    else if (request == CLGET_SERVER_ADDR) *(struct sockaddr_in *)value = k->server;
    else if (request == CLSET_RETRY_TIMEOUT && datagrams) k->retry = *(struct timeval *)value;
    else if (request == CLGET_RETRY_TIMEOUT && datagrams) *(struct timeval *)value = k->retry;
    else return FALSE;
    return TRUE;
}
static bool_t no_control(CLIENT *c, int request, char *value) { return FALSE; }

static struct client *new_client(struct sockaddr_in *server, unsigned long prog, unsigned long vers, int *sockp, int type, int protocol)
{
    if (!server->sin_port) {
        unsigned short port = pmap_getport(server, prog, vers, (unsigned)protocol);
        if (!port) return 0;
        server->sin_port = htons(port);
    }
    struct client *k = calloc(1, sizeof(*k));
    if (!k) return creation_failed(RPC_SYSTEMERROR, errno);
    k->server = *server;
    k->head.rm_xid = first_id();
    k->head.rm_call.cb_prog = prog;
    k->head.rm_call.cb_vers = vers;
    k->c.cl_auth = authnone_create();
    k->owned = *sockp < 0;
    if (k->owned) {
        *sockp = socket(AF_INET, type, protocol);
        if (*sockp >= 0 && !geteuid()) bindresvport(*sockp, 0);
        if (*sockp < 0 || (type == SOCK_STREAM && connect(*sockp, (struct sockaddr *)server, sizeof(*server)) < 0)) {
            creation_failed(RPC_SYSTEMERROR, errno);
            if (*sockp >= 0) close(*sockp);
            free(k);
            return 0;
        }
    }
    k->sock = *sockp;
    return k;
}

static enum clnt_stat datagram_call(CLIENT *c, unsigned long proc, xdrproc_t args, void *value, xdrproc_t results, void *result, struct timeval timeout)
{
    struct client *k = (struct client *)c;
    XDR x;
    if (k->wait_set) timeout = k->wait;
    ++k->head.rm_xid;
    xdrmem_create(&x, k->out, k->out_size, XDR_ENCODE);
    if (!put_call(k, &x, proc, args, value)) return k->error.re_status = RPC_CANTENCODEARGS;
    ssize_t size = (ssize_t)xdr_getpos(&x);
    int64_t end = now_micros() + micros(timeout), again = 0;
    for (;;) {
        int64_t now = now_micros();
        if (now >= again) {
            struct sockaddr *to = k->connected ? 0 : (struct sockaddr *)&k->server;
            if (sendto(k->sock, k->out, (size_t)size, 0, to, to ? sizeof(k->server) : 0) != size) return failed(k, RPC_CANTSEND);
            if (!micros(timeout)) return k->error.re_status = RPC_TIMEDOUT;
            again = now + micros(k->retry);
        }
        if (now >= end) return k->error.re_status = RPC_TIMEDOUT;
        int r = readable(k->sock, (again < end ? again : end) - now);
        if (r < 0) return failed(k, RPC_CANTRECV);
        if (!r) continue;
        ssize_t got = recv(k->sock, k->in, k->in_size, 0);
        if (got < 0 && errno != EINTR && errno != EWOULDBLOCK) return failed(k, RPC_CANTRECV);
        if (got < 4) continue;
        xdrmem_create(&x, k->in, (unsigned)got, XDR_DECODE);
        if (get_reply(k, &x, results, result)) return k->error.re_status;
    }
}

static struct clnt_ops datagram_ops = {datagram_call, client_abort, client_error, client_free_results, client_destroy, client_control};

CLIENT *clntudp_bufcreate(struct sockaddr_in *server, unsigned long prog, unsigned long vers, struct timeval retry, int *sockp, unsigned send, unsigned receive)
{
    struct client *k = new_client(server, prog, vers, sockp, SOCK_DGRAM, IPPROTO_UDP);
    if (!k) return 0;
    k->out_size = (send + 3) & ~3u;
    k->in_size = (receive + 3) & ~3u;
    k->out = malloc(k->out_size);
    k->in = malloc(k->in_size);
    k->retry = retry;
    k->wait.tv_sec = -1;
    k->wait.tv_usec = -1;
    k->c.cl_ops = &datagram_ops;
    return &k->c;
}
CLIENT *clntudp_create(struct sockaddr_in *server, unsigned long prog, unsigned long vers, struct timeval retry, int *sockp)
{
    return clntudp_bufcreate(server, prog, vers, retry, sockp, UDPMSGSIZE, UDPMSGSIZE);
}

static int client_read(void *client, void *to, int size)
{
    struct client *k = client;
    int r = readable(k->sock, micros(k->wait));
    if (r <= 0) {
        failed(k, r ? RPC_CANTRECV : RPC_TIMEDOUT);
        return -1;
    }
    ssize_t got = read(k->sock, to, (size_t)size);
    if (!got) errno = ECONNRESET;
    if (got <= 0) failed(k, RPC_CANTRECV);
    return got <= 0 ? -1 : (int)got;
}
static int write_all(int sock, const char *from, int size)
{
    for (int left = size; left;) {
        ssize_t put = write(sock, from, (size_t)left);
        if (put < 0 && errno == EINTR) continue;
        if (put < 0) return -1;
        from += put;
        left -= put;
    }
    return size;
}
static int client_write(void *client, void *from, int size)
{
    struct client *k = client;
    int r = write_all(k->sock, from, size);
    if (r < 0) failed(k, RPC_CANTSEND);
    return r;
}

static enum clnt_stat stream_call(CLIENT *c, unsigned long proc, xdrproc_t args, void *value, xdrproc_t results, void *result, struct timeval timeout)
{
    struct client *k = (struct client *)c;
    if (!k->wait_set) k->wait = timeout;
    int now = results || micros(k->wait);
    k->stream.x_op = XDR_ENCODE;
    k->error.re_status = RPC_SUCCESS;
    ++k->head.rm_xid;
    if (!put_call(k, &k->stream, proc, args, value)) {
        if (k->error.re_status == RPC_SUCCESS) k->error.re_status = RPC_CANTENCODEARGS;
        xdrrec_endofrecord(&k->stream, TRUE);
        return k->error.re_status;
    }
    if (!xdrrec_endofrecord(&k->stream, now)) return k->error.re_status = RPC_CANTSEND;
    if (!now) return RPC_SUCCESS;
    if (!micros(k->wait)) return k->error.re_status = RPC_TIMEDOUT;
    k->stream.x_op = XDR_DECODE;
    while (xdrrec_skiprecord(&k->stream)) {
        k->error.re_status = RPC_SUCCESS;
        int read = get_reply(k, &k->stream, results, result);
        if (read || k->error.re_status != RPC_SUCCESS) break;
    }
    return k->error.re_status;
}

static struct clnt_ops stream_ops = {stream_call, client_abort, client_error, client_free_results, client_destroy, client_control};

CLIENT *clnttcp_create(struct sockaddr_in *server, unsigned long prog, unsigned long vers, int *sockp, unsigned send, unsigned receive)
{
    struct client *k = new_client(server, prog, vers, sockp, SOCK_STREAM, IPPROTO_TCP);
    if (!k) return 0;
    xdrrec_create(&k->stream, send, receive, k, client_read, client_write);
    k->c.cl_ops = &stream_ops;
    return &k->c;
}

CLIENT *clnt_create(char *host, unsigned long prog, unsigned long vers, char *protocol)
{
    struct hostent *h = gethostbyname(host);
    struct sockaddr_in server;
    int sock = RPC_ANYSOCK;
    if (!h) return creation_failed(RPC_UNKNOWNHOST, 0);
    if (h->h_addrtype != AF_INET) return creation_failed(RPC_SYSTEMERROR, EAFNOSUPPORT);
    memset(&server, 0, sizeof(server));
    server.sin_len = sizeof(server);
    server.sin_family = AF_INET;
    memcpy(&server.sin_addr, h->h_addr_list[0], sizeof(server.sin_addr));
    struct protoent *p = getprotobyname(protocol);
    if (!p) return creation_failed(RPC_UNKNOWNPROTO, EPFNOSUPPORT);
    const struct timeval retry = {5, 0};
    struct timeval wait = {25, 0};
    CLIENT *c = p->p_proto == IPPROTO_UDP ? clntudp_create(&server, prog, vers, retry, &sock)
              : p->p_proto == IPPROTO_TCP ? clnttcp_create(&server, prog, vers, &sock, 0, 0)
                                          : creation_failed(RPC_SYSTEMERROR, EPFNOSUPPORT);
    if (c) clnt_control(c, CLSET_TIMEOUT, (char *)&wait);
    return c;
}

/* servers */

static SVCXPRT *transports[FD_SETSIZE];
static struct service {
    unsigned long prog, vers;
    void (*run)(struct svc_req *, SVCXPRT *);
    struct service *next;
} *services;

struct connection {
    XDR stream;
    unsigned long id;
    int dead;
    unsigned send, receive;
    char verifier[MOST_AUTH];
};

void xprt_register(SVCXPRT *t)
{
    if (t->xp_sock < 0 || t->xp_sock >= FD_SETSIZE) return;
    transports[t->xp_sock] = t;
    FD_SET(t->xp_sock, &svc_fdset);
}

void xprt_unregister(SVCXPRT *t)
{
    if (t->xp_sock < 0 || t->xp_sock >= FD_SETSIZE || transports[t->xp_sock] != t) return;
    transports[t->xp_sock] = 0;
    FD_CLR(t->xp_sock, &svc_fdset);
}

static struct service **find_service(unsigned long prog, unsigned long vers)
{
    struct service **s = &services;
    while (*s && ((*s)->prog != prog || (*s)->vers != vers)) s = &(*s)->next;
    return s;
}

bool_t svc_register(SVCXPRT *t, unsigned long prog, unsigned long vers, void (*function)(), int protocol)
{
    struct service **s = find_service(prog, vers);
    void (*handler)(struct svc_req *, SVCXPRT *) = (void *)function;
    if (*s && (*s)->run != handler) return FALSE;
    if (!*s) {
        struct service *own = malloc(sizeof(*own));
        if (!own) return FALSE;
        *own = (struct service){prog, vers, handler, services};
        services = own;
    }
    return !protocol || pmap_set(prog, vers, protocol, t->xp_port);
}

void svc_unregister(unsigned long prog, unsigned long vers)
{
    struct service **s = find_service(prog, vers), *old = *s;
    if (!old) return;
    *s = old->next;
    free(old);
    pmap_unset(prog, vers);
}

static bool_t answer(SVCXPRT *t, enum accept_stat status, xdrproc_t proc, char *value, unsigned long low, unsigned long high)
{
    struct rpc_msg m;
    memset(&m, 0, sizeof(m));
    m.rm_direction = REPLY;
    m.rm_reply.rp_stat = MSG_ACCEPTED;
    m.acpted_rply.ar_verf = t->xp_verf;
    m.acpted_rply.ar_stat = status;
    if (status == SUCCESS) {
        m.acpted_rply.ar_results.where = value;
        m.acpted_rply.ar_results.proc = proc;
    } else {
        m.acpted_rply.ar_vers.low = low;
        m.acpted_rply.ar_vers.high = high;
    }
    return svc_reply(t, &m);
}
bool_t svc_sendreply(SVCXPRT *t, xdrproc_t proc, char *value) { return answer(t, SUCCESS, proc, value, 0, 0); }
void svcerr_noproc(SVCXPRT *t) { answer(t, PROC_UNAVAIL, 0, 0, 0, 0); }
void svcerr_decode(SVCXPRT *t) { answer(t, GARBAGE_ARGS, 0, 0, 0, 0); }
void svcerr_systemerr(SVCXPRT *t) { answer(t, SYSTEM_ERR, 0, 0, 0, 0); }
void svcerr_noprog(SVCXPRT *t) { answer(t, PROG_UNAVAIL, 0, 0, 0, 0); }
void svcerr_progvers(SVCXPRT *t, unsigned long low, unsigned long high) { answer(t, PROG_MISMATCH, 0, 0, low, high); }
void svcerr_auth(SVCXPRT *t, enum auth_stat why)
{
    struct rpc_msg m;
    memset(&m, 0, sizeof(m));
    m.rm_direction = REPLY;
    m.rm_reply.rp_stat = MSG_DENIED;
    m.rjcted_rply.rj_stat = AUTH_ERROR;
    m.rjcted_rply.rj_why = why;
    svc_reply(t, &m);
}
void svcerr_weakauth(SVCXPRT *t) { svcerr_auth(t, AUTH_TOOWEAK); }

struct unix_caller {
    struct authunix_parms parts;
    char machine[MOST_NAME + 1];
    int groups[MOST_GROUPS];
};

enum auth_stat _authenticate(struct svc_req *r, struct rpc_msg *m)
{
    r->rq_cred = m->rm_call.cb_cred;
    r->rq_xprt->xp_verf.oa_flavor = _null_auth.oa_flavor;
    r->rq_xprt->xp_verf.oa_length = 0;
    if (r->rq_cred.oa_flavor == AUTH_NULL) return AUTH_OK;
    if (r->rq_cred.oa_flavor != AUTH_UNIX) return AUTH_REJECTEDCRED;
    struct unix_caller *who = (struct unix_caller *)r->rq_clntcred;
    XDR x;
    who->parts.aup_machname = who->machine;
    who->parts.aup_gids = who->groups;
    xdrmem_create(&x, r->rq_cred.oa_base, r->rq_cred.oa_length, XDR_DECODE);
    return xdr_authunix_parms(&x, &who->parts) ? AUTH_OK : AUTH_BADCRED;
}

static void serve_one(SVCXPRT *t)
{
    char cred[MOST_AUTH], verf[MOST_AUTH];
    struct unix_caller caller;
    _Static_assert(sizeof(caller) <= MOST_CLIENT_CREDS, "a caller fits");
    enum xprt_stat state;
    do {
        struct rpc_msg m;
        memset(&m, 0, sizeof(m));
        m.rm_call.cb_cred.oa_base = cred;
        m.rm_call.cb_verf.oa_base = verf;
        if (svc_recv(t, &m)) {
            struct svc_req r;
            memset(&r, 0, sizeof(r));
            r.rq_xprt = t;
            r.rq_prog = m.rm_call.cb_prog;
            r.rq_vers = m.rm_call.cb_vers;
            r.rq_proc = m.rm_call.cb_proc;
            r.rq_clntcred = (caddr_t)&caller;
            enum auth_stat why = _authenticate(&r, &m);
            struct service *s = *find_service(r.rq_prog, r.rq_vers);
            if (why != AUTH_OK) svcerr_auth(t, why);
            else if (s) s->run(&r, t);
            else {
                unsigned long low = ULONG_MAX, high = 0;
                for (s = services; s; s = s->next) {
                    if (s->prog != r.rq_prog) continue;
                    if (s->vers < low) low = s->vers;
                    if (s->vers > high) high = s->vers;
                }
                if (low <= high) svcerr_progvers(t, low, high);
                else svcerr_noprog(t);
            }
        }
        state = svc_stat(t);
        if (state == XPRT_DIED) svc_destroy(t);
    } while (state == XPRT_MOREREQS);
}

void svc_getreqset(fd_set *ready)
{
    for (int k = 0; k < FD_SETSIZE; ++k)
        if (FD_ISSET(k, ready) && transports[k]) serve_one(transports[k]);
}

void svc_getreq(int bits)
{
    fd_set ready;
    FD_ZERO(&ready);
    ready.fds_bits[0] = bits;
    svc_getreqset(&ready);
}

void svc_run(void)
{
    for (;;) {
        fd_set ready = svc_fdset;
        int r = select(FD_SETSIZE, &ready, 0, 0, 0);
        if (r > 0) svc_getreqset(&ready);
        if (r < 0 && errno != EINTR) {
            perror("svc_run: - select failed");
            return;
        }
    }
}

static struct connection *connection(SVCXPRT *t) { return (struct connection *)t->xp_p2; }
static bool_t get_args(SVCXPRT *t, xdrproc_t proc, char *value) { return run(proc, &connection(t)->stream, value); }
static bool_t free_args(SVCXPRT *t, xdrproc_t proc, char *value)
{
    XDR x;
    memset(&x, 0, sizeof(x));
    x.x_op = XDR_FREE;
    return run(proc, &x, value);
}
static enum xprt_stat idle(SVCXPRT *t) { return XPRT_IDLE; }

static SVCXPRT *new_transport(int sock, struct xp_ops *ops)
{
    SVCXPRT *t = calloc(1, sizeof(*t));
    struct connection *k = calloc(1, sizeof(*k));
    if (!t || !k) {
        free(t);
        free(k);
        return 0;
    }
    t->xp_sock = sock;
    t->xp_ops = ops;
    t->xp_p2 = (caddr_t)k;
    t->xp_verf.oa_base = k->verifier;
    return t;
}
static void close_transport(SVCXPRT *t)
{
    xprt_unregister(t);
    close(t->xp_sock);
    free(t->xp_p1);
    free(t->xp_p2);
    free(t);
}

/* a socket of a server's own gets a port; one the program bound keeps its own */
static int listen_on(int sock, int type, unsigned short *port)
{
    struct sockaddr_in a;
    socklen_t size = sizeof(a);
    int own = sock == RPC_ANYSOCK;
    if (own && (sock = socket(AF_INET, type, 0)) < 0) return -1;
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    if (geteuid() || bindresvport(sock, &a)) {
        a.sin_port = 0;
        bind(sock, (struct sockaddr *)&a, sizeof(a));
    }
    if (getsockname(sock, (struct sockaddr *)&a, &size) || (type == SOCK_STREAM && listen(sock, 2))) {
        if (own) close(sock);
        return -1;
    }
    *port = ntohs(a.sin_port);
    return sock;
}

static bool_t datagram_receive(SVCXPRT *t, struct rpc_msg *m)
{
    struct connection *k = connection(t);
    socklen_t size = sizeof(t->xp_raddr);
    ssize_t got;
    do got = recvfrom(t->xp_sock, t->xp_p1, k->receive, 0, (struct sockaddr *)&t->xp_raddr, &size);
    while (got < 0 && errno == EINTR);
    t->xp_addrlen = (int)size;
    if (got < 16) return FALSE;
    xdrmem_create(&k->stream, t->xp_p1, (unsigned)got, XDR_DECODE);
    if (!xdr_callmsg(&k->stream, m)) return FALSE;
    k->id = m->rm_xid;
    return TRUE;
}
static bool_t datagram_reply(SVCXPRT *t, struct rpc_msg *m)
{
    struct connection *k = connection(t);
    XDR x;
    m->rm_xid = k->id;
    xdrmem_create(&x, t->xp_p1, k->receive, XDR_ENCODE);
    if (!xdr_replymsg(&x, m)) return FALSE;
    unsigned size = xdr_getpos(&x);
    return sendto(t->xp_sock, t->xp_p1, size, 0, (struct sockaddr *)&t->xp_raddr, (socklen_t)t->xp_addrlen) == (ssize_t)size;
}
static struct xp_ops datagram_server = {(void *)datagram_receive, (void *)idle, (void *)get_args, (void *)datagram_reply, (void *)free_args, (void *)close_transport};

SVCXPRT *svcudp_bufcreate(int sock, unsigned send, unsigned receive)
{
    unsigned short port = 0;
    int bound = listen_on(sock, SOCK_DGRAM, &port);
    SVCXPRT *t = bound < 0 ? 0 : new_transport(bound, &datagram_server);
    if (!t) return 0;
    connection(t)->receive = ((send > receive ? send : receive) + 3) & ~3u;
    t->xp_p1 = malloc(connection(t)->receive);
    t->xp_port = port;
    xprt_register(t);
    return t;
}
SVCXPRT *svcudp_create(int sock) { return svcudp_bufcreate(sock, UDPMSGSIZE, UDPMSGSIZE); }

static int server_read(void *transport, void *to, int size)
{
    SVCXPRT *t = transport;
    ssize_t got = readable(t->xp_sock, 35000000) > 0 ? read(t->xp_sock, to, (size_t)size) : 0;
    if (got > 0) return (int)got;
    connection(t)->dead = 1;
    return -1;
}
static int server_write(void *transport, void *from, int size)
{
    SVCXPRT *t = transport;
    int r = write_all(t->xp_sock, from, size);
    if (r < 0) connection(t)->dead = 1;
    return r;
}
static bool_t stream_receive(SVCXPRT *t, struct rpc_msg *m)
{
    struct connection *k = connection(t);
    k->stream.x_op = XDR_DECODE;
    if (!xdrrec_skiprecord(&k->stream) || !xdr_callmsg(&k->stream, m)) return FALSE;
    k->id = m->rm_xid;
    return TRUE;
}
static enum xprt_stat stream_state(SVCXPRT *t)
{
    struct connection *k = connection(t);
    if (k->dead) return XPRT_DIED;
    return xdrrec_eof(&k->stream) ? XPRT_IDLE : XPRT_MOREREQS;
}
static bool_t stream_reply(SVCXPRT *t, struct rpc_msg *m)
{
    struct connection *k = connection(t);
    k->stream.x_op = XDR_ENCODE;
    m->rm_xid = k->id;
    bool_t ok = xdr_replymsg(&k->stream, m);
    xdrrec_endofrecord(&k->stream, TRUE);
    k->stream.x_op = XDR_DECODE;
    return ok;
}
static void stream_destroy(SVCXPRT *t)
{
    xdr_destroy(&connection(t)->stream);
    close_transport(t);
}
static struct xp_ops stream_server = {(void *)stream_receive, (void *)stream_state, (void *)get_args, (void *)stream_reply, (void *)free_args, (void *)stream_destroy};

SVCXPRT *svcfd_create(int fd, u_int send, u_int receive)
{
    SVCXPRT *t = new_transport(fd, &stream_server);
    if (!t) return 0;
    xdrrec_create(&connection(t)->stream, send, receive, t, server_read, server_write);
    connection(t)->stream.x_op = XDR_DECODE;
    xprt_register(t);
    return t;
}

static bool_t accept_one(SVCXPRT *t, struct rpc_msg *m)
{
    struct sockaddr_in from;
    socklen_t size = sizeof(from);
    int fd;
    do fd = accept(t->xp_sock, (struct sockaddr *)&from, &size);
    while (fd < 0 && errno == EINTR);
    SVCXPRT *own = fd < 0 ? 0 : svcfd_create(fd, connection(t)->send, connection(t)->receive);
    if (own) {
        own->xp_raddr = from;
        own->xp_addrlen = (int)size;
    }
    return FALSE;
}
static bool_t never(void) { return FALSE; }
static struct xp_ops accepting = {(void *)accept_one, (void *)idle, (void *)never, (void *)never, (void *)never, (void *)close_transport};

SVCXPRT *svctcp_create(int sock, unsigned send, unsigned receive)
{
    unsigned short port = 0;
    int bound = listen_on(sock, SOCK_STREAM, &port);
    SVCXPRT *t = bound < 0 ? 0 : new_transport(bound, &accepting);
    if (!t) return 0;
    connection(t)->send = send;
    connection(t)->receive = receive;
    t->xp_port = port;
    xprt_register(t);
    return t;
}

/* a client and a server that meet in memory */

static char raw_space[UDPMSGSIZE];
static unsigned raw_size;
static SVCXPRT *raw_server;

static bool_t raw_receive(SVCXPRT *t, struct rpc_msg *m)
{
    struct connection *k = connection(t);
    xdrmem_create(&k->stream, raw_space, raw_size, XDR_DECODE);
    raw_size = 0;
    if (!xdr_callmsg(&k->stream, m)) return FALSE;
    k->id = m->rm_xid;
    return TRUE;
}
static bool_t raw_reply(SVCXPRT *t, struct rpc_msg *m)
{
    XDR x;
    m->rm_xid = connection(t)->id;
    xdrmem_create(&x, raw_space, sizeof(raw_space), XDR_ENCODE);
    if (!xdr_replymsg(&x, m)) return FALSE;
    raw_size = xdr_getpos(&x);
    return TRUE;
}
static struct xp_ops raw_ops = {(void *)raw_receive, (void *)idle, (void *)get_args, (void *)raw_reply, (void *)free_args, (void *)never};

SVCXPRT *svcraw_create(void)
{
    if (!raw_server) raw_server = new_transport(0, &raw_ops);
    return raw_server;
}

static enum clnt_stat raw_call(CLIENT *c, unsigned long proc, xdrproc_t args, void *value, xdrproc_t results, void *result, struct timeval timeout)
{
    struct client *k = (struct client *)c;
    XDR x;
    ++k->head.rm_xid;
    xdrmem_create(&x, raw_space, sizeof(raw_space), XDR_ENCODE);
    if (!put_call(k, &x, proc, args, value)) return k->error.re_status = RPC_CANTENCODEARGS;
    raw_size = xdr_getpos(&x);
    if (!raw_server) return k->error.re_status = RPC_FAILED;
    serve_one(raw_server);
    xdrmem_create(&x, raw_space, raw_size, XDR_DECODE);
    if (!get_reply(k, &x, results, result)) k->error.re_status = RPC_CANTDECODERES;
    return k->error.re_status;
}
static struct clnt_ops raw_client_ops = {raw_call, client_abort, client_error, client_free_results, client_destroy, no_control};

CLIENT *clntraw_create(unsigned long prog, unsigned long vers)
{
    struct client *k = calloc(1, sizeof(*k));
    if (!k) return creation_failed(RPC_SYSTEMERROR, errno);
    k->head.rm_call.cb_prog = prog;
    k->head.rm_call.cb_vers = vers;
    k->c.cl_auth = authnone_create();
    k->c.cl_ops = &raw_client_ops;
    return &k->c;
}

/* the portmapper */

static const struct timeval port_retry = {5, 0}, port_wait = {60, 0};

/* connected, so that a machine without one says so at once */
static CLIENT *port_mapper(struct sockaddr_in *server, struct timeval retry)
{
    int sock = RPC_ANYSOCK;
    server->sin_port = htons(PMAPPORT);
    CLIENT *c = clntudp_bufcreate(server, PMAPPROG, PMAPVERS, retry, &sock, RPCSMALLMSGSIZE, RPCSMALLMSGSIZE);
    if (c) ((struct client *)c)->connected = !connect(sock, (struct sockaddr *)server, sizeof(*server));
    return c;
}

static bool_t port_change(unsigned long proc, struct pmap map, char *complaint)
{
    struct sockaddr_in here;
    bool_t done = FALSE;
    memset(&here, 0, sizeof(here));
    here.sin_len = sizeof(here);
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CLIENT *c = port_mapper(&here, port_retry);
    if (!c) return FALSE;
    if (clnt_call(c, proc, (xdrproc_t)xdr_pmap, &map, (xdrproc_t)xdr_bool, &done, port_wait) != RPC_SUCCESS) {
        done = FALSE;
        if (complaint) clnt_perror(c, complaint);
    }
    clnt_destroy(c);
    return done;
}
bool_t pmap_set(unsigned long prog, unsigned long vers, int protocol, int port)
{
    return port_change(PMAPPROC_SET, (struct pmap){prog, vers, (unsigned long)protocol, (unsigned long)port}, "Cannot register service");
}
bool_t pmap_unset(unsigned long prog, unsigned long vers) { return port_change(PMAPPROC_UNSET, (struct pmap){prog, vers, 0, 0}, 0); }

unsigned short pmap_getport(struct sockaddr_in *server, unsigned long prog, unsigned long vers, unsigned protocol)
{
    struct pmap map = {prog, vers, protocol, 0};
    unsigned short port = 0;
    CLIENT *c = port_mapper(server, port_retry);
    if (c) {
        if (clnt_call(c, PMAPPROC_GETPORT, (xdrproc_t)xdr_pmap, &map, (xdrproc_t)xdr_u_short, &port, port_wait) != RPC_SUCCESS) {
            rpc_createerr.cf_stat = RPC_PMAPFAILURE;
            clnt_geterr(c, &rpc_createerr.cf_error);
            port = 0;
        } else if (!port) rpc_createerr.cf_stat = RPC_PROGNOTREGISTERED;
        clnt_destroy(c);
    }
    server->sin_port = 0;
    return port;
}

struct pmaplist *pmap_getmaps(struct sockaddr_in *server)
{
    struct pmaplist *list = 0;
    int sock = RPC_ANYSOCK;
    server->sin_port = htons(PMAPPORT);
    CLIENT *c = clnttcp_create(server, PMAPPROG, PMAPVERS, &sock, 50, 500);
    if (c) {
        if (clnt_call(c, PMAPPROC_DUMP, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_pmaplist, &list, port_wait) != RPC_SUCCESS) clnt_perror(c, "pmap_getmaps rpc problem");
        clnt_destroy(c);
    }
    server->sin_port = 0;
    return list;
}

enum clnt_stat pmap_rmtcall(struct sockaddr_in *server, unsigned long prog, unsigned long vers, unsigned long proc, xdrproc_t args, caddr_t value,
                            xdrproc_t results, caddr_t result, struct timeval timeout, unsigned long *port)
{
    const struct timeval retry = {3, 0};
    struct rmtcallargs call = {prog, vers, proc, 0, value, args};
    struct rmtcallres reply = {port, 0, result, results};
    enum clnt_stat status = RPC_FAILED;
    CLIENT *c = port_mapper(server, retry);
    if (c) {
        status = clnt_call(c, PMAPPROC_CALLIT, (xdrproc_t)xdr_rmtcall_args, &call, (xdrproc_t)xdr_rmtcallres, &reply, timeout);
        clnt_destroy(c);
    }
    server->sin_port = 0;
    return status;
}

/* nothing is sent to every machine of a network at once */
enum clnt_stat clnt_broadcast(unsigned long prog, unsigned long vers, unsigned long proc, xdrproc_t args, char *value, xdrproc_t results, char *result, bool_t (*each)())
{
    return RPC_CANTSEND;
}

int getrpcport(char *host, int prog, int vers, int protocol)
{
    struct hostent *h = gethostbyname(host);
    struct sockaddr_in server;
    if (!h || h->h_length != sizeof(server.sin_addr)) return 0;
    memset(&server, 0, sizeof(server));
    server.sin_len = sizeof(server);
    server.sin_family = AF_INET;
    memcpy(&server.sin_addr, h->h_addr_list[0], sizeof(server.sin_addr));
    return pmap_getport(&server, (unsigned long)prog, (unsigned long)vers, (unsigned)protocol);
}
