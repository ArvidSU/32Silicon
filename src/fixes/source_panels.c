#include "fixes.h"

#include <string.h>

#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* The Source engine's bin/vguimatsurface.dylib, in Half-Life 2, Portal, Counter-Strike: Source, Left 4 Dead and others.

   Windows center themselves in the panel that holds everything, whose size CMatEmbeddedPanel::OnThink sets when a frame
   is drawn. The server browser is made before the first frame, while that panel still has the 64x24 of any new panel, so
   it opens with its title bar beyond the top left corner, where it can't be moved. The fix gives such a window the size
   of the screen, which the engine knows by then. */

enum { NEW_WIDE = 64, NEW_TALL = 24, GET_SIZE_SLOT = 0x18, SEARCH = 0xb0 };

static uint32_t panels, surface, get_screen_size;

BRIDGE(b_holder_size)
{
    uint32_t object = gr32(panels), wide = A(c, 2), tall = A(c, 3);
    const uint32_t size[] = {object, A(c, 1), wide, tall};
    cpu_call(gr32(gr32(object) + GET_SIZE_SLOT), size, 4);
    if (gr32(wide) == NEW_WIDE && gr32(tall) == NEW_TALL) {
        const uint32_t screen[] = {surface, wide, tall};
        cpu_call(get_screen_size, screen, 3);
        if ((int32_t)gr32(wide) <= 0 || (int32_t)gr32(tall) <= 0) {
            gw32(wide, NEW_WIDE);
            gw32(tall, NEW_TALL);
        }
    }
    R32(c, 0);
}

static void apply(struct gimage *image)
{
    static const uint8_t ask[] = {0x89, 0x04, 0x24, 0xff, 0x51, 0x18}; /* mov %eax, (%esp); call *0x18(%ecx) */
    static const uint8_t nop = 0x90;
    uint32_t bounds = loader_local_symbol(image, "__ZN17CMatSystemSurface18GetWorkspaceBoundsERiS0_S0_S0_");
    panels = loader_local_symbol(image, "_g_pVGuiPanel");
    surface = loader_local_symbol(image, "_g_MatSystemSurface");
    get_screen_size = loader_local_symbol(image, "__ZN17CMatSystemSurface13GetScreenSizeERiS0_");
    if (!bounds || !panels || !surface || !get_screen_size) return;
    const uint8_t *code = g2h(bounds), *at = memmem(code, SEARCH, ask, sizeof(ask));
    if (!at) return;
    uint32_t call = bounds + (uint32_t)(at - code);
    if (fixes_call(call, bridge_callback(b_holder_size, "Source engine fix: size of the panel that holds everything")) == 0 &&
        fixes_patch(call + 5, &nop, 1) == 0)
        s32_debug("game fix: Source engine windows open on the screen");
}

const struct game_fix fix_source_panels = {"Source games (windows)", "vguimatsurface.dylib", apply};
