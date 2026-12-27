#include "fixes.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

/* Team Fortress 2 (Steam app 440), Valve's last Mac build, bin/shaderapidx9.dylib.

   Valve stopped updating the Mac program in January 2024 but still updates the files the systems share, and later
   shader files have more variants: fog has a third kind, so every number after it moved. The Mac program still counts
   the old way and gets the wrong variant or none, which shows as black boxes around text and pictures.

   A variant's number is static part * variants per static part + dynamic part. When a file has the new number of
   variants, the fix converts the static part and puts the loaded variants back in the order the program expects. A file
   with the old number is left alone. */

struct shader {
    const char *name;
    uint16_t before, now;
    uint16_t stride; /* what the fog kind counts by */
    uint8_t constant; /* the old file has no variants for fog, it reads a constant */
};

static const struct shader shaders[] = {
    {"cable_ps20b", 4, 6, 1, 0},
    {"compositor_ps20b", 1, 2, 1, 0},
    {"decalmodulate_ps20b", 2, 3, 1, 0},
    {"decalmodulate_ps30", 2, 3, 1, 0},
    {"eye_refract_ps20b", 10, 30, 10, 1},
    {"eye_refract_ps30", 10, 30, 10, 1},
    {"eyes_flashlight_ps20b", 4, 6, 1, 0},
    {"eyes_flashlight_ps30", 4, 6, 1, 0},
    {"eyes_ps20b", 4, 6, 2, 0},
    {"eyes_ps30", 4, 6, 2, 0},
    {"lightmappedgeneric_decal_ps20b", 2, 3, 1, 0},
    {"lightmappedgeneric_ps20b", 96, 288, 8, 0},
    {"refract_ps20b", 4, 6, 1, 0},
    {"skin_ps20b", 160, 240, 2, 0},
    {"skin_ps30", 160, 240, 2, 0},
    {"sprite_ps20b", 4, 6, 2, 0},
    {"teeth_bump_ps20b", 40, 60, 1, 0},
    {"teeth_bump_ps30", 40, 60, 1, 0},
    {"teeth_flashlight_ps20b", 4, 6, 1, 0},
    {"teeth_flashlight_ps30", 4, 6, 1, 0},
    {"teeth_ps20b", 4, 6, 1, 0},
    {"teeth_ps30", 4, 6, 1, 0},
    {"vertexlit_and_unlit_generic_bump_ps20b", 20, 60, 1, 1},
    {"vertexlit_and_unlit_generic_bump_ps30", 20, 60, 1, 1},
    {"vertexlit_and_unlit_generic_ps20b", 24, 72, 1, 1},
    {"vertexlit_and_unlit_generic_ps30", 24, 72, 1, 1},
    {"water_ps20b", 4, 6, 1, 0},
    {"watercheap_ps20b", 4, 6, 2, 0},
    {"windowimposter_ps20b", 2, 3, 1, 0},
};

enum {
    LOOKUP_STATIC = 0x4,
    LOOKUP_COUNT = 0x8,
    LOOKUP_HANDLES = 0xc,
    LOOKUP_CODE = 0x10,
    LOOKUP_FLAGS = 0x14,
    CODE_SIZE = 0x1c,
    SYMBOLS = 0x64,
    CREATE_LENGTH = 0x120,
    SET_LENGTH = 0x12b,
    SET_HASH = 0x476e3561u,
    MOST = 288,
};

static uint32_t load_shaders, symbol_text;

static uint32_t place(const struct shader *s, uint32_t number)
{
    uint32_t group = s->constant ? 1 : 2;
    return number % (s->stride * group) + 3 * s->stride * (number / (s->stride * group));
}

static void reorder(uint32_t array, uint32_t size, const uint16_t *order, uint32_t count)
{
    uint8_t *data = g2h(array), *copy = malloc((size_t)size * count);
    if (!copy) return;
    memcpy(copy, data, (size_t)size * count);
    for (uint32_t k = 0; k < count; ++k) memcpy(data + (size_t)size * k, copy + (size_t)size * order[k], size);
    free(copy);
}

/* puts each variant where the program looks for it, and those it doesn't know behind them */
static void sort(const struct shader *s, uint32_t lookup)
{
    uint16_t order[MOST];
    uint8_t taken[MOST] = {0};
    uint32_t used = 0;
    for (; used < s->before; ++used) taken[order[used] = (uint16_t)place(s, used)] = 1;
    for (uint32_t k = 0; k < s->now; ++k)
        if (!taken[k]) order[used++] = (uint16_t)k;
    if (gr32(lookup + LOOKUP_HANDLES)) reorder(gr32(lookup + LOOKUP_HANDLES), 4, order, s->now);
    if (gr32(lookup + LOOKUP_CODE)) reorder(gr32(lookup + LOOKUP_CODE), CODE_SIZE, order, s->now);
}

BRIDGE(b_load_shaders)
{
    uint32_t manager = A(c, 0), lookup = A(c, 1), number = gr32(lookup + LOOKUP_STATIC);
    const uint32_t load[] = {manager, lookup, A(c, 2), A(c, 3)}, name[] = {manager + SYMBOLS, lookup};
    uint32_t text = (uint32_t)cpu_call(symbol_text, name, 2);
    const struct shader *s = NULL;
    for (size_t k = 0; k < sizeof(shaders) / sizeof(shaders[0]) && text && !s; ++k)
        if (!strcasecmp(g2h(text), shaders[k].name)) s = &shaders[k];
    if (s) gw32(lookup + LOOKUP_STATIC, number / s->before * s->now);
    uint32_t loaded = (uint32_t)cpu_call(load_shaders, load, 4);
    if (s) {
        gw32(lookup + LOOKUP_STATIC, number);
        if (gr32(lookup + LOOKUP_COUNT) == s->now) {
            sort(s, lookup);
        } else {
            for (uint32_t k = LOOKUP_COUNT; k <= LOOKUP_FLAGS; k += 4) gw32(lookup + k, 0);
            loaded = (uint32_t)cpu_call(load_shaders, load, 4);
        }
    }
    R32(c, loaded);
}

static void apply(struct gimage *image)
{
    uint32_t create = loader_local_symbol(image, "__ZN14CShaderManager17CreatePixelShaderEPKciPc");
    uint32_t set = loader_local_symbol(image, "__ZN14CShaderManager14SetPixelShaderEi");
    load_shaders = loader_local_symbol(image, "__ZN14CShaderManager20LoadAndCreateShadersERNS_14ShaderLookup_tEbPc");
    symbol_text = loader_local_symbol(image, "__ZNK15CUtlSymbolTable6StringE10CUtlSymbol");
    if (!create || !set || !load_shaders || !symbol_text || fixes_code_hash(set, SET_LENGTH) != SET_HASH) return;
    for (uint32_t at = create; at < create + CREATE_LENGTH; ++at) {
        if (gr8(at) != 0xe8 || at + 5 + gr32(at + 1) != load_shaders) continue;
        if (fixes_call(at, bridge_callback(b_load_shaders, "Team Fortress 2 fix: shader numbers")) == 0)
            s32_debug("game fix: Team Fortress 2 finds its shaders in Valve's newer files");
        return;
    }
}

const struct game_fix fix_source_shaders = {"Team Fortress 2 (shaders)", "shaderapidx9.dylib", apply};
