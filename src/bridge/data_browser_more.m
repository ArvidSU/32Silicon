#import "data_browser.h"

#include "../log.h"

#include <math.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int32_t db_set_request(struct dbrowser *b, uint32_t id, uint32_t property, struct dbvalue *value);
void db_rows_invalidate(struct dbrowser *b);

#define BROWSER(var)                                                                                                   \
    struct dbrowser *var = db_of(A(c, 0));                                                                             \
    if (!var) {                                                                                                        \
        R32(c, (uint32_t)paramErr);                                                                                    \
        return;                                                                                                        \
    }

static int editing_focus;

static CFStringRef field_text(struct dbrowser *b)
{
    if (b->edit.field && ctl_view(b->edit.field)) return ctl_text_get(b->edit.field);
    return b->edit.start_text ? CFStringCreateCopy(NULL, b->edit.start_text) : CFStringCreateCopy(NULL, CFSTR(""));
}

static void field_selection(struct dbrowser *b, int16_t *start, int16_t *end)
{
    *start = *end = 0;
    if (!b->edit.field) return;
    uint32_t buf = gcalloc(1, 4);
    int32_t actual = 0;
    if (ctl_get_data(b->edit.field, 0, 'sele', buf, 4, &actual) == noErr) {
        *start = (int16_t)gr16(buf);
        *end = (int16_t)gr16(buf + 2);
    }
    gfree(buf);
}

static void key_entry(struct gcall *c)
{
    uint32_t event = A(c, 1);
    struct dbrowser *b = db_of(A(c, 2));
    UniChar u[4];
    if (!b || !b->edit.item || !carbon_event_get_param(event, 'tstx', 'utxt', sizeof(u), u)) {
        R32(c, (uint32_t)eventNotHandledErr);
        return;
    }
    if (u[0] == 0x0D || u[0] == 0x03 || u[0] == 0x1B) {
        db_end_edit(b, u[0] != 0x1B);
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)eventNotHandledErr);
}

static uint32_t key_proc(void)
{
    static uint32_t proc;
    if (!proc) proc = bridge_callback(key_entry, "data browser edit keys");
    return proc;
}

int32_t db_start_edit(struct dbrowser *b, uint32_t item, uint32_t property)
{
    struct dbitem *it = db_find(b, item);
    if (!it || db_row_of(b, it) < 0) return DB_ITEM_NOT_FOUND;
    struct dbcolumn *col = db_column(b, property, NULL);
    if (b->style == DB_COLUMN && property == P_SELF) col = NULL;
    else if (!col) return DB_PROPERTY_NOT_FOUND;
    if (col && (!(col->flags & 1) || (col->type != T_TEXT && col->type != T_ICON_TEXT && col->type != T_CUSTOM)))
        return noErr;
    if (b->edit.item) db_end_edit(b, 1);
    struct dbvalue v;
    db_request(b, it, 0, P_EDITABLE, property, &v);
    int editable = (v.mask & V_BOOL) && v.boolean;
    db_value_clear(&v);
    if (!editable) return DB_NOT_SUPPORTED;
    CFStringRef text = NULL;
    CGRect r = CGRectZero;
    if (col && col->type == T_CUSTOM) {
        if (!b->custom[1]) return noErr;
        CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
        db_part_rect(b, it, property, '----', &r);
        int16_t q[4];
        ctl_rect_to_qd(r, q);
        uint32_t rect = gmemdup(q, 8), shrink = gcalloc(1, 1);
        gw8(shrink, 1);
        uint32_t args[6] = {b->v->ref, item, property, s32_cf_to_guest(s), rect, shrink};
        int ok = (uint8_t)cpu_call(b->custom[1], args, 6) != 0;
        gfree(rect);
        gfree(shrink);
        if (!ok) {
            CFRelease(s);
            return noErr;
        }
        text = s;
    } else {
        db_fetch(b, it, property);
        if (!(it = db_find(b, item))) return DB_ITEM_NOT_FOUND;
        struct dbcell *cell = db_cell(it, property, 1);
        text = cell->v.text ? CFRetain(cell->v.text) : CFStringCreateCopy(NULL, CFSTR(""));
        db_part_rect(b, it, property, col ? T_TEXT : 0, &r);
    }
    b->edit.item = item;
    b->edit.property = property;
    b->edit.start_text = text;
    struct cview *cv = ctl_view(b->v);
    struct hiobject *parent = cv ? cv->superview : NULL;
    CGRect frame = CGRectOffset(r, cv->frame.origin.x - ctl_bounds(b->v).origin.x,
                                cv->frame.origin.y - ctl_bounds(b->v).origin.y);
    struct hiobject *f = parent ? ctl_new(ctl_unicode_text_kind(), &frame, 1) : NULL;
    if (f) {
        ctl_text_init_model(f, text, 0, 0);
        if (ctl_embed(f, parent) != noErr) {
            uint32_t ref = f->ref;
            int ok = 0;
            ctl_guest_call("_DisposeControl", &ref, 1, &ok);
            f = NULL;
        }
    }
    b->edit.field = f;
    if (f) {
        uint32_t sel = gcalloc(1, 4);
        gw16(sel, 0);
        gw16(sel + 2, (uint16_t)CFStringGetLength(text));
        ctl_set_data(f, 0, 'sele', sel, 4);
        gfree(sel);
        uint32_t specs[2] = {'text', 2}, out = 0;
        carbon_install_handler(f->target, key_proc(), 1, specs, b->v->ref, 0, &out);
        struct cwindow *w = ctl_window(b->v);
        editing_focus = 1;
        if (w) ctl_set_focus(w, f, -1, 0);
        editing_focus = 0;
    }
    db_notify(b, item, N_EDIT_STARTED);
    return noErr;
}

