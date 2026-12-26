#import "carbon_controls.h"

#include "carbon_dialogs.h"
#include "fonts.h"
#include "icon_internal.h"
#include "../log.h"

#include <math.h>

enum {
    L_VIEW = 0,
    L_PORT = 8,
    L_INDENT = 12,
    L_CELLSIZE = 16,
    L_VISIBLE = 20,
    L_VSCROLL = 28,
    L_HSCROLL = 32,
    L_SELFLAGS = 36,
    L_ACTIVE = 37,
    L_RESERVED = 38,
    L_FLAGS = 39,
    L_CLIKTIME = 40,
    L_CLIKLOC = 44,
    L_MOUSELOC = 48,
    L_CLICKLOOP = 52,
    L_LASTCLICK = 56,
    L_REFCON = 60,
    L_DEFPROC = 64,
    L_USERHANDLE = 68,
    L_DATABOUNDS = 72,
    L_CELLS = 80,
    L_MAXINDEX = 84,
    L_CELLARRAY = 86,
};

enum { LM_INIT = 0, LM_DRAW = 1, LM_HILITE = 2, LM_CLOSE = 3 };
enum { F_HAUTO = 1, F_VAUTO = 2, F_DRAWOFF = 8 };
enum { S_ONLYONE = -128, S_EXTENDDRAG = 64, S_NODISJOINT = 32, S_NOEXTEND = 16, S_NORECT = 8, S_USESENSE = 4,
       S_NONILHILITE = 2 };
enum { DEF_TEXT = 1, DEF_ICON = 2, DEF_USER = 0 };
enum { MAX_DATA = 32000 };

struct lhost {
    uint32_t list;
    int def_kind;
    uint32_t def_proc;
    struct lhost *next;
};

struct reg {
    int16_t id;
    uint32_t proc;
    struct reg *next;
};

static struct lhost *lists;
static struct reg *regs;
static uint32_t action_cb, text_ldef_cb, icon_ldef_cb;

static struct lhost *lhost_of(uint32_t l)
{
    for (struct lhost *h = lists; h; h = h->next) {
        if (h->list == l) return h;
    }
    return NULL;
}

static int valid(uint32_t l) { return l && lhost_of(l) && gr32(l); }

static uint32_t LP(uint32_t l) { return gr32(l); }
static int16_t R16(uint32_t l, uint32_t off) { return (int16_t)gr16(LP(l) + off); }
static void W16(uint32_t l, uint32_t off, int32_t v) { gw16(LP(l) + off, (uint16_t)v); }
static uint32_t RL(uint32_t l, uint32_t off) { return gr32(LP(l) + off); }
static void WL(uint32_t l, uint32_t off, uint32_t v) { gw32(LP(l) + off, v); }
static uint8_t R8(uint32_t l, uint32_t off) { return gr8(LP(l) + off); }
static void W8(uint32_t l, uint32_t off, uint8_t v) { gw8(LP(l) + off, v); }
static void rrect(uint32_t l, uint32_t off, int16_t r[4]) { memcpy(r, g2h(LP(l) + off), 8); }
static void wrect(uint32_t l, uint32_t off, const int16_t r[4]) { memcpy(g2h(LP(l) + off), r, 8); }

static int rows(uint32_t l) { return R16(l, L_DATABOUNDS + 4) - R16(l, L_DATABOUNDS); }
static int cols(uint32_t l) { return R16(l, L_DATABOUNDS + 6) - R16(l, L_DATABOUNDS + 2); }
static int ncells(uint32_t l)
{
    int r = rows(l), c = cols(l);
    return r > 0 && c > 0 ? r * c : 0;
}

static int cell_valid(uint32_t l, int16_t v, int16_t h)
{
    int16_t b[4];
    rrect(l, L_DATABOUNDS, b);
    return h >= b[1] && h < b[3] && v >= b[0] && v < b[2];
}

static int cell_index(uint32_t l, int16_t v, int16_t h)
{
    return (v - R16(l, L_DATABOUNDS)) * cols(l) + (h - R16(l, L_DATABOUNDS + 2));
}

static uint16_t entry(uint32_t l, int k) { return gr16(LP(l) + L_CELLARRAY + 2 * (uint32_t)k); }
static void set_entry(uint32_t l, int k, uint16_t v) { gw16(LP(l) + L_CELLARRAY + 2 * (uint32_t)k, v); }

static int cell_offset(uint32_t l, int k) { return entry(l, k) & 0x7FFF; }
static int cell_length(uint32_t l, int k) { return (entry(l, k + 1) & 0x7FFF) - (entry(l, k) & 0x7FFF); }
static int cell_selected(uint32_t l, int k) { return (entry(l, k) & 0x8000) != 0; }

static int total_data(uint32_t l)
{
    int n = ncells(l);
    return entry(l, n) & 0x7FFF;
}

struct cellbuf {
    int n;
    uint8_t **data;
    int *len;
    int *sel;
};

static void cells_load(uint32_t l, struct cellbuf *b)
{
    int n = ncells(l);
    b->n = n;
    b->data = calloc((size_t)(n ? n : 1), sizeof(uint8_t *));
    b->len = calloc((size_t)(n ? n : 1), sizeof(int));
    b->sel = calloc((size_t)(n ? n : 1), sizeof(int));
    uint32_t ch = RL(l, L_CELLS);
    uint32_t base = ch ? gr32(ch) : 0;
    for (int k = 0; k < n; ++k) {
        b->len[k] = cell_length(l, k);
        b->sel[k] = cell_selected(l, k);
        if (b->len[k] > 0 && base) {
            b->data[k] = malloc((size_t)b->len[k]);
            memcpy(b->data[k], g2h(base + (uint32_t)cell_offset(l, k)), (size_t)b->len[k]);
        }
    }
}

static void cells_free(struct cellbuf *b)
{
    for (int k = 0; k < b->n; ++k) free(b->data[k]);
    free(b->data);
    free(b->len);
    free(b->sel);
}

static void cells_store(uint32_t l, struct cellbuf *b)
{
    int total = 0;
    for (int k = 0; k < b->n; ++k) total += b->len[k];
    s32_handle_resize(l, L_CELLARRAY + 2 * ((uint32_t)b->n + 1));
    uint32_t ch = RL(l, L_CELLS);
    s32_handle_resize(ch, (uint32_t)total);
    uint32_t base = gr32(ch);
    int at = 0;
    for (int k = 0; k < b->n; ++k) {
        set_entry(l, k, (uint16_t)(at | (b->sel[k] ? 0x8000 : 0)));
        if (b->len[k] > 0) memcpy(g2h(base + (uint32_t)at), b->data[k], (size_t)b->len[k]);
        at += b->len[k];
    }
    set_entry(l, b->n, (uint16_t)at);
    W16(l, L_MAXINDEX, 2 * b->n);
}

static int drawing(uint32_t l)
{
    if (R8(l, L_FLAGS) & F_DRAWOFF) return 0;
    uint32_t port = RL(l, L_PORT);
    if (!ctl_port_valid(port)) return 0;
    uint32_t w = s32_window_for_port(port);
    if (!w) return 1;
    struct cwindow *cw = carbon_window(w);
    return cw && cw->visible && !cw->disposed;
}

static void cell_rect(uint32_t l, int16_t v, int16_t h, int16_t out[4])
{
    int16_t view[4], vis[4];
    rrect(l, L_VIEW, view);
    rrect(l, L_VISIBLE, vis);
    int16_t cv = R16(l, L_CELLSIZE), chh = R16(l, L_CELLSIZE + 2);
    out[0] = (int16_t)(view[0] + (v - vis[0]) * cv);
    out[1] = (int16_t)(view[1] + (h - vis[1]) * chh);
    out[2] = (int16_t)(out[0] + cv);
    out[3] = (int16_t)(out[1] + chh);
}

static void call_ldef(uint32_t l, int16_t message, int selected, const int16_t r[4], int16_t v, int16_t h, int offset,
                      int len)
{
    struct lhost *lh = lhost_of(l);
    if (!lh) return;
    uint32_t proc = lh->def_kind == DEF_USER ? lh->def_proc : lh->def_kind == DEF_ICON ? icon_ldef_cb : text_ldef_cb;
    if (!proc) return;
    uint32_t rect = gcalloc(1, 8);
    if (r) memcpy(g2h(rect), r, 8);
    uint32_t args[7] = {(uint32_t)(int32_t)message, (uint32_t)(selected != 0), rect, dg_point(v, h),
                        (uint32_t)(int32_t)(int16_t)offset, (uint32_t)(int32_t)(int16_t)len, l};
    cpu_call(proc, args, 7);
    gfree(rect);
}

