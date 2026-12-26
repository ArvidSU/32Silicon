#ifndef S32_PANELS_H
#define S32_PANELS_H

#include <stdint.h>

enum {
    PANEL_NONE,
    PANEL_CANCEL,
    PANEL_OK,
    PANEL_SAVE,
    PANEL_DONTSAVE,
    PANEL_DISCARD,
    PANEL_REVIEW,
    PANEL_COLOR,
    PANEL_PATHS,
    PANEL_UNKNOWN,
};

struct panel_answer {
    int kind;
    int count;
    char **paths;
    uint16_t rgb[3];
    char *text;
};

struct panel_waiter {
    const char *kind;
    int done;
    struct panel_answer answer;
    void (*answered)(struct panel_waiter *w);
    void *context;
    struct panel_waiter *next;
};

int panel_parse(const char *text, struct panel_answer *out);
int panel_take(const char *kind, struct panel_answer *out);
int panel_next(const char *kind, struct panel_answer *out, void (*pump)(double wait));
void panel_free(struct panel_answer *a);
void panel_unfit(const char *kind, const struct panel_answer *a);
void panel_waiter_add(struct panel_waiter *w);
void panel_waiter_remove(struct panel_waiter *w);
int panel_script_pending(void);
int s32_panel_script(const char *answer);
int s32_input_script_pending(const char *action);
void s32_input_script_poll(void);

#endif
