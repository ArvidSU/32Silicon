// sdk: 10.6
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <resolv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u_char answer[] = {
    0x12, 0x34, 0x85, 0x80, 0, 1, 0, 3, 0, 1, 0, 1,
    3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1,
    0xc0, 12, 0, 5, 0, 1, 0, 0, 14, 16, 0, 6, 3, 'w', 'e', 'b', 0xc0, 16,
    0xc0, 45, 0, 1, 0, 1, 0, 0, 1, 44, 0, 4, 192, 0, 2, 7,
    0xc0, 16, 0, 16, 0, 1, 0, 0, 0, 60, 0, 12, 5, 'h', 'e', 'l', 'l', 'o', 5, 't', 'h', 'e', 'r', 'e',
    0xc0, 16, 0, 2, 0, 1, 0, 1, 81, 128, 0, 5, 2, 'n', 's', 0xc0, 16,
    0xc0, 105, 0, 28, 0, 1, 0, 1, 81, 128, 0, 16, 0x20, 1, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9,
};

static void bytes(const char *what, const u_char *p, int n)
{
    printf("%s %d", what, n);
    for (int k = 0; k < n && k < 64; ++k) printf("%s%02x", k ? "" : " ", p[k]);
    printf("\n");
}

static int asked, answered;

static res_sendhookact asking(struct sockaddr *const *server, const u_char **query, int *length, u_char *reply, int room, int *replied)
{
    ++asked;
    const struct sockaddr_in *in = (const struct sockaddr_in *)*server;
    printf("  asked server %d query of %d room %d id %02x%02x\n", in != 0 && in->sin_family == AF_INET, *length, room, (*query)[0], (*query)[1]);
    memcpy(reply, answer, sizeof(answer));
    *replied = sizeof(answer);
    return res_done;
}

static res_sendhookact answering(const struct sockaddr *server, const u_char *query, int length, u_char *reply, int room, int *replied)
{
    ++answered;
    return res_done;
}