static void with_list_port(uint32_t l, uint32_t *saved, struct qrgn **clip, const int16_t r[4])
{
    *saved = ctl_current_port();
    uint32_t port = RL(l, L_PORT);
    ctl_set_current_port(port);
    *clip = wm_rgn_new();
    ctl_port_get_clip(port, *clip);
    if (r) {
        struct qrgn *c = wm_rgn_new();
        wm_rgn_copy(c, *clip);
        int16_t view[4];
        rrect(l, L_VIEW, view);
        wm_rgn_sect_rect(c, view);
        wm_rgn_sect_rect(c, r);
        ctl_port_set_clip(port, c);
        wm_rgn_free(c);
    }
}

static void end_list_port(uint32_t l, uint32_t saved, struct qrgn *clip)
{
    ctl_port_set_clip(RL(l, L_PORT), clip);
    wm_rgn_free(clip);
    ctl_set_current_port(saved);
}

static int cell_visible(uint32_t l, int16_t v, int16_t h)
{
    int16_t vis[4];
    rrect(l, L_VISIBLE, vis);
    return v >= vis[0] && v < vis[2] && h >= vis[1] && h < vis[3];
}

static void draw_cell(uint32_t l, int16_t v, int16_t h, int16_t message)
{
    if (!cell_valid(l, v, h) || !drawing(l) || !cell_visible(l, v, h)) return;
    int16_t r[4];
    cell_rect(l, v, h, r);
    int k = cell_index(l, v, h);
    uint32_t saved;
    struct qrgn *clip;
    with_list_port(l, &saved, &clip, r);
    int sel = cell_selected(l, k);
    if (message == LM_HILITE && !R8(l, L_ACTIVE)) sel = 0;
    call_ldef(l, message, sel, r, v, h, cell_offset(l, k), cell_length(l, k));
    if (valid(l)) end_list_port(l, saved, clip);
    else {
        wm_rgn_free(clip);
        ctl_set_current_port(saved);
    }
}

static void draw_visible(uint32_t l, const struct qrgn *area)
{
    if (!drawing(l)) return;
    int16_t vis[4];
    rrect(l, L_VISIBLE, vis);
    for (int16_t v = vis[0]; v < vis[2]; ++v) {
        for (int16_t h = vis[1]; h < vis[3]; ++h) {
            if (area) {
                int16_t r[4];
                cell_rect(l, v, h, r);
                struct qrgn *t = wm_rgn_new();
                wm_rgn_copy(t, area);
                wm_rgn_sect_rect(t, r);
                int meets = !wm_rgn_empty(t);
                wm_rgn_free(t);
                if (!meets) continue;
            }
            draw_cell(l, v, h, LM_DRAW);
            if (!valid(l)) return;
        }
    }
}

static void compute_visible(uint32_t l)
{
    int16_t view[4], vis[4], b[4];
    rrect(l, L_VIEW, view);
    rrect(l, L_VISIBLE, vis);
    rrect(l, L_DATABOUNDS, b);
    int16_t cv = R16(l, L_CELLSIZE), ch = R16(l, L_CELLSIZE + 2);
    int across = ch > 0 ? (view[3] - view[1] + ch - 1) / ch : 0;
    int down = cv > 0 ? (view[2] - view[0] + cv - 1) / cv : 0;
    if (vis[1] < b[1]) vis[1] = b[1];
    if (vis[0] < b[0]) vis[0] = b[0];
    vis[3] = (int16_t)(vis[1] + across);
    vis[2] = (int16_t)(vis[0] + down);
    wrect(l, L_VISIBLE, vis);
}

static int fit_rows(uint32_t l)
{
    int16_t view[4];
    rrect(l, L_VIEW, view);
    int16_t cv = R16(l, L_CELLSIZE);
    return cv > 0 ? (view[2] - view[0]) / cv : 0;
}

static int fit_cols(uint32_t l)
{
    int16_t view[4];
    rrect(l, L_VIEW, view);
    int16_t ch = R16(l, L_CELLSIZE + 2);
    return ch > 0 ? (view[3] - view[1]) / ch : 0;
}

static void update_bars(uint32_t l)
{
    int16_t vis[4], b[4];
    rrect(l, L_VISIBLE, vis);
    rrect(l, L_DATABOUNDS, b);
    uint32_t vs = RL(l, L_VSCROLL), hs = RL(l, L_HSCROLL);
    if (vs) {
        int max = rows(l) - fit_rows(l);
        if (max < 0) max = 0;
        DG("_SetControl32BitMaximum", vs, (uint32_t)max);
        DG("_SetControlViewSize", vs, (uint32_t)(vis[2] - vis[0] + 1));
        DG("_SetControl32BitValue", vs, (uint32_t)(vis[0] - b[0]));
    }
    if (hs) {
        int max = cols(l) - fit_cols(l);
        if (max < 0) max = 0;
        DG("_SetControl32BitMaximum", hs, (uint32_t)max);
        DG("_SetControlViewSize", hs, (uint32_t)(vis[3] - vis[1] + 1));
        DG("_SetControl32BitValue", hs, (uint32_t)(vis[1] - b[1]));
    }
}

static void pin_visible(uint32_t l)
{
    int16_t vis[4], b[4];
    rrect(l, L_VISIBLE, vis);
    rrect(l, L_DATABOUNDS, b);
    int maxtop = b[2] - fit_rows(l), maxleft = b[3] - fit_cols(l);
    if (maxtop < b[0]) maxtop = b[0];
    if (maxleft < b[1]) maxleft = b[1];
    if (vis[0] > maxtop) vis[0] = (int16_t)maxtop;
    if (vis[1] > maxleft) vis[1] = (int16_t)maxleft;
    if (vis[0] < b[0]) vis[0] = b[0];
    if (vis[1] < b[1]) vis[1] = b[1];
    wrect(l, L_VISIBLE, vis);
    compute_visible(l);
}

static void erase_view(uint32_t l)
{
    if (!drawing(l)) return;
    int16_t view[4];
    rrect(l, L_VIEW, view);
    uint32_t saved;
    struct qrgn *clip;
    with_list_port(l, &saved, &clip, view);
    uint32_t g = dg_rect(view);
    DG("_EraseRect", g);
    gfree(g);
    end_list_port(l, saved, clip);
}

static void redraw_all(uint32_t l)
{
    if (!drawing(l)) return;
    erase_view(l);
    draw_visible(l, NULL);
}

static void scroll_to(uint32_t l, int top, int left)
{
    int16_t vis[4], b[4];
    rrect(l, L_VISIBLE, vis);
    rrect(l, L_DATABOUNDS, b);
    int maxtop = b[2] - fit_rows(l), maxleft = b[3] - fit_cols(l);
    if (maxtop < b[0]) maxtop = b[0];
    if (maxleft < b[1]) maxleft = b[1];
    if (top > maxtop) top = maxtop;
    if (left > maxleft) left = maxleft;
    if (top < b[0]) top = b[0];
    if (left < b[1]) left = b[1];
    int dv = top - vis[0], dh = left - vis[1];
    if (!dv && !dh) return;
    vis[0] = (int16_t)top;
    vis[1] = (int16_t)left;
    wrect(l, L_VISIBLE, vis);
    compute_visible(l);
    update_bars(l);
    if (!drawing(l)) return;
    int16_t view[4];
    rrect(l, L_VIEW, view);
    uint32_t saved;
    struct qrgn *clip;
    with_list_port(l, &saved, &clip, view);
    uint32_t rgn = DG0("_NewRgn"), g = dg_rect(view);
    DG("_ScrollRect", g, (uint32_t)(-dh * R16(l, L_CELLSIZE + 2)), (uint32_t)(-dv * R16(l, L_CELLSIZE)), rgn);
    gfree(g);
    struct qrgn *exposed = wm_rgn_new();
    wm_rgn_read(rgn, exposed);
    DG("_DisposeRgn", rgn);
    end_list_port(l, saved, clip);
    draw_visible(l, exposed);
    wm_rgn_free(exposed);
}

static void set_select(uint32_t l, int16_t v, int16_t h, int on, int draw)
{
    if (!cell_valid(l, v, h)) return;
    int k = cell_index(l, v, h);
    if (cell_selected(l, k) == (on != 0)) return;
    set_entry(l, k, (uint16_t)((entry(l, k) & 0x7FFF) | (on ? 0x8000 : 0)));
    if (draw) draw_cell(l, v, h, LM_HILITE);
}

