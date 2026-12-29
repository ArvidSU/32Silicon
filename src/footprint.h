#ifndef S32_FOOTPRINT_H
#define S32_FOOTPRINT_H

#include <mach/vm_statistics.h>
#include <stdint.h>
#include <stdio.h>

/* what vmmap and footprint show as "Memory Tag N" */
enum {
    S32_VM_GUEST = VM_MEMORY_APPLICATION_SPECIFIC_1,
    S32_VM_GUEST_HEAP,
    S32_VM_GUEST_IMAGES,
    S32_VM_TRANSLATED,
    S32_VM_MICRO_OPS,
    S32_VM_TRANSLATOR_TABLES,
    S32_VM_GL_COMMANDS,
    S32_VM_GL_BUFFERS,
};
#define S32_VM(tag) VM_MAKE_TAG(tag)

enum gkind { GKIND_OTHER, GKIND_HEAP, GKIND_LARGE, GKIND_CODE, GKIND_DATA, GKIND_LINKEDIT, GKIND_STACK, GKIND_FILE, GKIND_GL, GKIND_RUNTIME, GKINDS };

/* With S32_MEMORY_REPORT=seconds, prints where the memory is every so many seconds. */
void s32_memory_start(void);
extern uint8_t *gmem_kinds;
void gmem_note(uint32_t address, uint32_t size, enum gkind kind);
void gheap_report(FILE *f);
extern void (*s32_memory_translator)(FILE *f);
extern void (*s32_memory_graphics)(FILE *f);
extern int s32_memory_reporting;

#endif
