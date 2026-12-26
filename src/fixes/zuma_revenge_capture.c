#include "fixes.h"
#include "../bridge/bridge.h"
#include "../host.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* Zuma's Revenge! (2010), the game executable.

   Sexy::Board allocates its screen-capture buffer once, in its constructor, at a fixed 1920x1200x4 bytes.
   Board::GetScreenCapture, used for the transition after a level's score screen, reads the whole picture
   (the DDInterface's width and height) into that buffer with glReadPixels, flips it in place and copies it
   out. In full screen on a display larger than 1920x1200 the read runs past the end of the buffer.

   This fix sends the constructor's operator new[] call through a bridge that asks for at least the
   current display's size. */

enum {
    CONSTRUCTOR_LENGTH = 0x8f1,
    CONSTRUCTOR_HASH = 0xe7a7fb3du,
    NEW_CALL = 0x8ec,
    CAPTURE_SIZE = 1920 * 1200 * 4,
};

static uint32_t operator_new_array;

BRIDGE(b_capture_buffer)
{
    uint32_t size = A(c, 0), width = 0, height = 0;
    s32_host_open()->display_mode(&width, &height, NULL);
    uint64_t screen = (uint64_t)width * height * 4;
    if (size == CAPTURE_SIZE && screen > size && screen < 0x10000000u) size = (uint32_t)screen;
    const uint32_t args[] = {size};
    R32(c, (uint32_t)cpu_call(operator_new_array, args, 1));
}

static void apply(struct gimage *image)
{
    uint32_t constructor = loader_local_symbol(image, "__ZN4Sexy5BoardC2EPNS_7GameAppEi");
    if (!constructor || fixes_code_hash(constructor, CONSTRUCTOR_LENGTH) != CONSTRUCTOR_HASH) return;
    uint32_t site = constructor + NEW_CALL;
    operator_new_array = site + 5 + gr32(site + 1);
    if (fixes_call(site, bridge_callback(b_capture_buffer, "Zuma's Revenge capture buffer fix")) == 0)
        s32_debug("game fix: Zuma's Revenge's screen capture buffer fits the display");
}

const struct game_fix fix_zuma_revenge_capture = {"Zuma's Revenge!", "Zuma's Revenge!", apply};
