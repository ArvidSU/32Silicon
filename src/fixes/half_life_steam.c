#include "fixes.h"
#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <string.h>

/* Half-Life (Steam app 70), Valve's 25th anniversary Mac build: hw.dylib, engine.dylib and the server browser.

   They were built with an old Steamworks SDK, whose libsteam_api exports SteamApps(), SteamUser() and so on,
   but the game comes with a newer libsteam_api, where those are inline functions in the headers and no longer
   exported. Every call to one ends in a missing symbol.

   The newer library still hands out the old interfaces by name, so this fix points those imports at functions
   that ask it for the version the old headers named. The virtual calls the engine makes agree with these
   versions; SteamGameServer014 moved the methods it uses. */

struct accessor {
    const char *symbol;
    const char *version;
    int server;
};

static const struct accessor accessors[] = {
    {"_SteamApps", "STEAMAPPS_INTERFACE_VERSION006", 0},
    {"_SteamFriends", "SteamFriends014", 0},
    {"_SteamGameServer", "SteamGameServer012", 1},
    {"_SteamHTTP", "STEAMHTTP_INTERFACE_VERSION002", 0},
    {"_SteamMatchmaking", "SteamMatchMaking009", 0},
    {"_SteamMatchmakingServers", "SteamMatchMakingServers002", 0},
    {"_SteamUser", "SteamUser017", 0},
};

enum { ACCESSORS = sizeof(accessors) / sizeof(accessors[0]) };

static uint32_t versions[ACCESSORS];

static uint32_t call(const char *function, const uint32_t *args, unsigned count)
{
    uint32_t address = loader_lookup_global(function);
    return address ? (uint32_t)cpu_call(address, args, count) : 0;
}

static uint32_t find(unsigned which)
{
    int server = accessors[which].server;
    uint32_t user = call(server ? "_SteamGameServer_GetHSteamUser" : "_SteamAPI_GetHSteamUser", NULL, 0);
    if (!user) return 0;
    if (!versions[which]) versions[which] = gstrdup(accessors[which].version);
    const uint32_t args[] = {user, versions[which]};
    return call(server ? "_SteamInternal_FindOrCreateGameServerInterface" : "_SteamInternal_FindOrCreateUserInterface",
                args, 2);
}

#define ACCESSOR(n) BRIDGE(b_accessor_##n) { R32(c, find(n)); }
ACCESSOR(0) ACCESSOR(1) ACCESSOR(2) ACCESSOR(3) ACCESSOR(4) ACCESSOR(5) ACCESSOR(6)

BRIDGE(b_game_server_init)
{
    const uint32_t args[] = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5)};
    R32(c, call("_SteamInternal_GameServer_Init", args, 6));
}

static uint32_t replacement(const char *name)
{
    static const bridge_fn functions[ACCESSORS] = {b_accessor_0, b_accessor_1, b_accessor_2, b_accessor_3,
                                                   b_accessor_4, b_accessor_5, b_accessor_6};
    if (loader_defines(name)) return 0;
    for (unsigned k = 0; k < ACCESSORS; ++k)
        if (!strcmp(name, accessors[k].symbol)) return bridge_callback(functions[k], accessors[k].symbol);
    return strcmp(name, "_SteamGameServer_Init") ? 0 : bridge_callback(b_game_server_init, "_SteamGameServer_Init");
}

static void apply(struct gimage *image)
{
    if (!image->symtab || !image->dysymtab || !loader_defines("_SteamInternal_FindOrCreateUserInterface")) return;
    const uint32_t *indirect = (const void *)(image->file + image->dysymtab->indirectsymoff);
    const struct nlist *symbols = (const void *)(image->file + image->symtab->symoff);
    const char *names = (const char *)image->file + image->symtab->stroff;
    unsigned changed = 0;
    for (unsigned k = 0; k < image->nsections; ++k) {
        const struct gsection *s = &image->sections[k];
        uint32_t type = s->flags & SECTION_TYPE;
        if (type != S_LAZY_SYMBOL_POINTERS && type != S_NON_LAZY_SYMBOL_POINTERS) continue;
        for (uint32_t n = 0; n < s->size / 4 && s->reserved1 + n < image->dysymtab->nindirectsyms; ++n) {
            uint32_t index = indirect[s->reserved1 + n];
            if (index >= image->symtab->nsyms || symbols[index].n_un.n_strx >= image->symtab->strsize) continue;
            const char *name = names + symbols[index].n_un.n_strx;
            uint32_t function = strncmp(name, "_Steam", 6) ? 0 : replacement(name);
            if (!function) continue;
            fixes_patch(s->addr + 4 * n, &function, 4);
            ++changed;
        }
    }
    if (changed) s32_debug("game fix: %u Steam functions of Half-Life's %s come from the newer libsteam_api", changed, image->path);
}

const struct game_fix fix_half_life_steam_hw = {"Half-Life", "hw.dylib", apply};
const struct game_fix fix_half_life_steam_software = {"Half-Life", "engine.dylib", apply};
const struct game_fix fix_half_life_steam_browser = {"Half-Life", "serverbrowser_osx.dylib", apply};
