#include "steam_servers.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../log.h"
#include "bridge.h"

enum { DETAILS_SIZE = 372, MAX_SERVERS = 1 << 16 };

struct response {
    void *const *vtable;
    uint32_t guest;
    char kind;
    struct response *next;
};

struct request {
    void *host;
    uint32_t handle;
    uint32_t *details;
    uint32_t capacity;
    struct request *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct response *responses;
static struct request *requests;

static void call_guest(struct response *r, unsigned slot, const uint32_t *more, unsigned count)
{
    uint32_t args[4] = {r->guest};
    for (unsigned k = 0; k < count; ++k) args[k + 1] = more[k];
    cpu_call(gr32(gr32(r->guest) + slot * 4), args, count + 1);
}

static void list_call(struct response *r, unsigned slot, void *request, int32_t value)
{
    call_guest(r, slot, (uint32_t[]){s32_steam_request(request), (uint32_t)value}, 2);
}

static void list_responded(struct response *r, void *request, int32_t server) { list_call(r, 0, request, server); }
static void list_failed(struct response *r, void *request, int32_t server) { list_call(r, 1, request, server); }
static void list_complete(struct response *r, void *request, int32_t result)
{
    s32_debug("steamclient: server list 0x%x is complete, result %d", s32_steam_request(request), result);
    list_call(r, 2, request, result);
}

static void old_list_responded(struct response *r, int32_t server) { call_guest(r, 0, (uint32_t[]){(uint32_t)server}, 1); }
static void old_list_failed(struct response *r, int32_t server) { call_guest(r, 1, (uint32_t[]){(uint32_t)server}, 1); }
static void old_list_complete(struct response *r, int32_t result) { call_guest(r, 2, (uint32_t[]){(uint32_t)result}, 1); }

static void ping_responded(struct response *r, const void *details)
{
    uint32_t copy = gmalloc(DETAILS_SIZE);
    memcpy(g2h(copy), details, DETAILS_SIZE);
    call_guest(r, 0, &copy, 1);
    gfree(copy);
}

static void player_added(struct response *r, const char *name, int32_t score, float seconds)
{
    uint32_t args[3] = {gstrdup(name ? name : ""), (uint32_t)score};
    memcpy(&args[2], &seconds, sizeof(seconds));
    call_guest(r, 0, args, 3);
    gfree(args[0]);
}

static void rule_added(struct response *r, const char *rule, const char *value)
{
    uint32_t args[2] = {gstrdup(rule ? rule : ""), gstrdup(value ? value : "")};
    call_guest(r, 0, args, 2);
    gfree(args[0]);
    gfree(args[1]);
}

static void second_slot(struct response *r) { call_guest(r, 1, NULL, 0); }
static void third_slot(struct response *r) { call_guest(r, 2, NULL, 0); }

static void *const *vtable_for(char kind)
{
    static void *const list[] = {(void *)list_responded, (void *)list_failed, (void *)list_complete};
    static void *const old_list[] = {(void *)old_list_responded, (void *)old_list_failed, (void *)old_list_complete};
    static void *const ping[] = {(void *)ping_responded, (void *)second_slot};
    static void *const players[] = {(void *)player_added, (void *)second_slot, (void *)third_slot};
    static void *const rules[] = {(void *)rule_added, (void *)second_slot, (void *)third_slot};
    return kind == 'l' ? list : kind == 'm' ? old_list : kind == 'g' ? ping : kind == 'y' ? players : rules;
}

void *s32_steam_response(uint32_t guest, char kind)
{
    if (!guest) return NULL;
    pthread_mutex_lock(&lock);
    struct response *r = responses;
    while (r && (r->guest != guest || r->kind != kind)) r = r->next;
    if (!r) {
        r = malloc(sizeof(*r));
        *r = (struct response){vtable_for(kind), guest, kind, responses};
        responses = r;
    }
    pthread_mutex_unlock(&lock);
    return r;
}

uint32_t s32_steam_request(void *host)
{
    static uint32_t last = 0x100;
    if (!host) return 0;
    pthread_mutex_lock(&lock);
    struct request *q = requests;
    while (q && q->host != host) q = q->next;
    if (!q) {
        q = calloc(1, sizeof(*q));
        q->host = host;
        q->handle = ++last;
        q->next = requests;
        requests = q;
    }
    uint32_t handle = q->handle;
    pthread_mutex_unlock(&lock);
    return handle;
}

void *s32_steam_request_host(uint32_t handle)
{
    pthread_mutex_lock(&lock);
    struct request *q = requests;
    while (q && q->handle != handle) q = q->next;
    void *host = q ? q->host : NULL;
    pthread_mutex_unlock(&lock);
    return host;
}

void s32_steam_request_released(uint32_t handle)
{
    pthread_mutex_lock(&lock);
    for (struct request **p = &requests; *p; p = &(*p)->next) {
        struct request *q = *p;
        if (q->handle != handle) continue;
        *p = q->next;
        for (uint32_t k = 0; k < q->capacity; ++k)
            if (q->details[k]) gfree(q->details[k]);
        free(q->details);
        free(q);
        break;
    }
    pthread_mutex_unlock(&lock);
}

/* The oldest interface names its lists by a small number instead of a handle. */
uint32_t s32_steam_server_details(const void *host, uint32_t handle, uint32_t index)
{
    if (!host || index >= MAX_SERVERS) return 0;
    pthread_mutex_lock(&lock);
    struct request *q = requests;
    while (q && q->handle != handle) q = q->next;
    if (!q) {
        q = calloc(1, sizeof(*q));
        q->handle = handle;
        q->next = requests;
        requests = q;
    }
    if (index >= q->capacity) {
        uint32_t capacity = index * 2 + 64;
        q->details = realloc(q->details, capacity * sizeof(*q->details));
        memset(q->details + q->capacity, 0, (capacity - q->capacity) * sizeof(*q->details));
        q->capacity = capacity;
    }
    if (!q->details[index]) q->details[index] = gmalloc(DETAILS_SIZE);
    uint32_t copy = q->details[index];
    if (copy) memcpy(g2h(copy), host, DETAILS_SIZE);
    pthread_mutex_unlock(&lock);
    return copy;
}
