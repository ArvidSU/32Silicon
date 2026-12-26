#include "fixes.h"
#include "../host.h"
#include "../loader/loader.h"
#include "../log.h"

/* SmartDX, the Direct3D layer Zuma's Revenge! (2010) ships as a framework.

   In the game's own full screen, CDGL_IDirect3DDevice9::_setUpMatrices draws the game's 16:10 layout over
   the whole display whenever the display is wider than 4:3, so on a 16:9 or wider display everything is
   stretched sideways. This fix gives the program an emulated 16:10 display that fits inside the real one;
   the game then fills it exactly and the rest of the screen stays black. */

enum {
    SETUP_LENGTH = 0x300,
    SETUP_HASH = 0x8cc777f6u,
};

static void apply(struct gimage *image)
{
    uint32_t setup = loader_local_symbol(image, "__ZN21CDGL_IDirect3DDevice914_setUpMatricesEv");
    if (!setup || fixes_code_hash(setup, SETUP_LENGTH) != SETUP_HASH) return;
    uint32_t width = 0, height = 0;
    s32_host_open()->display_native(&width, &height);
    if (!width || !height || height * 4 >= width * 3) return;
    uint32_t fit_width = width, fit_height = height;
    if (width * 5 > height * 8) fit_width = height * 8 / 5;
    else fit_height = width * 5 / 8;
    if (fit_width * 1000 >= width * 995 && fit_height * 1000 >= height * 995) return;
    s32_host_open()->display_switch(fit_width, fit_height, 32);
    s32_debug("game fix: SmartDX's 16:10 full screen gets a %ux%u display inside the %ux%u one", fit_width, fit_height,
              width, height);
}

const struct game_fix fix_zuma_revenge_aspect = {"Zuma's Revenge!", "SmartDX", apply};
