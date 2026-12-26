// sdk: 10.6
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    svcerr_noproc(t);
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
}

int main(void)
{
    SVCXPRT *raw = svcraw_create();
    int r = svc_register(raw, PROGRAM, 1, serve, 0);
    printf("raw %d %d port %d\n", raw != 0, r, raw->xp_port);
    CLIENT *c = clntraw_create(PROGRAM, 1);
    ask(c, "raw");
    clnt_destroy(c);
    svc_unregister(PROGRAM, 1);
    c = clntraw_create(PROGRAM, 1);
    struct timeval wait = {1, 0};
    enum clnt_stat s = clnt_call(c, 0, (xdrproc_t)xdr_void, 0, (xdrproc_t)xdr_void, 0, wait);
    printf("unregistered %d\n", s);
    clnt_destroy(c);
    return 0;
}
