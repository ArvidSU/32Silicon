#ifndef S32_PRINTING_H
#define S32_PRINTING_H

#include <ApplicationServices/ApplicationServices.h>
#include <stdint.h>

struct pr_panel {
    int setup;
    PMPrintSettings settings;
    PMPageFormat format;
    int has_options;
    uint32_t options;
    CFStringRef presets;
};

int pr_panel_modal(const struct pr_panel *p, CFURLRef *pdf);
int pr_panel_sheet(const struct pr_panel *p, uint32_t window_ref, void (*done)(void *context, int accepted, CFURLRef pdf),
                   void *context);

#endif
