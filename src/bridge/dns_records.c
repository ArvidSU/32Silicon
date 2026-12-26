#include "bridge.h"
#include "handles.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <dns.h>
#include <dns_util.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

FILE *bridge_host_file(uint32_t guest);
int s32_network_disabled(void);
uint32_t s32_static_string(const char *text);

/* a record's fields: 1, 2, 4 and 6 (an IPv6 address) are values, s a text, M a bit map after its length, T a list
   of texts after its count, R bytes after their length */

static const char *shape_of(unsigned type)
{
    switch (type) {
    case 1: return "4";
    case 2: case 3: case 4: case 5: case 7: case 8: case 9: case 12: case 19: return "s";
    case 6: return "ss44444";
    case 11: return "41M";
    case 13: case 14: case 17: case 20: return "ss";
    case 15: case 21: return "2s";
    case 16: return "T";
    case 18: return "4s";
    case 28: return "6";
    case 29: return "1111444";
    case 33: return "222s";
    default: return "R";
    }
}

enum { ROOM = 64 };

struct place {
    uint32_t guest;
    char *host;
    size_t g, h;
};

static void align(struct place *p, size_t guest, size_t host)
{
    p->g = (p->g + guest - 1) & ~(guest - 1);
    p->h = (p->h + host - 1) & ~(host - 1);
}

static uint32_t text_out(const char *text) { return text ? gstrdup(text) : 0; }

static uint32_t fields_out(const char *shape, const void *host)
{
    if (!host) return 0;
    struct place p = {gcalloc(1, ROOM), (char *)host, 0, 0};
    for (; *shape; ++shape) {
        size_t size = 0;
        uint32_t length = 0;
        const char *data;
        switch (*shape) {
        case '1': case '2': case '4': size = (size_t)(*shape - '0'); break;
        case '6': size = 16; break;
        case 'M': case 'T':
            align(&p, 4, 4);
            memcpy(&length, p.host + p.h, 4);
            gw32(p.guest + (uint32_t)p.g, length);
            p.g += 4, p.h += 4;
            break;
        case 'R': {
            uint16_t bytes;
            memcpy(&bytes, p.host + p.h, 2);
            gw16(p.guest + (uint32_t)p.g, length = bytes);
            p.g += 2, p.h += 2;
            break;
        }
        }
        if (size) {
            align(&p, size > 4 ? 4 : size, size > 4 ? 4 : size);
            memcpy(g2h(p.guest + (uint32_t)p.g), p.host + p.h, size);
            p.g += size, p.h += size;
            continue;
        }
        align(&p, 4, 8);
        memcpy(&data, p.host + p.h, sizeof(data));
        uint32_t copy = 0;
        if (*shape == 's') copy = text_out(data);
        else if (*shape == 'T') {
            copy = gcalloc(length + 1, 4);
            for (uint32_t k = 0; k < length; ++k) gw32(copy + 4 * k, text_out(((char *const *)data)[k]));
        } else if (data) copy = gmemdup(data, *shape == 'M' ? (length + 7) / 8 : length);
        gw32(p.guest + (uint32_t)p.g, copy);
        p.g += 4, p.h += 8;
    }
    return p.guest;
}