static uint32_t make_bar(uint32_t window, const int16_t r[4], uint32_t l)
{
    uint32_t g = dg_rect(r), slot = gcalloc(1, 4);
    DG("_CreateScrollBarControl", window, g, 0, 0, 0, 0, 1, action_cb, slot);
    uint32_t c = gr32(slot);
    gfree(g);
    gfree(slot);
    if (c) DG("_SetControlReference", c, l);
    return c;
}

static void ensure_callbacks(void);

static int16_t font_height(int16_t font, int16_t face, int16_t size)
{
    int intrinsic = 0, want = face & (bold | italic);
    CTFontRef f = s32_font_create(s32_font_for_family(font, want, &intrinsic), size > 0 ? size : 12, 0);
    if (!f) return 0;
    double h = CTFontGetAscent(f) + CTFontGetDescent(f);
    CFRelease(f);
    return (int16_t)ceil(h - 0.001);
}

static uint32_t new_list(const int16_t view[4], const int16_t bounds[4], int16_t cv, int16_t ch, int def_kind, uint32_t def_proc,
                         uint32_t window, int draw, int horiz, int vert)
{
    ensure_callbacks();
    struct cwindow *w = carbon_window(window);
    if (!w) return 0;
    uint32_t port = w->port;
    if (cv <= 0) {
        int16_t font, face, size, mode;
        ctl_port_text(port, &font, &face, &size, &mode);
        cv = font_height(font, face, size);
    }
    if (ch <= 0) {
        int ncol = bounds[3] - bounds[1];
        ch = (int16_t)(ncol > 0 ? (view[3] - view[1]) / ncol : view[3] - view[1]);
    }
    int n = (bounds[2] - bounds[0]) * (bounds[3] - bounds[1]);
    if (bounds[2] <= bounds[0] || bounds[3] <= bounds[1]) n = 0;
    uint32_t l = s32_handle_new(L_CELLARRAY + 2 * ((uint32_t)n + 1), 1);
    if (!l) return 0;
    struct lhost *lh = calloc(1, sizeof(*lh));
    lh->list = l;
    lh->def_kind = def_kind;
    lh->def_proc = def_proc;
    lh->next = lists;
    lists = lh;
    wrect(l, L_VIEW, view);
    WL(l, L_PORT, port);
    W16(l, L_CELLSIZE, cv);
    W16(l, L_CELLSIZE + 2, ch);
    wrect(l, L_DATABOUNDS, bounds);
    int16_t vis[4] = {bounds[0], bounds[1], bounds[0], bounds[1]};
    wrect(l, L_VISIBLE, vis);
    W8(l, L_ACTIVE, 1);
    W16(l, L_LASTCLICK, -1);
    W16(l, L_LASTCLICK + 2, -1);
    WL(l, L_CELLS, s32_handle_new(0, 1));
    W16(l, L_MAXINDEX, 2 * n);
    uint8_t flags = 0;
    if (vert) {
        int16_t r[4] = {(int16_t)(view[0] - 1), view[3], (int16_t)(view[2] + 1), (int16_t)(view[3] + 16)};
        WL(l, L_VSCROLL, make_bar(window, r, l));
        flags |= F_VAUTO;
    }
    if (horiz) {
        int16_t r[4] = {view[2], (int16_t)(view[1] - 1), (int16_t)(view[2] + 16), (int16_t)(view[3] + 1)};
        WL(l, L_HSCROLL, make_bar(window, r, l));
        flags |= F_HAUTO;
    }
    if (!draw) flags |= F_DRAWOFF;
    W8(l, L_FLAGS, flags);
    compute_visible(l);
    uint32_t saved = ctl_current_port();
    ctl_set_current_port(port);
    call_ldef(l, LM_INIT, 0, NULL, 0, 0, 0, 0);
    ctl_set_current_port(saved);
    if (!valid(l)) return 0;
    if (draw) draw_visible(l, NULL);
    return l;
}

static uint32_t registered(int16_t id)
{
    for (struct reg *r = regs; r; r = r->next) {
        if (r->id == id) return r->proc;
    }
    return 0;
}

BRIDGE(b_LNew)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    int16_t view[4], bounds[4];
    memcpy(view, AP(c, 0), 8);
    memcpy(bounds, AP(c, 1), 8);
    int16_t proc = (int16_t)A(c, 3);
    uint32_t user = proc ? registered(proc) : 0;
    int kind = user ? DEF_USER : DEF_TEXT;
    R32(c, new_list(view, bounds, (int16_t)(A(c, 2) & 0xFFFF), (int16_t)(A(c, 2) >> 16), kind, user, A(c, 4), (uint8_t)A(c, 5),
                    (uint8_t)A(c, 7), (uint8_t)A(c, 8)));
}