int main(void)
{
    int fixed = 105, r;
    char name[256], text[1024];
    if (answer[fixed] != 2) {
        for (fixed = 0; answer[fixed] != 2 || answer[fixed + 1] != 'n'; ++fixed) {}
        answer[fixed + 6] = (u_char)fixed;
    }
    const u_char *end = answer + sizeof(answer);
    ns_msg m;
    ns_rr rr;
    printf("sizes %d %d %d\n", (int)sizeof(m), (int)sizeof(rr), (int)sizeof(struct __res_state));
    r = ns_initparse(answer, sizeof(answer), &m);
    printf("parse %d id %x size %d counts %d %d %d %d", r, ns_msg_id(m), (int)ns_msg_size(m), ns_msg_count(m, ns_s_qd), ns_msg_count(m, ns_s_an), ns_msg_count(m, ns_s_ns), ns_msg_count(m, ns_s_ar));
    printf(" flags %d %d %d %d\n", ns_msg_getflag(m, ns_f_qr), ns_msg_getflag(m, ns_f_aa), ns_msg_getflag(m, ns_f_tc), ns_msg_getflag(m, ns_f_rcode));
    for (int s = 0; s < 4; ++s)
        for (int k = 0; k < ns_msg_count(m, s); ++k) {
            r = ns_parserr(&m, (ns_sect)s, k, &rr);
            printf(" %d.%d %d %s type %d class %d", s, k, r, ns_rr_name(rr), ns_rr_type(rr), ns_rr_class(rr));
            if (s) printf(" ttl %u data %d at %d", ns_rr_ttl(rr), ns_rr_rdlen(rr), (int)(ns_rr_rdata(rr) - answer));
            printf("\n");
            if (!s) continue;
            r = ns_sprintrr(&m, &rr, 0, 0, text, sizeof(text));
            printf("   %d %s\n", r, text);
        }
    errno = 0;
    r = ns_parserr(&m, ns_s_an, 9, &rr);
    printf("beyond %d %d", r, errno);
    errno = 0;
    r = ns_initparse(answer, 40, &m);
    printf(" cut %d %d\n", r, errno);
    r = ns_sprintrrf(answer, sizeof(answer), "short", ns_c_in, ns_t_a, 5, (const u_char *)"\1\2\3\4", 4, 0, 0, text, sizeof(text));
    printf("record %d %s", r, text);
    r = ns_sprintrrf(answer, sizeof(answer), "short", ns_c_in, ns_t_a, 5, (const u_char *)"\1\2\3\4", 4, 0, 0, text, 8);
    printf(" small %d\n", r);

    r = dn_expand(answer, end, answer + 45, name, sizeof(name));
    printf("expand %d %s", r, name);
    r = dn_skipname(answer + 12, end);
    printf(" skip %d", r);
    r = dn_skipname(answer + 45, end);
    printf(" %d", r);
    r = ns_skiprr(answer + 33, end, ns_s_an, 2);
    printf(" records %d", r);
    const u_char *at = answer + 12;
    r = ns_name_skip(&at, end);
    printf(" name %d %d\n", r, (int)(at - answer));
    u_char flat[256];
    r = ns_name_unpack(answer, end, answer + 45, flat, sizeof(flat));
    bytes("unpack", flat, 17);
    printf("  %d", r);
    r = ns_name_uncompress(answer, end, answer + 45, name, sizeof(name));
    printf(" %d %s\n", r, name);

    u_char message[512];
    memset(message, 0, sizeof(message));
    u_char *known[10] = {message, 0}, **last = known + 10;
    u_char *p = message + 12;
    int one = dn_comp("www.example.com", p, 200, known, last);
    int two = dn_comp("mail.example.com", p + one, 200, known, last);
    int three = dn_comp("www.example.com", p + one + two, 200, known, last);
    int count = 0;
    while (known[count]) ++count;
    printf("compress %d %d %d remembered %d first %d\n", one, two, three, count, (int)(known[1] - message));
    bytes("  message", p, one + two + three);
    int four = ns_name_compress("ftp.example.com", p + one + two + three, 200, (const u_char **)known, (const u_char **)last);
    ns_name_rollback(p + one + two + three, (const u_char **)known, (const u_char **)last);
    count = 0;
    while (known[count]) ++count;
    printf("  %d after going back %d\n", four, count);
    r = ns_name_pack((const u_char *)"\3abc\7example\3com", p + 100, 100, (const u_char **)known, (const u_char **)last);
    bytes("  packed", p + 100, r);

    struct __res_state state;
    memset(&state, 0, sizeof(state));
    r = res_ninit(&state);
    printf("init %d ready %d tries %d dots %d recursion %d search %d\n", r, (state.options & RES_INIT) != 0, state.retry > 0, state.ndots, (state.options & RES_RECURSE) != 0, state.dnsrch[0] != 0 || !state.defdname[0]);
    strcpy(state.defdname, "one.example two.example");
    state.dnsrch[0] = state.defdname, state.dnsrch[1] = state.defdname + 12, state.dnsrch[2] = 0;
    state.defdname[11] = 0;
    state.id = 0x4321;
    r = res_nmkquery(&state, ns_o_query, "www.example.com", ns_c_in, ns_t_a, 0, 0, 0, message, sizeof(message));
    printf("query %d flags %02x%02x\n", r, message[2], message[3]);
    bytes("  question", message + 12, r - 12);
    int length = r;
    printf("in the query %d %d same %d\n", res_nameinquery("www.example.com", ns_t_a, ns_c_in, message, message + r), res_nameinquery("no.example.com", ns_t_a, ns_c_in, message, message + r),
           res_queriesmatch(message, message + r, message, message + r));
    r = res_nopt(&state, length, message, sizeof(message), 1280);
    bytes("extended", message + length, r - length);
    r = res_mkquery(ns_o_query, "www.example.com", ns_c_in, ns_t_mx, 0, 0, 0, message, sizeof(message));
    printf("plain query %d type %d\n", r, message[r - 3]);

    struct sockaddr_in where;
    memset(&where, 0, sizeof(where));
    where.sin_len = sizeof(where), where.sin_family = AF_INET, where.sin_port = htons(53), where.sin_addr.s_addr = htonl(0x7f000001);
    union res_sockaddr_union servers[4];
    memset(servers, 0, sizeof(servers));
    servers[0].sin = where;
    servers[1].sin = where;
    servers[1].sin.sin_addr.s_addr = htonl(0x7f000002);
    res_setservers(&state, servers, 2);
    printf("servers %d %s", state.nscount, inet_ntoa(state.nsaddr_list[1].sin_addr));
    memset(servers, 0, sizeof(servers));
    r = res_getservers(&state, servers, 4);
    printf(" get %d %s", r, inet_ntoa(servers[0].sin.sin_addr));
    printf(" ours %d", res_nisourserver(&state, &where));
    where.sin_addr.s_addr = htonl(0x7f000009);
    printf(" other %d\n", res_nisourserver(&state, &where));

    state.qhook = asking;
    state.rhook = answering;
    memset(message, 0, sizeof(message));
    r = res_nmkquery(&state, ns_o_query, "www.example.com", ns_c_in, ns_t_a, 0, 0, 0, message, sizeof(message));
    message[0] = 0x12, message[1] = 0x34;
    u_char reply[1024];
    r = res_nsend(&state, message, r, reply, sizeof(reply));
    printf("send %d asked %d answered %d same %d\n", r, asked, answered, r == sizeof(answer) && !memcmp(reply, answer, sizeof(answer)));
    printf("suffix %s %s\n", res_get_nibblesuffix(&state), res_get_nibblesuffix2(&state));
    res_nclose(&state);
    res_ndestroy(&state);

    printf("shown\n");
    fp_nquery(answer, sizeof(answer), stdout);
    p_cdname(answer + 12, answer, stdout);
    printf("\n");
    p_fqname(answer + 12, answer, stdout);
    printf("\n");
    at = p_fqnname(answer + 45, answer, sizeof(answer), name, sizeof(name));
    printf("full %s %d\n", name, (int)(at - answer));
    int size = sizeof(answer), kind = 0;
    u_char *signature = ns_find_tsig(answer, answer + sizeof(answer));
    r = ns_verify(answer, &size, 0, 0, 0, reply, &kind, 0, 0);
    printf("signature %d verify %d\n", signature != 0, r);
    return 0;
}
