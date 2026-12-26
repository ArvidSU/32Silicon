#include "fixes.h"
#include "../loader/loader.h"
#include "../log.h"

#include <mach-o/loader.h>

/* BioShock Infinite (Aspyr's Steam build 1.3.1), the game executable.

   At startup the game builds a table with an entry for each display's OpenGL renderers, then lists each
   entry's display modes. An entry on the same display as the entry before it shares that entry's mode list
   instead of asking again. The "display before it" starts out as display ID 1, so when the first entry's
   display is display 1 it copies a mode count and list pointer from the memory before the table, allocates
   that many modes (garbage, usually gigabytes), and copies them from the garbage pointer.

   On the Intel Macs the game was made for, display IDs were large numbers and never 1. On Apple silicon the
   built-in display of a MacBook or iMac is display 1, so the game crashed there as soon as Launch Game was
   pressed. This fix starts the comparison from kCGNullDirectDisplay (0), which is never a display. The
   function has no symbol of its own, so it is found by address and checked byte for byte. */

enum {
    FUNCTION = 0xddca,
    FUNCTION_LENGTH = 0xcae,
    FUNCTION_HASH = 0x871f91eau,
    FIRST_DISPLAY = 0x820, /* the 32-bit operand of the function's "mov $1, %eax" */
};

static void apply(struct gimage *image)
{
    if (image->filetype != MH_EXECUTE) return;
    uint32_t function = FUNCTION + image->slide;
    if (fixes_code_hash(function, FUNCTION_LENGTH) != FUNCTION_HASH) return;
    static const uint8_t none[4] = {0, 0, 0, 0};
    if (fixes_patch(function + FIRST_DISPLAY, none, sizeof(none)) == 0)
        s32_debug("game fix: BioShock Infinite's display table starts from no display instead of display 1");
}

const struct game_fix fix_bioshock_infinite_displays = {"BioShock Infinite", "BioShock3", apply};