BRIDGE(b_CreateCustomList)
{
    uint32_t out = A(c, 9);
    if (out) gw32(out, 0);
    uint32_t spec = A(c, 3);
    if (!A(c, 0) || !A(c, 1) || !spec) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t type = gr32(spec);
    int kind = type == 0 ? DEF_USER : type == 1 ? DEF_TEXT : type == 2 ? DEF_ICON : -1;
    if (kind < 0 || (kind == DEF_USER && !gr32(spec + 4))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t view[4], bounds[4];
    memcpy(view, AP(c, 0), 8);
    memcpy(bounds, AP(c, 1), 8);
    uint32_t l = new_list(view, bounds, (int16_t)(A(c, 2) & 0xFFFF), (int16_t)(A(c, 2) >> 16), kind, gr32(spec + 4), A(c, 4),
                          (uint8_t)A(c, 5), (uint8_t)A(c, 7), (uint8_t)A(c, 8));
    if (out) gw32(out, l);
    R32(c, l ? noErr : (uint32_t)memFullErr);
}

BRIDGE(b_LDispose)
{
    uint32_t l = A(c, 0);
    if (!valid(l)) return;
    uint32_t saved = ctl_current_port();
    ctl_set_current_port(RL(l, L_PORT));
    call_ldef(l, LM_CLOSE, 0, NULL, 0, 0, 0, 0);
    ctl_set_current_port(saved);
    if (!valid(l)) return;
    if (RL(l, L_VSCROLL)) DG("_DisposeControl", RL(l, L_VSCROLL));
    if (RL(l, L_HSCROLL)) DG("_DisposeControl", RL(l, L_HSCROLL));
    if (RL(l, L_CELLS)) s32_handle_dispose(RL(l, L_CELLS));
    for (struct lhost **link = &lists; *link; link = &(*link)->next) {
        if ((*link)->list == l) {
            struct lhost *h = *link;
            *link = h->next;
            free(h);
            break;
        }
    }
    s32_handle_dispose(l);
}

BRIDGE(b_RegisterListDefinition)
{
    int16_t id = (int16_t)A(c, 0);
    uint32_t spec = A(c, 1);
    for (struct reg **link = &regs; *link; link = &(*link)->next) {
        if ((*link)->id == id) {
            struct reg *r = *link;
            *link = r->next;
            free(r);
            break;
        }
    }
    if (!spec) {
        R32(c, noErr);
        return;
    }
    if (gr32(spec) != 0 || !gr32(spec + 4)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct reg *r = calloc(1, sizeof(*r));
    r->id = id;
    r->proc = gr32(spec + 4);
    r->next = regs;
    regs = r;
    R32(c, noErr);
}

static void change_cell(uint32_t l, int16_t v, int16_t h, const uint8_t *bytes, int n, int append)
{
    if (!cell_valid(l, v, h)) return;
    int k = cell_index(l, v, h);
    int old = cell_length(l, k);
    int now = append ? old + n : n;
    if (total_data(l) - old + now > MAX_DATA) return;
    struct cellbuf b;
    cells_load(l, &b);
    uint8_t *d = malloc((size_t)(now ? now : 1));
    if (append && old) memcpy(d, b.data[k], (size_t)old);
    if (n) memcpy(d + (append ? old : 0), bytes, (size_t)n);
    free(b.data[k]);
    b.data[k] = d;
    b.len[k] = now;
    cells_store(l, &b);
    cells_free(&b);
    if (drawing(l) && cell_visible(l, v, h)) {
        int16_t r[4];
        cell_rect(l, v, h, r);
        draw_cell(l, v, h, LM_DRAW);
    }
}

static uint8_t *copy_in(uint32_t p, int n)
{
    uint8_t *b = malloc((size_t)(n > 0 ? n : 1));
    if (n > 0 && p) memcpy(b, g2h(p), (size_t)n);
    return b;
}

BRIDGE(b_LSetCell)
{
    uint32_t l = A(c, 3);
    if (!valid(l)) return;
    int n = (int16_t)A(c, 1);
    if (n < 0) n = 0;
    uint8_t *b = copy_in(A(c, 0), n);
    change_cell(l, (int16_t)(A(c, 2) & 0xFFFF), (int16_t)(A(c, 2) >> 16), b, A(c, 0) ? n : 0, 0);
    free(b);
}

BRIDGE(b_LAddToCell)
{
    uint32_t l = A(c, 3);
    if (!valid(l)) return;
    int n = (int16_t)A(c, 1);
    if (n < 0) n = 0;
    uint8_t *b = copy_in(A(c, 0), n);
    change_cell(l, (int16_t)(A(c, 2) & 0xFFFF), (int16_t)(A(c, 2) >> 16), b, A(c, 0) ? n : 0, 1);
    free(b);
}

BRIDGE(b_LClrCell)
{
    uint32_t l = A(c, 1);
    if (valid(l)) change_cell(l, (int16_t)(A(c, 0) & 0xFFFF), (int16_t)(A(c, 0) >> 16), NULL, 0, 0);
}

BRIDGE(b_LGetCell)
{
    uint32_t buf = A(c, 0), lenp = A(c, 1), l = A(c, 3);
    int16_t v = (int16_t)(A(c, 2) & 0xFFFF), h = (int16_t)(A(c, 2) >> 16);
    if (!lenp) return;
    if (!valid(l) || !cell_valid(l, v, h)) {
        gw16(lenp, 0);
        return;
    }
    int k = cell_index(l, v, h);
    int have = cell_length(l, k), want = (int16_t)gr16(lenp);
    int n = have < want ? have : want;
    if (n < 0) n = 0;
    uint32_t ch = RL(l, L_CELLS);
    if (n && buf && ch && gr32(ch)) memcpy(g2h(buf), g2h(gr32(ch) + (uint32_t)cell_offset(l, k)), (size_t)n);
    if (have < want) gw16(lenp, (uint16_t)have);
}

BRIDGE(b_LGetCellDataLocation)
{
    uint32_t op = A(c, 0), lp = A(c, 1), l = A(c, 3);
    int16_t v = (int16_t)(A(c, 2) & 0xFFFF), h = (int16_t)(A(c, 2) >> 16);
    int ok = valid(l) && cell_valid(l, v, h);
    int k = ok ? cell_index(l, v, h) : 0;
    if (op) gw16(op, (uint16_t)(ok ? cell_offset(l, k) : -1));
    if (lp) gw16(lp, (uint16_t)(ok ? cell_length(l, k) : -1));
}

static void reshape(uint32_t l, int axis, int at, int count, int insert)
{
    struct cellbuf b;
    cells_load(l, &b);
    int r = rows(l), cl = cols(l);
    int nr = r, nc = cl;
    if (axis == 0) nr = insert ? r + count : r - count;
    else nc = insert ? cl + count : cl - count;
    if (nr < 0) nr = 0;
    if (nc < 0) nc = 0;
    int nn = nr > 0 && nc > 0 ? nr * nc : 0;
    struct cellbuf o = {nn, calloc((size_t)(nn ? nn : 1), sizeof(uint8_t *)), calloc((size_t)(nn ? nn : 1), sizeof(int)),
                        calloc((size_t)(nn ? nn : 1), sizeof(int))};
    for (int v = 0; v < nr; ++v) {
        for (int h = 0; h < nc; ++h) {
            int sv = v, sh = h;
            if (axis == 0) {
                if (insert) {
                    if (v >= at && v < at + count) continue;
                    if (v >= at + count) sv = v - count;
                } else if (v >= at) {
                    sv = v + count;
                }
            } else {
                if (insert) {
                    if (h >= at && h < at + count) continue;
                    if (h >= at + count) sh = h - count;
                } else if (h >= at) {
                    sh = h + count;
                }
            }
            if (sv < 0 || sv >= r || sh < 0 || sh >= cl) continue;
            int from = sv * cl + sh, to = v * nc + h;
            o.data[to] = b.data[from];
            b.data[from] = NULL;
            o.len[to] = b.len[from];
            o.sel[to] = b.sel[from];
        }
    }
    cells_free(&b);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (axis == 0) db[2] = (int16_t)(db[0] + nr);
    else db[3] = (int16_t)(db[1] + nc);
    wrect(l, L_DATABOUNDS, db);
    cells_store(l, &o);
    cells_free(&o);
    pin_visible(l);
    update_bars(l);
    redraw_all(l);
}

BRIDGE(b_LAddRow)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) {
        R32(c, 0);
        return;
    }
    int count = (int16_t)A(c, 0), row = (int16_t)A(c, 1);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (row < db[0] || row >= db[2]) row = db[2];
    if (count > 0) reshape(l, 0, row - db[0], count, 1);
    else update_bars(l);
    R32(c, (uint32_t)row);
}

BRIDGE(b_LAddColumn)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) {
        R32(c, 0);
        return;
    }
    int count = (int16_t)A(c, 0), col = (int16_t)A(c, 1);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (col < db[1] || col >= db[3]) col = db[3];
    if (count > 0) reshape(l, 1, col - db[1], count, 1);
    else update_bars(l);
    R32(c, (uint32_t)col);
}

BRIDGE(b_LDelRow)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) return;
    int count = (int16_t)A(c, 0), row = (int16_t)A(c, 1);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (count == 0) {
        reshape(l, 0, 0, rows(l), 0);
        return;
    }
    if (row < db[0] || row >= db[2] || count < 0) return;
    if (row + count > db[2]) count = db[2] - row;
    reshape(l, 0, row - db[0], count, 0);
}

BRIDGE(b_LDelColumn)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) return;
    int count = (int16_t)A(c, 0), col = (int16_t)A(c, 1);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (count == 0) {
        reshape(l, 1, 0, cols(l), 0);
        return;
    }
    if (col < db[1] || col >= db[3] || count < 0) return;
    if (col + count > db[3]) count = db[3] - col;
    reshape(l, 1, col - db[1], count, 0);
}

BRIDGE(b_LSetSelect)
{
    uint32_t l = A(c, 2);
    if (valid(l)) set_select(l, (int16_t)(A(c, 1) & 0xFFFF), (int16_t)(A(c, 1) >> 16), (uint8_t)A(c, 0), 1);
}

static int next_selected(uint32_t l, int16_t *v, int16_t *h)
{
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    int16_t sv = *v, sh = *h;
    if (sv < db[0]) sv = db[0], sh = db[1];
    if (sh < db[1]) sh = db[1];
    for (int16_t r = sv; r < db[2]; ++r) {
        for (int16_t col = r == sv ? sh : db[1]; col < db[3]; ++col) {
            if (cell_selected(l, cell_index(l, r, col))) {
                *v = r;
                *h = col;
                return 1;
            }
        }
    }
    return 0;
}

BRIDGE(b_LGetSelect)
{
    uint32_t cp = A(c, 1), l = A(c, 2);
    if (!valid(l) || !cp) {
        R32(c, 0);
        return;
    }
    int16_t v = (int16_t)gr16(cp), h = (int16_t)gr16(cp + 2);
    if (!(uint8_t)A(c, 0)) {
        R32(c, cell_valid(l, v, h) && cell_selected(l, cell_index(l, v, h)));
        return;
    }
    int found = next_selected(l, &v, &h);
    if (found) {
        gw16(cp, (uint16_t)v);
        gw16(cp + 2, (uint16_t)h);
    }
    R32(c, (uint32_t)found);
}

BRIDGE(b_LNextCell)
{
    int hn = (uint8_t)A(c, 0), vn = (uint8_t)A(c, 1);
    uint32_t cp = A(c, 2), l = A(c, 3);
    if (!valid(l) || !cp || (!hn && !vn)) {
        R32(c, 0);
        return;
    }
    int16_t v = (int16_t)gr16(cp), h = (int16_t)gr16(cp + 2);
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    if (hn && vn) {
        if (h + 1 < db[3]) ++h;
        else {
            h = db[1];
            ++v;
        }
    } else if (hn) {
        ++h;
    } else {
        ++v;
    }
    if (!cell_valid(l, v, h)) {
        R32(c, 0);
        return;
    }
    gw16(cp, (uint16_t)v);
    gw16(cp + 2, (uint16_t)h);
    R32(c, 1);
}

