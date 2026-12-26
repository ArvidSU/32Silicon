#ifndef S32_DATA_BROWSER_H
#define S32_DATA_BROWSER_H

#import "carbon_controls.h"

enum {
    DB_LIST = 'lstv',
    DB_COLUMN = 'clmv',
    DB_ITEM_NOT_FOUND = -4971,
    DB_PROPERTY_NOT_FOUND = -4972,
    DB_INVALID_PART = -4973,
    DB_NOT_ADDED = -4975,
    DB_BAD_OPERATION = -30580,
    DB_NOT_EDITING = -30581,
    DB_BAD_VIEW_STYLE = -4970,
    DB_BAD_DATA_REF = -4974,
    DB_NOT_SUPPORTED = -4979,
    P_ACTIVE = 1,
    P_SELECTABLE = 2,
    P_EDITABLE = 3,
    P_CONTAINER = 4,
    P_OPENABLE = 5,
    P_CLOSABLE = 6,
    P_SORTABLE = 7,
    P_SELF = 8,
    P_ALIAS = 9,
    P_PREVIEW = 10,
    P_PARENT = 11,
    N_ADDED = 1,
    N_REMOVED = 2,
    N_EDIT_STARTED = 3,
    N_EDIT_STOPPED = 4,
    N_SELECTED = 5,
    N_DESELECTED = 6,
    N_DOUBLE_CLICKED = 7,
    N_OPENED = 8,
    N_CLOSING = 9,
    N_CLOSED = 10,
    N_SORTING = 11,
    N_SORTED = 12,
    N_USER_STATE = 13,
    N_SELECTION_SET = 14,
    N_TARGET = 15,
    N_USER_TOGGLED = 16,
    N_SORT_PROPERTY = 1001,
    T_CUSTOM = 0x3F3F3F3F,
    T_ICON = 'icnr',
    T_TEXT = 'text',
    T_DATE = 'date',
    T_SLIDER = 'sldr',
    T_CHECKBOX = 'chbx',
    T_PROGRESS = 'prog',
    T_RANK = 'rank',
    T_POPUP = 'menu',
    T_ICON_TEXT = 'ticn',
    S_SELECTED = 1,
    S_OPEN = 2,
    S_DRAG_TARGET = 4,
};

enum {
    V_TEXT = 1 << 0,
    V_ICON = 1 << 1,
    V_VALUE = 1 << 2,
    V_MIN = 1 << 3,
    V_MAX = 1 << 4,
    V_BOOL = 1 << 5,
    V_MENU = 1 << 6,
    V_DRAW_STATE = 1 << 7,
    V_BUTTON = 1 << 8,
    V_TRANSFORM = 1 << 9,
    V_DATE = 1 << 10,
    V_ITEM = 1 << 11,
};

struct dbvalue {
    uint32_t mask;
    CFStringRef text;
    uint32_t icon;
    int32_t value, minimum, maximum;
    uint8_t boolean;
    uint32_t menu;
    uint32_t draw_state, button, transform;
    int64_t date;
    uint32_t item;
};

struct dbcell {
    uint32_t property;
    int known;
    struct dbvalue v;
};

struct dbitem {
    uint32_t id, seq;
    struct dbitem *parent;
    int selected, open, drag_target, is_container, active;
    int depth;
    uint16_t row_height;
    int has_row_height;
    struct dbcell *cells;
    int ncells;
    struct dbitem **kids;
    int nkids, ckids;
    struct dbitem *hash_next;
};

struct dbcolumn {
    uint32_t property, type, flags;
    uint16_t minimum, maximum, width;
    int16_t title_offset;
    CFStringRef title;
    uint16_t initial_order, order;
    uint8_t font_style[24];
    uint8_t content[6];
};

struct dbreq {
    uint32_t guest;
    uint32_t property, column, accepts;
    int set;
    struct dbvalue v;
    struct dbreq *outer;
};

struct dbedit {
    uint32_t item, property;
    struct hiobject *field;
    CFStringRef start_text;
};