/* in: the texts stay in guest memory, only the structures around them are new */
static void *fields_in(const char *shape, uint32_t guest)
{
    if (!guest) return NULL;
    struct place p = {guest, calloc(1, ROOM), 0, 0};
    for (; *shape; ++shape) {
        size_t size = 0;
        uint32_t length = 0;
        switch (*shape) {
        case '1': case '2': case '4': size = (size_t)(*shape - '0'); break;
        case '6': size = 16; break;
        case 'M': case 'T':
            align(&p, 4, 4);
            length = gr32(guest + (uint32_t)p.g);
            memcpy(p.host + p.h, &length, 4);
            p.g += 4, p.h += 4;
            break;
        case 'R':
            memcpy(p.host + p.h, g2h(guest + (uint32_t)p.g), 2);
            p.g += 2, p.h += 2;
            break;
        }
        if (size) {
            align(&p, size > 4 ? 4 : size, size > 4 ? 4 : size);
            memcpy(p.host + p.h, g2h(guest + (uint32_t)p.g), size);
            p.g += size, p.h += size;
            continue;
        }
        align(&p, 4, 8);
        void *data = gp(gr32(guest + (uint32_t)p.g));
        if (*shape == 'T') {
            char **texts = calloc(length + 1, sizeof(char *));
            for (uint32_t k = 0; k < length; ++k) texts[k] = gp(gr32(gr32(guest + (uint32_t)p.g) + 4 * k));
            data = texts;
        }
        memcpy(p.host + p.h, &data, sizeof(data));
        p.g += 4, p.h += 8;
    }
    return p.host;
}

static void fields_free(const char *shape, uint32_t guest)
{
    if (!guest) return;
    struct place p = {guest, NULL, 0, 0};
    for (; *shape; ++shape) {
        size_t size = *shape == '6' ? 16 : *shape >= '1' && *shape <= '4' ? (size_t)(*shape - '0') : 0;
        uint32_t length = 0;
        if (size) {
            align(&p, size > 4 ? 4 : size, 1);
            p.g += size;
            continue;
        }
        if (*shape == 'M' || *shape == 'T') {
            align(&p, 4, 1);
            length = gr32(guest + (uint32_t)p.g);
            p.g += 4;
        }
        if (*shape == 'R') p.g += 2;
        align(&p, 4, 1);
        uint32_t data = gr32(guest + (uint32_t)p.g);
        for (uint32_t k = 0; *shape == 'T' && data && k < length; ++k) gfree(gr32(data + 4 * k));
        if (data) gfree(data);
        p.g += 4;
    }
    gfree(guest);
}

/* questions: name 0, dnstype 4, dnsclass 6; records: name 0, dnstype 4, dnsclass 6, ttl 8, data 12 */

static uint32_t question_out(const dns_question_t *q)
{
    if (!q) return 0;
    uint32_t g = gcalloc(1, 8);
    gw32(g, text_out(q->name));
    gw16(g + 4, q->dnstype);
    gw16(g + 6, q->dnsclass);
    return g;
}

static void question_free(uint32_t g)
{
    if (!g) return;
    if (gr32(g)) gfree(gr32(g));
    gfree(g);
}

static dns_question_t question_in(uint32_t g) { return (dns_question_t){gp(gr32(g)), gr16(g + 4), gr16(g + 6)}; }

static uint32_t record_out(const dns_resource_record_t *r)
{
    if (!r) return 0;
    uint32_t g = gcalloc(1, 16);
    gw32(g, text_out(r->name));
    gw16(g + 4, r->dnstype);
    gw16(g + 6, r->dnsclass);
    gw32(g + 8, r->ttl);
    gw32(g + 12, fields_out(shape_of(r->dnstype), r->data.A));
    return g;
}

static void record_free(uint32_t g)
{
    if (!g) return;
    fields_free(shape_of(gr16(g + 4)), gr32(g + 12));
    question_free(g);
}

static dns_resource_record_t record_in(uint32_t g)
{
    dns_resource_record_t r = {gp(gr32(g)), gr16(g + 4), gr16(g + 6), gr32(g + 8), {fields_in(shape_of(gr16(g + 4)), gr32(g + 12))}};
    return r;
}

static void record_done(dns_resource_record_t *r)
{
    if (r->dnstype == 16 && r->data.TXT) free(r->data.TXT->strings);
    free(r->data.A);
}

/* replies: status 0, server 4, header 8, question 12, answer 16, authority 20, additional 24 */

static uint32_t records_out(dns_resource_record_t *const *records, unsigned count)
{
    if (!records) return 0;
    uint32_t list = gcalloc(count + 1, 4);
    for (uint32_t k = 0; k < count; ++k) gw32(list + 4 * k, record_out(records[k]));
    return list;
}