int db_editing_focus(void) { return editing_focus; }

void db_end_edit(struct dbrowser *b, int commit)
{
    if (!b->edit.item) return;
    uint32_t item = b->edit.item, property = b->edit.property;
    CFStringRef now = field_text(b);
    CFStringRef start = b->edit.start_text;
    struct hiobject *f = b->edit.field;
    b->edit.item = 0;
    b->edit.property = 0;
    b->edit.field = NULL;
    b->edit.start_text = NULL;
    if (commit && now && (!start || !CFEqual(now, start))) {
        struct dbvalue v;
        memset(&v, 0, sizeof(v));
        v.mask = V_TEXT;
        v.text = CFRetain(now);
        if (db_set_request(b, item, property, &v) == noErr) {
            struct dbitem *it = db_find(b, item);
            if (it) {
                struct dbcell *cell = db_cell(it, property, 1);
                if (cell->v.text) CFRelease(cell->v.text);
                cell->v.text = CFRetain(now);
                cell->v.mask |= V_TEXT;
            }
        }
        db_value_clear(&v);
    }
    if (now) CFRelease(now);
    if (start) CFRelease(start);
    if (f && ctl_view(f)) {
        uint32_t ref = f->ref;
        int ok = 0;
        ctl_guest_call("_DisposeControl", &ref, 1, &ok);
    }
    db_notify(b, item, N_EDIT_STOPPED);
    db_changed(b);
}

BRIDGE(b_SetDataBrowserEditItem)
{
    BROWSER(b);
    if (!A(c, 1) || !A(c, 2)) {
        db_end_edit(b, 1);
        R32(c, noErr);
        return;
    }
    if (b->edit.item == A(c, 1) && b->edit.property == A(c, 2)) {
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)db_start_edit(b, A(c, 1), A(c, 2)));
}

BRIDGE(b_GetDataBrowserEditItem)
{
    BROWSER(b);
    if (A(c, 1)) gw32(A(c, 1), b->edit.item);
    if (A(c, 2)) gw32(A(c, 2), b->edit.item ? b->edit.property : 0);
    R32(c, noErr);
}

BRIDGE(b_CopyDataBrowserEditText)
{
    BROWSER(b);
    if (A(c, 1)) gw32(A(c, 1), 0);
    if (!b->edit.item || !A(c, 1)) {
        R32(c, (uint32_t)(b->edit.item ? paramErr : DB_NOT_EDITING));
        return;
    }
    gw32(A(c, 1), s32_cf_to_guest(field_text(b)));
    R32(c, noErr);
}

