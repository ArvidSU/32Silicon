#include "fixes.h"

#include <string.h>

#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* Day of Defeat (Steam app 30) and the other games on Half-Life's engine, hw.dylib and engine.dylib.

   When a demo starts, Day of Defeat loads a file named after the map before the map has a name. COM_LoadFile gets an
   empty name, and unlike Windows, a Mac opens the game's folder as if it were a file. The engine then stops the game with
   "COM_LoadFile: bad path name for", although the code after that message closes the file and answers that there is none.
   The fix leaves out the message. */

enum { SEARCH = 0x180 };

static void apply(struct gimage *image)
{
    static const uint8_t before[] = {0x89, 0x04, 0x24, 0xe8}; /* movl %eax, (%esp); call Sys_Error */
    static const uint8_t after[] = {0x89, 0x3c, 0x24, 0xe8};  /* movl %edi, (%esp); call FS_Close */
    static const uint8_t answer[] = {0x31, 0xc0};             /* xorl %eax, %eax */
    static const uint8_t nops[] = {0x90, 0x90, 0x90, 0x90, 0x90};
    static const char message[] = "COM_LoadFile: bad path name";
    uint32_t load = loader_local_symbol(image, "_COM_LoadFile");
    if (!load || !gmem_is_mapped(load, SEARCH)) return;
    const uint8_t *code = g2h(load);
    if (code[12] != 0xe8 || code[17] != 0x5b) return; /* call; popl %ebx */
    for (uint32_t k = 24; k + 18 < SEARCH; ++k) {
        if (memcmp(code + k, before, sizeof(before)) || memcmp(code + k + 8, after, sizeof(after)) ||
            memcmp(code + k + 16, answer, sizeof(answer)) || code[k - 6] != 0x8d || code[k - 5] != 0x83) continue; /* leal n(%ebx), %eax */
        uint32_t text = load + 17 + gr32(load + k - 4);
        if (!gmem_is_mapped(text, sizeof(message)) || strncmp(g2h(text), message, sizeof(message) - 1)) continue;
        if (fixes_patch(load + k + 3, nops, sizeof(nops)) == 0) s32_debug("game fix: Half-Life's engine takes an empty file name");
        return;
    }
}

const struct game_fix fix_half_life_demos_hw = {"Half-Life games (demos)", "hw.dylib", apply};
const struct game_fix fix_half_life_demos_software = {"Half-Life games (demos)", "engine.dylib", apply};
