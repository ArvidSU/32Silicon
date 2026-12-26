#ifndef S32_DYLD_PRIV_H
#define S32_DYLD_PRIV_H

#include <mach-o/dyld.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct dyld_unwind_sections {
    const struct mach_header *mh;
    const void *dwarf_section;
    uintptr_t dwarf_section_length;
    const void *compact_unwind_section;
    uintptr_t compact_unwind_section_length;
};

extern bool _dyld_find_unwind_sections(void *address, struct dyld_unwind_sections *info);

#ifdef __cplusplus
}
#endif

#endif