BRIDGE(b_LLastClick)
{
    uint32_t l = A(c, 0);
    R32(c, valid(l) ? RL(l, L_LASTCLICK) : dg_point(-1, -1));
}

BRIDGE(b_LRect)
{
    uint32_t out = A(c, 0), l = A(c, 2);
    int16_t v = (int16_t)(A(c, 1) & 0xFFFF), h = (int16_t)(A(c, 1) >> 16);
    int16_t r[4] = {0, 0, 0, 0};
    if (valid(l)) cell_rect(l, v, h, r);
    if (out) memcpy(g2h(out), r, 8);
}

BRIDGE(b_LActivate)
{
    uint32_t l = A(c, 1);
    if (!valid(l)) return;
    int on = (uint8_t)A(c, 0) != 0;
    int was = R8(l, L_ACTIVE) != 0;
    W8(l, L_ACTIVE, (uint8_t)on);
    if (RL(l, L_VSCROLL)) DG(on ? "_ActivateControl" : "_DeactivateControl", RL(l, L_VSCROLL));
    if (RL(l, L_HSCROLL)) DG(on ? "_ActivateControl" : "_DeactivateControl", RL(l, L_HSCROLL));
    update_bars(l);
    if (was == on || !drawing(l)) return;
    int16_t vis[4];
    rrect(l, L_VISIBLE, vis);
    for (int16_t v = vis[0]; v < vis[2]; ++v) {
        for (int16_t h = vis[1]; h < vis[3]; ++h) {
            if (cell_valid(l, v, h) && cell_selected(l, cell_index(l, v, h))) draw_cell(l, v, h, LM_HILITE);
        }
    }
}

BRIDGE(b_LUpdate)
{
    uint32_t l = A(c, 1);
    if (!valid(l)) return;
    struct qrgn *area = NULL;
    if (A(c, 0)) {
        area = wm_rgn_new();
        wm_rgn_read(A(c, 0), area);
    }
    update_bars(l);
    draw_visible(l, area);
    if (valid(l) && drawing(l)) {
        uint32_t bars[2] = {RL(l, L_VSCROLL), RL(l, L_HSCROLL)};
        for (int k = 0; k < 2; ++k) {
            if (!bars[k]) continue;
            int meets = 1;
            if (area) {
                uint32_t g = gcalloc(1, 8);
                DG("_GetControlBounds", bars[k], g);
                int16_t r[4];
                memcpy(r, g2h(g), 8);
                gfree(g);
                struct qrgn *t = wm_rgn_new();
                wm_rgn_copy(t, area);
                wm_rgn_sect_rect(t, r);
                meets = !wm_rgn_empty(t);
                wm_rgn_free(t);
            }
            if (meets) DG("_Draw1Control", bars[k]);
        }
    }
    if (area) wm_rgn_free(area);
}

BRIDGE(b_LDraw)
{
    uint32_t l = A(c, 1);
    if (valid(l)) draw_cell(l, (int16_t)(A(c, 0) & 0xFFFF), (int16_t)(A(c, 0) >> 16), LM_DRAW);
}

BRIDGE(b_LSetDrawingMode)
{
    uint32_t l = A(c, 1);
    if (!valid(l)) return;
    uint8_t f = R8(l, L_FLAGS);
    if ((uint8_t)A(c, 0)) f &= (uint8_t)~F_DRAWOFF;
    else f |= F_DRAWOFF;
    W8(l, L_FLAGS, f);
    if (!(f & F_DRAWOFF)) update_bars(l);
}

BRIDGE(b_LScroll)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) return;
    int16_t vis[4];
    rrect(l, L_VISIBLE, vis);
    scroll_to(l, vis[0] + (int16_t)A(c, 1), vis[1] + (int16_t)A(c, 0));
}

BRIDGE(b_LAutoScroll)
{
    uint32_t l = A(c, 0);
    if (!valid(l)) return;
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    int16_t v = db[0], h = db[1];
    if (next_selected(l, &v, &h)) scroll_to(l, v, h);
}

static void move_bars(uint32_t l)
{
    int16_t view[4];
    rrect(l, L_VIEW, view);
    uint32_t vs = RL(l, L_VSCROLL), hs = RL(l, L_HSCROLL);
    if (vs) {
        int16_t r[4] = {(int16_t)(view[0] - 1), view[3], (int16_t)(view[2] + 1), (int16_t)(view[3] + 16)};
        uint32_t g = dg_rect(r);
        DG("_SetControlBounds", vs, g);
        gfree(g);
    }
    if (hs) {
        int16_t r[4] = {view[2], (int16_t)(view[1] - 1), (int16_t)(view[2] + 16), (int16_t)(view[3] + 1)};
        uint32_t g = dg_rect(r);
        DG("_SetControlBounds", hs, g);
        gfree(g);
    }
}

BRIDGE(b_LSize)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) return;
    int16_t view[4];
    rrect(l, L_VIEW, view);
    view[3] = (int16_t)(view[1] + (int16_t)A(c, 0));
    view[2] = (int16_t)(view[0] + (int16_t)A(c, 1));
    wrect(l, L_VIEW, view);
    move_bars(l);
    pin_visible(l);
    update_bars(l);
    draw_visible(l, NULL);
}

BRIDGE(b_LCellSize)
{
    uint32_t l = A(c, 1);
    if (!valid(l)) return;
    W16(l, L_CELLSIZE, (int16_t)(A(c, 0) & 0xFFFF));
    W16(l, L_CELLSIZE + 2, (int16_t)(A(c, 0) >> 16));
    pin_visible(l);
    update_bars(l);
}

static int default_match(const uint8_t *a, int an, const uint8_t *b, int bn)
{
    if (an != bn) return 1;
    CFStringRef sa = CFStringCreateWithBytes(NULL, a, an, kCFStringEncodingMacRoman, false);
    CFStringRef sb = CFStringCreateWithBytes(NULL, b, bn, kCFStringEncodingMacRoman, false);
    int r = 1;
    if (sa && sb)
        r = CFStringCompare(sa, sb, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive) == kCFCompareEqualTo ? 0 : 1;
    if (sa) CFRelease(sa);
    if (sb) CFRelease(sb);
    return r;
}

BRIDGE(b_LSearch)
{
    uint32_t data = A(c, 0), proc = A(c, 2), cp = A(c, 3), l = A(c, 4);
    int n = (int16_t)A(c, 1);
    if (!valid(l) || !cp) {
        R32(c, 0);
        return;
    }
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    int16_t sv = (int16_t)gr16(cp), sh = (int16_t)gr16(cp + 2);
    if (sv < db[0]) sv = db[0], sh = db[1];
    if (sh < db[1]) sh = db[1];
    for (int16_t v = sv; v < db[2]; ++v) {
        for (int16_t h = v == sv ? sh : db[1]; h < db[3]; ++h) {
            int k = cell_index(l, v, h);
            uint32_t ch = RL(l, L_CELLS);
            uint32_t at = (ch ? gr32(ch) : 0) + (uint32_t)cell_offset(l, k);
            int len = cell_length(l, k), r;
            if (proc) {
                uint32_t args[4] = {at, data, (uint32_t)len, (uint32_t)(n < 0 ? 0 : n)};
                r = (int16_t)cpu_call(proc, args, 4);
            } else {
                r = default_match(g2h(at), len, data ? g2h(data) : (void *)"", n < 0 ? 0 : n);
            }
            if (!valid(l)) {
                R32(c, 0);
                return;
            }
            if (r == 0) {
                gw16(cp, (uint16_t)v);
                gw16(cp + 2, (uint16_t)h);
                R32(c, 1);
                return;
            }
        }
    }
    R32(c, 0);
}

static void local_point(uint32_t l, double gh, double gv, int16_t *v, int16_t *h)
{
    uint32_t saved = ctl_current_port();
    ctl_set_current_port(RL(l, L_PORT));
    uint32_t pt = gcalloc(1, 4);
    gw16(pt, (uint16_t)(int16_t)lround(gv));
    gw16(pt + 2, (uint16_t)(int16_t)lround(gh));
    DG("_GlobalToLocal", pt);
    *v = (int16_t)gr16(pt);
    *h = (int16_t)gr16(pt + 2);
    gfree(pt);
    ctl_set_current_port(saved);
}

