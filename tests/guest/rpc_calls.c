// sdk: 10.6
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <rpc/rpc.h>

#define PROGRAM 0x20001234ul

static void serve(struct svc_req *r, SVCXPRT *t)
{
    int n = 0;
    char *s = 0;
    switch (r->rq_proc) {
    case 0:
        svc_sendreply(t, (xdrproc_t)xdr_void, 0);
        return;
    case 1:
        if (!svc_getargs(t, (xdrproc_t)xdr_int, (char *)&n)) {
            svcerr_decode(t);
            return;
        }
        n = n * 2 + (int)r->rq_vers;
        svc_sendreply(t, (xdrproc_t)xdr_int, (char *)&n);
        return;
    case 2:
        if (!svc_getargs(t, (xdrproc_t)xdr_wrapstring, (char *)&s)) {
            svcerr_decode(t);
            return;
        }
        for (char *c = s; *c; ++c) *c ^= 0x20;
        svc_sendreply(t, (xdrproc_t)xdr_wrapstring, (char *)&s);
        svc_freeargs(t, (xdrproc_t)xdr_wrapstring, (char *)&s);
        return;
    case 3:
        svcerr_weakauth(t);
        return;
    case 4:
        svcerr_systemerr(t);
        return;
    case 5:
        svcerr_auth(t, AUTH_BADCRED);
        return;
    case 6:
        n = r->rq_cred.oa_flavor;
        if (n == AUTH_UNIX) n = 1000 * ((struct authunix_parms *)r->rq_clntcred)->aup_uid + ((struct authunix_parms *)r->rq_clntcred)->aup_gids[1];
        svc_sendreply(t, (xdrproc_t)xdr_int, (char *)&n);
        return;
    case 7:
        return;
    case 8:
        svcerr_noprog(t);
        return;
    case 9:
        svcerr_progvers(t, 5, 7);
        return;
    case 10:
        svcerr_decode(t);
        return;
    }
    if (r->rq_proc >= 20) svcerr_auth(t, r->rq_proc - 20);
    else svcerr_noproc(t);
}

