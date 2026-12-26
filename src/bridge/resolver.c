#include "bridge.h"
#include "handles.h"

#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <stdio.h>
#include <resolv.h>
#include <stdlib.h>
#include <string.h>

FILE *bridge_host_file(uint32_t guest);
int s32_network_disabled(void);
uint32_t s32_static_string(const char *text);

/* results the library keeps in its own buffers go through a few turns of guest memory */
static uint32_t passing_text(const char *text)
{
    enum { TURNS = 8, SIZE = 1100 };
    static uint32_t cells;
    static unsigned turn;
    if (!text) return 0;
    if (h_in_guest(text)) return h2g(text);
    if (!cells) cells = gcalloc(TURNS, SIZE);
    uint32_t cell = cells + SIZE * (__atomic_fetch_add(&turn, 1, __ATOMIC_RELAXED) % TURNS);
    strlcpy(g2h(cell), text, SIZE);
    return cell;
}

static uint32_t inside(const void *p) { return p && h_in_guest(p) ? h2g(p) : 0; }

static void number(struct gcall *c, int result)
{
    if (result < 0) guest_set_errno(errno);
    R32(c, (uint32_t)result);
}

/* struct __res_state */

enum {
    G_RETRANS = 0, G_RETRY = 4, G_OPTIONS = 8, G_NSCOUNT = 12, G_NSADDR = 16, G_ID = 64, G_SEARCH = 68, G_DOMAIN = 96, G_PFCODE = 352,
    G_DOTS = 356, G_SORT = 360, G_QHOOK = 440, G_RHOOK = 444, G_H_ERRNO = 448, G_STATE_SIZE = 512,
};

struct state {
    uint32_t guest;
    struct __res_state host;
    struct state *next;
};

static struct state *states;
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local struct state *sending;

static struct state *state_find(uint32_t guest)
{
    pthread_mutex_lock(&state_lock);
    struct state *s = states;
    while (s && s->guest != guest) s = s->next;
    pthread_mutex_unlock(&state_lock);
    return s;
}

static res_sendhookact ask_query_hook(struct sockaddr *const *server, const u_char **query, int *length, u_char *answer, int room, int *replied)
{
    uint32_t hook = gr32(sending->guest + G_QHOOK), size = *server ? (*server)->sa_len : 0;
    uint32_t cells = gcalloc(1, 16 + 128 + (uint32_t)room), address = cells + 16, reply = address + 128;
    uint32_t question = inside(*query), copied = question ? 0 : gmemdup(*query, (uint32_t)*length);
    if (size) memcpy(g2h(address), *server, size);
    gw32(cells, size ? address : 0);
    gw32(cells + 4, question ? question : copied);
    gw32(cells + 8, (uint32_t)*length);
    const uint32_t args[] = {cells, cells + 4, cells + 8, reply, (uint32_t)room, cells + 12};
    res_sendhookact act = (res_sendhookact)(uint32_t)cpu_call(hook, args, 6);
    *query = gp(gr32(cells + 4));
    *length = (int)gr32(cells + 8);
    int got = (int)gr32(cells + 12);
    if (act == res_done) {
        *replied = got;
        if (got > 0) memcpy(answer, g2h(reply), (size_t)(got < room ? got : room));
    }
    gfree(cells);
    return act;
}

static res_sendhookact ask_response_hook(const struct sockaddr *server, const u_char *query, int length, u_char *answer, int room, int *replied)
{
    uint32_t cells = gcalloc(1, 16 + 128 + (uint32_t)room), address = cells + 16, reply = address + 128, size = server ? server->sa_len : 0;
    uint32_t question = gmemdup(query, (uint32_t)length);
    if (size) memcpy(g2h(address), server, size);
    if (*replied > 0) memcpy(g2h(reply), answer, (size_t)(*replied < room ? *replied : room));
    gw32(cells, (uint32_t)*replied);
    const uint32_t args[] = {size ? address : 0, question, (uint32_t)length, reply, (uint32_t)room, cells};
    res_sendhookact act = (res_sendhookact)(uint32_t)cpu_call(gr32(sending->guest + G_RHOOK), args, 6);
    *replied = (int)gr32(cells);
    if (*replied > 0) memcpy(answer, g2h(reply), (size_t)(*replied < room ? *replied : room));
    gfree(question);
    gfree(cells);
    return act;
}

