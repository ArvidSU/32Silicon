#ifndef S32_CARBON_DIALOGS_H
#define S32_CARBON_DIALOGS_H

#include "bridge.h"

#define DG(name, ...)                                                                                                 \
    ({                                                                                                                \
        static uint32_t fn_;                                                                                          \
        static const char *nm_;                                                                                       \
        const char *n_ = (name);                                                                                      \
        if (!fn_ || nm_ != n_) fn_ = bridge_lookup(nm_ = n_);                                                         \
        uint32_t a_[] = {__VA_ARGS__};                                                                                \
        fn_ ? (uint32_t)cpu_call(fn_, a_, (unsigned)(sizeof(a_) / sizeof(a_[0]))) : 0u;                               \
    })
#define DG0(name)                                                                                                     \
    ({                                                                                                                \
        static uint32_t fn_;                                                                                          \
        if (!fn_) fn_ = bridge_lookup(name);                                                                          \
        fn_ ? (uint32_t)cpu_call(fn_, NULL, 0) : 0u;                                                                  \
    })

static inline uint32_t dg_rect(const int16_t r[4]) { return gmemdup(r, 8); }
static inline uint32_t dg_point(int16_t v, int16_t h) { return (uint32_t)(uint16_t)v | (uint32_t)(uint16_t)h << 16; }

enum {
    TE_DEST = 0,
    TE_VIEW = 8,
    TE_SELRECT = 16,
    TE_LINEHEIGHT = 24,
    TE_ASCENT = 26,
    TE_SELPOINT = 28,
    TE_SELSTART = 32,
    TE_SELEND = 34,
    TE_ACTIVE = 36,
    TE_WORDBREAK = 38,
    TE_CLICKLOOP = 42,
    TE_CLICKTIME = 46,
    TE_CLICKLOC = 50,
    TE_CARETTIME = 52,
    TE_CARETSTATE = 56,
    TE_JUST = 58,
    TE_LENGTH = 60,
    TE_HTEXT = 62,
    TE_DISPATCH = 66,
    TE_CLIKSTUFF = 70,
    TE_CRONLY = 72,
    TE_TXFONT = 74,
    TE_TXFACE = 76,
    TE_TXMODE = 78,
    TE_TXSIZE = 80,
    TE_INPORT = 82,
    TE_HIGHHOOK = 86,
    TE_CARETHOOK = 90,
    TE_NLINES = 94,
    TE_LINESTARTS = 96,
};

uint32_t te_new_record(uint32_t port, const int16_t dest[4], const int16_t view[4], int styled);
void te_dispose(uint32_t te);
int te_valid(uint32_t te);
void te_set_text(uint32_t te, const uint8_t *bytes, int32_t length);
void te_set_select(uint32_t te, int32_t start, int32_t end);
void te_key(uint32_t te, uint8_t ch);
void te_click(uint32_t te, int16_t v, int16_t h, int extend);
void te_activate(uint32_t te, int on);
void te_idle(uint32_t te);
void te_update(uint32_t te, const int16_t r[4]);
void te_cut(uint32_t te);
void te_copy(uint32_t te);
void te_paste(uint32_t te);
void te_delete(uint32_t te);
void te_set_rects(uint32_t te, const int16_t dest[4], const int16_t view[4]);
void te_set_font(uint32_t te, int16_t font, int16_t face, int16_t size);
int32_t te_text_height(uint32_t te);
int32_t te_wrapped_height(uint32_t port, const uint8_t *text, int32_t n, int16_t width, int16_t font, int16_t face,
                          int16_t size);
uint32_t te_control_handle(uint32_t control);
void te_set_tsmte_hooks(uint32_t te, uint32_t *pre, uint32_t *post, int which);
void te_tsmte_procs(uint32_t te, uint32_t *pre, uint32_t *post);
void te_replace_range(uint32_t te, int32_t start, int32_t end, const uint8_t *bytes, int32_t n);
void te_sel_view(uint32_t te);
void te_redraw_selection(uint32_t te);
int32_t te_length(uint32_t te);
uint32_t te_text_handle(uint32_t te);
struct hiobject;
void te_set_classic_keys(int (*fn)(struct hiobject *v));
void te_set_click_hook(int (*hook)(uint32_t te, int16_t v, int16_t h));

uint32_t dlg_tsm_doc(uint32_t window, int set, uint32_t value);
uint32_t dlg_tsm_rec(uint32_t window, int set, uint32_t value);
int dlg_is_tsmte(uint32_t window);
uint32_t dlg_text_te(uint32_t window);
void dlg_set_tsm_hook(void (*hook)(uint32_t window));
int dlg_exists(uint32_t window);
void bridge_carbon_lists_register(void);
void bridge_carbon_tsm_register(void);

#endif
