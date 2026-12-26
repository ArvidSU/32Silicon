#include "bridge.h"
#include "handles.h"
#include "../gmem.h"

#include <unicode/uregex.h>
#include <unicode/ustring.h>

/* what RegexKitLite uses of libicucore. An expression reads the text it was given in place, so the guest keeps that
   memory for as long as it would on a Mac */

_Static_assert(sizeof(UChar) == 2 && sizeof(UErrorCode) == 4 && sizeof(UParseError) == 72, "as on i386");

static URegularExpression *regex_at(uint32_t handle)
{
    return handle && handle_is_opaque(handle) ? handle_host(handle) : NULL;
}

static void opened(struct gcall *c, URegularExpression *regex) { R32(c, regex ? handle_for_opaque(regex) : 0); }

BRIDGE(b_uregex_open)
{
    opened(c, uregex_open(AP(c, 0), (int32_t)A(c, 1), A(c, 2), AP(c, 3), AP(c, 4)));
}

BRIDGE(b_uregex_clone) { opened(c, uregex_clone(regex_at(A(c, 0)), AP(c, 1))); }

BRIDGE(b_uregex_close)
{
    URegularExpression *regex = regex_at(A(c, 0));
    if (!regex) return;
    handle_drop(A(c, 0));
    uregex_close(regex);
}

BRIDGE(b_uregex_setText) { uregex_setText(regex_at(A(c, 0)), AP(c, 1), (int32_t)A(c, 2), AP(c, 3)); }
BRIDGE(b_uregex_reset) { uregex_reset(regex_at(A(c, 0)), (int32_t)A(c, 1), AP(c, 2)); }
BRIDGE(b_uregex_find) { R32(c, (uint8_t)uregex_find(regex_at(A(c, 0)), (int32_t)A(c, 1), AP(c, 2))); }
BRIDGE(b_uregex_findNext) { R32(c, (uint8_t)uregex_findNext(regex_at(A(c, 0)), AP(c, 1))); }
BRIDGE(b_uregex_groupCount) { R32(c, (uint32_t)uregex_groupCount(regex_at(A(c, 0)), AP(c, 1))); }
BRIDGE(b_uregex_start) { R32(c, (uint32_t)uregex_start(regex_at(A(c, 0)), (int32_t)A(c, 1), AP(c, 2))); }
BRIDGE(b_uregex_end) { R32(c, (uint32_t)uregex_end(regex_at(A(c, 0)), (int32_t)A(c, 1), AP(c, 2))); }

/* the two append calls move the guest's 32-bit buffer pointer on */
BRIDGE(b_uregex_appendReplacement)
{
    uint32_t cell = A(c, 3);
    UChar *start = cell ? gp(gr32(cell)) : NULL, *buffer = start;
    R32(c, (uint32_t)uregex_appendReplacement(regex_at(A(c, 0)), AP(c, 1), (int32_t)A(c, 2), cell ? &buffer : NULL, AP(c, 4), AP(c, 5)));
    if (buffer != start) gw32(cell, h2g(buffer));
}

BRIDGE(b_uregex_appendTail)
{
    uint32_t cell = A(c, 1);
    UChar *start = cell ? gp(gr32(cell)) : NULL, *buffer = start;
    R32(c, (uint32_t)uregex_appendTail(regex_at(A(c, 0)), cell ? &buffer : NULL, AP(c, 2), AP(c, 3)));
    if (buffer != start) gw32(cell, h2g(buffer));
}

BRIDGE(b_u_errorName) { R32(c, s32_static_string(u_errorName((UErrorCode)A(c, 0)))); }
BRIDGE(b_u_strlen) { R32(c, (uint32_t)u_strlen(AP(c, 0))); }

static const struct bridge_def defs[] = {
#define D(name) BFN("_" #name, b_##name)
    D(uregex_open), D(uregex_clone), D(uregex_close), D(uregex_setText), D(uregex_reset), D(uregex_find), D(uregex_findNext),
    D(uregex_groupCount), D(uregex_start), D(uregex_end), D(uregex_appendReplacement), D(uregex_appendTail),
    D(u_errorName), D(u_strlen),
};

void bridge_icu_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