static void state_out(struct state *s)
{
    const struct __res_state *h = &s->host;
    uint32_t g = s->guest;
    gw32(g + G_RETRANS, (uint32_t)h->retrans);
    gw32(g + G_RETRY, (uint32_t)h->retry);
    gw32(g + G_OPTIONS, (uint32_t)h->options);
    gw32(g + G_NSCOUNT, (uint32_t)h->nscount);
    memcpy(g2h(g + G_NSADDR), h->nsaddr_list, sizeof(h->nsaddr_list));
    gw16(g + G_ID, h->id);
    memcpy(g2h(g + G_DOMAIN), h->defdname, sizeof(h->defdname));
    for (uint32_t k = 0; k <= MAXDNSRCH; ++k) {
        const char *at = h->dnsrch[k];
        int own = at >= h->defdname && at < h->defdname + sizeof(h->defdname);
        gw32(g + G_SEARCH + 4 * k, own ? g + G_DOMAIN + (uint32_t)(at - h->defdname) : inside(at));
    }
    gw32(g + G_PFCODE, (uint32_t)h->pfcode);
    gw8(g + G_DOTS, (uint8_t)(h->ndots | h->nsort << 4));
    memcpy(g2h(g + G_SORT), h->sort_list, sizeof(h->sort_list));
    gw32(g + G_H_ERRNO, (uint32_t)h->res_h_errno);
}

static void state_in(struct state *s)
{
    struct __res_state *h = &s->host;
    uint32_t g = s->guest;
    h->retrans = (int)gr32(g + G_RETRANS);
    h->retry = (int)gr32(g + G_RETRY);
    h->options = gr32(g + G_OPTIONS);
    if (memcmp(h->nsaddr_list, g2h(g + G_NSADDR), sizeof(h->nsaddr_list)) || h->nscount != (int)gr32(g + G_NSCOUNT)) {
        union res_sockaddr_union servers[MAXNS];
        int count = (int)gr32(g + G_NSCOUNT);
        if (count > MAXNS) count = MAXNS;
        memset(servers, 0, sizeof(servers));
        for (int k = 0; k < count; ++k) memcpy(&servers[k].sin, g2h(g + G_NSADDR + 16 * (uint32_t)k), sizeof(servers[k].sin));
        res_setservers(h, servers, count);
    }
    h->id = gr16(g + G_ID);
    memcpy(h->defdname, g2h(g + G_DOMAIN), sizeof(h->defdname));
    for (uint32_t k = 0; k <= MAXDNSRCH; ++k) {
        uint32_t at = gr32(g + G_SEARCH + 4 * k);
        h->dnsrch[k] = at >= g + G_DOMAIN && at < g + G_PFCODE ? h->defdname + (at - g - G_DOMAIN) : gp(at);
    }
    h->pfcode = gr32(g + G_PFCODE);
    h->ndots = gr8(g + G_DOTS) & 15;
    h->nsort = gr8(g + G_DOTS) >> 4;
    memcpy(h->sort_list, g2h(g + G_SORT), sizeof(h->sort_list));
    h->qhook = gr32(g + G_QHOOK) ? ask_query_hook : NULL;
    h->rhook = gr32(g + G_RHOOK) ? ask_response_hook : NULL;
}

static struct state *state_make(uint32_t guest, int preset, int *result)
{
    struct state *s = state_find(guest);
    int fresh = !s;
    if (fresh) {
        s = calloc(1, sizeof(*s));
        s->guest = guest;
    } else {
        res_nclose(&s->host);
    }
    if (preset) state_in(s);
    int r = preset ? __res_vinit(&s->host, preset) : res_ninit(&s->host);
    if (result) *result = r;
    state_out(s);
    if (!fresh) return s;
    pthread_mutex_lock(&state_lock);
    s->next = states;
    states = s;
    pthread_mutex_unlock(&state_lock);
    return s;
}

static struct state *state_for(uint32_t guest)
{
    struct state *s = state_find(guest);
    if (!s) return state_make(guest, 0, NULL);
    state_in(s);
    return s;
}

static uint32_t shared_state(void) { return bridge_lookup("__res"); }
static struct state *own_state(void) { return state_for(shared_state()); }

static void state_drop(uint32_t guest, int destroy)
{
    pthread_mutex_lock(&state_lock);
    struct state **link = &states;
    while (*link && (*link)->guest != guest) link = &(*link)->next;
    struct state *s = *link;
    if (s) *link = s->next;
    pthread_mutex_unlock(&state_lock);
    if (!s) return;
    if (destroy) res_ndestroy(&s->host);
    else res_nclose(&s->host);
    free(s);
}

/* a call that may ask a server; without the network only a program's own hook can answer it */
static int may_ask(struct gcall *c, struct state *s)
{
    if (!s32_network_disabled() || s->host.qhook) {
        sending = s;
        return 1;
    }
    guest_set_errno(ENETDOWN);
    gw32(s->guest + G_H_ERRNO, TRY_AGAIN);
    gw32(bridge_lookup("_h_errno"), TRY_AGAIN);
    R32(c, (uint32_t)-1);
    return 0;
}

static void asked(struct gcall *c, struct state *s, int result)
{
    int error = errno;
    state_out(s);
    gw32(bridge_lookup("_h_errno"), (uint32_t)s->host.res_h_errno);
    if (result < 0) guest_set_errno(error);
    R32(c, (uint32_t)result);
}

