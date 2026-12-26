// sdk: 10.6
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <errno.h>
#include <netinet/in.h>
#include <resolv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void bytes(const char *what, const u_char *p, int n)
{
    printf("%s %d", what, n);
    for (int k = 0; k < n && k < 64; ++k) printf("%s%02x", k ? "" : " ", p[k]);
    printf("\n");
}

int main(void)
{
    char text[512];
    u_char raw[512];
    int r, ok;
    r = b64_ntop((const u_char *)"any carnal pleas", 16, text, sizeof(text));
    printf("base64 %d %s", r, text);
    r = b64_ntop((const u_char *)"xyz", 3, text, 3);
    printf(" too small %d", r);
    r = b64_pton("  YW55 IGNhcm5h bCBwbGVhcw== ", raw, sizeof(raw));
    printf(" back %d %.16s", r, raw);
    r = b64_pton("YW5!", raw, sizeof(raw));
    printf(" wrong %d\n", r);

    r = loc_aton("42 21 54 N 71 06 18 W -24m 30m", raw);
    bytes("location", raw, r);
    printf("  %s\n", loc_ntoa(raw, text));
    printf("  %s\n", loc_ntoa(raw, 0));
    r = loc_aton("nonsense", raw);
    printf("  wrong %d\n", r);

    printf("class %s %s %s type %s %s %s %s\n", p_class(ns_c_in), p_class(ns_c_any), p_class(77), p_type(ns_t_a), p_type(ns_t_srv), p_type(ns_t_aaaa), p_type(1234));
    printf("code %s %s", p_rcode(ns_r_nxdomain), p_rcode(99));
    printf(" section %s %s", p_section(ns_s_an, ns_o_query), p_section(ns_s_an, ns_o_update));
    printf(" option %s", p_option(RES_DEBUG));
    printf(" %s\n", p_option(RES_RECURSE));
    printf("time %s", p_time(93784));
    printf(" %s", p_time(0));
    printf(" seconds %s\n", p_secstodate(1200000000));
    u_int16_t n = res_nametoclass("IN", &ok);
    printf("names %d %d", n, ok);
    n = res_nametoclass("CLASS77", &ok);
    printf(" %d %d", n, ok);
    n = res_nametoclass("what", &ok);
    printf(" %d", ok);
    n = res_nametotype("MX", &ok);
    printf(" %d %d", n, ok);
    n = res_nametotype("TYPE1234", &ok);
    printf(" %d %d", n, ok);
    n = res_nametotype("what", &ok);
    printf(" %d\n", ok);
    r = sym_ston(__p_type_syms, "CNAME", &ok);
    printf("symbols %d %d", r, ok);
    printf(" %s", sym_ntos(__p_type_syms, 15, &ok));
    printf(" %d", ok);
    printf(" %s", sym_ntop(__p_type_syms, 15, &ok));
    printf(" %s", sym_ntos(__p_type_syms, 9999, &ok));
    printf(" %d\n", ok);

    printf("host names %d %d %d", res_hnok("www.example.com"), res_hnok("bad_name.example.com"), res_hnok("-x.com"));
    printf(" owners %d %d", res_ownok("*.example.com"), res_ownok("a*.example.com"));
    printf(" %d %d %d", res_ownok("a_b.example.com"), res_mailok("some_body.example.com"), res_mailok("somebody.ex_ample.com"));
    printf(" mail %d %d", res_mailok("some.body.example.com"), res_mailok("x"));
    printf(" domains %d %d\n", res_dnok("any_thing.at.all"), res_dnok("sp ace"));
    printf("labels %d %d %d", dn_count_labels("www.example.com"), dn_count_labels("*.example.com"), dn_count_labels("."));
    printf(" same %d %d", ns_samename("WWW.example.com", "www.EXAMPLE.com."), ns_samename("a.com", "b.com"));
    printf(" domain %d %d", ns_samedomain("www.example.com", "example.com"), ns_samedomain("example.com", "www.example.com"));
    printf(" below %d %d\n", ns_subdomain("www.example.com", "example.com"), ns_subdomain("example.com", "example.com"));
    r = ns_makecanon("example.com", text, sizeof(text));
    printf("canonical %d %s", r, text);
    errno = 0;
    r = ns_makecanon("example.com", text, 5);
    printf(" small %d %d\n", r, errno);

    r = ns_name_pton("Mail.Example\\.x.com", raw, sizeof(raw));
    bytes("packed", raw, 20);
    printf("  %d", r);
    r = ns_name_ntop(raw, text, sizeof(text));
    printf(" %d %s", r, text);
    u_char low[64];
    r = ns_name_ntol(raw, low, sizeof(low));
    printf(" %d %.4s", r, low + 1);
    errno = 0;
    r = ns_name_ntop(raw, text, 4);
    printf(" small %d %d\n", r, errno);

    r = ns_format_ttl(93784, text, sizeof(text));
    printf("ttl %d %s", r, text);
    u_long ttl = 0;
    r = ns_parse_ttl("1d2h3m4s", &ttl);
    printf(" %d %lu", r, ttl);
    r = ns_parse_ttl("junk", &ttl);
    printf(" %d", r);
    int problem = 5;
    u_int32_t seconds = ns_datetosecs("20080110212640", &problem);
    printf(" date %u %d", seconds, problem);
    ns_datetosecs("2008", &problem);
    printf(" %d\n", problem != 0);

    memset(raw, 0, sizeof(raw));
    ns_put16(0x1234, raw);
    ns_put32(0x56789abc, raw + 2);
    putshort(0xdef0, raw + 6);
    putlong(0x12345678, raw + 8);
    bytes("numbers", raw, 12);
    printf("  %x %lx %x %x\n", ns_get16(raw), ns_get32(raw + 2), _getshort(raw + 6), (unsigned)_getlong(raw + 8));

    printf("protocol %s %s", res_protocolname(6), res_protocolname(17));
    printf(" service %s %s\n", res_servicename(80, "tcp"), res_servicename(64999, "tcp"));
    res_buildprotolist();
    res_destroyprotolist();
    res_destroyservicelist();
    unsigned one = res_randomid(), differs = 0;
    for (int k = 0; k < 10; ++k) differs |= res_randomid() != one;
    printf("random %d\n", differs);
    return 0;
}
