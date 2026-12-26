// sdk: 10.6
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <rpc/rpc.h>
#include <rpcsvc/yp.h>
#include <rpcsvc/ypclnt.h>
#include <rpcsvc/yppasswd.h>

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

int main(void)
{
    char *text = "example", *back = 0;
    PUT("domain", xdr_domainname(&x, (char *)&text)); GET(xdr_domainname(&x, (char *)&back)); printf(" %s\n", back);
    PUT("map", xdr_mapname(&x, (char *)&text));
    PUT("peer", xdr_peername(&x, (char *)&text));
    char longest[80];
    memset(longest, 'x', 79);
    longest[79] = 0;
    text = longest;
    PUT("long domain", xdr_domainname(&x, (char *)&text));
    PUT("long map", xdr_mapname(&x, (char *)&text));
    keydat d = {3, "key"}, d2 = {0, 0};
    PUT("key", xdr_keydat(&x, &d)); GET(xdr_keydat(&x, &d2)); printf(" %d %.3s\n", d2.keydat_len, d2.keydat_val);
    PUT("value", xdr_valdat(&x, (valdat *)&d));
    ypreq_key rk = {"dom", "map", {1, "k"}};
    PUT("request", xdr_ypreq_key(&x, &rk));
    ypreq_nokey rn = {"dom", "map"};
    PUT("no key", xdr_ypreq_nokey(&x, &rn));
    ypbind_binding b = {{127, 0, 0, 1}, {0x12, 0x34}}, b2;
    PUT("binding", xdr_ypbind_binding(&x, &b)); GET(xdr_ypbind_binding(&x, &b2)); printf(" %d\n", !memcmp(&b, &b2, 6));
    ypbind_resptype t = YPBIND_FAIL_VAL;
    PUT("type", xdr_ypbind_resptype(&x, &t));
    ypstat st = YP_NOKEY;
    PUT("stat", xdr_ypstat(&x, &st));
    ypbind_resp br = {YPBIND_SUCC_VAL}, br2;
    br.ypbind_resp_u.ypbind_bindinfo = b;
    PUT("bound", xdr_ypbind_resp(&x, &br)); GET(xdr_ypbind_resp(&x, &br2)); printf(" %d\n", br2.ypbind_status);
    br.ypbind_status = YPBIND_FAIL_VAL;
    br.ypbind_resp_u.ypbind_error = 2;
    PUT("not bound", xdr_ypbind_resp(&x, &br));
    br.ypbind_status = 9;
    PUT("neither", xdr_ypbind_resp(&x, &br));
    ypbind_setdom sd = {"dom", b, 2};
    PUT("set", xdr_ypbind_setdom(&x, &sd));
    ypresp_val rv = {YP_TRUE, {5, "value"}}, rv2 = {0, {0, 0}};
    PUT("answer", xdr_ypresp_val(&x, &rv)); GET(xdr_ypresp_val(&x, &rv2)); printf(" %d %.5s\n", rv2.stat, rv2.val.valdat_val);
    ypresp_key_val kv = {YP_TRUE, {1, "k"}, {5, "value"}}, kv2;
    PUT("pair", xdr_ypresp_key_val(&x, &kv));
    memset(&kv2, 0, sizeof(kv2));
    GET(xdr_ypresp_key_val(&x, &kv2)); printf(" %.1s %.5s\n", kv2.key.keydat_val, kv2.val.valdat_val);
    ypresp_all all = {TRUE, {kv}};
    PUT("all", xdr_ypresp_all(&x, &all));
    all.more = FALSE;
    PUT("all done", xdr_ypresp_all(&x, &all));
    ypresp_master m = {YP_TRUE, "server"};
    PUT("master", xdr_ypresp_master(&x, &m));
    ypresp_order o = {YP_TRUE, 77};
    PUT("order", xdr_ypresp_order(&x, &o));
    ypmaplist two = {"second", 0}, one = {"first", &two};
    PUT("maps", xdr_ypmaplist(&x, &one));
    ypresp_maplist list = {YP_TRUE, &one}, list2 = {0, 0};
    PUT("map list", xdr_ypresp_maplist(&x, &list)); GET(xdr_ypresp_maplist(&x, &list2)); printf(" %s %s\n", list2.maps->map, list2.maps->next->map);
    x_passwd e = {"joe", "x", 5, 6, "Joe", "/", "/bin/sh"};
    yppasswd c = {"old", e};
    PUT("entry", xdr_x_passwd(&x, &e));
    PUT("change", xdr_yppasswd(&x, &c));

    for (int k = 0; k < 19; ++k) printf("%d %s\n", k, yperr_string(k));
    for (int k = -9; k < 4; ++k) printf("%d:%d ", k, ypprot_err(k));
    printf("\n");
    char *domain = "unset", *out = "same";
    int r = yp_get_default_domain(&domain), n = 9;
    printf("domain %d %s\n", r, domain ? domain : "none");
    r = yp_bind(0);
    printf("no domain %d", r);
    r = yp_bind("");
    printf(" empty %d", r);
    r = yp_match(0, "map", "k", 1, &out, &n);
    printf(" match %d", r);
    r = yp_match("dom", "", "k", 1, &out, &n);
    printf(" %d", r);
    r = yp_match("dom", "map", 0, 0, &out, &n);
    printf(" %d", r);
    char *key = "same";
    r = yp_first(0, "map", &key, &n, &out, &n);
    printf(" first %d", r);
    r = yp_next("dom", 0, "k", 1, &key, &n, &out, &n);
    printf(" next %d", r);
    r = yp_master("", "map", &out);
    printf(" master %d", r);
    r = yp_order("dom", 0, &n);
    printf(" order %d", r);
    struct ypmaplist *maps = 0;
    r = yp_maplist(0, &maps);
    printf(" maps %d", r);
    struct ypall_callback every = {0, 0};
    r = yp_all(0, "map", &every);
    printf(" all %d\n", r);
    r = yp_bind("dom");
    printf("a domain %d", r);
    r = yp_match("dom", "map", "k", 1, &out, &n);
    printf(" match %d", r);
    r = yp_first("dom", "map", &key, &n, &out, &n);
    printf(" first %d", r);
    r = yp_order("dom", "map", &n);
    printf(" order %d", r);
    r = yp_all("dom", "map", &every);
    printf(" all %d", r);
    r = yp_maplist("dom", &maps);
    printf(" maps %d\n", r);
    yp_unbind("dom");
    return 0;
}