#define ASK(whose, call)                     \
    do {                                     \
        struct state *s = whose;             \
        if (may_ask(c, s)) asked(c, s, call); \
    } while (0)

BRIDGE(b_res_ninit) { int r; state_make(A(c, 0), 0, &r); R32(c, (uint32_t)r); }
BRIDGE(b_res_vinit) { int r; state_make(A(c, 0), (int)A(c, 1), &r); R32(c, (uint32_t)r); }
BRIDGE(b_res_init) { int r; state_make(shared_state(), 0, &r); R32(c, (uint32_t)r); }
BRIDGE(b_res_nclose) { state_drop(A(c, 0), 0); }
BRIDGE(b_res_ndestroy) { state_drop(A(c, 0), 1); }
BRIDGE(b_res_close) { (void)c; state_drop(shared_state(), 0); }

BRIDGE(b_res_nquery) { ASK(state_for(A(c, 0)), res_nquery(&s->host, AS(c, 1), (int)A(c, 2), (int)A(c, 3), AP(c, 4), (int)A(c, 5))); }
BRIDGE(b_res_query) { ASK(own_state(), res_nquery(&s->host, AS(c, 0), (int)A(c, 1), (int)A(c, 2), AP(c, 3), (int)A(c, 4))); }
BRIDGE(b_res_nsearch) { ASK(state_for(A(c, 0)), res_nsearch(&s->host, AS(c, 1), (int)A(c, 2), (int)A(c, 3), AP(c, 4), (int)A(c, 5))); }
BRIDGE(b_res_search) { ASK(own_state(), res_nsearch(&s->host, AS(c, 0), (int)A(c, 1), (int)A(c, 2), AP(c, 3), (int)A(c, 4))); }
BRIDGE(b_res_nquerydomain)
{
    ASK(state_for(A(c, 0)), res_nquerydomain(&s->host, AS(c, 1), AP(c, 2), (int)A(c, 3), (int)A(c, 4), AP(c, 5), (int)A(c, 6)));
}
BRIDGE(b_res_querydomain)
{
    ASK(own_state(), res_nquerydomain(&s->host, AS(c, 0), AP(c, 1), (int)A(c, 2), (int)A(c, 3), AP(c, 4), (int)A(c, 5)));
}
BRIDGE(b_res_nsend) { ASK(state_for(A(c, 0)), res_nsend(&s->host, AP(c, 1), (int)A(c, 2), AP(c, 3), (int)A(c, 4))); }
BRIDGE(b_res_send) { ASK(own_state(), res_nsend(&s->host, AP(c, 0), (int)A(c, 1), AP(c, 2), (int)A(c, 3))); }

static ns_tsig_key *signing_key(uint32_t guest, ns_tsig_key *key)
{
    if (!guest) return NULL;
    memcpy(key->name, g2h(guest), 2 * NS_MAXDNAME);
    key->data = gp(gr32(guest + 2052));
    key->len = (int)gr32(guest + 2056);
    return key;
}
BRIDGE(b_res_nsendsigned)
{
    ns_tsig_key key;
    ASK(state_for(A(c, 0)), res_nsendsigned(&s->host, AP(c, 1), (int)A(c, 2), signing_key(A(c, 3), &key), AP(c, 4), (int)A(c, 5)));
}
BRIDGE(b_res_sendsigned)
{
    ns_tsig_key key;
    ASK(own_state(), res_nsendsigned(&s->host, AP(c, 0), (int)A(c, 1), signing_key(A(c, 2), &key), AP(c, 3), (int)A(c, 4)));
}
BRIDGE(b_res_findzonecut)
{
    ASK(state_for(A(c, 0)), res_findzonecut(&s->host, AS(c, 1), (ns_class)A(c, 2), (int)A(c, 3), AP(c, 4), A(c, 5), AP(c, 6), (int)A(c, 7)));
}
BRIDGE(b_res_findzonecut2)
{
    ASK(state_for(A(c, 0)), res_findzonecut2(&s->host, AS(c, 1), (ns_class)A(c, 2), (int)A(c, 3), AP(c, 4), A(c, 5), AP(c, 6), (int)A(c, 7)));
}

