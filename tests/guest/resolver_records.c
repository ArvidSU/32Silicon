// sdk: 10.6
#include <arpa/inet.h>
#include <stdio.h>
#include <dns.h>
#include <dns_util.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static unsigned char packet[1024];
static int size;

static void add(const void *p, int n)
{
    memcpy(packet + size, p, (size_t)n);
    size += n;
}
static void byte(int v) { packet[size++] = (unsigned char)v; }
static void word(int v) { byte(v >> 8), byte(v); }
static void name(const char *s)
{
    while (*s) {
        const char *dot = strchr(s, '.');
        int n = dot ? (int)(dot - s) : (int)strlen(s);
        byte(n);
        add(s, n);
        s += n + (dot != 0);
    }
    byte(0);
}
static void text(const char *s) { byte((int)strlen(s)), add(s, (int)strlen(s)); }

static int start(int type)
{
    word(0xc00c), word(type), word(1), word(0), word(600), word(0);
    return size;
}
static void finish(int from)
{
    packet[from - 2] = (unsigned char)((size - from) >> 8);
    packet[from - 1] = (unsigned char)(size - from);
}

static void show(const dns_resource_record_t *r)
{
    printf("  %s type %d class %d ttl %u ", r->name, r->dnstype, r->dnsclass, r->ttl);
    char v6[64];
    switch (r->dnstype) {
    case 1: printf("%s", inet_ntoa(r->data.A->addr)); break;
    case 2: case 5: case 12: printf("%s", r->data.CNAME->name); break;
    case 6: printf("%s %s %u %u %u %u %u", r->data.SOA->mname, r->data.SOA->rname, r->data.SOA->serial, r->data.SOA->refresh, r->data.SOA->retry, r->data.SOA->expire, r->data.SOA->minimum); break;
    case 13: printf("%s %s", r->data.HINFO->cpu, r->data.HINFO->os); break;
    case 15: printf("%d %s", r->data.MX->preference, r->data.MX->name); break;
    case 16:
        for (unsigned k = 0; k < r->data.TXT->string_count; ++k) printf("[%s]", r->data.TXT->strings[k]);
        break;
    case 11: printf("%s %d %u", inet_ntoa(r->data.WKS->addr), r->data.WKS->protocol, r->data.WKS->maplength); break;
    case 17: printf("%s %s", r->data.RP->mailbox, r->data.RP->txtdname); break;
    case 20: printf("%s %s", r->data.ISDN->isdn_address, r->data.ISDN->subaddress); break;
    case 18: printf("%u %s", r->data.AFSDB->subtype, r->data.AFSDB->hostname); break;
    case 28: printf("%s", inet_ntop(AF_INET6, &r->data.AAAA->addr, v6, sizeof(v6))); break;
    case 29: printf("%d %d %d %d %u %u %u", r->data.LOC->version, r->data.LOC->size, r->data.LOC->horizontal_precision, r->data.LOC->vertical_precision, r->data.LOC->latitude, r->data.LOC->longitude, r->data.LOC->altitude); break;
    case 33: printf("%d %d %d %s", r->data.SRV->priority, r->data.SRV->weight, r->data.SRV->port, r->data.SRV->target); break;
    default:
        printf("raw %d", r->data.DNSNULL ? r->data.DNSNULL->length : -1);
        for (int k = 0; r->data.DNSNULL && k < r->data.DNSNULL->length; ++k) printf(" %02x", (unsigned char)r->data.DNSNULL->data[k]);
    }
    printf("\n");
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    word(0x2345), word(0x8580), word(1), word(15), word(1), word(0);
    name("www.example.com"), word(1), word(1);
    int question = size, at, first;
    first = size;
    at = start(1), byte(192), byte(0), byte(2), byte(7), finish(at);
    int first_end = size;
    at = start(5), name("web.example.com"), finish(at);
    at = start(6), name("ns.example.com"), name("who.example.com"), word(0), word(5), word(0), word(100), word(0), word(200), word(0), word(300), word(0), word(400), finish(at);
    at = start(13), text("box"), text("system"), finish(at);
    at = start(15), word(10), name("mail.example.com"), finish(at);
    at = start(16), text("first text"), text("second"), text(""), finish(at);
    at = start(11), byte(10), byte(0), byte(0), byte(1), byte(6), byte(0x80), byte(1), finish(at);
    at = start(17), name("me.example.com"), name("txt.example.com"), finish(at);
    at = start(28), word(0x2001), word(0xdb8), word(0), word(0), word(0), word(0), word(0), word(9), finish(at);
    at = start(29), byte(0), byte(0x12), byte(0x16), byte(0x13), word(0x8000), word(100), word(0x7fff), word(200), word(0x98), word(300), finish(at);
    at = start(33), word(1), word(2), word(8080), name("srv.example.com"), finish(at);
    at = start(12), name("ptr.example.com"), finish(at);
    at = start(20), text("150862028003217"), text("004"), finish(at);
    at = start(99), add("odd data", 8), finish(at);
    at = start(10), add("null", 4), finish(at);
    at = start(2), name("ns.example.com"), finish(at);

    printf("packet of %d\n", size);
    dns_reply_t *r = dns_parse_packet((char *)packet, (uint32_t)size);
    printf("parsed %d header %d question %d answer %d authority %d additional %d\n", r != 0, r && r->header, r && r->question, r && r->answer, r && r->authority, r && r->additional);
    printf("status %d server %d id %x flags %x counts %d %d %d %d\n", (int)r->status, r->server != 0, r->header->xid, r->header->flags, r->header->qdcount, r->header->ancount, r->header->nscount, r->header->arcount);
    printf("question %s %d %d\n", r->question[0]->name, r->question[0]->dnstype, r->question[0]->dnsclass);
    for (int k = 0; k < r->header->ancount; ++k) show(r->answer[k]);
    show(r->authority[0]);
    printf("additional %d\n", r->additional != 0);
    r->answer[6]->data.WKS->maplength = 0;
    dns_print_reply(r, stdout, 0xffff);
    dns_print_reply(r, stdout, DNS_PRINT_QUESTION | DNS_PRINT_XID);
    dns_print_question(r->question[0], stdout);
    dns_print_resource_record(r->answer[4], stdout);
    dns_free_reply(r);

    dns_question_t *q = dns_parse_question((char *)packet + 12, (uint32_t)(question - 12));
    printf("one question %d", q != 0);
    if (q) printf(" %s %d %d", q->name, q->dnstype, q->dnsclass), dns_free_question(q);
    printf("\n");
    unsigned char single[64];
    int n = size;
    size = 0;
    memmove(single, packet + first, (size_t)(first_end - first));
    unsigned char whole[64];
    memcpy(whole, "\4host\7example\0", 14);
    memcpy(whole + 14, single + 2, (size_t)(first_end - first - 2));
    dns_resource_record_t *rr = dns_parse_resource_record((char *)whole, (uint32_t)(14 + first_end - first - 2));
    printf("one record %d\n", rr != 0);
    if (rr) show(rr), dns_free_resource_record(rr);
    r = dns_parse_packet((char *)packet, 6);
    printf("short %d\n", r != 0);
    r = dns_parse_packet((char *)packet, (uint32_t)(n - 40));
    printf("cut %d\n", r != 0);

    printf("classes %s %s %s", dns_class_string(1), dns_class_string(255), dns_class_string(4321));
    uint16_t number = 0;
    int32_t result = dns_class_number("IN", &number);
    printf(" %d %d", (int)result, number);
    result = dns_class_number("chaos", &number);
    printf(" %d %d", (int)result, number);
    result = dns_class_number("nothing", &number);
    printf(" %d\n", (int)result);
    printf("types %s %s %s", dns_type_string(1), dns_type_string(28), dns_type_string(4321));
    result = dns_type_number("mx", &number);
    printf(" %d %d", (int)result, number);
    result = dns_type_number("SRV", &number);
    printf(" %d %d", (int)result, number);
    result = dns_type_number("nothing", &number);
    printf(" %d\n", (int)result);

    dns_handle_t d = dns_open(0);
    printf("open %d buffer %u", d != 0, dns_get_buffer_size(d));
    dns_set_buffer_size(d, 4000);
    printf(" %u", dns_get_buffer_size(d));
    dns_set_buffer_size(d, 10);
    printf(" %u", dns_get_buffer_size(d));
    dns_set_buffer_size(d, 100000);
    printf(" %u\n", dns_get_buffer_size(d));
    dns_set_debug(d, 0);
    dns_free(d);
    d = dns_open("no.such.client.example");
    printf("other client %d\n", d != 0);
    if (d) dns_free(d);
    return 0;
}
