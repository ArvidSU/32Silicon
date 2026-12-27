#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CONTROLLER 0x0123456789abcdefull

typedef struct {
    bool state, active;
} digital_t;

typedef struct {
    int mode;
    float x, y;
    bool active;
} analog_t;

typedef struct {
    float values[10];
} motion_t;

static int connected(void *self, uint64_t *out)
{
    out[0] = CONTROLLER;
    return 1;
}

static digital_t digital(void *self, uint64_t controller, uint64_t action)
{
    return (digital_t){controller == CONTROLLER && action == 7, controller == CONTROLLER && action == 8};
}

static analog_t analog(void *self, uint64_t controller, uint64_t action)
{
    return (analog_t){(int)action, 0.5f, -0.25f, controller == CONTROLLER};
}

static motion_t motion(void *self, uint64_t controller)
{
    motion_t m;
    for (int k = 0; k < 10; ++k) m.values[k] = controller == CONTROLLER ? (float)(k + 1) : -1.0f;
    return m;
}

static void *methods[48] = {[6] = connected, [17] = digital, [21] = analog, [29] = motion};
static struct {
    void **vtable;
} input = {methods};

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

enum { UGC_SET_TAGS = 20, LEADERBOARD_ENTRY = 30, FILE_DETAILS = 23, PUBLISH = 27, VOICE = 10 };

static bool query_result(void *self, uint64_t query, uint32_t index, details_t *d)
{
    if (query != 77 || index != 1) return false;
    memset(d, 0, sizeof(*d));
    d->id = 0x1122334455667788ull;
    strcpy(d->title, "A mod");
    d->owner = 0x0110000100000001ull;
    d->updated = 1234;
    strcpy(d->tags, "Map,Sound");
    d->file = 0x8877665544332211ull;
    strcpy(d->name, "mod.zip");
    d->size = 4096;
    d->score = 0.75f;
    d->children = 3;
    return true;
}

static bool set_tags(void *self, uint64_t update, const strings_t *tags)
{
    return update == 78 && tags->count == 2 && !strcmp(tags->strings[0], "Map") && !strcmp(tags->strings[1], "Units");
}

static bool leaderboard_entry(void *self, uint64_t entries, int index, entry_t *e, int32_t *details, int room)
{
    *e = (entry_t){0x0110000100000002ull, index + 1, 5000, 2, 0xabcdef0123456789ull};
    for (int k = 0; k < room && k < 2; ++k) details[k] = 10 * (k + 1);
    return entries == 79;
}

static bool file_details(void *self, uint64_t file, uint32_t *app, char **name, int32_t *size, uint64_t *owner)
{
    static char text[] = "shared.dat";
    *app = 480;
    *name = text;
    *size = 99;
    *owner = 0x0110000100000003ull;
    return file == 80;
}

static uint64_t publish(void *self, const char *file, const char *preview, uint32_t app, const char *title,
                        const char *description, int visibility, const strings_t *tags, int type)
{
    printf("published %s %s %u %s %s %d [%s] %d\n", file, preview, app, title, description, visibility,
           tags && tags->count == 1 ? tags->strings[0] : "none", type);
    fflush(stdout);
    return 0x5566778899ull;
}

static int voice(void *self, bool compressed, void *data, uint32_t room, uint32_t *written, bool raw, void *raw_data,
                 uint32_t raw_room, uint32_t *raw_written, uint32_t rate)
{
    memcpy(data, "voice", 6);
    *written = room;
    memcpy(raw_data, "raw", 4);
    *raw_written = raw_room + rate;
    return compressed && !raw ? 3 : 4;
}

static void *ugc_methods[48], *stats_methods[48], *storage_methods[48], *user_methods[48];
static struct {
    void **vtable;
} ugc = {ugc_methods}, stats = {stats_methods}, storage = {storage_methods}, user = {user_methods};

static void *workshop(const char *version)
{
    ugc_methods[3] = query_result;
    ugc_methods[UGC_SET_TAGS] = set_tags;
    stats_methods[LEADERBOARD_ENTRY] = leaderboard_entry;
    storage_methods[FILE_DETAILS] = file_details;
    storage_methods[PUBLISH] = publish;
    user_methods[VOICE] = voice;
    if (!strcmp(version, "STEAMUGC_INTERFACE_VERSION003")) return &ugc;
    if (!strcmp(version, "STEAMUSERSTATS_INTERFACE_VERSION011")) return &stats;
    if (!strcmp(version, "STEAMREMOTESTORAGE_INTERFACE_VERSION012")) return &storage;
    if (!strcmp(version, "SteamUser017")) return &user;
    return NULL;
}

void *CreateInterface(const char *version, int *status)
{
    void *found = !version ? NULL : !strcmp(version, "SteamInput006") ? (void *)&input : workshop(version);
    if (status) *status = !found;
    return found;
}