BRIDGE(b_res_nmkquery)
{
    struct state *s = state_for(A(c, 0));
    asked(c, s, res_nmkquery(&s->host, (int)A(c, 1), AS(c, 2), (int)A(c, 3), (int)A(c, 4), AP(c, 5), (int)A(c, 6), AP(c, 7), AP(c, 8), (int)A(c, 9)));
}
BRIDGE(b_res_mkquery)
{
    struct state *s = own_state();
    asked(c, s, res_nmkquery(&s->host, (int)A(c, 0), AS(c, 1), (int)A(c, 2), (int)A(c, 3), AP(c, 4), (int)A(c, 5), AP(c, 6), AP(c, 7), (int)A(c, 8)));
}
BRIDGE(b_res_nopt)
{
    struct state *s = state_for(A(c, 0));
    asked(c, s, res_nopt(&s->host, (int)A(c, 1), AP(c, 2), (int)A(c, 3), (int)A(c, 4)));
}
BRIDGE(b_res_setservers)
{
    struct state *s = state_for(A(c, 0));
    res_setservers(&s->host, AP(c, 1), (int)A(c, 2));
    state_out(s);
}
BRIDGE(b_res_getservers) { R32(c, (uint32_t)res_getservers(&state_for(A(c, 0))->host, AP(c, 1), (int)A(c, 2))); }
BRIDGE(b_res_nisourserver) { R32(c, (uint32_t)res_nisourserver(&state_for(A(c, 0))->host, AP(c, 1))); }
BRIDGE(b_res_isourserver) { R32(c, (uint32_t)res_nisourserver(&own_state()->host, AP(c, 0))); }
BRIDGE(b_res_send_setqhook) { own_state(); gw32(shared_state() + G_QHOOK, A(c, 0)); }
BRIDGE(b_res_send_setrhook) { own_state(); gw32(shared_state() + G_RHOOK, A(c, 0)); }
BRIDGE(b_res_hostalias) { R32(c, inside(res_hostalias(&state_for(A(c, 0))->host, AS(c, 1), AP(c, 2), A(c, 3)))); }
BRIDGE(b_hostalias)
{
    char name[NS_MAXDNAME];
    R32(c, passing_text(res_hostalias(&own_state()->host, AS(c, 0), name, sizeof(name))));
}
BRIDGE(b_res_get_nibblesuffix) { R32(c, passing_text(res_get_nibblesuffix(&state_for(A(c, 0))->host))); }
BRIDGE(b_res_get_nibblesuffix2) { R32(c, passing_text(res_get_nibblesuffix2(&state_for(A(c, 0))->host))); }
BRIDGE(b_res_get_bitstringsuffix) { R32(c, passing_text("ip6.arpa")); }

/* showing packets */

BRIDGE(b_fp_resstat) { fp_resstat(A(c, 0) ? &state_for(A(c, 0))->host : NULL, bridge_host_file(A(c, 1))); }
BRIDGE(b_res_pquery) { res_pquery(&state_for(A(c, 0))->host, AP(c, 1), (int)A(c, 2), bridge_host_file(A(c, 3))); }
BRIDGE(b_fp_nquery) { res_pquery(&own_state()->host, AP(c, 0), (int)A(c, 1), bridge_host_file(A(c, 2))); }
BRIDGE(b_fp_query) { res_pquery(&own_state()->host, AP(c, 0), NS_PACKETSZ, bridge_host_file(A(c, 1))); }
BRIDGE(b_p_query) { res_pquery(&own_state()->host, AP(c, 0), NS_PACKETSZ, stdout); }
BRIDGE(b_p_cdname) { R32(c, inside(p_cdname(AP(c, 0), AP(c, 1), bridge_host_file(A(c, 2))))); }
BRIDGE(b_p_cdnname) { R32(c, inside(p_cdnname(AP(c, 0), AP(c, 1), (int)A(c, 2), bridge_host_file(A(c, 3))))); }
BRIDGE(b_p_fqname) { R32(c, inside(p_fqname(AP(c, 0), AP(c, 1), bridge_host_file(A(c, 2))))); }
BRIDGE(b_p_fqnname) { R32(c, inside(p_fqnname(AP(c, 0), AP(c, 1), (int)A(c, 2), AP(c, 3), (int)A(c, 4)))); }

/* names of things */

BRIDGE(b_p_class) { R32(c, passing_text(p_class((int)A(c, 0)))); }
BRIDGE(b_p_type) { R32(c, passing_text(p_type((int)A(c, 0)))); }
BRIDGE(b_p_rcode) { R32(c, passing_text(p_rcode((int)A(c, 0)))); }
BRIDGE(b_p_section) { R32(c, passing_text(p_section((int)A(c, 0), (int)A(c, 1)))); }
BRIDGE(b_p_option) { R32(c, passing_text(p_option(A(c, 0)))); }
BRIDGE(b_p_time)
{
    char text[40];
    R32(c, ns_format_ttl(A(c, 0), text, sizeof(text)) < 0 ? passing_text(p_time(A(c, 0))) : passing_text(text));
}
BRIDGE(b_p_secstodate) { R32(c, passing_text(p_secstodate(A(c, 0)))); }
BRIDGE(b_res_nametoclass) { R32(c, res_nametoclass(AS(c, 0), AP(c, 1))); }
BRIDGE(b_res_nametotype) { R32(c, res_nametotype(AS(c, 0), AP(c, 1))); }
BRIDGE(b_res_protocolname) { R32(c, passing_text(res_protocolname((int)A(c, 0)))); }
BRIDGE(b_res_servicename) { R32(c, passing_text(res_servicename((uint16_t)A(c, 0), AS(c, 1)))); }
BRIDGE(b_res_buildprotolist) { (void)c; res_buildprotolist(); }
BRIDGE(b_res_destroyprotolist) { (void)c; res_destroyprotolist(); }
BRIDGE(b_res_destroyservicelist) { (void)c; res_destroyservicelist(); }
BRIDGE(b_res_randomid) { R32(c, res_randomid()); }

