#include "fixes.h"
#include "../loader/loader.h"
#include "../log.h"

#include <mach-o/loader.h>

/* BioShock Infinite (Aspyr's Steam build 1.3.1), the game executable.

   When a step of the cloth and debris simulation ends, the last task of NVIDIA's APEX library drops its reference to
   the game's completion task and then clears its pointer to it. The game starts the next step as soon as that task has
   run, and stores the pointer again. If the thread is held up in between, as on a busy Mac, its late clearing wipes out
   the new pointer: the next step ends without telling anyone and the game waits for it forever.

   The fix clears the pointer first, with the same instructions in another order. The function has no symbol of its
   own, so it is found by address and checked byte for byte. */

enum {
    FUNCTION = 0x3cc702,
    FUNCTION_LENGTH = 0x4c,
    FUNCTION_HASH = 0xc19f3794u,
    RELEASE = 0x35, /* after "mov 0x1c(%esi), %eax; test %eax, %eax" */
};

static void apply(struct gimage *image)
{
    if (image->filetype != MH_EXECUTE) return;
    uint32_t function = FUNCTION + image->slide;
    if (fixes_code_hash(function, FUNCTION_LENGTH) != FUNCTION_HASH) return;
    static const uint8_t clear_first[] = {
        0x74, 0x0f,                               /* je past it all */
        0xc7, 0x46, 0x1c, 0x00, 0x00, 0x00, 0x00, /* movl $0, 0x1c(%esi) */
        0x8b, 0x08,                               /* mov (%eax), %ecx */
        0x89, 0x04, 0x24,                         /* mov %eax, (%esp) */
        0xff, 0x51, 0x14,                         /* call *0x14(%ecx) */
    };
    if (fixes_patch(function + RELEASE, clear_first, sizeof(clear_first)) == 0)
        s32_debug("game fix: BioShock Infinite's physics steps always report their end");
}

const struct game_fix fix_bioshock_infinite_physics = {"BioShock Infinite", "BioShock3", apply};
