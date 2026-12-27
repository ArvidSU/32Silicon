#include "fixes.h"
#include "half_life_classes.h"
#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

#include <string.h>

/* Half-Life (Steam app 70), Valve's 25th anniversary Mac build: the game library and the client library.

   That update changed the virtual functions of the classes every object in the game derives from:
   CBaseEntity::MyTogglePointer and CBaseToggle::IsAllowedToSpeak are new, and three sentence functions left
   CBaseMonster. Only about half of the source files were compiled again. The two halves disagree about the position of
   everything after a change, so a call from one to the other reaches the wrong function and most maps crash within
   seconds.

   The fix brings both halves together: it takes MyTogglePointer out of the tables that have it, moves the newer files'
   calls down by one, and points the older files' calls to monsters at the present entries. Only
   CScriptedSentence::FindEntity uses MyTogglePointer; its two calls go to a helper, which leaves out the doors and
   buttons of the older files because they have no IsAllowedToSpeak. tools/gen_half_life_classes.py finds the places. */

enum { TOGGLE_SLOT = 17, SPEAK_SLOT = 58 };

BRIDGE(b_toggle_pointer)
{
    uint32_t object = A(c, 0), offset;
    const char *function = loader_symbol_for(gr32(gr32(object) + 4 * SPEAK_SLOT), &offset);
    R32(c, function && strstr(function, "16IsAllowedToSpeakEv") ? object : 0);
}

static void move_calls(struct gimage *image, const uint32_t *calls, unsigned count, int distance)
{
    for (unsigned k = 0; k < count; ++k) {
        uint32_t at = calls[k] + image->slide;
        int wide = (gr8(at - 1) & 0xc0) == 0x80;
        uint32_t offset = (wide ? gr32(at) : gr8(at)) + distance;
        fixes_patch(at, &offset, wide ? 4 : 1);
    }
}

static void apply_layout(struct gimage *image, const struct class_layout *layout)
{
    const struct gsection *text = loader_section(image, "__TEXT", "__text");
    if (!text || text->size != layout->text_size || fixes_code_hash(text->addr, text->size) != layout->text_hash) return;
    for (unsigned k = 0; k < layout->table_count; ++k) {
        uint32_t entries[256], address = layout->tables[k].address + image->slide, count = layout->tables[k].entries;
        memcpy(entries, g2h(address), 4 * count);
        memmove(entries + TOGGLE_SLOT, entries + TOGGLE_SLOT + 1, 4 * (count - TOGGLE_SLOT - 1));
        entries[count - 1] = 0;
        fixes_patch(address, entries, 4 * count);
    }
    move_calls(image, layout->lower, layout->lower_count, -4);
    move_calls(image, layout->higher, layout->higher_count, 4);
    uint32_t helper = layout->toggles[0] ? bridge_callback(b_toggle_pointer, "CBaseEntity::MyTogglePointer") : 0;
    for (unsigned k = 0; k < 2 && layout->toggles[k]; ++k) {
        /* mov (%object), %table; mov %object, (%esp); call *0x44(%table) */
        uint32_t from = layout->toggles[k] + image->slide - 5;
        uint8_t pass[3];
        memcpy(pass, g2h(from + 2), 3);
        fixes_patch(from, pass, 3);
        fixes_call(from + 3, helper);
    }
    s32_debug("game fix: Half-Life's classes have one layout in %s", image->path);
}

static void apply_server(struct gimage *image)
{
    apply_layout(image, &half_life_server);
}

static void apply_client(struct gimage *image)
{
    apply_layout(image, &half_life_client);
}

const struct game_fix fix_half_life_classes_server = {"Half-Life", "hl.dylib", apply_server};
const struct game_fix fix_half_life_classes_client = {"Half-Life", "client.dylib", apply_client};