static uint32_t reply_out(dns_reply_t *r)
{
    if (!r) return 0;
    uint32_t g = gcalloc(1, 28);
    gw32(g, r->status);
    if (r->server) gw32(g + 4, gmemdup(r->server, r->server->sa_len));
    if (r->header) {
        gw32(g + 8, gmemdup(r->header, sizeof(*r->header)));
        if (r->question) {
            uint32_t list = gcalloc(r->header->qdcount + 1u, 4);
            for (uint32_t k = 0; k < r->header->qdcount; ++k) gw32(list + 4 * k, question_out(r->question[k]));
            gw32(g + 12, list);
        }
        gw32(g + 16, records_out(r->answer, r->header->ancount));
        gw32(g + 20, records_out(r->authority, r->header->nscount));
        gw32(g + 24, records_out(r->additional, r->header->arcount));
    }
    dns_free_reply(r);
    return g;
}

BRIDGE(b_dns_free_reply)
{
    uint32_t g = A(c, 0), header = g ? gr32(g + 8) : 0;
    if (!g) return;
    for (uint32_t part = 0; header && part < 4; ++part) {
        uint32_t list = gr32(g + 12 + 4 * part);
        for (uint32_t k = 0; list && k < gr16(header + 4 + 2 * part); ++k) (part ? record_free : question_free)(gr32(list + 4 * k));
        if (list) gfree(list);
    }
    if (header) gfree(header);
    if (gr32(g + 4)) gfree(gr32(g + 4));
    gfree(g);
}

BRIDGE(b_dns_print_reply)
{
    uint32_t g = A(c, 0);
    if (!g) {
        dns_print_reply(NULL, bridge_host_file(A(c, 1)), (uint16_t)A(c, 2));
        return;
    }
    dns_reply_t r = {.status = gr32(g), .server = gp(gr32(g + 4)), .header = gp(gr32(g + 8))};
    unsigned counts[4] = {0}, all = 0;
    for (int k = 0; r.header && k < 4; ++k) all += counts[k] = (&r.header->qdcount)[k];
    dns_question_t *questions = calloc(counts[0] + 1, sizeof(*questions));
    dns_resource_record_t *records = calloc(all + 1, sizeof(*records)), *next = records;
    void **lists[4];
    for (uint32_t part = 0; part < 4; ++part) {
        uint32_t list = gr32(g + 12 + 4 * part);
        lists[part] = calloc(counts[part] + 1, sizeof(void *));
        for (uint32_t k = 0; list && k < counts[part]; ++k) {
            uint32_t item = gr32(list + 4 * k);
            if (!part) questions[k] = question_in(item), lists[part][k] = &questions[k];
            else *next = record_in(item), lists[part][k] = next++;
        }
    }
    r.question = (dns_question_t **)lists[0];
    r.answer = (dns_resource_record_t **)lists[1];
    r.authority = (dns_resource_record_t **)lists[2];
    r.additional = (dns_resource_record_t **)lists[3];
    dns_print_reply(&r, bridge_host_file(A(c, 1)), (uint16_t)A(c, 2));
    while (next-- > records) record_done(next);
    for (int k = 0; k < 4; ++k) free(lists[k]);
    free(records);
    free(questions);
}

BRIDGE(b_dns_print_question) { dns_question_t q = question_in(A(c, 0)); dns_print_question(&q, bridge_host_file(A(c, 1))); }
BRIDGE(b_dns_print_resource_record)
{
    dns_resource_record_t r = record_in(A(c, 0));
    dns_print_resource_record(&r, bridge_host_file(A(c, 1)));
    record_done(&r);
}