static int cell_at(uint32_t l, int16_t v, int16_t h, int16_t *cv, int16_t *chh)
{
    int16_t view[4], vis[4];
    rrect(l, L_VIEW, view);
    rrect(l, L_VISIBLE, vis);
    int16_t sv = R16(l, L_CELLSIZE), sh = R16(l, L_CELLSIZE + 2);
    if (sv <= 0 || sh <= 0) return 0;
    *cv = (int16_t)(vis[0] + (int16_t)floor((double)(v - view[0]) / sv));
    *chh = (int16_t)(vis[1] + (int16_t)floor((double)(h - view[1]) / sh));
    return cell_valid(l, *cv, *chh);
}

static int empty_cell(uint32_t l, int16_t v, int16_t h) { return cell_length(l, cell_index(l, v, h)) == 0; }

static void select_only_rect(uint32_t l, int16_t v0, int16_t h0, int16_t v1, int16_t h1, int nonil)
{
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    int16_t top = v0 < v1 ? v0 : v1, bottom = v0 < v1 ? v1 : v0, left = h0 < h1 ? h0 : h1, right = h0 < h1 ? h1 : h0;
    for (int16_t v = db[0]; v < db[2]; ++v) {
        for (int16_t h = db[1]; h < db[3]; ++h) {
            int in = v >= top && v <= bottom && h >= left && h <= right;
            if (in && nonil && empty_cell(l, v, h)) continue;
            set_select(l, v, h, in, 1);
        }
    }
}

static void set_rect(uint32_t l, int16_t v0, int16_t h0, int16_t v1, int16_t h1, int on, int nonil)
{
    int16_t top = v0 < v1 ? v0 : v1, bottom = v0 < v1 ? v1 : v0, left = h0 < h1 ? h0 : h1, right = h0 < h1 ? h1 : h0;
    for (int16_t v = top; v <= bottom; ++v) {
        for (int16_t h = left; h <= right; ++h) {
            if (on && nonil && empty_cell(l, v, h)) continue;
            set_select(l, v, h, on, 1);
        }
    }
}

static int last_selected(uint32_t l, int16_t *v, int16_t *h)
{
    int16_t db[4];
    rrect(l, L_DATABOUNDS, db);
    for (int16_t r = (int16_t)(db[2] - 1); r >= db[0]; --r) {
        for (int16_t col = (int16_t)(db[3] - 1); col >= db[1]; --col) {
            if (cell_selected(l, cell_index(l, r, col))) {
                *v = r;
                *h = col;
                return 1;
            }
        }
    }
    return 0;
}

static int before(int16_t v0, int16_t h0, int16_t v1, int16_t h1) { return v0 < v1 || (v0 == v1 && h0 < h1); }

static int track_bar(uint32_t bar, int16_t v, int16_t h)
{
    DG("_TrackControl", bar, dg_point(v, h), action_cb);
    return 0;
}

static int in_bar(uint32_t bar, int16_t v, int16_t h)
{
    if (!bar) return 0;
    uint32_t g = gcalloc(1, 8);
    DG("_GetControlBounds", bar, g);
    int16_t r[4];
    memcpy(r, g2h(g), 8);
    gfree(g);
    return v >= r[0] && v < r[2] && h >= r[1] && h < r[3];
}

static int list_click(uint32_t l, int16_t pv, int16_t ph, uint16_t mods)
{
    uint32_t vs = RL(l, L_VSCROLL), hs = RL(l, L_HSCROLL);
    if (in_bar(vs, pv, ph)) return track_bar(vs, pv, ph);
    if (in_bar(hs, pv, ph)) return track_bar(hs, pv, ph);
    int16_t view[4];
    rrect(l, L_VIEW, view);
    if (!(pv >= view[0] && pv < view[2] && ph >= view[1] && ph < view[3])) return 0;
    int8_t sel_flags = (int8_t)R8(l, L_SELFLAGS);
    int only = (sel_flags & S_ONLYONE) != 0, nonil = (sel_flags & S_NONILHILITE) != 0;
    int cmd = !only && (mods & cmdKey), shift = !only && !cmd && (mods & shiftKey);
    int extend = !only && !cmd && !shift && (sel_flags & S_EXTENDDRAG);
    int16_t cv = 0, ch = 0;
    int have = cell_at(l, pv, ph, &cv, &ch);
    uint32_t now = DG0("_TickCount");
    struct carbon_input *in = carbon_input_state();
    int16_t lv = R16(l, L_LASTCLICK), lh = R16(l, L_LASTCLICK + 2);
    int dbl = have && in->click_count >= 2 && lv == cv && lh == ch &&
              (int32_t)(now - RL(l, L_CLIKTIME)) < (int32_t)DG0("_GetDblTime");
    WL(l, L_CLIKTIME, now);
    gw16(LP(l) + L_CLIKLOC, (uint16_t)pv);
    gw16(LP(l) + L_CLIKLOC + 2, (uint16_t)ph);
    gw16(LP(l) + L_MOUSELOC, (uint16_t)pv);
    gw16(LP(l) + L_MOUSELOC + 2, (uint16_t)ph);
    if (!have) {
        if (!cmd && !shift && !extend) select_only_rect(l, -1, -1, -2, -2, 0);
        return 0;
    }
    W16(l, L_LASTCLICK, cv);
    W16(l, L_LASTCLICK + 2, ch);
    int anchor_state = 1, single = !shift && !extend;
    int16_t fixv = cv, fixh = ch;
    if (cmd) {
        if (sel_flags & S_NODISJOINT) select_only_rect(l, -1, -1, -2, -2, 0);
        else anchor_state = !cell_selected(l, cell_index(l, cv, ch));
        set_rect(l, cv, ch, cv, ch, anchor_state, nonil);
    } else if (shift && (sel_flags & S_NOEXTEND)) {
        single = 1;
        if (sel_flags & S_USESENSE) anchor_state = !cell_selected(l, cell_index(l, cv, ch));
        set_rect(l, cv, ch, cv, ch, anchor_state, nonil);
    } else if (shift) {
        int16_t db[4], fv, fh, lastv, lasth;
        rrect(l, L_DATABOUNDS, db);
        fv = db[0];
        fh = db[1];
        if (next_selected(l, &fv, &fh)) {
            last_selected(l, &lastv, &lasth);
            int first = before(fv, fh, cv, ch);
            fixv = first ? fv : lastv;
            fixh = first ? fh : lasth;
        }
        if ((sel_flags & S_USESENSE) && cell_selected(l, cell_index(l, cv, ch))) anchor_state = 0;
        single = (sel_flags & S_NORECT) != 0;
        if (single || !anchor_state) set_rect(l, fixv, fixh, cv, ch, anchor_state, nonil);
        else select_only_rect(l, fixv, fixh, cv, ch, nonil);
    } else if (extend && !(sel_flags & S_NORECT)) {
        if (sel_flags & S_USESENSE) anchor_state = !cell_selected(l, cell_index(l, cv, ch));
        set_rect(l, cv, ch, cv, ch, anchor_state, nonil);
    } else {
        select_only_rect(l, cv, ch, cv, ch, nonil);
    }
    int16_t prevv = cv, prevh = ch;
    for (;;) {
        uint32_t loop = valid(l) ? RL(l, L_CLICKLOOP) : 0;
        if (loop) {
            if (!(uint8_t)cpu_call(loop, NULL, 0)) break;
        }
        if (!valid(l)) return 0;
        struct track_event e;
        int k = carbon_track_next(1, 0.05, 0, 0, &e);
        if (k == TRACK_TIMEOUT || k == TRACK_CANCEL || k == TRACK_MODIFIERS) {
            if (k != TRACK_TIMEOUT) continue;
        }
        int16_t mv = 0, mh = 0;
        if (k == TRACK_MOVED || k == TRACK_DRAGGED || k == TRACK_UP || k == TRACK_RELEASED || k == TRACK_TIMEOUT) {
            local_point(l, e.h, e.v, &mv, &mh);
            if (k == TRACK_TIMEOUT) {
                struct carbon_input *now_in = carbon_input_state();
                local_point(l, now_in->h, now_in->v, &mv, &mh);
            }
            gw16(LP(l) + L_MOUSELOC, (uint16_t)mv);
            gw16(LP(l) + L_MOUSELOC + 2, (uint16_t)mh);
            uint8_t lf = R8(l, L_FLAGS);
            int16_t vis[4];
            rrect(l, L_VISIBLE, vis);
            if ((lf & F_VAUTO) && mv < view[0]) scroll_to(l, vis[0] - 1, vis[1]);
            else if ((lf & F_VAUTO) && mv >= view[2]) scroll_to(l, vis[0] + 1, vis[1]);
            if ((lf & F_HAUTO) && mh < view[1]) scroll_to(l, vis[0], vis[1] - 1);
            else if ((lf & F_HAUTO) && mh >= view[3]) scroll_to(l, vis[0], vis[1] + 1);
            int16_t pv2 = mv, ph2 = mh;
            if (pv2 < view[0]) pv2 = view[0];
            if (pv2 >= view[2]) pv2 = (int16_t)(view[2] - 1);
            if (ph2 < view[1]) ph2 = view[1];
            if (ph2 >= view[3]) ph2 = (int16_t)(view[3] - 1);
            int16_t dv, dh;
            if (cell_at(l, pv2, ph2, &dv, &dh) && (dv != prevv || dh != prevh)) {
                if (single && !cmd && !shift) select_only_rect(l, dv, dh, dv, dh, nonil);
                else if (single) set_rect(l, dv, dh, dv, dh, anchor_state, nonil);
                else if (extend || !anchor_state) set_rect(l, fixv, fixh, dv, dh, anchor_state, nonil);
                else select_only_rect(l, fixv, fixh, dv, dh, nonil);
                prevv = dv;
                prevh = dh;
            }
        }
        if (k == TRACK_UP || k == TRACK_RELEASED || k == TRACK_DOWN) break;
    }
    return dbl;
}