/* struct res_sym: number, name, humanname */

static uint32_t symbol_find(uint32_t table, int wanted, uint32_t *text)
{
    for (; gr32(table + 4); table += 12)
        if ((int)gr32(table) == wanted) {
            *text = gr32(table + 4);
            return table;
        }
    return 0;
}

BRIDGE(b_sym_ston)
{
    uint32_t at = A(c, 0);
    while (gr32(at + 4) && strcasecmp(AS(c, 1), gp(gr32(at + 4)))) at += 12;
    if (A(c, 2)) gw32(A(c, 2), gr32(at + 4) != 0);
    R32(c, gr32(at));
}

static void symbol_text(struct gcall *c, uint32_t offset)
{
    uint32_t text, found = symbol_find(A(c, 0), (int)A(c, 1), &text);
    if (A(c, 2)) gw32(A(c, 2), found != 0);
    char digits[20];
    snprintf(digits, sizeof(digits), "%d", (int)A(c, 1));
    R32(c, found ? gr32(found + offset) : passing_text(digits));
}
BRIDGE(b_sym_ntos) { symbol_text(c, 4); }
BRIDGE(b_sym_ntop) { symbol_text(c, 8); }

struct named {
    int number;
    const char *name, *human;
};
enum { SYMBOLS = 128 };

static void fill_symbols(uint32_t address, const char *symbol)
{
    const struct named *from = dlsym(RTLD_DEFAULT, symbol);
    for (uint32_t k = 0; from && from[k].name && k < SYMBOLS - 1; ++k) {
        gw32(address + 12 * k, (uint32_t)from[k].number);
        gw32(address + 12 * k + 4, s32_static_string(from[k].name));
        gw32(address + 12 * k + 8, from[k].human ? s32_static_string(from[k].human) : 0);
    }
}
static void init_class_symbols(uint32_t address) { fill_symbols(address, "__res_9_p_class_syms"); }
static void init_type_symbols(uint32_t address) { fill_symbols(address, "__res_9_p_type_syms"); }
static void init_rcode_symbols(uint32_t address) { fill_symbols(address, "__res_9_p_rcode_syms"); }

static void init_flags(uint32_t address)
{
    static const uint32_t flags[16][2] = {{0x8000, 15}, {0x7800, 11}, {0x0400, 10}, {0x0200, 9}, {0x0100, 8}, {0x0080, 7}, {0x0040, 6}, {0x0020, 5}, {0x0010, 4}, {0x000f, 0}};
    memcpy(g2h(address), flags, sizeof(flags));
}
static void init_state(uint32_t address) { (void)address; }

/* checks and conversions */

/* newer libraries let an underscore into a host name */
static int plain(const char *name) { return !name || !strchr(name, '_'); }
BRIDGE(b_res_hnok) { R32(c, plain(AS(c, 0)) && res_hnok(AS(c, 0))); }
BRIDGE(b_res_ownok) { R32(c, plain(AS(c, 0)) && res_ownok(AS(c, 0))); }
BRIDGE(b_res_mailok)
{
    const char *at = AS(c, 0);
    while (*at && *at != '.') at += *at == '\\' && at[1] ? 2 : 1;
    R32(c, plain(at) && res_mailok(AS(c, 0)));
}
BRIDGE(b_res_dnok) { R32(c, (uint32_t)res_dnok(AS(c, 0))); }
BRIDGE(b_b64_ntop) { number(c, b64_ntop(AP(c, 0), A(c, 1), AP(c, 2), A(c, 3))); }
BRIDGE(b_b64_pton) { number(c, b64_pton(AS(c, 0), AP(c, 1), A(c, 2))); }
BRIDGE(b_loc_aton) { number(c, loc_aton(AS(c, 0), AP(c, 1))); }
BRIDGE(b_loc_ntoa)
{
    char text[256];
    loc_ntoa(AP(c, 0), text);
    if (A(c, 1)) strcpy(AP(c, 1), text);
    R32(c, A(c, 1) ? A(c, 1) : passing_text(text));
}
BRIDGE(b_dn_skipname) { number(c, dn_skipname(AP(c, 0), AP(c, 1))); }
BRIDGE(b_dn_expand) { number(c, dn_expand(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3), (int)A(c, 4))); }
BRIDGE(b_dn_count_labels) { R32(c, (uint32_t)dn_count_labels(AS(c, 0))); }
BRIDGE(b_res_nameinquery) { R32(c, (uint32_t)res_nameinquery(AS(c, 0), (int)A(c, 1), (int)A(c, 2), AP(c, 3), AP(c, 4))); }
BRIDGE(b_res_queriesmatch) { R32(c, (uint32_t)res_queriesmatch(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3))); }

