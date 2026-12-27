#include "fixes.h"

#include <string.h>

#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* Team Fortress 2 (Steam app 440) and Valve's other Mac builds of 2024, bin/launcher.dylib.

   CreateHiddenGameWindow calls SDL_CreateWindow only when the game was started with -vulkan, and without
   SDL_WINDOW_OPENGL. That is right on Linux, where a second call for OpenGL follows, but the Mac file has no second
   call and no Vulkan, so the game always stops with "Failed to create SDL window". The fix makes the call in every
   case and asks for an OpenGL window. */

enum { SEARCH = 0x140, WINDOW_OPENGL = 2 };

static void apply(struct gimage *image)
{
    static const uint8_t skip[] = {0x85, 0xc0, 0x74, 0x39, 0x8b, 0x45, 0x0c}; /* test %eax, %eax; je; mov 0xc(%ebp), %eax */
    static const uint8_t flags[] = {0xc7, 0x44, 0x24, 0x14, 0x08, 0x00, 0x00, 0x00}; /* movl $8, 0x14(%esp) */
    static const uint8_t nops[] = {0x90, 0x90};
    static const uint8_t opengl = 8 | WINDOW_OPENGL;
    uint32_t create = loader_local_symbol(image, "__ZN7CSDLMgr22CreateHiddenGameWindowEPKcii");
    if (!create) return;
    const uint8_t *code = g2h(create);
    const uint8_t *branch = memmem(code, SEARCH, skip, sizeof(skip));
    const uint8_t *window = memmem(code, SEARCH, flags, sizeof(flags));
    if (!branch || !window || window < branch || window - branch > 0x39) return;
    if (fixes_patch(create + (uint32_t)(window - code) + 4, &opengl, 1) == 0 &&
        fixes_patch(create + (uint32_t)(branch - code) + 2, nops, sizeof(nops)) == 0)
        s32_debug("game fix: the Source engine creates its OpenGL window");
}

const struct game_fix fix_source_window = {"Source games (window)", "launcher.dylib", apply};