BRIDGE(b_LClick)
{
    uint32_t l = A(c, 2);
    if (!valid(l)) {
        R32(c, 0);
        return;
    }
    R32(c, (uint32_t)list_click(l, (int16_t)(A(c, 0) & 0xFFFF), (int16_t)(A(c, 0) >> 16), (uint16_t)A(c, 1)));
}

static void b_action(struct gcall *c)
{
    uint32_t bar = A(c, 0);
    int16_t part = (int16_t)A(c, 1);
    uint32_t l = DG("_GetControlReference", bar);
    if (!valid(l)) return;
    int vertical = RL(l, L_VSCROLL) == bar;
    int16_t vis[4];
    rrect(l, L_VISIBLE, vis);
    int page = (vertical ? fit_rows(l) : fit_cols(l)) - 1;
    if (page < 1) page = 1;
    int delta = 0;
    switch (part) {
    case kControlUpButtonPart: delta = -1; break;
    case kControlDownButtonPart: delta = 1; break;
    case kControlPageUpPart: delta = -page; break;
    case kControlPageDownPart: delta = page; break;
    default: {
        int16_t db[4];
        rrect(l, L_DATABOUNDS, db);
        int value = (int32_t)DG("_GetControl32BitValue", bar);
        if (vertical) scroll_to(l, db[0] + value, vis[1]);
        else scroll_to(l, vis[0], db[1] + value);
        return;
    }
    }
    if (vertical) scroll_to(l, vis[0] + delta, vis[1]);
    else scroll_to(l, vis[0], vis[1] + delta);
}

static void plot_cell_icon(uint32_t h, const int16_t r[4], int16_t transform)
{
    if (!h) return;
    uint32_t g = dg_rect(r);
    if (DG("_IsValidIconRef", h) & 0xFF)
        DG("_PlotIconRef", g, (uint32_t)kAlignNone, (uint32_t)transform, (uint32_t)kIconServicesNormalUsageFlag, h);
    else if (icon_suite_valid(h))
        DG("_PlotIconSuite", g, (uint32_t)kAlignNone, (uint32_t)transform, h);
    else
        DG("_PlotCIcon", g, h);
    gfree(g);
}

static void standard_text(uint32_t message, int selected, uint32_t rect, int16_t v, int16_t h, int offset, int len, uint32_t l,
                          int icon)
{
    if (message == LM_INIT) {
        if (icon) return;
        uint32_t fi = gcalloc(1, 8);
        DG("_GetFontInfo", fi);
        W16(l, L_INDENT, (int16_t)gr16(fi));
        W16(l, L_INDENT + 2, 4);
        gfree(fi);
        return;
    }
    if (message != LM_DRAW && message != LM_HILITE) return;
    (void)v;
    (void)h;
    int16_t r[4];
    memcpy(r, g2h(rect), 8);
    uint32_t port = RL(l, L_PORT);
    uint16_t bk[3];
    ctl_port_bk(port, bk);
    int active = R8(l, L_ACTIVE) != 0;
    int empty = len == 0;
    int8_t flags = (int8_t)R8(l, L_SELFLAGS);
    if (empty && (flags & S_NONILHILITE)) selected = 0;
    if (selected && active) {
        uint32_t hl = gcalloc(1, 8);
        DG("_LMGetHiliteRGB", hl);
        uint16_t rgb[3];
        memcpy(rgb, g2h(hl), 6);
        gfree(hl);
        ctl_port_set_bk(port, rgb);
    }
    uint32_t g = dg_rect(r);
    DG("_EraseRect", g);
    ctl_port_set_bk(port, bk);
    uint32_t ch = RL(l, L_CELLS);
    uint32_t data = (ch ? gr32(ch) : 0) + (uint32_t)offset;
    int16_t iv = R16(l, L_INDENT), ih = R16(l, L_INDENT + 2);
    if (icon) {
        if (len >= 266) {
            int16_t font = (int16_t)gr16(data + 4), size = (int16_t)gr16(data + 8);
            uint8_t face = gr8(data + 6);
            int16_t f0, fa0, s0, m0;
            ctl_port_text(port, &f0, &fa0, &s0, &m0);
            ctl_port_set_text(port, font, face, size, -1);
            uint32_t fi = gcalloc(1, 8);
            DG("_GetFontInfo", fi);
            int ascent = (int16_t)gr16(fi);
            gfree(fi);
            uint8_t n = gr8(data + 10);
            int line = n ? font_height(font, face, size) : 0;
            int top = r[0] + (r[2] - r[0] - 32 - line) / 2, left = r[1] + (r[3] - r[1] - 32) / 2;
            if (top < r[0]) top = r[0];
            int16_t ir[4] = {(int16_t)top, (int16_t)left, (int16_t)(top + 32), (int16_t)(left + 32)};
            plot_cell_icon(gr32(data), ir, selected && active ? kTransformSelected : kTransformNone);
            int16_t w = (int16_t)DG("_TextWidth", data + 11, 0, n);
            DG("_MoveTo", (uint32_t)(r[1] + ((r[3] - r[1]) - w) / 2), (uint32_t)(top + 32 + ascent));
            DG("_DrawText", data + 11, 0, n);
            ctl_port_set_text(port, f0, fa0, s0, -1);
        }
    } else if (len > 0) {
        DG("_MoveTo", (uint32_t)(r[1] + ih), (uint32_t)(r[0] + iv));
        DG("_DrawText", data, 0, (uint32_t)len);
    }
    if (selected && !active) DG("_FrameRect", g);
    gfree(g);
}

static void b_text_ldef(struct gcall *c)
{
    standard_text(A(c, 0) & 0xFFFF, (uint8_t)A(c, 1), A(c, 2), (int16_t)(A(c, 3) & 0xFFFF), (int16_t)(A(c, 3) >> 16),
                  (int16_t)A(c, 4), (int16_t)A(c, 5), A(c, 6), 0);
}

static void b_icon_ldef(struct gcall *c)
{
    standard_text(A(c, 0) & 0xFFFF, (uint8_t)A(c, 1), A(c, 2), (int16_t)(A(c, 3) & 0xFFFF), (int16_t)(A(c, 3) >> 16),
                  (int16_t)A(c, 4), (int16_t)A(c, 5), A(c, 6), 1);
}

static void ensure_callbacks(void)
{
    if (action_cb) return;
    action_cb = bridge_callback(b_action, "List Manager scroll bar action");
    text_ldef_cb = bridge_callback(b_text_ldef, "List Manager standard text LDEF");
    icon_ldef_cb = bridge_callback(b_icon_ldef, "List Manager standard icon LDEF");
}

static uint32_t lv(struct gcall *c, unsigned i) { return valid(A(c, i)) ? A(c, i) : 0; }

static void copy_out(struct gcall *c, uint32_t l, uint32_t off, uint32_t size)
{
    uint32_t out = A(c, 1);
    if (out && l) memcpy(g2h(out), g2h(LP(l) + off), size);
    R32(c, out);
}

