// sdk: 10.6
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <rpc/rpc.h>

static char wire[4096];
static unsigned length;
static void dump(const char *what, int ok, XDR *x)
{
    length = xdr_getpos(x);
    printf("%s %d %d:", what, ok, length);
    for (unsigned k = 0; k < length && k < 80; ++k) printf("%s%02x", k % 4 ? "" : " ", (unsigned char)wire[k]);
    printf("\n");
}
#define PUT(what, call) do { XDR x; memset(wire, 0x5a, sizeof(wire)); xdrmem_create(&x, wire, sizeof(wire), XDR_ENCODE); int ok = call; dump(what, ok, &x); } while (0)
#define GET(call) do { XDR x; xdrmem_create(&x, wire, length, XDR_DECODE); int ok = call; printf("  back %d at %d", ok, xdr_getpos(&x)); } while (0)

static void reply(const char *what, struct rpc_msg *m)
{
    static int result;
    struct rpc_msg back;
    memset(&back, 0, sizeof(back));
    back.acpted_rply.ar_results.where = (caddr_t)&result;
    back.acpted_rply.ar_results.proc = (xdrproc_t)xdr_int;
    PUT(what, xdr_replymsg(&x, m));
    GET(xdr_replymsg(&x, &back));
    struct rpc_err e;
    memset(&e, 0, sizeof(e));
    _seterr_reply(&back, &e);
    printf(" status %d %ld %ld\n", e.re_status, e.re_vers.low, e.re_vers.high);
}

int main(void)
{
    for (int k = 0; k < 20; ++k) printf("%d %s\n", k, clnt_sperrno(k));
    memset(&rpc_createerr, 0, sizeof(rpc_createerr));
    printf("[%s]\n", clnt_spcreateerror("make"));
    rpc_createerr.cf_stat = RPC_UNKNOWNHOST;
    printf("[%s]\n", clnt_spcreateerror("make"));
    rpc_createerr.cf_stat = RPC_SYSTEMERROR;
    rpc_createerr.cf_error.re_errno = 61;
    printf("[%s]\n", clnt_spcreateerror("make"));
    rpc_createerr.cf_stat = RPC_PMAPFAILURE;
    rpc_createerr.cf_error.re_status = RPC_TIMEDOUT;
    printf("[%s]\n", clnt_spcreateerror("make"));

    struct rpc_msg call, back;
    memset(&call, 0, sizeof(call));
    call.rm_xid = 0x1234;
    call.rm_direction = CALL;
    call.rm_call.cb_rpcvers = RPC_MSG_VERSION;
    call.rm_call.cb_prog = 200000;
    call.rm_call.cb_vers = 3;
    call.rm_call.cb_proc = 9;
    call.rm_call.cb_cred.oa_flavor = 1;
    call.rm_call.cb_cred.oa_base = "abcdefgh";
    call.rm_call.cb_cred.oa_length = 8;
    PUT("call", xdr_callmsg(&x, &call));
    memset(&back, 0, sizeof(back));
    GET(xdr_callmsg(&x, &back));
    printf(" %lx %ld %ld %ld %d %.8s %d\n", back.rm_xid, back.rm_call.cb_prog, back.rm_call.cb_vers, back.rm_call.cb_proc, back.rm_call.cb_cred.oa_flavor, back.rm_call.cb_cred.oa_base, back.rm_call.cb_verf.oa_length);
    call.rm_call.cb_cred.oa_length = 401;
    PUT("long name", xdr_callmsg(&x, &call));
    call.rm_call.cb_rpcvers = 3;
    PUT("header", xdr_callhdr(&x, &call));
    call.rm_direction = REPLY;
    PUT("not a call", xdr_callmsg(&x, &call));

    int number = 77;
    struct rpc_msg m;
    memset(&m, 0, sizeof(m));
    m.rm_xid = 5;
    m.rm_direction = REPLY;
    m.acpted_rply.ar_results.where = (caddr_t)&number;
    m.acpted_rply.ar_results.proc = (xdrproc_t)xdr_int;
    reply("success", &m);
    for (int k = 1; k < 7; ++k) {
        m.acpted_rply.ar_stat = k;
        m.acpted_rply.ar_vers.low = 2;
        m.acpted_rply.ar_vers.high = 4;
        reply("accepted", &m);
    }
    m.rm_reply.rp_stat = MSG_DENIED;
    m.rjcted_rply.rj_stat = RPC_MISMATCH;
    m.rjcted_rply.rj_vers.low = 2;
    m.rjcted_rply.rj_vers.high = 2;
    reply("mismatch", &m);
    m.rjcted_rply.rj_stat = AUTH_ERROR;
    m.rjcted_rply.rj_why = AUTH_TOOWEAK;
    reply("weak", &m);

    AUTH *none = authnone_create();
    printf("none %d %d %d %d\n", none->ah_cred.oa_flavor, none->ah_cred.oa_length, none->ah_verf.oa_flavor, none->ah_verf.oa_length);
    PUT("none", auth_marshall(none, &x));
    int valid = auth_validate(none, &none->ah_verf), refresh = auth_refresh(none);
    printf("valid %d refresh %d\n", valid, refresh);
    int groups[] = {20, 80, 81};
    AUTH *unix_auth = authunix_create("machine", 501, 20, 3, groups);
    printf("unix %d %d %d %d\n", unix_auth->ah_cred.oa_flavor, unix_auth->ah_cred.oa_length, unix_auth->ah_verf.oa_flavor, unix_auth->ah_verf.oa_length);
    XDR u;
    xdrmem_create(&u, wire, sizeof(wire), XDR_ENCODE);
    int ok = auth_marshall(unix_auth, &u);
    length = xdr_getpos(&u);
    memset(wire + 8, 0, 4);
    dump("unix", ok, &u);
    struct authunix_parms p;
    memset(&p, 0, sizeof(p));
    xdrmem_create(&u, wire + 8, length - 16, XDR_DECODE);
    ok = xdr_authunix_parms(&u, &p);
    printf("parts %d %s %d %d %d: %d %d %d\n", ok, p.aup_machname, p.aup_uid, p.aup_gid, p.aup_len, p.aup_gids[0], p.aup_gids[1], p.aup_gids[2]);
    PUT("parts", xdr_authunix_parms(&x, &p));
    valid = auth_validate(unix_auth, &unix_auth->ah_verf);
    refresh = auth_refresh(unix_auth);
    printf("valid %d refresh %d\n", valid, refresh);
    struct opaque_auth handle = {1, "\0\0\0\0\0\0\0\2\0\0\0\0\0\0\0\0", 8}, shorter = {2, (caddr_t)"\0\0\0\2\0\0\0\4wxyz", 12};
    valid = auth_validate(unix_auth, &handle);
    printf("other verifier %d", valid);
    valid = auth_validate(unix_auth, &shorter);
    xdrmem_create(&u, wire, sizeof(wire), XDR_ENCODE);
    ok = auth_marshall(unix_auth, &u);
    printf(" short %d then %d %d", valid, ok, xdr_getpos(&u));
    refresh = auth_refresh(unix_auth);
    printf(" refresh %d", refresh);
    refresh = auth_refresh(unix_auth);
    printf(" again %d\n", refresh);
    auth_destroy(unix_auth);
    AUTH *mine = authunix_create_default();
    printf("mine %d %d\n", mine->ah_cred.oa_flavor, mine->ah_cred.oa_length > 20);
    auth_destroy(mine);
    printf("null %d %d %d\n", _null_auth.oa_flavor, _null_auth.oa_base == 0, _null_auth.oa_length);
    return 0;
}
