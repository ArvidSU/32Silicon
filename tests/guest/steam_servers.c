#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    char key[256], value[256];
} filter_t;

typedef struct {
    void **vtable;
    const char *name;
} object_t;

typedef struct {
    uint32_t words[5];
} address_t;

typedef struct {
    int32_t user, id;
    void *data;
    int32_t size;
} message_t;

#pragma pack(push, 4)
typedef struct {
    uint32_t browser;
    const char *url, *post;
    bool redirect;
    const char *title;
    bool fresh;
} url_changed_t;

typedef struct {
    uint32_t browser;
    const char *picture;
    uint32_t wide, tall, rest[8];
} needs_paint_t;
#pragma pack(pop)

enum { DETAILS_MAP = 48, PUBLIC_IP = 36 };

typedef void *(*create_fn)(const char *, int *);

static void *shown;

static void responded(object_t *o, void *request, int server)
{
    printf("%s: server %d responded\n", o->name, server);
    shown = request;
}

static void failed(object_t *o, void *request, int server) { printf("%s: server %d failed, same list %d\n", o->name, server, request == shown); }
static void complete(object_t *o, void *request, int result) { printf("%s: complete %d, same list %d\n", o->name, result, request == shown); }
static void pinged(object_t *o, const char *details) { printf("%s: %s\n", o->name, details + DETAILS_MAP); }
static void player(object_t *o, const char *name, int score, float seconds) { printf("%s: %s %d %.1f\n", o->name, name, score, seconds); }
static void rule(object_t *o, const char *name, const char *value) { printf("%s: %s %s\n", o->name, name, value); }
static void no_answer(object_t *o) { printf("%s: no answer\n", o->name); }
static void done(object_t *o) { printf("%s: done\n", o->name); }

int main(void)
{
    char dir[1024], path[1200];
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!getcwd(dir, sizeof(dir))) return 1;
    snprintf(path, sizeof(path), "%s/steamclient/steamclient.dylib", dir);
    void *library = dlopen(path, RTLD_NOW);
    create_fn create = library ? (create_fn)dlsym(library, "CreateInterface") : NULL;
    object_t *servers = create ? create("SteamMatchMakingServers002", NULL) : NULL;
    if (!servers) {
        printf("no server list\n");
        return 1;
    }

    void *list_methods[] = {responded, failed, complete}, *ping_methods[] = {pinged, no_answer};
    void *player_methods[] = {player, no_answer, done}, *rule_methods[] = {rule, no_answer, done};
    object_t list = {list_methods, "list"}, ping = {ping_methods, "ping"}, players = {player_methods, "players"},
             rules = {rule_methods, "rules"};

    static filter_t filters[2] = {{"gamedir", "cstrike"}, {"map", "de_dust2"}};
    const filter_t *filter = filters;
    void *request = ((void *(*)(object_t *, uint32_t, const filter_t **, uint32_t, object_t *))servers->vtable[0])(
        servers, 240, &filter, 2, &list);
    printf("same list %d\n", request && request == shown);
    const char *(*details)(object_t *, void *, int) = servers->vtable[7];
    const char *first = details(servers, request, 0);
    printf("map %s, same pointer %d, beyond the end %d\n", first ? first + DETAILS_MAP : "none",
           details(servers, request, 0) == first, details(servers, request, 1) != NULL);

    int (*ask)(object_t *, uint32_t, uint16_t, object_t *) = servers->vtable[13];
    printf("%d\n", ask(servers, 1000, 27015, &ping));
    ask = servers->vtable[14];
    printf("%d\n", ask(servers, 1000, 27015, &players));
    ask = servers->vtable[15];
    printf("%d\n", ask(servers, 1000, 27015, &rules));
    ((void (*)(object_t *, void *))servers->vtable[6])(servers, request);

    object_t *game_server = create("SteamGameServer013", NULL);
    address_t a = ((address_t(*)(object_t *))game_server->vtable[PUBLIC_IP])(game_server);
    printf("address %x %x %x %x %x\n", a.words[0], a.words[1], a.words[2], a.words[3], a.words[4]);

    bool (*next)(int, message_t *) = (bool (*)(int, message_t *))dlsym(library, "Steam_BGetCallback");
    void (*release)(int) = (void (*)(int))dlsym(library, "Steam_FreeLastCallback");
    message_t m;
    while (next(1, &m)) {
        if (m.id == 4505) {
            const url_changed_t *u = m.data;
            printf("%d bytes %d: %u %s, post %d, redirect %d, %s, new %d\n", m.id, m.size == sizeof(*u), u->browser, u->url,
                   u->post != NULL, u->redirect, u->title, u->fresh);
        } else {
            const needs_paint_t *p = m.data;
            printf("%d bytes %d: %u %.8s %ux%u %u\n", m.id, m.size == sizeof(*p), p->browser, p->picture, p->wide, p->tall, p->rest[0]);
        }
        release(1);
    }
    return 0;
}