BRIDGE(b_SetDataBrowserEditText)
{
    BROWSER(b);
    CFTypeRef s = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!b->edit.item || !s || CFGetTypeID(s) != CFStringGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (b->edit.field) {
        ctl_text_put(b->edit.field, s);
    } else {
        if (b->edit.start_text) CFRelease(b->edit.start_text);
        b->edit.start_text = CFStringCreateCopy(NULL, s);
    }
    R32(c, noErr);
}

BRIDGE(b_GetDataBrowserEditText)
{
    BROWSER(b);
    CFTypeRef s = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!b->edit.item || !s || CFGetTypeID(s) != CFStringGetTypeID()) {
        R32(c, (uint32_t)(b->edit.item ? paramErr : DB_NOT_EDITING));
        return;
    }
    CFStringRef now = field_text(b);
    CFStringReplaceAll((CFMutableStringRef)s, now);
    CFRelease(now);
    R32(c, noErr);
}

static int scrap_text(void)
{
    int ok = 0;
    uint32_t slot = gcalloc(1, 4), size = gcalloc(1, 4);
    ctl_guest_call("_GetCurrentScrap", &slot, 1, &ok);
    int found = 0;
    uint32_t types[2] = {'utxt', 'TEXT'};
    for (int k = 0; ok && k < 2 && !found; ++k) {
        uint32_t args[3] = {gr32(slot), types[k], size};
        found = (int32_t)ctl_guest_call("_GetScrapFlavorSize", args, 3, &ok) == noErr;
    }
    gfree(slot);
    gfree(size);
    return found;
}

static int command_enabled(struct dbrowser *b, uint32_t command)
{
    if (!b->edit.item) return command == 'sall' && !(b->sel_flags & 2);
    int16_t s, e;
    field_selection(b, &s, &e);
    switch (command) {
    case 'cut ':
    case 'copy':
    case 'clea': return s != e;
    case 'past': return scrap_text();
    case 'sall': return 1;
    }
    return 0;
}

BRIDGE(b_EnableDataBrowserEditCommand)
{
    struct dbrowser *b = db_of(A(c, 0));
    R32(c, b && command_enabled(b, A(c, 1)));
}

BRIDGE(b_ExecuteDataBrowserEditCommand)
{
    BROWSER(b);
    if (!b->edit.item && A(c, 1) == 'sall') {
        R32(c, (uint32_t)db_select_all(b));
        return;
    }
    if (!command_enabled(b, A(c, 1)) || !b->edit.field) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint8_t cmd[14] = {0};
    uint32_t command = A(c, 1);
    memcpy(cmd + 4, &command, 4);
    uint32_t event = carbon_event_create('cmds', 1, nil);
    carbon_event_set_param(event, '----', 'hcmd', 14, cmd);
    ctl_send(event, b->edit.field);
    carbon_event_release(event);
    R32(c, noErr);
}

static CFNumberRef number(int64_t v) { return CFNumberCreate(NULL, kCFNumberSInt64Type, &v); }

static int64_t number_of(CFTypeRef n, int64_t fallback)
{
    int64_t v = fallback;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    return v;
}

static void put_numbers(CFMutableDictionaryRef d, CFStringRef key, struct dbrowser *b, int what)
{
    CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int k = 0; k < b->ncols; ++k) {
        struct dbcolumn *col = &b->cols[k];
        CFNumberRef n = number(what == 0 ? col->property : what == 1 ? col->width : col->order);
        CFArrayAppendValue(list, n);
        CFRelease(n);
    }
    CFDictionarySetValue(d, key, list);
    CFRelease(list);
}

BRIDGE(b_GetDataBrowserUserState)
{
    BROWSER(b);
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put_numbers(d, CFSTR("COLUMNS"), b, 0);
    put_numbers(d, CFSTR("COLWIDS"), b, 1);
    put_numbers(d, CFSTR("SORTDIR"), b, 2);
    CFNumberRef n = number(b->sort_property);
    CFDictionarySetValue(d, CFSTR("SORTCOL"), n);
    CFRelease(n);
    gw32(A(c, 1), s32_cf_to_guest(d));
    R32(c, noErr);
}