BRIDGE(b_ns_get16) { R32(c, ns_get16(AP(c, 0))); }
BRIDGE(b_ns_get32) { R32(c, (uint32_t)ns_get32(AP(c, 0))); }
BRIDGE(b_ns_put16) { ns_put16(A(c, 0) & 0xffff, AP(c, 1)); }
BRIDGE(b_ns_put32) { ns_put32(A(c, 0), AP(c, 1)); }
BRIDGE(b_ns_format_ttl) { number(c, ns_format_ttl(A(c, 0), AP(c, 1), A(c, 2))); }
BRIDGE(b_ns_parse_ttl)
{
    u_long ttl = 0;
    int r = ns_parse_ttl(AS(c, 0), &ttl);
    if (!r) gw32(A(c, 1), (uint32_t)ttl);
    number(c, r);
}
BRIDGE(b_ns_datetosecs) { R32(c, ns_datetosecs(AS(c, 0), AP(c, 1))); }
BRIDGE(b_ns_samedomain) { R32(c, (uint32_t)ns_samedomain(AS(c, 0), AS(c, 1))); }
BRIDGE(b_ns_subdomain) { R32(c, (uint32_t)ns_subdomain(AS(c, 0), AS(c, 1))); }
BRIDGE(b_ns_samename) { R32(c, (uint32_t)ns_samename(AS(c, 0), AS(c, 1))); }
BRIDGE(b_ns_makecanon) { number(c, ns_makecanon(AS(c, 0), AP(c, 1), A(c, 2))); }

BRIDGE(b_ns_name_ntol) { number(c, ns_name_ntol(AP(c, 0), AP(c, 1), A(c, 2))); }
BRIDGE(b_ns_name_ntop) { number(c, ns_name_ntop(AP(c, 0), AP(c, 1), A(c, 2))); }
BRIDGE(b_ns_name_pton) { number(c, ns_name_pton(AS(c, 0), AP(c, 1), A(c, 2))); }
BRIDGE(b_ns_name_unpack) { number(c, ns_name_unpack(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3), A(c, 4))); }
BRIDGE(b_ns_name_uncompress) { number(c, ns_name_uncompress(AP(c, 0), AP(c, 1), AP(c, 2), AP(c, 3), A(c, 4))); }
BRIDGE(b_ns_name_skip)
{
    const u_char *at = gp(gr32(A(c, 0)));
    int r = ns_name_skip(&at, AP(c, 1));
    gw32(A(c, 0), inside(at));
    number(c, r);
}

/* the names a message already holds: a list of places ended by a null one */
struct places {
    uint32_t guest, count;
    const u_char **host;
};

static struct places places_in(uint32_t first, uint32_t last)
{
    struct places p = {first, first && last > first ? (last - first) / 4 : 0, NULL};
    if (!p.count) return p;
    p.host = calloc(p.count, sizeof(*p.host));
    for (uint32_t k = 0; k < p.count && (p.host[k] = gp(gr32(first + 4 * k))); ++k) {}
    return p;
}

static void places_out(struct places *p)
{
    for (uint32_t k = 0; k < p->count; ++k) {
        gw32(p->guest + 4 * k, inside(p->host[k]));
        if (!p->host[k]) break;
    }
    free(p->host);
}

BRIDGE(b_dn_comp)
{
    struct places p = places_in(A(c, 3), A(c, 4));
    number(c, ns_name_compress(AS(c, 0), AP(c, 1), A(c, 2), p.host, p.host ? p.host + p.count : NULL));
    places_out(&p);
}
BRIDGE(b_ns_name_pack)
{
    struct places p = places_in(A(c, 3), A(c, 4));
    number(c, ns_name_pack(AP(c, 0), AP(c, 1), (int)A(c, 2), p.host, p.host ? p.host + p.count : NULL));
    places_out(&p);
}
BRIDGE(b_ns_name_rollback)
{
    for (uint32_t at = A(c, 1); at < A(c, 2) && gr32(at); at += 4)
        if (gr32(at) >= A(c, 0)) {
            gw32(at, 0);
            break;
        }
}

/* ns_msg: _msg 0, _eom 4, _id 8, _flags 10, _counts 12, _sections 20, _sect 36, _rrnum 40, _msg_ptr 44 */

