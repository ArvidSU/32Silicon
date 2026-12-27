#include "fixes.h"

#include <string.h>

#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* The menus of Counter-Strike (Steam app 10), Day of Defeat (30), Team Fortress Classic (20), Opposing Force (50),
   Deathmatch Classic (40) and Ricochet (60): valve/cl_dlls/gameui.dylib.

   The menu's background is a grid of pictures, laid out for 800x600 in resource/BackgroundLayout.txt. Valve's 2023 file
   says "fit" for each of them. The Mac library is older and only knows "scaled": it scales the place of a "fit" picture to
   the window but not its size, so every window larger than 800x600 has stripes between them. The fix scales them all. */

enum { SEARCH = 0x200 };

static void apply(struct gimage *image)
{
    static const uint8_t test[] = {0x80, 0x3c, 0x1f, 0x00, 0x89, 0x7d}; /* cmpb $0, (%edi,%ebx); movl %edi, n(%ebp) */
    static const uint8_t load[] = {0x8b, 0x7c, 0x1f, 0xf8, 0x74};       /* movl -8(%edi,%ebx), %edi; je unscaled */
    static const uint8_t nops[] = {0x90, 0x90};
    uint32_t draw = loader_local_symbol(image, "__ZN10CBasePanel19DrawBackgroundImageEv");
    if (!draw || !gmem_is_mapped(draw, SEARCH)) return;
    const uint8_t *code = g2h(draw);
    for (uint32_t k = 0; k + 13 < SEARCH; ++k) {
        if (memcmp(code + k, test, sizeof(test)) || memcmp(code + k + 7, load, sizeof(load))) continue;
        if (fixes_patch(draw + k + 11, nops, sizeof(nops)) == 0) s32_debug("game fix: the menu background is scaled");
        return;
    }
}

const struct game_fix fix_half_life_menus = {"Half-Life games (menus)", "gameui.dylib", apply};