static CFArrayRef list_of(CFDictionaryRef d, CFStringRef key)
{
    CFTypeRef list = CFDictionaryGetValue(d, key);
    return list && CFGetTypeID(list) == CFArrayGetTypeID() ? list : NULL;
}

static int64_t entry(CFArrayRef list, CFIndex k, int64_t fallback)
{
    return list && k < CFArrayGetCount(list) ? number_of(CFArrayGetValueAtIndex(list, k), fallback) : fallback;
}

BRIDGE(b_SetDataBrowserUserState)
{
    BROWSER(b);
    CFTypeRef d = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFArrayRef cols = list_of(d, CFSTR("COLUMNS")), widths = list_of(d, CFSTR("COLWIDS")), orders = list_of(d, CFSTR("SORTDIR"));
    int at = 0;
    for (CFIndex k = 0; b->style == DB_LIST && cols && k < CFArrayGetCount(cols); ++k) {
        int index = 0;
        struct dbcolumn *col = db_column(b, (uint32_t)entry(cols, k, 0), &index);
        if (!col || index < at) continue;
        col->width = (uint16_t)entry(widths, k, col->width);
        col->order = entry(orders, k, col->order) == 2 ? 2 : 1;
        struct dbcolumn keep = *col;
        memmove(&b->cols[index], &b->cols[index + 1], sizeof(*b->cols) * (size_t)(b->ncols - index - 1));
        memmove(&b->cols[at + 1], &b->cols[at], sizeof(*b->cols) * (size_t)(b->ncols - 1 - at));
        b->cols[at++] = keep;
    }
    uint32_t property = (uint32_t)number_of(CFDictionaryGetValue(d, CFSTR("SORTCOL")), b->sort_property);
    if (property != b->sort_property) {
        b->sort_property = property;
        db_notify(b, 0, N_SORT_PROPERTY);
        db_sort(b, &b->root);
    }
    db_changed(b);
    R32(c, noErr);
}

