#ifndef S32_KEYBOARD_LAYOUTS_H
#define S32_KEYBOARD_LAYOUTS_H

#include <stdint.h>

/* The guest 'KCHR' data and the identifier of the current keyboard layout. */
uint32_t keyboard_current_kchr(void);
int32_t keyboard_current_identifier(void);

#endif