BRIDGE(b_dns_parse_packet) { R32(c, reply_out(dns_parse_packet(AP(c, 0), A(c, 1)))); }
BRIDGE(b_dns_parse_question)
{
    dns_question_t *q = dns_parse_question(AP(c, 0), A(c, 1));
    R32(c, question_out(q));
    if (q) dns_free_question(q);
}
BRIDGE(b_dns_parse_resource_record)
{
    dns_resource_record_t *r = dns_parse_resource_record(AP(c, 0), A(c, 1));
    R32(c, record_out(r));
    if (r) dns_free_resource_record(r);
}
BRIDGE(b_dns_free_question) { question_free(A(c, 0)); }
BRIDGE(b_dns_free_resource_record) { record_free(A(c, 0)); }

BRIDGE(b_dns_class_string) { R32(c, s32_static_string(dns_class_string((uint16_t)A(c, 0)))); }
BRIDGE(b_dns_type_string) { R32(c, s32_static_string(dns_type_string((uint16_t)A(c, 0)))); }
BRIDGE(b_dns_class_number) { R32(c, (uint32_t)dns_class_number(AS(c, 0), AP(c, 1))); }
BRIDGE(b_dns_type_number) { R32(c, (uint32_t)dns_type_number(AS(c, 0), AP(c, 1))); }

/* clients */

static dns_handle_t client(uint32_t handle) { return handle_host(handle); }

BRIDGE(b_dns_open)
{
    dns_handle_t d = dns_open(AP(c, 0));
    R32(c, d ? handle_for_opaque(d) : 0);
}
BRIDGE(b_dns_free)
{
    dns_handle_t d = client(A(c, 0));
    if (!d) return;
    handle_drop(A(c, 0));
    dns_free(d);
}
BRIDGE(b_dns_set_debug) { dns_set_debug(client(A(c, 0)), A(c, 1)); }
BRIDGE(b_dns_get_buffer_size) { R32(c, dns_get_buffer_size(client(A(c, 0)))); }
BRIDGE(b_dns_set_buffer_size) { dns_set_buffer_size(client(A(c, 0)), A(c, 1)); }
BRIDGE(b_dns_print_handle) { dns_print_handle(client(A(c, 0)), bridge_host_file(A(c, 1))); }
BRIDGE(b_dns_search_list_domain_count)
{
    dns_handle_t d = client(A(c, 0));
    uint32_t count = 0;
    for (char *name; d && (name = dns_search_list_domain(d, count)); free(name)) ++count;
    R32(c, count);
}
BRIDGE(b_dns_search_list_domain)
{
    char *name = dns_search_list_domain(client(A(c, 0)), A(c, 1));
    R32(c, text_out(name));
    free(name);
}

static void ask(struct gcall *c, int32_t (*question)(dns_handle_t, const char *, uint32_t, uint32_t, char *, uint32_t, struct sockaddr *, uint32_t *))
{
    if (s32_network_disabled()) {
        guest_set_errno(ENETDOWN);
        R32(c, (uint32_t)-1);
        return;
    }
    int32_t r = question(client(A(c, 0)), AS(c, 1), A(c, 2), A(c, 3), AP(c, 4), A(c, 5), AP(c, 6), AP(c, 7));
    if (r < 0) guest_set_errno(errno);
    R32(c, (uint32_t)r);
}
BRIDGE(b_dns_query) { ask(c, dns_query); }
BRIDGE(b_dns_search) { ask(c, dns_search); }
BRIDGE(b_dns_lookup) { R32(c, s32_network_disabled() ? 0 : reply_out(dns_lookup(client(A(c, 0)), AS(c, 1), A(c, 2), A(c, 3)))); }

static const struct bridge_def defs[] = {
#define D(name) BFN("_dns_" #name, b_dns_##name)
    D(open), D(free), D(set_debug), D(get_buffer_size), D(set_buffer_size), D(print_handle), D(search_list_domain_count), D(search_list_domain),
    D(query), D(search), D(lookup), D(parse_packet), D(parse_question), D(parse_resource_record), D(free_reply), D(free_question),
    D(free_resource_record), D(print_reply), D(print_question), D(print_resource_record), D(class_string), D(type_string), D(class_number),
    D(type_number),
};

void bridge_dns_records_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