BRIDGE(b_InitDataBrowserCustomCallbacks)
{
    if (!A(c, 0) || gr32(A(c, 0)) != 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    memset(g2h(A(c, 0) + 4), 0, 28);
    R32(c, noErr);
}

BRIDGE(b_SetDataBrowserCustomCallbacks)
{
    BROWSER(b);
    if (!A(c, 1) || gr32(A(c, 1)) != 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    memcpy(b->custom, g2h(A(c, 1) + 4), 28);
    db_changed(b);
    R32(c, noErr);
}

BRIDGE(b_GetDataBrowserCustomCallbacks)
{
    BROWSER(b);
    if (!A(c, 1) || gr32(A(c, 1)) != 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    memcpy(g2h(A(c, 1) + 4), b->custom, 28);
    R32(c, noErr);
}

int32_t db_set_path(struct dbrowser *b, uint32_t n, const uint32_t *path)
{
    if (!n || !path) return paramErr;
    uint32_t common = 0, old = b->target;
    while (common < n && common < (uint32_t)b->npath && b->path[common] == path[common]) ++common;
    if (!common) {
        db_retarget(b, path[0]);
        old = path[n - 1];
        common = 1;
    }
    for (int k = b->npath - 1; k >= (int)common; --k) {
        struct dbitem *it = db_find(b, b->path[k]);
        if (it && it->open) db_close(b, it, 0);
        if ((it = db_find(b, b->path[k]))) it->selected = 0;
    }
    uint32_t *next = calloc(n, sizeof(uint32_t));
    memcpy(next, path, sizeof(uint32_t) * n);
    free(b->path);
    b->path = next;
    b->npath = (int)n;
    b->target = path[n - 1];
    uint32_t parent = 0;
    for (uint32_t k = 1; k < n; ++k) {
        struct dbitem *up = k == 1 ? &b->root : db_find(b, parent), *it = db_find(b, path[k]);
        if (!it && up) {
            it = db_new_item(b, up, path[k]);
            db_notify(b, path[k], N_ADDED);
            it = db_find(b, path[k]);
        }
        if (!it) break;
        it->selected = 1;
        parent = path[k];
        if (k < common) continue;
        struct dbvalue v;
        db_request(b, it, 0, P_ALIAS, 0, &v);
        db_value_clear(&v);
        if (db_find(b, parent) == it) db_open(b, it);
    }
    if ((b->attributes & 1) && b->style == DB_COLUMN) {
        int need = (int)n * b->column_view_width - (int)db_row_area(b).size.width;
        struct cwindow *w = ctl_window(b->v);
        if (need > 0 && w) {
            int16_t r[4];
            wm_port_rect(w->port, r);
            uint32_t args[4] = {w->ref, (uint32_t)(r[3] - r[1] + need), (uint32_t)(r[2] - r[0]), 1};
            int ok = 0;
            ctl_guest_call("_SizeWindow", args, 4, &ok);
        }
    }
    if (b->target != old) db_notify(b, b->target, N_TARGET);
    db_changed(b);
    return noErr;
}

int32_t db_column_target(struct dbrowser *b, uint32_t t)
{
    uint32_t chain[64];
    int n = 0;
    uint32_t select = 0;
    struct dbvalue v;
    if (t) {
        db_request(b, NULL, t, P_CONTAINER, 0, &v);
        int container = (v.mask & V_BOOL) && v.boolean;
        db_value_clear(&v);
        if (!container) select = t;
    }
    uint32_t at = t;
    if (select) {
        db_request(b, NULL, t, P_PARENT, 0, &v);
        at = (v.mask & V_ITEM) ? v.item : 0;
        db_value_clear(&v);
    }
    while (at && n < 63) {
        chain[n++] = at;
        db_request(b, NULL, at, P_PARENT, 0, &v);
        uint32_t up = (v.mask & V_ITEM) ? v.item : 0;
        db_value_clear(&v);
        if (up == at) break;
        at = up;
    }
    chain[n++] = 0;
    uint32_t path[64];
    for (int k = 0; k < n; ++k) path[k] = chain[n - 1 - k];
    int32_t e = db_set_path(b, (uint32_t)n, path);
    if (select) {
        struct dbitem *it = db_find(b, select);
        if (it) db_select(b, 1, &select, 1);
    }
    return e;
}

BRIDGE(b_SetDataBrowserColumnViewPath)
{
    BROWSER(b);
    if (b->style != DB_COLUMN) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t n = A(c, 1);
    uint32_t *path = calloc(n ? n : 1, sizeof(uint32_t));
    if (n && A(c, 2)) memcpy(path, g2h(A(c, 2)), 4u * n);
    R32(c, (uint32_t)db_set_path(b, n, path));
    free(path);
}

BRIDGE(b_GetDataBrowserColumnViewPathLength)
{
    BROWSER(b);
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(A(c, 1), b->style == DB_COLUMN ? (uint32_t)b->npath : 0);
    R32(c, noErr);
}

BRIDGE(b_GetDataBrowserColumnViewPath)
{
    BROWSER(b);
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t n = b->style == DB_COLUMN ? (uint32_t)b->npath : 0;
    s32_handle_resize(A(c, 1), 4 * n);
    if (n) memcpy(g2h(gr32(A(c, 1))), b->path, 4 * n);
    R32(c, noErr);
}

BRIDGE(b_GetDataBrowserColumnViewDisplayType)
{
    BROWSER(b);
    if (A(c, 1)) gw32(A(c, 1), b->display_type);
    R32(c, noErr);
}

BRIDGE(b_SetDataBrowserColumnViewDisplayType)
{
    BROWSER(b);
    uint32_t type = A(c, 1);
    if (type != T_TEXT && type != T_ICON && type != T_ICON_TEXT) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    b->display_type = type;
    db_changed(b);
    R32(c, noErr);
}

struct axkey {
    uint32_t container, item, property, part;
    int32_t row, column;
};

static struct axkey *axkeys;
static int naxkeys, caxkeys;

static uint64_t ax_identifier(const struct axkey *k)
{
    for (int i = 0; i < naxkeys; ++i) {
        if (!memcmp(&axkeys[i], k, sizeof(*k))) return (uint64_t)i + 1;
    }
    if (naxkeys == caxkeys) {
        caxkeys = caxkeys ? caxkeys * 2 : 64;
        axkeys = realloc(axkeys, sizeof(*axkeys) * (size_t)caxkeys);
    }
    axkeys[naxkeys++] = *k;
    return (uint64_t)naxkeys;
}

BRIDGE(b_AXUIElementCreateWithDataBrowserAndItemInfo)
{
    struct dbrowser *b = db_of(A(c, 0));
    uint32_t info = A(c, 1);
    if (!b || !info || gr32(info) > 1) {
        R32(c, 0);
        return;
    }
    struct axkey k = {gr32(info + 4), gr32(info + 8), gr32(info + 12), gr32(info + 16), -1, -1};
    struct dbitem *it = k.item ? db_find(b, k.item) : NULL;
    int ok = it || !k.item;
    if (ok && k.property && b->style == DB_LIST && !db_column(b, k.property, NULL)) ok = 0;
    if (ok && it && k.part) {
        CGRect r;
        int32_t e = db_part_rect(b, it, k.property, k.part, &r);
        ok = e != DB_INVALID_PART && e != DB_PROPERTY_NOT_FOUND;
    }
    if (!ok) {
        R32(c, 0);
        return;
    }
    if (it) k.row = db_row_of(b, it);
    if (k.property) {
        int index = -1;
        db_column(b, k.property, &index);
        k.column = index;
    }
    if (gr32(info) == 1) {
        k.row = (int32_t)gr32(info + 20);
        k.column = (int32_t)gr32(info + 24);
    }
    uint64_t id = ax_identifier(&k);
    uint32_t args[3] = {b->v->ref, (uint32_t)id, (uint32_t)(id >> 32)};
    int found = 0;
    uint32_t el = ctl_guest_call("_AXUIElementCreateWithHIObjectAndIdentifier", args, 3, &found);
    R32(c, found ? el : 0);
}

BRIDGE(b_AXUIElementGetDataBrowserItemInfo)
{
    struct dbrowser *b = db_of(A(c, 1));
    uint32_t version = A(c, 2), out = A(c, 3);
    int ok = 0;
    uint32_t object = A(c, 0) ? ctl_guest_call("_AXUIElementGetHIObject", &c->args[0], 1, &ok) : 0;
    if (!b || !out || version > 1 || object != b->v->ref) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t slot = gcalloc(1, 8);
    uint32_t args[2] = {A(c, 0), slot};
    ctl_guest_call("_AXUIElementGetIdentifier", args, 2, &ok);
    uint64_t id = gr64(slot);
    gfree(slot);
    if (!id || id > (uint64_t)naxkeys || !axkeys[id - 1].item) {
        R32(c, (uint32_t)DB_ITEM_NOT_FOUND);
        return;
    }
    const struct axkey *k = &axkeys[id - 1];
    gw32(out, version);
    gw32(out + 4, k->container);
    gw32(out + 8, k->item);
    gw32(out + 12, k->property);
    gw32(out + 16, k->part);
    if (version == 1) {
        gw32(out + 20, (uint32_t)k->row);
        gw32(out + 24, (uint32_t)k->column);
    }
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_SetDataBrowserEditItem", b_SetDataBrowserEditItem),
    BFN("_GetDataBrowserEditItem", b_GetDataBrowserEditItem),
    BFN("_CopyDataBrowserEditText", b_CopyDataBrowserEditText),
    BFN("_SetDataBrowserEditText", b_SetDataBrowserEditText),
    BFN("_GetDataBrowserEditText", b_GetDataBrowserEditText),
    BFN("_EnableDataBrowserEditCommand", b_EnableDataBrowserEditCommand),
    BFN("_ExecuteDataBrowserEditCommand", b_ExecuteDataBrowserEditCommand),
    BFN("_GetDataBrowserUserState", b_GetDataBrowserUserState),
    BFN("_SetDataBrowserUserState", b_SetDataBrowserUserState),
    BFN("_InitDataBrowserCustomCallbacks", b_InitDataBrowserCustomCallbacks),
    BFN("_SetDataBrowserCustomCallbacks", b_SetDataBrowserCustomCallbacks),
    BFN("_GetDataBrowserCustomCallbacks", b_GetDataBrowserCustomCallbacks),
    BFN("_SetDataBrowserColumnViewPath", b_SetDataBrowserColumnViewPath),
    BFN("_GetDataBrowserColumnViewPathLength", b_GetDataBrowserColumnViewPathLength),
    BFN("_GetDataBrowserColumnViewPath", b_GetDataBrowserColumnViewPath),
    BFN("_GetDataBrowserColumnViewDisplayType", b_GetDataBrowserColumnViewDisplayType),
    BFN("_SetDataBrowserColumnViewDisplayType", b_SetDataBrowserColumnViewDisplayType),
    BFN("_AXUIElementCreateWithDataBrowserAndItemInfo", b_AXUIElementCreateWithDataBrowserAndItemInfo),
    BFN("_AXUIElementGetDataBrowserItemInfo", b_AXUIElementGetDataBrowserItemInfo),
    BFN("_NewDataBrowserAddDragItemUPP", bridge_upp_new),
    BFN("_NewDataBrowserAcceptDragUPP", bridge_upp_new),
    BFN("_NewDataBrowserReceiveDragUPP", bridge_upp_new),
    BFN("_NewDataBrowserPostProcessDragUPP", bridge_upp_new),
    BFN("_NewDataBrowserGetContextualMenuUPP", bridge_upp_new),
    BFN("_NewDataBrowserSelectContextualMenuUPP", bridge_upp_new),
    BFN("_NewDataBrowserItemHelpContentUPP", bridge_upp_new),
    BFN("_NewDataBrowserDrawItemUPP", bridge_upp_new),
    BFN("_NewDataBrowserEditItemUPP", bridge_upp_new),
    BFN("_NewDataBrowserHitTestUPP", bridge_upp_new),
    BFN("_NewDataBrowserTrackingUPP", bridge_upp_new),
    BFN("_NewDataBrowserItemDragRgnUPP", bridge_upp_new),
    BFN("_NewDataBrowserItemAcceptDragUPP", bridge_upp_new),
    BFN("_NewDataBrowserItemReceiveDragUPP", bridge_upp_new),
    BFN("_DisposeDataBrowserAddDragItemUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserAcceptDragUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserReceiveDragUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserPostProcessDragUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserGetContextualMenuUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserSelectContextualMenuUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserItemHelpContentUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserDrawItemUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserEditItemUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserHitTestUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserTrackingUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserItemDragRgnUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserItemAcceptDragUPP", bridge_upp_dispose),
    BFN("_DisposeDataBrowserItemReceiveDragUPP", bridge_upp_dispose),
    BFN("_InvokeDataBrowserAddDragItemUPP", bridge_upp_invoke4),
    BFN("_InvokeDataBrowserAcceptDragUPP", bridge_upp_invoke3),
    BFN("_InvokeDataBrowserReceiveDragUPP", bridge_upp_invoke3),
    BFN("_InvokeDataBrowserPostProcessDragUPP", bridge_upp_invoke3),
    BFN("_InvokeDataBrowserGetContextualMenuUPP", bridge_upp_invoke5),
    BFN("_InvokeDataBrowserSelectContextualMenuUPP", bridge_upp_invoke5),
    BFN("_InvokeDataBrowserItemHelpContentUPP", bridge_upp_invoke6),
    BFN("_InvokeDataBrowserDrawItemUPP", bridge_upp_invoke7),
    BFN("_InvokeDataBrowserEditItemUPP", bridge_upp_invoke6),
    BFN("_InvokeDataBrowserHitTestUPP", bridge_upp_invoke5),
    BFN("_InvokeDataBrowserTrackingUPP", bridge_upp_invoke6),
    BFN("_InvokeDataBrowserItemDragRgnUPP", bridge_upp_invoke5),
    BFN("_InvokeDataBrowserItemAcceptDragUPP", bridge_upp_invoke5),
    BFN("_InvokeDataBrowserItemReceiveDragUPP", bridge_upp_invoke5),
};

void db_phase4_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
