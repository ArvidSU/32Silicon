#include "fixes.h"

#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../host.h"
#include "../loader/loader.h"
#include "../log.h"

/* Deus Ex: Human Revolution - Director's Cut, the main program.

   The game reads the keyboard through IOHIDManager as well as from events. Command-Tab belongs to the system, so no event
   reports its Tab, but IOHIDManager does, while the game is still in front. The game takes it for its own Tab and opens
   its menu, which the player finds on the way back. The function that gets these reports leaves out one without an
   element; the fix gives that answer for a Tab pressed with Command. A release always goes through, so no key stays
   down. */

enum { REPORT = 0xb2e450, LENGTH = 0x95, HASH = 0x56852960, GET_ELEMENT = 0x18 };

static uint32_t get_element;

BRIDGE(b_reported_element)
{
    const uint32_t value = A(c, 0);
    R32(c, s32_host_open()->hid_command_tab(value) ? 0 : (uint32_t)cpu_call(get_element, &value, 1));
}

static void apply(struct gimage *image)
{
    uint32_t report = REPORT + image->slide, call = report + GET_ELEMENT;
    if (fixes_code_hash(report, LENGTH) != HASH) return;
    get_element = call + 5 + gr32(call + 1);
    if (fixes_call(call, bridge_callback(b_reported_element, "Deus Ex: Human Revolution fix: the Tab of Command-Tab")) == 0)
        s32_debug("game fix: Deus Ex: Human Revolution leaves the Tab of Command-Tab to the system");
}

const struct game_fix fix_deus_ex_command_tab = {"Deus Ex: Human Revolution (Command-Tab)", "Deus Ex Human Revolution - Directors Cut", apply};