BRIDGE(b_GetListViewBounds) { copy_out(c, lv(c, 0), L_VIEW, 8); }
BRIDGE(b_GetListPort) { R32(c, lv(c, 0) ? RL(A(c, 0), L_PORT) : 0); }
BRIDGE(b_GetListCellIndent) { copy_out(c, lv(c, 0), L_INDENT, 4); }
BRIDGE(b_GetListCellSize) { copy_out(c, lv(c, 0), L_CELLSIZE, 4); }
BRIDGE(b_GetListVisibleCells) { copy_out(c, lv(c, 0), L_VISIBLE, 8); }
BRIDGE(b_GetListVerticalScrollBar) { R32(c, lv(c, 0) ? RL(A(c, 0), L_VSCROLL) : 0); }
BRIDGE(b_GetListHorizontalScrollBar) { R32(c, lv(c, 0) ? RL(A(c, 0), L_HSCROLL) : 0); }
BRIDGE(b_GetListActive) { R32(c, lv(c, 0) ? R8(A(c, 0), L_ACTIVE) : 0); }
BRIDGE(b_GetListClickTime) { R32(c, lv(c, 0) ? RL(A(c, 0), L_CLIKTIME) : 0); }
BRIDGE(b_GetListClickLocation) { copy_out(c, lv(c, 0), L_CLIKLOC, 4); }
BRIDGE(b_GetListMouseLocation) { copy_out(c, lv(c, 0), L_MOUSELOC, 4); }
BRIDGE(b_GetListClickLoop) { R32(c, lv(c, 0) ? RL(A(c, 0), L_CLICKLOOP) : 0); }
BRIDGE(b_GetListRefCon) { R32(c, lv(c, 0) ? RL(A(c, 0), L_REFCON) : 0); }
BRIDGE(b_GetListDefinition) { R32(c, lv(c, 0) ? RL(A(c, 0), L_DEFPROC) : 0); }
BRIDGE(b_GetListUserHandle) { R32(c, lv(c, 0) ? RL(A(c, 0), L_USERHANDLE) : 0); }
BRIDGE(b_GetListDataBounds) { copy_out(c, lv(c, 0), L_DATABOUNDS, 8); }
BRIDGE(b_GetListDataHandle) { R32(c, lv(c, 0) ? RL(A(c, 0), L_CELLS) : 0); }
BRIDGE(b_GetListFlags) { R32(c, lv(c, 0) ? R8(A(c, 0), L_FLAGS) : 0); }
BRIDGE(b_GetListSelectionFlags) { R32(c, lv(c, 0) ? R8(A(c, 0), L_SELFLAGS) : 0); }

BRIDGE(b_SetListViewBounds)
{
    uint32_t l = lv(c, 0);
    if (!l || !A(c, 1)) return;
    wrect(l, L_VIEW, AP(c, 1));
    pin_visible(l);
    update_bars(l);
}

BRIDGE(b_SetListPort)
{
    uint32_t l = lv(c, 0);
    if (l) WL(l, L_PORT, A(c, 1));
}

BRIDGE(b_SetListCellIndent)
{
    uint32_t l = lv(c, 0);
    if (l && A(c, 1)) memcpy(g2h(LP(l) + L_INDENT), AP(c, 1), 4);
}

BRIDGE(b_SetListClickTime)
{
    uint32_t l = lv(c, 0);
    if (l) WL(l, L_CLIKTIME, A(c, 1));
}

BRIDGE(b_SetListClickLoop)
{
    uint32_t l = lv(c, 0);
    if (l) WL(l, L_CLICKLOOP, A(c, 1));
}

BRIDGE(b_SetListLastClick)
{
    uint32_t l = lv(c, 0);
    if (l && A(c, 1)) memcpy(g2h(LP(l) + L_LASTCLICK), AP(c, 1), 4);
}

BRIDGE(b_SetListRefCon)
{
    uint32_t l = lv(c, 0);
    if (l) WL(l, L_REFCON, A(c, 1));
}

BRIDGE(b_SetListUserHandle)
{
    uint32_t l = lv(c, 0);
    if (l) WL(l, L_USERHANDLE, A(c, 1));
}

BRIDGE(b_SetListFlags)
{
    uint32_t l = lv(c, 0);
    if (l) W8(l, L_FLAGS, (uint8_t)A(c, 1));
}

BRIDGE(b_SetListSelectionFlags)
{
    uint32_t l = lv(c, 0);
    if (l) W8(l, L_SELFLAGS, (uint8_t)A(c, 1));
}

static const struct bridge_def defs[] = {
    BFN("_LNew", b_LNew),
    BFN("_CreateCustomList", b_CreateCustomList),
    BFN("_LDispose", b_LDispose),
    BFN("_RegisterListDefinition", b_RegisterListDefinition),
    BFN("_LAddRow", b_LAddRow),
    BFN("_LAddColumn", b_LAddColumn),
    BFN("_LDelRow", b_LDelRow),
    BFN("_LDelColumn", b_LDelColumn),
    BFN("_LSetCell", b_LSetCell),
    BFN("_LAddToCell", b_LAddToCell),
    BFN("_LClrCell", b_LClrCell),
    BFN("_LGetCell", b_LGetCell),
    BFN("_LGetCellDataLocation", b_LGetCellDataLocation),
    BFN("_LSetSelect", b_LSetSelect),
    BFN("_LGetSelect", b_LGetSelect),
    BFN("_LNextCell", b_LNextCell),
    BFN("_LLastClick", b_LLastClick),
    BFN("_LRect", b_LRect),
    BFN("_LClick", b_LClick),
    BFN("_LActivate", b_LActivate),
    BFN("_LUpdate", b_LUpdate),
    BFN("_LDraw", b_LDraw),
    BFN("_LSetDrawingMode", b_LSetDrawingMode),
    BFN("_LScroll", b_LScroll),
    BFN("_LAutoScroll", b_LAutoScroll),
    BFN("_LSize", b_LSize),
    BFN("_LCellSize", b_LCellSize),
    BFN("_LSearch", b_LSearch),
    BFN("_NewListSearchUPP", bridge_upp_new),
    BFN("_NewListClickLoopUPP", bridge_upp_new),
    BFN("_NewListDefUPP", bridge_upp_new),
    BFN("_DisposeListSearchUPP", bridge_upp_dispose),
    BFN("_DisposeListClickLoopUPP", bridge_upp_dispose),
    BFN("_DisposeListDefUPP", bridge_upp_dispose),
    BFN("_InvokeListSearchUPP", bridge_upp_invoke4),
    BFN("_InvokeListClickLoopUPP", bridge_upp_invoke0),
    BFN("_InvokeListDefUPP", bridge_upp_invoke7),
    BFN("_GetListViewBounds", b_GetListViewBounds),
    BFN("_GetListPort", b_GetListPort),
    BFN("_GetListCellIndent", b_GetListCellIndent),
    BFN("_GetListCellSize", b_GetListCellSize),
    BFN("_GetListVisibleCells", b_GetListVisibleCells),
    BFN("_GetListVerticalScrollBar", b_GetListVerticalScrollBar),
    BFN("_GetListHorizontalScrollBar", b_GetListHorizontalScrollBar),
    BFN("_GetListActive", b_GetListActive),
    BFN("_GetListClickTime", b_GetListClickTime),
    BFN("_GetListClickLocation", b_GetListClickLocation),
    BFN("_GetListMouseLocation", b_GetListMouseLocation),
    BFN("_GetListClickLoop", b_GetListClickLoop),
    BFN("_GetListRefCon", b_GetListRefCon),
    BFN("_GetListDefinition", b_GetListDefinition),
    BFN("_GetListUserHandle", b_GetListUserHandle),
    BFN("_GetListDataBounds", b_GetListDataBounds),
    BFN("_GetListDataHandle", b_GetListDataHandle),
    BFN("_GetListFlags", b_GetListFlags),
    BFN("_GetListSelectionFlags", b_GetListSelectionFlags),
    BFN("_SetListViewBounds", b_SetListViewBounds),
    BFN("_SetListPort", b_SetListPort),
    BFN("_SetListCellIndent", b_SetListCellIndent),
    BFN("_SetListClickTime", b_SetListClickTime),
    BFN("_SetListClickLoop", b_SetListClickLoop),
    BFN("_SetListLastClick", b_SetListLastClick),
    BFN("_SetListRefCon", b_SetListRefCon),
    BFN("_SetListUserHandle", b_SetListUserHandle),
    BFN("_SetListFlags", b_SetListFlags),
    BFN("_SetListSelectionFlags", b_SetListSelectionFlags),
};

void bridge_carbon_lists_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
