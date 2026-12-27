#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#pragma pack(push, 4)
typedef struct {
    uint64_t id;
    int32_t result, type;
    uint32_t creator, consumer;
    char title[129], description[8000];
    uint64_t owner;
    uint32_t created, updated, added;
    int32_t visibility;
    bool banned, accepted, truncated;
    char tags[1025];
    uint64_t file, preview;
    char name[260];
    int32_t size, preview_size;
    char url[256];
    uint32_t up, down;
    float score;
    uint32_t children;
} details_t;

typedef struct {
    uint64_t user;
    int32_t rank, score, details;
    uint64_t file;
} entry_t;

typedef struct {
    const char **strings;
    int32_t count;
} strings_t;
#pragma pack(pop)

typedef void *(*create_fn)(const char *, int *);

static create_fn create;

static void *method(const char *version, int slot, void **self)
{
    *self = create(version, NULL);
    return *self ? (**(void ****)self)[slot] : NULL;
}

int main(void)
{
    char dir[1024], path[1200];
    if (!getcwd(dir, sizeof(dir))) return 1;
    snprintf(path, sizeof(path), "%s/steamclient/steamclient.dylib", dir);
    void *library = dlopen(path, RTLD_NOW), *self;
    create = library ? (create_fn)dlsym(library, "CreateInterface") : NULL;
    if (!create) {
        printf("no steamclient\n");
        return 1;
    }

    static details_t d;
    bool (*query)(void *, uint64_t, uint32_t, details_t *) = method("STEAMUGC_INTERFACE_VERSION003", 3, &self);
    printf("result 0: %d\n", query(self, 77, 0, &d));
    printf("result 1: %d\n", query(self, 77, 1, &d));
    printf("  %llx \"%s\" owner %llx updated %u tags %s\n", d.id, d.title, d.owner, d.updated, d.tags);
    printf("  file %llx %s %d score %.2f children %u\n", d.file, d.name, d.size, d.score, d.children);

    const char *names[] = {"Map", "Units"};
    strings_t tags = {names, 2}, one = {names, 1};
    bool (*set)(void *, uint64_t, const strings_t *) = method("STEAMUGC_INTERFACE_VERSION003", 20, &self);
    printf("tags %d\n", set(self, 78, &tags));

    uint32_t (*count)(void *) = method("STEAMUGC_INTERFACE_VERSION017", 70, &self);
    uint32_t (*list)(void *, uint64_t *, uint32_t) = method("STEAMUGC_INTERFACE_VERSION017", 71, &self);
    uint64_t items[4] = {0};
    uint32_t all = count(self), got = list(self, items, 4);
    printf("subscribed %u, %u: %llx %llx\n", all, got, items[0], items[1]);

    entry_t e;
    int32_t values[3] = {0};
    bool (*entry)(void *, uint64_t, int, entry_t *, int32_t *, int) =
        method("STEAMUSERSTATS_INTERFACE_VERSION011", 30, &self);
    printf("entry %d", entry(self, 79, 4, &e, values, 3));
    printf(": user %llx rank %d score %d details %d (%d %d %d) file %llx\n", e.user, e.rank, e.score, e.details, values[0],
           values[1], values[2], e.file);

    uint32_t app = 0;
    char *name = NULL;
    int32_t size = 0;
    uint64_t owner = 0;
    bool (*file)(void *, uint64_t, uint32_t *, char **, int32_t *, uint64_t *) =
        method("STEAMREMOTESTORAGE_INTERFACE_VERSION012", 23, &self);
    printf("file %d", file(self, 80, &app, &name, &size, &owner));
    printf(": app %u name %s size %d owner %llx\n", app, name, size, owner);

    uint64_t (*publish)(void *, const char *, const char *, uint32_t, const char *, const char *, int, const strings_t *,
                        int) = method("STEAMREMOTESTORAGE_INTERFACE_VERSION012", 27, &self);
    fflush(stdout);
    printf("call %llx\n", publish(self, "a.dat", "a.png", 480, "Title", "Text", 2, &one, 5));

    char data[8] = "", raw[8] = "";
    uint32_t written = 0, raw_written = 0;
    int (*voice)(void *, bool, void *, uint32_t, uint32_t *, bool, void *, uint32_t, uint32_t *, uint32_t) =
        method("SteamUser017", 10, &self);
    int r = voice(self, true, data, 8, &written, false, raw, 7, &raw_written, 11025);
    printf("voice %d: %s %u, %s %u\n", r, data, written, raw, raw_written);
    return 0;
}