static ns_msg message_in(uint32_t g)
{
    ns_msg m;
    memset(&m, 0, sizeof(m));
    m._msg = gp(gr32(g));
    m._eom = gp(gr32(g + 4));
    m._id = gr16(g + 8);
    m._flags = gr16(g + 10);
    for (uint32_t k = 0; k < ns_s_max; ++k) {
        m._counts[k] = gr16(g + 12 + 2 * k);
        m._sections[k] = gp(gr32(g + 20 + 4 * k));
    }
    m._sect = (ns_sect)gr32(g + 36);
    m._rrnum = (int)gr32(g + 40);
    m._msg_ptr = gp(gr32(g + 44));
    return m;
}

static void message_out(uint32_t g, const ns_msg *m)
{
    gw32(g, inside(m->_msg));
    gw32(g + 4, inside(m->_eom));
    gw16(g + 8, m->_id);
    gw16(g + 10, m->_flags);
    for (uint32_t k = 0; k < ns_s_max; ++k) {
        gw16(g + 12 + 2 * k, m->_counts[k]);
        gw32(g + 20 + 4 * k, inside(m->_sections[k]));
    }
    gw32(g + 36, (uint32_t)m->_sect);
    gw32(g + 40, (uint32_t)m->_rrnum);
    gw32(g + 44, inside(m->_msg_ptr));
}

BRIDGE(b_ns_initparse)
{
    ns_msg m;
    memset(&m, 0, sizeof(m));
    int r = ns_initparse(AP(c, 0), (int)A(c, 1), &m);
    message_out(A(c, 2), &m);
    number(c, r);
}
BRIDGE(b_ns_msg_getflag)
{
    static const struct { int mask, shift; } flags[] = {{0x8000, 15}, {0x7800, 11}, {0x0400, 10}, {0x0200, 9}, {0x0100, 8}, {0x0080, 7}, {0x0040, 6}, {0x0020, 5}, {0x0010, 4}, {0x000f, 0}};
    uint32_t flag = A(c, 12);
    R32(c, flag < 10 ? (uint32_t)((A(c, 2) >> 16 & (uint32_t)flags[flag].mask) >> flags[flag].shift) : 0);
}
BRIDGE(b_ns_skiprr) { number(c, ns_skiprr(AP(c, 0), AP(c, 1), (ns_sect)A(c, 2), (int)A(c, 3))); }

/* ns_rr: name 0, type 1026, rr_class 1028, ttl 1032, rdlength 1036, rdata 1040 */
BRIDGE(b_ns_parserr)
{
    ns_msg m = message_in(A(c, 0));
    ns_rr rr;
    memset(&rr, 0, sizeof(rr));
    int r = ns_parserr(&m, (ns_sect)A(c, 1), (int)A(c, 2), &rr);
    message_out(A(c, 0), &m);
    if (!r) {
        uint32_t g = A(c, 3);
        memcpy(g2h(g), rr.name, sizeof(rr.name));
        gw16(g + 1026, rr.type);
        gw16(g + 1028, rr.rr_class);
        gw32(g + 1032, rr.ttl);
        gw16(g + 1036, rr.rdlength);
        gw32(g + 1040, inside(rr.rdata));
    }
    number(c, r);
}
BRIDGE(b_ns_sprintrr)
{
    ns_msg m = message_in(A(c, 0));
    uint32_t g = A(c, 1);
    number(c, ns_sprintrrf(m._msg, (size_t)(m._eom - m._msg), gp(g), (ns_class)gr16(g + 1028), (ns_type)gr16(g + 1026), gr32(g + 1032), gp(gr32(g + 1040)), gr16(g + 1036),
                           AP(c, 2), AP(c, 3), AP(c, 4), A(c, 5)));
}
BRIDGE(b_ns_sprintrrf)
{
    number(c, ns_sprintrrf(AP(c, 0), A(c, 1), AS(c, 2), (ns_class)A(c, 3), (ns_type)A(c, 4), A(c, 5), AP(c, 6), A(c, 7), AP(c, 8), AP(c, 9), AP(c, 10), A(c, 11)));
}

/* signed messages; the keys come from a library that is not public, so only unsigned ones can be made */

static time_t *time_in(uint32_t guest, time_t *time) { return guest ? (*time = (int32_t)gr32(guest), time) : NULL; }