struct dbrowser {
    struct hiobject *v;
    uint32_t style;
    uint32_t attributes, sel_flags, target, sort_property;
    int active_items, has_h, has_v, plain, var_width, var_height, hilite, brdr;
    int16_t inset[4];
    uint32_t scroll_top, scroll_left;
    uint16_t row_height, column_width, column_view_width, header_height;
    double metrics[6];
    int metric_default[6];
    uint32_t disclosure, seq;
    int expandable, depth;
    struct dbcolumn *cols;
    int ncols;
    struct dbitem root;
    struct dbitem **hash;
    int hash_size, count;
    uint32_t cb[10];
    uint32_t custom[7];
    uint32_t anchor;
    struct dbitem **rows;
    int nrows, rows_valid;
    uint32_t notifying[16][2];
    int nnotifying;
    struct dbedit edit;
    uint32_t *path;
    int npath;
    uint32_t display_type;
    uint32_t key_filter, validation;
    uint32_t click_item;
    double click_time;
    CFMutableStringRef type_select;
    double type_time;
    int focused, tracking, drawing;
    struct dbrowser *next;
};

const struct ctl_kind *ctl_browser_kind(void);
struct dbrowser *db_of(uint32_t ref);
struct dbitem *db_find(struct dbrowser *b, uint32_t id);
void db_value_clear(struct dbvalue *v);
void db_value_copy(struct dbvalue *to, const struct dbvalue *from);
int32_t db_request(struct dbrowser *b, struct dbitem *it, uint32_t id, uint32_t property, uint32_t column, struct dbvalue *out);
void db_notify(struct dbrowser *b, uint32_t item, uint32_t message);
struct dbcell *db_cell(struct dbitem *it, uint32_t property, int make);
struct dbcolumn *db_column(struct dbrowser *b, uint32_t property, int *index);
void db_rows(struct dbrowser *b);
int db_row_of(struct dbrowser *b, struct dbitem *it);
int db_row_height(struct dbrowser *b, struct dbitem *it);
CGRect db_content(struct dbrowser *b);
CGRect db_row_area(struct dbrowser *b);
CGRect db_vbar(struct dbrowser *b);
CGRect db_hbar(struct dbrowser *b);
int db_column_left(struct dbrowser *b, int index);
int db_column_width(struct dbrowser *b, int index);
int db_row_top(struct dbrowser *b, int row);
int db_total_height(struct dbrowser *b);
int db_total_width(struct dbrowser *b);
int32_t db_part_rect(struct dbrowser *b, struct dbitem *it, uint32_t property, uint32_t part, CGRect *out);
int32_t db_select(struct dbrowser *b, uint32_t n, const uint32_t *ids, uint32_t operation);
void db_fetch(struct dbrowser *b, struct dbitem *it, uint32_t property);
void db_prepare(struct dbrowser *b, CGRect clip);
int32_t db_select_all(struct dbrowser *b);
void db_retarget(struct dbrowser *b, uint32_t t);
int db_ask(struct dbrowser *b, uint32_t id, uint32_t property, int fallback);
void db_sort(struct dbrowser *b, struct dbitem *c);
int32_t db_open(struct dbrowser *b, struct dbitem *c);
int32_t db_close(struct dbrowser *b, struct dbitem *c, int user);
void db_clamp_scroll(struct dbrowser *b);
void db_changed(struct dbrowser *b);
void db_draw(struct hiobject *v, CGContextRef cg, int16_t part);
int32_t db_track(struct dbrowser *b, uint32_t event);
int32_t db_key(struct dbrowser *b, UniChar ch, uint32_t modifiers);
void db_end_edit(struct dbrowser *b, int commit);
int32_t db_start_edit(struct dbrowser *b, uint32_t item, uint32_t property);
uint32_t db_item_state(struct dbrowser *b, struct dbitem *it);
void db_phase4_register(void);
struct dbitem *db_new_item(struct dbrowser *b, struct dbitem *parent, uint32_t id);
int32_t db_set_path(struct dbrowser *b, uint32_t n, const uint32_t *path);
int32_t db_column_target(struct dbrowser *b, uint32_t t);
int db_editing_focus(void);
int32_t db_drag(struct dbrowser *b, uint32_t event, uint32_t kind);

#endif
