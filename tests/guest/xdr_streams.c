// sdk: 10.6
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <rpc/rpc.h>
#include <rpc/pmap_prot.h>
#include <rpc/pmap_rmt.h>

typedef struct { int id; char *name; } item;
static bool_t xdr_item(XDR *x, item *i) { return xdr_int(x, &i->id) && xdr_string(x, &i->name, 20); }
typedef struct link { int value; struct link *next; } link_t;
static bool_t xdr_link(XDR *x, link_t *l) { return xdr_int(x, &l->value) && xdr_pointer(x, (char **)&l->next, sizeof(link_t), (xdrproc_t)xdr_link); }

static char wire[4096];
static unsigned length;
static void dump(const char *what, int ok, XDR *x)
{
    length = xdr_getpos(x);
    printf("%s %d %d:", what, ok, length);
    for (unsigned k = 0; k < length && k < 60; ++k) printf("%s%02x", k % 4 ? "" : " ", (unsigned char)wire[k]);
    printf("\n");
}
#define PUT(what, call) do { XDR x; memset(wire, 0x5a, sizeof(wire)); xdrmem_create(&x, wire, sizeof(wire), XDR_ENCODE); int ok = call; dump(what, ok, &x); xdr_destroy(&x); } while (0)
#define GET(call) do { XDR x; xdrmem_create(&x, wire, length, XDR_DECODE); int ok = call; printf("  back %d at %d", ok, xdr_getpos(&x)); xdr_destroy(&x); } while (0)

static struct { char data[8192]; int in, out, step; } pipe_data;
static int pipe_read(void *h, void *to, int n)
{
    int left = pipe_data.in - pipe_data.out;
    if (!left) return -1;
    if (n > left) n = left;
    if (n > pipe_data.step) n = pipe_data.step;
    memcpy(to, pipe_data.data + pipe_data.out, n);
    pipe_data.out += n;
    return n;
}
static int pipe_write(void *h, void *from, int n)
{
    printf("[%s writes %d]", (char *)h, n);
    memcpy(pipe_data.data + pipe_data.in, from, n);
    pipe_data.in += n;
    return n;
}