BRIDGE(b_ns_find_tsig) { R32(c, inside(ns_find_tsig(AP(c, 0), AP(c, 1)))); }
BRIDGE(b_ns_verify)
{
    time_t when = 0, *signed_at = time_in(A(c, 7), &when);
    int r = ns_verify(AP(c, 0), AP(c, 1), NULL, AP(c, 3), (int)A(c, 4), AP(c, 5), AP(c, 6), signed_at, (int)A(c, 8));
    if (signed_at) gw32(A(c, 7), (uint32_t)when);
    R32(c, (uint32_t)r);
}
static void sign(struct gcall *c, int places)
{
    if (A(c, 4)) {
        R32(c, (uint32_t)-1);
        return;
    }
    struct places p = places_in(places ? A(c, 10) : 0, places ? A(c, 11) : 0);
    R32(c, (uint32_t)ns_sign2(AP(c, 0), AP(c, 1), (int)A(c, 2), (int)A(c, 3), NULL, AP(c, 5), (int)A(c, 6), AP(c, 7), AP(c, 8), (time_t)(int32_t)A(c, 9),
                              (u_char **)p.host, p.host ? (u_char **)p.host + p.count : NULL));
    places_out(&p);
}
BRIDGE(b_ns_sign) { sign(c, 0); }
BRIDGE(b_ns_sign2) { sign(c, 1); }
BRIDGE(b_ns_sign_tcp) { R32(c, (uint32_t)-1); }
BRIDGE(b_ns_sign_tcp2) { R32(c, (uint32_t)-1); }
BRIDGE(b_ns_sign_tcp_init) { R32(c, (uint32_t)-1); }
BRIDGE(b_ns_verify_tcp) { R32(c, (uint32_t)-1); }
BRIDGE(b_ns_verify_tcp_init) { R32(c, (uint32_t)-1); }

static const struct bridge_def defs[] = {
#define B(name) BFN("_" #name, b_##name)
#define N(name) BFN("_res_9_" #name, b_##name)
#define R(name) BFN("_res_9_" #name, b_res_##name)
    B(dn_comp), B(dn_expand), B(res_init), B(res_mkquery), B(res_query), B(res_querydomain), B(res_search), B(res_send), B(res_send_setqhook),
    B(res_send_setrhook), B(res_buildprotolist), B(res_destroyprotolist), B(res_destroyservicelist), B(res_get_bitstringsuffix),
    B(res_get_nibblesuffix), B(res_get_nibblesuffix2), B(res_protocolname), B(res_servicename),
    R(ninit), R(vinit), R(init), R(nclose), R(ndestroy), R(close), R(nquery), R(query), R(nsearch), R(search), R(nquerydomain), R(querydomain),
    R(nsend), R(send), R(nsendsigned), R(sendsigned), R(findzonecut), R(findzonecut2), R(nmkquery), R(mkquery), R(nopt), R(setservers),
    R(getservers), R(nisourserver), R(isourserver), R(pquery), R(nametoclass), R(nametotype), R(randomid), R(hnok), R(ownok), R(mailok), R(dnok),
    R(nameinquery), R(queriesmatch), R(send_setqhook), R(send_setrhook),
    BFN("_res_9_hostalias_1", b_hostalias), BFN("_res_9_hostalias_2", b_res_hostalias),
    N(fp_resstat), N(fp_nquery), N(fp_query), N(p_query), N(p_cdname), N(p_cdnname), N(p_fqname), N(p_fqnname), N(p_class), N(p_type), N(p_rcode),
    N(p_section), N(p_option), N(p_time), N(p_secstodate), N(sym_ston), N(sym_ntos), N(sym_ntop), N(b64_ntop), N(b64_pton), N(loc_aton),
    N(loc_ntoa), N(dn_skipname), N(dn_expand), N(dn_comp), N(dn_count_labels),
    BFN("_res_9_getshort", b_ns_get16), BFN("_res_9_getlong", b_ns_get32), BFN("_res_9_putshort", b_ns_put16), BFN("_res_9_putlong", b_ns_put32),
    N(ns_get16), N(ns_get32), N(ns_put16), N(ns_put32), N(ns_format_ttl), N(ns_parse_ttl), N(ns_datetosecs), N(ns_samedomain), N(ns_subdomain),
    N(ns_samename), N(ns_makecanon), N(ns_name_ntol), N(ns_name_ntop), N(ns_name_pton), N(ns_name_unpack), N(ns_name_uncompress), N(ns_name_skip),
    BFN("_res_9_ns_name_compress", b_dn_comp), N(ns_name_pack), N(ns_name_rollback), N(ns_initparse), N(ns_msg_getflag), N(ns_skiprr), N(ns_parserr),
    N(ns_sprintrr), N(ns_sprintrrf), N(ns_find_tsig), N(ns_verify), N(ns_sign), N(ns_sign2), N(ns_sign_tcp), N(ns_sign_tcp2), N(ns_sign_tcp_init),
    N(ns_verify_tcp), N(ns_verify_tcp_init),
    BDATA("__res", G_STATE_SIZE, init_state),
    BDATA("__res_9_ns_flagdata", 128, init_flags),
    BDATA("___res_9_p_class_syms", 12 * SYMBOLS, init_class_symbols),
    BDATA("___res_9_p_type_syms", 12 * SYMBOLS, init_type_symbols),
    BDATA("___res_9_p_rcode_syms", 12 * SYMBOLS, init_rcode_symbols),
};

void bridge_resolver_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
