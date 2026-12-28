#include "fixes.h"

#include <string.h>
#include <time.h>

#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* Left 4 Dead 2, bin/gameui.dylib.

   The menus ask SteamAPI_IsSteamRunning in every frame, also while they are closed. On Windows that is a look at the
   registry; on the Mac it is a question to launchd and another to a helper of Steam, whose answers the main thread waits
   for. The fix asks once a second. */

enum { ASK_NS = 1000000000 };

BRIDGE(b_is_steam_running)
{
    static uint64_t asked;
    static uint32_t running;
    uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (!asked || now - asked >= ASK_NS) {
        uint32_t original = loader_lookup_global("_SteamAPI_IsSteamRunning");
        running = original ? (uint32_t)cpu_call(original, NULL, 0) & 0xff : 0;
        asked = now;
    }
    R32(c, running);
}

static uint32_t replacement(const char *name)
{
    if (strcmp(name, "_SteamAPI_IsSteamRunning")) return 0;
    return bridge_callback(b_is_steam_running, "Left 4 Dead 2 fix: ask once a second whether Steam runs");
}

static void apply(struct gimage *image)
{
    if (fixes_imports(image, replacement)) s32_debug("game fix: the menus ask once a second whether Steam runs");
}

const struct game_fix fix_left_4_dead_2_steam = {"Left 4 Dead 2 (Steam)", "gameui.dylib", apply};