static void ask(CLIENT *c, const char *what)
{
    struct timeval wait = {5, 0}, soon = {0, 300000};
    int n = 20, answer = -1;
    enum clnt_stat s = clnt_call(c, 0, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
    printf("%s null %d", what, s);
    s = clnt_call(c, 1, (xdrproc_t)xdr_int, &n, (xdrproc_t)xdr_int, &answer, wait);
    printf(" double %d %d", s, answer);
    char *text = "Hello", *back = 0;
    s = clnt_call(c, 2, (xdrproc_t)xdr_wrapstring, &text, (xdrproc_t)xdr_wrapstring, &back, wait);
    printf(" text %d %s", s, back ? back : "none");
    int freed = clnt_freeres(c, (xdrproc_t)xdr_wrapstring, &back);
    printf(" freed %d %d\n", freed, back == 0);
    for (int p = 3; p < 12; ++p) {
        if (p == 6 || p == 7) continue;
        s = clnt_call(c, p, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
        printf("  %d: %d %s\n", p, s, clnt_sperror(c, "call"));
        struct rpc_err e;
        clnt_geterr(c, &e);
        if (e.re_status != s) printf("  another status %d\n", e.re_status);
    }
    s = clnt_call(c, 6, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_int, &answer, wait);
    printf("  identity %d %d", s, answer);
    int groups[] = {30, 40};
    AUTH *old = c->cl_auth;
    c->cl_auth = authunix_create("m", 7, 8, 2, groups);
    s = clnt_call(c, 6, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_int, &answer, wait);
    printf(" unix %d %d\n", s, answer);
    auth_destroy(c->cl_auth);
    c->cl_auth = old;
    s = clnt_call(c, 7, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, soon);
    printf("  silent %d %s\n", s, clnt_sperror(c, "wait"));
}

static void complaints(CLIENT *c)
{
    struct timeval wait = {5, 0};
    for (int k = 0; k < 9; ++k) {
        enum clnt_stat s = clnt_call(c, 20 + k, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
        printf("%d %d %s", k, s, clnt_sperror(c, "auth"));
    }
}

static int local(int type, struct sockaddr_in *a)
{
    int s = socket(AF_INET, type, 0);
    socklen_t n = sizeof(*a);
    memset(a, 0, sizeof(*a));
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, (struct sockaddr *)a, sizeof(*a));
    getsockname(s, (struct sockaddr *)a, &n);
    return s;
}

static void *run(void *unused)
{
    svc_run();
    return 0;
}

int main(void)
{
    struct sockaddr_in udp, tcp;
    int us = local(SOCK_DGRAM, &udp), ts = local(SOCK_STREAM, &tcp);
    SVCXPRT *u = svcudp_create(us), *t = svctcp_create(ts, 0, 0);
    printf("servers %d %d ports %d %d sockets %d %d", u != 0, t != 0, u->xp_port == ntohs(udp.sin_port), t->xp_port == ntohs(tcp.sin_port), u->xp_sock == us, t->xp_sock == ts);
    printf(" set %d %d\n", FD_ISSET(us, &svc_fdset) != 0, FD_ISSET(ts, &svc_fdset) != 0);
    int r = svc_register(u, PROGRAM, 2, serve, 0);
    printf("register %d", r);
    r = svc_register(t, PROGRAM, 2, serve, 0);
    printf(" twice %d", r);
    r = svc_register(t, PROGRAM, 2, (void (*)())main, 0);
    printf(" other %d\n", r);
    pthread_t thread;
    pthread_create(&thread, 0, run, 0);

    struct timeval wait = {1, 0}, got = {0, 0};
    int s = RPC_ANYSOCK;
    CLIENT *c = clntudp_create(&udp, PROGRAM, 2, wait, &s);
    printf("udp %d socket %d\n", c != 0, s >= 0);
    ask(c, "udp");
    r = clnt_control(c, CLGET_TIMEOUT, (char *)&got);
    printf("timeout %d %d %d", r, (int)got.tv_sec, (int)got.tv_usec);
    struct timeval three = {3, 5};
    r = clnt_control(c, CLSET_TIMEOUT, (char *)&three);
    clnt_control(c, CLGET_TIMEOUT, (char *)&got);
    printf(" set %d %d %d", r, (int)got.tv_sec, (int)got.tv_usec);
    r = clnt_control(c, CLGET_RETRY_TIMEOUT, (char *)&got);
    printf(" retry %d %d", r, (int)got.tv_sec);
    r = clnt_control(c, CLSET_RETRY_TIMEOUT, (char *)&three);
    clnt_control(c, CLGET_RETRY_TIMEOUT, (char *)&got);
    printf(" set %d %d", r, (int)got.tv_sec);
    struct sockaddr_in where;
    r = clnt_control(c, CLGET_SERVER_ADDR, (char *)&where);
    printf(" address %d %d", r, where.sin_port == udp.sin_port);
    r = clnt_control(c, 99, (char *)&got);
    printf(" unknown %d\n", r);
    clnt_destroy(c);
    errno = 0;
    r = close(s);
    printf("closed already %d\n", r);
    s = us;
    c = clntudp_create(&udp, PROGRAM, 2, wait, &s);
    clnt_destroy(c);
    r = fcntl(us, F_GETFD);
    printf("own socket kept %d\n", r >= 0);

    s = RPC_ANYSOCK;
    c = clntudp_create(&udp, PROGRAM + 1, 2, wait, &s);
    enum clnt_stat status = clnt_call(c, 0, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
    printf("no program %d %s\n", status, clnt_sperror(c, "call"));
    clnt_destroy(c);
    s = RPC_ANYSOCK;
    c = clntudp_create(&udp, PROGRAM, 9, wait, &s);
    status = clnt_call(c, 0, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
    printf("no version %d %s\n", status, clnt_sperror(c, "call"));
    clnt_destroy(c);

    s = RPC_ANYSOCK;
    c = clnttcp_create(&tcp, PROGRAM, 2, &s, 0, 0);
    printf("tcp %d socket %d\n", c != 0, s >= 0);
    if (!c) printf("%s\n", clnt_spcreateerror("tcp"));
    ask(c, "tcp");
    r = clnt_control(c, CLGET_TIMEOUT, (char *)&got);
    printf("timeout %d %d %d", r, (int)got.tv_sec, (int)got.tv_usec);
    r = clnt_control(c, CLGET_RETRY_TIMEOUT, (char *)&got);
    printf(" retry %d", r);
    memset(&where, 0, sizeof(where));
    r = clnt_control(c, CLGET_SERVER_ADDR, (char *)&where);
    printf(" address %d %d\n", r, where.sin_port == tcp.sin_port);
    clnt_destroy(c);
    s = RPC_ANYSOCK;
    c = clnttcp_create(&tcp, PROGRAM, 2, &s, 1000, 1000);
    struct timeval none = {0, 0};
    int n = 1, answer = 0;
    status = clnt_call(c, 7, (xdrproc_t)xdr_int, &n, 0, 0, none);
    printf("batched %d", status);
    status = clnt_call(c, 1, (xdrproc_t)xdr_int, &n, (xdrproc_t)xdr_int, &answer, wait);
    printf(" next %d %d\n", status, answer);
    complaints(c);
    clnt_destroy(c);

    struct sockaddr_in nobody;
    int unused = local(SOCK_STREAM, &nobody);
    close(unused);
    s = RPC_ANYSOCK;
    c = clnttcp_create(&nobody, PROGRAM, 2, &s, 0, 0);
    printf("refused %d %s\n", c == 0, clnt_spcreateerror("tcp"));
    s = RPC_ANYSOCK;
    c = clntudp_create(&nobody, PROGRAM, 2, wait, &s);
    status = clnt_call(c, 0, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
    printf("nobody there %d %s\n", status, clnt_sperror(c, "call"));
    clnt_destroy(c);
    c = clnt_create("127.0.0.1", PROGRAM, 2, "pigeon");
    printf("protocol %d %d %s\n", c == 0, rpc_createerr.cf_stat, clnt_spcreateerror("make"));
    return 0;
}