int main(void)
{
    int i = -2, i2 = 0;
    unsigned u = 0xfedcba98, u2 = 0;
    long l = -70000, l2 = 0;
    unsigned long ul = 0x80000001, ul2 = 0;
    short s = -3, s2 = 0;
    unsigned short us = 0xfff1, us2 = 0;
    char c = -4, c2 = 0;
    unsigned char uc = 0xf4, uc2 = 0;
    int64_t q = -5000000000ll, q2 = 0;
    u_int64_t uq = 0xfedcba9876543210ull, uq2 = 0;
    float f = 1.5f, f2 = 0;
    double d = -2.25, d2 = 0;
    bool_t b = 7, b2 = 0;
    enum_t e = 3, e2 = 0;
    PUT("int", xdr_int(&x, &i)); GET(xdr_int(&x, &i2)); printf(" %d\n", i2);
    PUT("u_int", xdr_u_int(&x, &u)); GET(xdr_u_int(&x, &u2)); printf(" %x\n", u2);
    PUT("long", xdr_long(&x, &l)); GET(xdr_long(&x, &l2)); printf(" %ld\n", l2);
    PUT("u_long", xdr_u_long(&x, &ul)); GET(xdr_u_long(&x, &ul2)); printf(" %lx\n", ul2);
    PUT("short", xdr_short(&x, &s)); GET(xdr_short(&x, &s2)); printf(" %d\n", s2);
    PUT("u_short", xdr_u_short(&x, &us)); GET(xdr_u_short(&x, &us2)); printf(" %x\n", us2);
    PUT("int16", xdr_int16_t(&x, &s)); GET(xdr_int16_t(&x, &s2)); printf(" %d\n", s2);
    PUT("u_int16", xdr_u_int16_t(&x, &us)); GET(xdr_u_int16_t(&x, &us2)); printf(" %x\n", us2);
    PUT("int32", xdr_int32_t(&x, &i)); GET(xdr_int32_t(&x, &i2)); printf(" %d\n", i2);
    PUT("u_int32", xdr_u_int32_t(&x, &u)); GET(xdr_u_int32_t(&x, &u2)); printf(" %x\n", u2);
    PUT("int64", xdr_int64_t(&x, &q)); GET(xdr_int64_t(&x, &q2)); printf(" %lld\n", q2);
    PUT("u_int64", xdr_u_int64_t(&x, &uq)); GET(xdr_u_int64_t(&x, &uq2)); printf(" %llx\n", uq2);
    PUT("hyper", xdr_hyper(&x, &q)); GET(xdr_hyper(&x, &q2)); printf(" %lld\n", q2);
    PUT("u_hyper", xdr_u_hyper(&x, &uq)); GET(xdr_u_hyper(&x, &uq2)); printf(" %llx\n", uq2);
    PUT("longlong", xdr_longlong_t(&x, &q)); GET(xdr_longlong_t(&x, &q2)); printf(" %lld\n", q2);
    PUT("u_longlong", xdr_u_longlong_t(&x, &uq)); GET(xdr_u_longlong_t(&x, &uq2)); printf(" %llx\n", uq2);
    PUT("char", xdr_char(&x, &c)); GET(xdr_char(&x, &c2)); printf(" %d\n", c2);
    PUT("u_char", xdr_u_char(&x, &uc)); GET(xdr_u_char(&x, &uc2)); printf(" %d\n", uc2);
    PUT("bool", xdr_bool(&x, &b)); GET(xdr_bool(&x, &b2)); printf(" %d\n", b2);
    PUT("enum", xdr_enum(&x, &e)); GET(xdr_enum(&x, &e2)); printf(" %d\n", e2);
    PUT("float", xdr_float(&x, &f)); GET(xdr_float(&x, &f2)); printf(" %g\n", f2);
    PUT("double", xdr_double(&x, &d)); GET(xdr_double(&x, &d2)); printf(" %g\n", d2);
    PUT("void", xdr_void());

    char blob[7] = "abcdef", blob2[7] = "", *text = "hello", *text2 = 0;
    PUT("opaque", xdr_opaque(&x, blob, 6)); GET(xdr_opaque(&x, blob2, 6)); printf(" %s\n", blob2);
    PUT("string", xdr_string(&x, &text, 10)); GET(xdr_string(&x, &text2, 10)); printf(" %s\n", text2);
    XDR x0;
    x0.x_op = XDR_FREE;
    int r = xdr_string(&x0, &text2, 10);
    printf("freed %d %d", r, text2 == 0);
    r = xdr_string(&x0, &text2, 10);
    printf(" twice %d\n", r);
    GET(xdr_string(&x, &text2, 4)); printf(" too long %d\n", text2 == 0);
    char room[20] = "", *own = room;
    GET(xdr_string(&x, &own, 10)); printf(" own space %s\n", room);
    PUT("too long", xdr_string(&x, &text, 4));
    PUT("wrapped", xdr_wrapstring(&x, &text)); GET(xdr_wrapstring(&x, &text2)); printf(" %s\n", text2);
    xdr_free((xdrproc_t)xdr_wrapstring, &text2);
    printf("xdr_free %d\n", text2 == 0);
    char *bytes = "12345", *bytes2 = 0;
    unsigned n = 5, n2 = 0;
    PUT("bytes", xdr_bytes(&x, &bytes, &n, 8)); GET(xdr_bytes(&x, &bytes2, &n2, 8)); printf(" %d %.5s\n", n2, bytes2);
    r = xdr_bytes(&x0, &bytes2, &n2, 8);
    printf("freed %d %d %d\n", r, bytes2 == 0, n2);
    GET(xdr_bytes(&x, &bytes2, &n2, 3)); printf(" limit %d %d\n", n2, bytes2 == 0);
    netobj o = {3, "xyz"}, o2 = {0, 0};
    PUT("netobj", xdr_netobj(&x, &o)); GET(xdr_netobj(&x, &o2)); printf(" %d %.3s\n", o2.n_len, o2.n_bytes);
    des_block key, key2;
    memcpy(key.c, "\1\2\3\4\5\6\7\10", 8);
    PUT("des", xdr_des_block(&x, &key)); GET(xdr_des_block(&x, &key2)); printf(" %d\n", !memcmp(&key, &key2, 8));

    item items[2] = {{1, "one"}, {2, "two"}}, *list = items, *list2 = 0;
    n = 2, n2 = 0;
    PUT("array", xdr_array(&x, (char **)&list, &n, 5, sizeof(item), (xdrproc_t)xdr_item));
    GET(xdr_array(&x, (char **)&list2, &n2, 5, sizeof(item), (xdrproc_t)xdr_item)); printf(" %d %s %s\n", n2, list2[0].name, list2[1].name);
    r = xdr_array(&x0, (char **)&list2, &n2, 5, sizeof(item), (xdrproc_t)xdr_item);
    printf("freed %d %d\n", r, list2 == 0);
    PUT("too many", xdr_array(&x, (char **)&list, &n, 1, sizeof(item), (xdrproc_t)xdr_item));
    int numbers[3] = {7, 8, 9}, numbers2[3] = {0};
    PUT("vector", xdr_vector(&x, (char *)numbers, 3, 4, (xdrproc_t)xdr_int)); GET(xdr_vector(&x, (char *)numbers2, 3, 4, (xdrproc_t)xdr_int)); printf(" %d %d %d\n", numbers2[0], numbers2[1], numbers2[2]);
    link_t third = {3, 0}, second = {2, &third}, first = {1, &second}, copy = {0, 0};
    PUT("list", xdr_link(&x, &first)); GET(xdr_link(&x, &copy)); printf(" %d %d %d %d\n", copy.value, copy.next->value, copy.next->next->value, copy.next->next->next == 0);
    xdr_free((xdrproc_t)xdr_link, &copy);
    printf("list freed %d\n", copy.next == 0);
    int *number = &numbers[1], *number2 = 0;
    PUT("reference", xdr_reference(&x, (char **)&number, 4, (xdrproc_t)xdr_int)); GET(xdr_reference(&x, (char **)&number2, 4, (xdrproc_t)xdr_int)); printf(" %d\n", *number2);
    static const struct xdr_discrim arms[] = {{1, (xdrproc_t)xdr_int}, {2, (xdrproc_t)xdr_double}, {0, 0}};
    union { int i; double d; short s; } value = {.d = 4.5}, value2 = {0};
    enum_t which = 2, which2 = 0;
    PUT("union", xdr_union(&x, &which, (char *)&value, arms, 0)); GET(xdr_union(&x, &which2, (char *)&value2, arms, 0)); printf(" %d %g\n", which2, value2.d);
    which = 5, value.s = -9;
    PUT("no arm", xdr_union(&x, &which, (char *)&value, arms, 0));
    PUT("other arm", xdr_union(&x, &which, (char *)&value, arms, (xdrproc_t)xdr_short));

    XDR m;
    memset(wire, 0, sizeof(wire));
    xdrmem_create(&m, wire, 12, XDR_ENCODE);
    r = xdr_int(&m, &i);
    unsigned at = xdr_getpos(&m);
    int32_t *in = xdr_inline(&m, 4);
    printf("small %d at %d inline %d at %d", r, at, in == (int32_t *)(wire + 4), xdr_getpos(&m));
    r = xdr_int(&m, &i);
    printf(" %d", r);
    r = xdr_int(&m, &i);
    printf(" full %d", r);
    in = xdr_inline(&m, 4);
    printf(" %d", in == 0);
    r = xdr_setpos(&m, 4);
    printf(" back %d %d", r, xdr_getpos(&m));
    r = xdr_setpos(&m, 13);
    printf(" past %d\n", r);

    FILE *file = tmpfile();
    XDR p;
    xdrstdio_create(&p, file, XDR_ENCODE);
    r = xdr_int(&p, &i) && xdr_string(&p, &text, 10) && xdr_double(&p, &d);
    printf("file %d at %d inline %d", r, xdr_getpos(&p), xdr_inline(&p, 4) == 0);
    xdr_destroy(&p);
    rewind(file);
    xdrstdio_create(&p, file, XDR_DECODE);
    r = xdr_setpos(&p, 4);
    text2 = 0;
    int ok = xdr_string(&p, &text2, 10) && xdr_double(&p, &d2);
    printf(" moved %d read %d %s %g", r, ok, text2, d2);
    r = xdr_int(&p, &i2);
    printf(" end %d\n", r);

    XDR w;
    xdrrec_create(&w, 0, 0, "socket", pipe_read, pipe_write);
    w.x_op = XDR_ENCODE;
    printf("record ");
    r = xdr_int(&w, &i) && xdr_string(&w, &text, 10);
    printf("%d at %d ", r, xdr_getpos(&w));
    r = xdrrec_endofrecord(&w, 0);
    printf("end %d ", r);
    r = xdr_int(&w, &i) && xdrrec_endofrecord(&w, 1);
    printf(" now %d\n", r);
    printf("sent %d:", pipe_data.in);
    for (int k = 0; k < pipe_data.in; ++k) printf("%s%02x", k % 4 ? "" : " ", (unsigned char)pipe_data.data[k]);
    printf("\n");
    pipe_data.step = 3;
    w.x_op = XDR_DECODE;
    text2 = 0, i2 = 0;
    r = xdrrec_skiprecord(&w);
    ok = xdr_int(&w, &i2) && xdr_string(&w, &text2, 10);
    printf("first %d %d %d %s", r, ok, i2, text2);
    r = xdr_int(&w, &i2);
    printf(" past the end %d", r);
    r = xdrrec_eof(&w);
    printf(" eof %d", r);
    r = xdrrec_skiprecord(&w);
    i2 = 0;
    ok = xdr_int(&w, &i2);
    printf(" second %d %d %d", r, ok, i2);
    r = xdrrec_eof(&w);
    printf(" eof %d\n", r);
    xdr_destroy(&w);
    pipe_data.in = pipe_data.out = 0;
    xdrrec_create(&w, 200, 200, "small", pipe_read, pipe_write);
    w.x_op = XDR_ENCODE;
    static char large[1000], large2[1000];
    for (int k = 0; k < 1000; ++k) large[k] = k * 7;
    r = xdr_opaque(&w, large, 999);
    printf(" %d", r);
    r = xdrrec_endofrecord(&w, 1);
    printf(" %d total %d\n", r, pipe_data.in);
    pipe_data.step = 77;
    w.x_op = XDR_DECODE;
    xdrrec_skiprecord(&w);
    r = xdr_opaque(&w, large2, 999);
    printf("fragments joined %d %d", r, !memcmp(large, large2, 999));
    r = xdrrec_eof(&w);
    printf(" eof %d\n", r);
    xdr_destroy(&w);

    struct pmap map = {100000, 2, 17, 111}, map2;
    PUT("pmap", xdr_pmap(&x, &map)); GET(xdr_pmap(&x, &map2)); printf(" %ld %ld %ld %ld\n", map2.pm_prog, map2.pm_vers, map2.pm_prot, map2.pm_port);
    struct pmaplist two = {{1, 2, 3, 4}, 0}, one = {{5, 6, 7, 8}, &two}, *maps = &one, *maps2 = 0;
    PUT("pmaplist", xdr_pmaplist(&x, &maps)); GET(xdr_pmaplist(&x, &maps2)); printf(" %ld %ld %d\n", maps2->pml_map.pm_prog, maps2->pml_next->pml_map.pm_port, maps2->pml_next->pml_next == 0);
    struct rmtcallargs call = {1, 2, 3, 99, (caddr_t)&i, (xdrproc_t)xdr_int};
    PUT("remote call", xdr_rmtcall_args(&x, &call)); printf(" length %ld\n", call.arglen);
    unsigned long port = 1234, port2 = 0;
    struct rmtcallres answer = {&port, 4, (caddr_t)&i, (xdrproc_t)xdr_int}, answer2 = {&port2, 0, (caddr_t)&i2, (xdrproc_t)xdr_int};
    i2 = 0;
    PUT("remote answer", xdr_rmtcallres(&x, &answer)); GET(xdr_rmtcallres(&x, &answer2)); printf(" %ld %ld %d\n", port2, answer2.resultslen, i2);
    return 0;
}
