#include "fixes.h"
#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

#include <stdio.h>
#include <string.h>

/* Half-Life (Steam app 70), Valve's 25th anniversary Mac build, libSDL2-2.0.0.dylib.

   Two of SDL's Objective-C classes, SDL_VideoData and SDL_WindowData, only declare properties and count on
   the compiler to add the variables and accessor methods. For 32-bit Intel the compiler doesn't: it warns and
   leaves them out. So the first property SDL uses at startup is an unrecognized selector, and since that build
   the game doesn't start on any Mac (https://github.com/ValveSoftware/halflife/issues/3454).

   This fix adds what is missing before the classes are registered: four bytes per property at the end of the
   instance, and an accessor pair for each, a few bytes of i386 code. */

enum { CLASS_SIZE = 48, NAME = 8, INSTANCE = 20, IVARS = 24, METHODS = 28, EXTENSION = 44, PROPERTIES = 8, THUNK = 32 };

static uint32_t selector(const char *property, int setter)
{
    char name[80];
    if (!setter) return gstrdup(property);
    snprintf(name, sizeof(name), "set%c%s:", property[0] >= 'a' && property[0] <= 'z' ? property[0] - 32 : property[0], property + 1);
    return gstrdup(name);
}

static void put(uint32_t *at, const void *bytes, uint32_t length)
{
    memcpy(g2h(*at), bytes, length);
    *at += length;
}

static void write_getter(uint32_t at, uint8_t offset)
{
    const uint8_t code[] = {0x8b, 0x44, 0x24, 4, 0x8b, 0x40, offset, 0xc3};
    put(&at, code, sizeof(code));
}

static void write_setter(uint32_t at, uint8_t offset, uint32_t store_strong)
{
    const uint8_t plain[] = {0x8b, 0x44, 0x24, 4, 0x8b, 0x4c, 0x24, 12, 0x89, 0x48, offset, 0xc3};
    const uint8_t strong[] = {0x8b, 0x44, 0x24, 4, 0x83, 0xc0, offset, 0x83, 0xec, 4, 0xff, 0x74, 0x24, 16, 0x50, 0xb8};
    const uint8_t leave[] = {0xff, 0xd0, 0x83, 0xc4, 12, 0xc3};
    if (!store_strong) {
        put(&at, plain, sizeof(plain));
        return;
    }
    put(&at, strong, sizeof(strong));
    put(&at, &store_strong, 4);
    put(&at, leave, sizeof(leave));
}

static int synthesize(uint32_t cls, uint32_t store_strong)
{
    uint32_t extension = gr32(cls + EXTENSION), list = extension ? gr32(extension + PROPERTIES) : 0, size = gr32(cls + INSTANCE);
    if (!list || gr32(list) != 8 || gr32(cls + METHODS) || gr32(cls + IVARS) || size != 4) return 0;
    uint32_t count = gr32(list + 4), code, methods = gcalloc(1, 8 + 24 * count);
    for (uint32_t k = 0; k < count; ++k)
        if (count > 30 || !strchr("iI^@", ((const char *)g2h(gr32(list + 12 + 8 * k)))[1])) return 0;
    code = gmem_map(0, (2 * THUNK * count + 4095) & ~4095u, GPROT_RWX, 0);
    if (!code || !methods) return 0;
    gw32(methods + 4, 2 * count);
    for (uint32_t k = 0; k < count; ++k) {
        const char *name = g2h(gr32(list + 8 + 8 * k)), *attributes = g2h(gr32(list + 12 + 8 * k));
        char kind = attributes[1], types[2][16];
        int object = kind == '@';
        snprintf(types[0], sizeof(types[0]), "%s%c8@0:4", kind == '^' ? "^" : "", kind == '^' ? 'v' : kind);
        snprintf(types[1], sizeof(types[1]), "v12@0:4%s%c8", kind == '^' ? "^" : "", kind == '^' ? 'v' : kind);
        uint8_t offset = (uint8_t)(size + 4 * k);
        uint32_t entry = methods + 8 + 24 * k, at = code + 2 * THUNK * k;
        write_getter(at, offset);
        write_setter(at + THUNK, offset, object ? store_strong : 0);
        for (int setter = 0; setter < 2; ++setter, entry += 12) {
            gw32(entry, selector(name, setter));
            gw32(entry + 4, gstrdup(types[setter]));
            gw32(entry + 8, at + (uint32_t)setter * THUNK);
        }
    }
    cpu_flush_code(code, 2 * THUNK * count);
    gw32(cls + METHODS, methods);
    gw32(cls + INSTANCE, size + 4 * count);
    return 1;
}

static void apply(struct gimage *image)
{
    const struct gsection *classes = loader_section(image, "__OBJC", "__class");
    uint32_t store_strong = loader_lookup_global("_objc_storeStrong");
    if (!classes || !store_strong) return;
    for (uint32_t at = 0; at + CLASS_SIZE <= classes->size; at += CLASS_SIZE) {
        uint32_t cls = classes->addr + at;
        const char *name = g2h(gr32(cls + NAME));
        if (strcmp(name, "SDL_VideoData") && strcmp(name, "SDL_WindowData")) continue;
        if (synthesize(cls, store_strong)) s32_debug("game fix: Half-Life's %s has its properties", name);
    }
}

const struct game_fix fix_half_life_properties = {"Half-Life", "libSDL2-2.0.0.dylib", apply};
