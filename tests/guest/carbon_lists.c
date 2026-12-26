// sdk: 10.6
// The List Manager (docs/specs/carbon-dialogs.md, Phase 3). Clicks are posted as Carbon events
// and taken with WaitNextEvent before LClick, as an application's event loop does. Expected
// results come from documentation only:
// - Inside Macintosh: More Macintosh Toolbox (1993), ch. 4: the list record (visible and
//   dataBounds "1 greater than the ... coordinates of the last ... cell"; "By default, the List
//   Manager enables ... vertical autoscrolling for a list if the list includes a vertical scroll
//   bar"; selFlags cleared at creation; lastClick "both the h and v fields ... contain negative
//   numbers" before a click); LNew (a cell size of (0,0) gives "the sum of the ascent, descent, and
//   leading of the current font" (real macOS leaves the leading out) and "(rView.right - rView.left) DIV (dataBounds.right -
//   dataBounds.left)"; it "returns NIL ... if LNew cannot load the resource specified by
//   theProc", but real macOS uses the standard text definition then); LSetCell, LGetCell ("If the
//   cell data is longer than dataLen, only dataLen bytes are copied
//   and the dataLen parameter is unchanged"), LAddToCell, LClrCell, LGetCellDataLocation
//   ("the first byte of cell data is located at ... cells^ + offset"; invalid cells give -1);
//   LAddRow and LAddColumn (return "the row number of the first row added"; "If the row number
//   ... is not already in the list, then new last rows are added"; later rows renumbered; "New
//   cells ... are initially empty"); LDelRow and LDelColumn ("If the row specified by rowNum is
//   invalid, then nothing is done"); LSetSelect and LGetSelect (next searches "cells in row
//   theCell.v, and then cells in the next row"); LNextCell; LRect ("(0,0,0,0)" outside the list, but
//   real macOS gives the place such a cell would have);
//   LScroll ("will not scroll beyond the data bounds"); LAutoScroll ("the first selected cell is in
//   the upper-left corner"); LSize ("adjusts the lower-right side"); LCellSize ("updates the list's
//   visible rectangle"); LSetDrawingMode; LActivate; LSearch (the default match "returns 0 if the
//   search data exactly matches the cell data, but ... considers the strings 'Rose' and 'rose' to be
//   equivalent"; a custom match function gets the cell data first and returns 0 for a match);
//   LClick and the selection rules of "Selection of List Items" and "Customizing Cell
//   Highlighting" (a plain click selects one cell; dragging leaves "only the last cell"; Shift
//   selects the range from the selected cell, losing discontiguity, or from the newly clicked cell
//   to the last selected cell when it precedes the first; Command toggles; a Command-drag adds or
//   removes the cells the mouse is over according to the first cell; lOnlyOne, lExtendDrag, lNoNilHilite); "LClick ... returns
//   TRUE if the click was a double-click"; clicks in the scroll bar scroll the list; the click-loop
//   procedure is called "until the user releases the mouse button" and returning FALSE makes LClick
//   return at once; the LDEF messages lInitMsg, lDrawMsg, lHiliteMsg, lCloseMsg, with the cell's
//   rectangle, data offset and length, and LDraw "makes the list's graphics port the current port,
//   sets the clipping region to the cell's rectangle"; LUpdate redraws "all visible cells ... that
//   intersect the region".
// - Lists.h: the ListRec layout and the Carbon accessors ("in Carbon use Get/SetListViewBounds"
//   and the rest); lDrawingModeOff 8 in listFlags; CreateCustomList and RegisterListDefinition.
// - Lists.h: StandardIconListCellDataRec, the cell data of kListDefStandardIconType lists; Icons.h:
//   NewIconSuite, AddIconToSuite, PlotIconSuite, RegisterIconRefFromIconFamily, PlotIconRef ('ICN#'
//   is a 32 x 32 1-bit icon followed by its mask). The icon LDEF plots the cell's icon suite or
//   IconRef with those calls, 32 x 32, centred with the line of its name below it.
// - Decisions of docs/specs/carbon-dialogs.md are marked "(decision)".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"
#include "carbon_ui_input.h"
#include "qd_check.h"

static void icon_row(const char *label, GWorldPtr gw, int y)
{
    printf("%s ", label);
    for (int x = 12; x < 52; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v;
}

static int icon_cell(ListHandle l, GWorldPtr gw, Handle icon, const char *name)
{
    StandardIconListCellDataRec rec;
    memset(&rec, 0, sizeof(rec));
    rec.iconHandle = icon;
    rec.size = 12;
    rec.name[0] = (unsigned char)strlen(name);
    memcpy(rec.name + 1, name, rec.name[0]);
    Cell c = {0, 0};
    LSetCell(&rec, sizeof(rec), c, l);
    SetGWorld(gw, NULL);
    qd_fill(gw, 0x00FF00);
    LDraw(c, l);
    return (int)sizeof(rec);
}

static WindowRef w;

static void rect(const char *label, const Rect *r) { printf("%s %d %d %d %d\n", label, r->top, r->left, r->bottom, r->right); }

static void visible(const char *label, ListHandle l)
{
    Rect r = {0, 0, 0, 0};
    if (l) r = (**l).visible;
    rect(label, &r);
}

static void cell_text(const char *label, ListHandle l, short h, short v)
{
    char buf[64];
    short len = 63;
    Cell c = {v, h};
    buf[0] = 0;
    if (l) LGetCell(buf, &len, c, l);
    else len = -1;
    if (len >= 0 && len < 64) buf[len] = 0;
    printf("%s (%d,%d) \"%s\" length %d\n", label, h, v, len >= 0 ? buf : "", len);
}

static void selection(const char *label, ListHandle l)
{
    printf("%s:", label);
    Cell c = {0, 0};
    int any = 0;
    while (l && LGetSelect(true, &c, l)) {
        printf(" %d", c.v);
        any = 1;
        if (!LNextCell(true, true, &c, l)) break;
    }
    printf("%s\n", any ? "" : " none");
}

static Point cell_point(short row) { Point p = {(short)(20 + 16 * row + 8), 70}; return p; }

static Boolean click_row(ListHandle l, short row, UInt32 modifiers, UInt32 clicks)
{
    Point p = cell_point(row);
    dt_click(w, p.h, p.v, modifiers, clicks);
    dt_watch("LClick");
    dt_take_mouse_down();
    Boolean dbl = l ? LClick(p, (EventModifiers)modifiers, l) : false;
    cc_flush();
    return dbl;
}

static void drag_rows(ListHandle l, short from, short to, UInt32 modifiers)
{
    Point a = cell_point(from), b = cell_point(to), g = dt_global(w, a.h, a.v), end = dt_global(w, b.h, b.v);
    ui_modifiers = modifiers;
    ui_press(g.h, g.v);
    ui_step(kEventMouseDragged, end.h, end.v);
    ui_step(kEventMouseUp, end.h, end.v);
    ui_run();
    LClick(a, (EventModifiers)modifiers, l);
    ui_end();
    ui_modifiers = 0;
}

static void clear(ListHandle l)
{
    Cell c = {0, 0};
    while (l && LGetSelect(true, &c, l)) LSetSelect(false, c, l);
}

static int search_calls, search_cell_len = -1, search_data_len = -1;
static pascal short starts_with(Ptr cellData, Ptr searchData, short cellLen, short searchLen)
{
    if (!search_calls++) {
        search_cell_len = cellLen;
        search_data_len = searchLen;
    }
    return cellLen >= searchLen && !memcmp(cellData, searchData, (size_t)searchLen) ? 0 : 1;
}

static int loop_calls;
static Boolean loop_result = true;
static pascal Boolean click_loop(void)
{
    ++loop_calls;
    return loop_result;
}

static int ldef_init, ldef_draws, ldef_hilites, ldef_closes, ldef_draw_row = -1, ldef_len = -1, ldef_offset = -1;
static int ldef_selected = -1, ldef_port_ok = -1, ldef_clip_ok = -1, ldef_rect_ok = -1, ldef_row2_draws, ldef_row0_draws;
static ListHandle ldef_list;
static pascal void ldef(short message, Boolean selected, Rect *r, Cell cell, short offset, short len, ListHandle l)
{
    switch (message) {
    case lInitMsg:
        ++ldef_init;
        ldef_list = l;
        break;
    case lDrawMsg: {
        ++ldef_draws;
        if (cell.v == 2) ++ldef_row2_draws;
        if (cell.v == 0) ++ldef_row0_draws;
        ldef_draw_row = cell.v;
        ldef_len = len;
        ldef_offset = offset;
        ldef_selected = selected;
        GrafPtr port = NULL;
        GetPort(&port);
        ldef_port_ok = port == (GrafPtr)(**l).port;
        RgnHandle clip = NewRgn();
        GetClip(clip);
        Rect cb;
        GetRegionBounds(clip, &cb);
        ldef_clip_ok = EqualRect(&cb, r);
        DisposeRgn(clip);
        Rect lr;
        LRect(&lr, cell, l);
        ldef_rect_ok = EqualRect(&lr, r);
        break;
    }
    case lHiliteMsg:
        ++ldef_hilites;
        ldef_selected = selected;
        break;
    case lCloseMsg: ++ldef_closes; break;
    }
}

int main(void)
{
    w = ui_window(kDocumentWindowClass, 0, 100, 100, 400, 500, 'W');
    ShowWindow(w);
    SelectWindow(w);
    SetPortWindowPort(w);
    ui_ready();
    TextFont(kFontIDGeneva);
    TextSize(12);
    FontInfo fi = {0, 0, 0, 0};
    GetFontInfo(&fi);

    Rect view = {20, 20, 68, 120};
    ListBounds data = {0, 0, 10, 1};
    Point size = {16, 100};
    ListHandle l = LNew(&view, &data, size, 0, w, true, false, false, true);
    printf("LNew %d\n", l != NULL);
    Rect zero = {0, 0, 0, 0};
    rect("rView", l ? &(**l).rView : &zero);
    printf("port is the window's %d\n", l && (**l).port == (GrafPtr)GetWindowPort(w));
    printf("cellSize %d %d\n", l ? (**l).cellSize.v : -1, l ? (**l).cellSize.h : -1);
    visible("visible", l);
    rect("dataBounds", l ? &(**l).dataBounds : &zero);
    printf("vertical bar %d, horizontal bar %d\n", l && (**l).vScroll != NULL, l && (**l).hScroll != NULL);
    printf("selFlags %d, lActive (decision) %d, listFlags %d\n", l ? (**l).selFlags : -1, l ? (**l).lActive : -1,
           l ? (**l).listFlags : -1);
    Cell last = l ? LLastClick(l) : (Cell){0, 0};
    printf("no click yet: last click negative %d\n", last.h < 0 && last.v < 0);
    printf("refCon %ld, userHandle NULL %d\n", l ? (long)(**l).refCon : -1L, l && (**l).userHandle == NULL);
    printf("indent inside the cell %d\n",
           l && (**l).indent.v > 0 && (**l).indent.v < 16 && (**l).indent.h >= 0 && (**l).indent.h < 100);
    ControlRef bar = l ? (**l).vScroll : NULL;
    Rect barRect = {0, 0, 0, 0};
    if (bar) GetControlBounds(bar, &barRect);
    printf("scroll bar just right of the view %d, value %d, maximum before the list is drawn %d\n", barRect.left == 120,
           bar ? (int)GetControlValue(bar) : -1, bar ? (int)GetControlMaximum(bar) : -1);

    LUpdate(NULL, l);
    printf("maximum after LUpdate %d\n", bar ? (int)GetControlMaximum(bar) : -1);

    Rect view2 = {20, 200, 68, 300};
    ListBounds data2 = {0, 0, 4, 2};
    Point automatic = {0, 0};
    ListHandle l2 = LNew(&view2, &data2, automatic, 0, w, true, false, false, false);
    printf("cell size (0,0): height is ascent+descent %d, width is view width / columns %d\n",
           l2 && (**l2).cellSize.v == fi.ascent + fi.descent, l2 && (**l2).cellSize.h == 50);

    Cell c00 = {0, 0}, c01 = {1, 0}, c02 = {2, 0};
    LSetCell("Apple", 5, c00, l);
    LSetCell("Banana", 6, c01, l);
    LSetCell("Cherry", 6, c02, l);
    cell_text("LGetCell", l, 0, 0);
    char buf[16];
    short len = 3;
    if (l) LGetCell(buf, &len, c00, l);
    printf("LGetCell into 3 bytes: \"%.3s\" length %d\n", buf, len);
    LAddToCell(" pie", 4, c00, l);
    cell_text("LAddToCell", l, 0, 0);
    short off = -9, dlen = -9;
    if (l) LGetCellDataLocation(&off, &dlen, c00, l);
    printf("LGetCellDataLocation length %d, the data is at the offset %d\n", dlen,
           l && off >= 0 && !memcmp(*(**l).cells + off, "Apple pie", 9));
    Cell bad = {20, 0};
    off = dlen = 0;
    if (l) LGetCellDataLocation(&off, &dlen, bad, l);
    printf("invalid cell location %d %d\n", off, dlen);
    LClrCell(c00, l);
    cell_text("LClrCell", l, 0, 0);
    LSetCell("Apple", 5, c00, l);

    printf("LAddRow(2, 1) %d\n", l ? LAddRow(2, 1, l) : -1);
    rect("dataBounds", l ? &(**l).dataBounds : &zero);
    cell_text("old row 1 moved to", l, 0, 3);
    cell_text("new cells are empty", l, 0, 1);
    printf("LAddRow(1, 100) adds a last row: %d\n", l ? LAddRow(1, 100, l) : -1);
    LDelRow(2, 1, l);
    cell_text("LDelRow(2, 1)", l, 0, 1);
    LDelRow(1, 100, l);
    printf("LDelRow of an invalid row does nothing: rows %d\n", l ? (**l).dataBounds.bottom : -1);
    printf("LAddColumn(1, 0) %d\n", l ? LAddColumn(1, 0, l) : -1);
    cell_text("old column 0 moved to", l, 1, 0);
    cell_text("new column empty", l, 0, 0);
    LDelColumn(1, 0, l);
    cell_text("LDelColumn(1, 0)", l, 0, 0);
    printf("columns %d\n", l ? (**l).dataBounds.right : -1);

    LSetSelect(true, c02, l);
    Cell c = c02;
    printf("LGetSelect at (0,2) %d, at (0,1) %d\n", l && LGetSelect(false, &c, l), l && LGetSelect(false, &c01, l));
    c = c00;
    Boolean found = l && LGetSelect(true, &c, l);
    printf("LGetSelect next from (0,0) %d at %d %d\n", found, c.h, c.v);
    Cell c03 = {3, 0};
    c = c03;
    printf("LGetSelect next from (0,3) %d\n", l && LGetSelect(true, &c, l));
    LSetSelect(false, c02, l);
    selection("after deselecting", l);

    c = c00;
    found = l && LNextCell(false, true, &c, l);
    printf("LNextCell down from (0,0) %d at %d %d\n", found, c.h, c.v);
    c = c00;
    printf("LNextCell across in a one-column list %d, neither %d\n", l && LNextCell(true, false, &c, l),
           l && LNextCell(false, false, &c, l));
    Cell lastRow = {10, 0};
    printf("LNextCell down from the last row %d\n", l && LNextCell(false, true, &lastRow, l));
    c = c00;
    LNextCell(true, true, &c, l2);
    printf("LNextCell in two columns: %d %d", c.h, c.v);
    LNextCell(true, true, &c, l2);
    printf(", then %d %d\n", c.h, c.v);

    Rect cr = zero;
    if (l) LRect(&cr, c01, l);
    rect("LRect (0,1)", &cr);
    Cell outside = {50, 0};
    cr = view;
    if (l) LRect(&cr, outside, l);
    rect("LRect outside the list", &cr);

    LScroll(0, 2, l);
    visible("LScroll(0, 2)", l);
    printf("scroll bar value follows (decision) %d\n", bar ? (int)GetControlValue(bar) : -1);
    cr = zero;
    if (l) LRect(&cr, c02, l);
    printf("LRect follows the scroll: top %d\n", cr.top);
    LScroll(0, 100, l);
    visible("LScroll pinned at the end", l);
    LScroll(0, -100, l);
    visible("LScroll pinned at the start", l);
    Cell c04 = {4, 0};
    LSetSelect(true, c04, l);
    LAutoScroll(l);
    visible("LAutoScroll to (0,4)", l);
    LSetSelect(false, c04, l);
    LScroll(0, -100, l);

    LSize(100, 64, l);
    rect("LSize 100 x 64: rView", l ? &(**l).rView : &zero);
    visible("visible", l);
    Point big = {32, 100};
    LCellSize(big, l);
    printf("LCellSize: %d %d\n", l ? (**l).cellSize.v : -1, l ? (**l).cellSize.h : -1);
    visible("visible", l);
    LCellSize(size, l);
    LSize(100, 48, l);
    visible("restored", l);

    LSetDrawingMode(false, l);
    printf("LSetDrawingMode(false): listFlags %d\n", l ? (**l).listFlags : -1);
    LSetDrawingMode(true, l);
    printf("LSetDrawingMode(true): listFlags %d\n", l ? (**l).listFlags : -1);
    LActivate(false, l);
    printf("LActivate(false): lActive %d, GetListActive %d\n", l ? (**l).lActive : -1, l ? GetListActive(l) : -1);
    LActivate(true, l);

    c = c00;
    found = l && LSearch("banana", 6, NULL, &c, l);
    printf("LSearch banana %d at %d %d\n", found, c.h, c.v);
    c = c01;
    printf("LSearch from (0,1) for apple %d, for the prefix Ban %d\n", l && LSearch("apple", 5, NULL, &c, l),
           l && LSearch("Ban", 3, NULL, &(Cell){0, 0}, l));
    c = c00;
    found = l && LSearch("Ch", 2, NewListSearchUPP(starts_with), &c, l);
    printf("custom match %d at %d %d, first call cell length %d search length %d\n", found, c.h, c.v, search_cell_len,
           search_data_len);

    LSize(100, 96, l);
    printf("click on row 1 returns %d\n", click_row(l, 1, 0, 1));
    selection("selected", l);
    last = l ? LLastClick(l) : (Cell){0, 0};
    printf("LLastClick %d %d\n", last.h, last.v);
    click_row(l, 2, 0, 1);
    selection("click on row 2", l);
    click_row(l, 4, shiftKey, 1);
    selection("shift-click on row 4", l);
    click_row(l, 3, cmdKey, 1);
    selection("command-click on row 3", l);
    click_row(l, 0, cmdKey, 1);
    selection("command-click on row 0", l);
    click_row(l, 3, shiftKey, 1);
    selection("shift-click on row 3 loses the discontiguity", l);
    click_row(l, 2, 0, 1);
    click_row(l, 3, shiftKey, 1);
    click_row(l, 0, shiftKey, 1);
    selection("shift-click before the first selected cell", l);
    clear(l);
    drag_rows(l, 0, 2, 0);
    selection("drag from row 0 to row 2", l);
    click_row(l, 0, 0, 1);
    drag_rows(l, 1, 3, cmdKey);
    selection("command-drag from row 1 to row 3 changes the cells the mouse is over", l);
    drag_rows(l, 2, 3, cmdKey);
    selection("command-drag over rows 2 to 3", l);
    clear(l);
    drag_rows(l, 1, 3, shiftKey);
    selection("shift-drag from row 1 to row 3 with nothing selected", l);
    SetListSelectionFlags(l, lExtendDrag);
    clear(l);
    drag_rows(l, 0, 2, 0);
    selection("lExtendDrag: drag from row 0 to row 2", l);
    SetListSelectionFlags(l, lOnlyOne);
    click_row(l, 1, 0, 1);
    click_row(l, 3, shiftKey, 1);
    selection("lOnlyOne: shift-click", l);
    click_row(l, 0, cmdKey, 1);
    selection("lOnlyOne: command-click", l);
    SetListSelectionFlags(l, lNoNilHilite);
    click_row(l, 5, 0, 1);
    selection("lNoNilHilite: click on an empty cell", l);
    SetListSelectionFlags(l, 0);
    click_row(l, 1, 0, 1);
    printf("double-click returns %d\n", click_row(l, 1, 0, 2));

    Point page = {21, 128};
    while (bar && page.v < 116 && TestControl(bar, page) != kControlPageDownPart) ++page.v;
    Point page_at = dt_global(w, page.h, page.v);
    ui_press(page_at.h, page_at.v);
    ui_step(kEventMouseUp, page_at.h, page_at.v);
    ui_run();
    LClick(page, 0, l);
    ui_end();
    printf("click below the thumb scrolls a page less one row: top %d\n", l ? (**l).visible.top : -1);
    LScroll(0, -100, l);

    SetListClickLoop(l, NewListClickLoopUPP(click_loop));
    printf("GetListClickLoop %d\n", l && GetListClickLoop(l) == (ListClickLoopUPP)click_loop);
    drag_rows(l, 0, 2, 0);
    printf("click loop called %d\n", loop_calls > 0);
    loop_result = false;
    drag_rows(l, 1, 3, 0);
    selection("a click loop returning false ends LClick", l);
    loop_result = true;
    SetListClickLoop(l, NULL);

    if (l) {
        Rect r1, r2 = {30, 30, 60, 110};
        Point ind = {3, 4};
        Cell lc = {2, 0};
        GrafPtr port = (**l).port;
        printf("getters: view %d, port %d, size %d, visible %d, bars %d %d, active %d, click time %d, click loc %d, "
               "mouse loc %d, data bounds %d, data handle %d, flags %d, selection flags %d\n",
               EqualRect(GetListViewBounds(l, &r1), &(**l).rView), GetListPort(l) == (CGrafPtr)(**l).port,
               GetListCellSize(l, &ind)->v == (**l).cellSize.v, EqualRect(GetListVisibleCells(l, &r1), &(**l).visible),
               GetListVerticalScrollBar(l) == (**l).vScroll, GetListHorizontalScrollBar(l) == NULL,
               GetListActive(l) == (**l).lActive, GetListClickTime(l) == (**l).clikTime,
               GetListClickLocation(l, &ind)->h == (**l).clikLoc.h, GetListMouseLocation(l, &ind)->v == (**l).mouseLoc.v,
               EqualRect(GetListDataBounds(l, &r1), &(**l).dataBounds), GetListDataHandle(l) == (**l).cells,
               GetListFlags(l) == (OptionBits)(UInt8)(**l).listFlags,
               GetListSelectionFlags(l) == (OptionBits)(UInt8)(**l).selFlags);
        SetListViewBounds(l, &r2);
        int view_ok = EqualRect(&(**l).rView, &r2);
        SetListViewBounds(l, &view);
        SetListPort(l, (CGrafPtr)port);
        SetListCellIndent(l, &ind);
        int indent_ok = (**l).indent.v == ind.v && (**l).indent.h == ind.h;
        SetListClickTime(l, 1234);
        SetListLastClick(l, &lc);
        SetListRefCon(l, 0x1234);
        Handle uh = NewHandle(4);
        SetListUserHandle(l, uh);
        SetListFlags(l, lDoVAutoscroll | lDoHAutoscroll);
        SetListSelectionFlags(l, lNoDisjoint);
        Cell lastc = LLastClick(l);
        printf("setters: view %d, indent %d, click time %d, last click %d, refcon %d %d, user handle %d %d, flags %d, "
               "selection flags %d\n",
               view_ok, indent_ok, (**l).clikTime == 1234, lastc.v == 2, (**l).refCon == 0x1234,
               GetListRefCon(l) == 0x1234, (**l).userHandle == uh, GetListUserHandle(l) == uh, (**l).listFlags == 3,
               (**l).selFlags == lNoDisjoint);
        printf("GetListDefinition NULL (decision) %d\n", GetListDefinition(l) == NULL);
        SetListUserHandle(l, NULL);
        DisposeHandle(uh);
    } else {
        printf("no list\n");
    }

    ListDefSpec spec;
    spec.defType = kListDefUserProcType;
    spec.u.userProc = NewListDefUPP(ldef);
    Rect view3 = {120, 20, 168, 120};
    ListBounds data3 = {0, 0, 3, 1};
    ListHandle cl = NULL;
    OSStatus err = CreateCustomList(&view3, &data3, size, &spec, w, true, false, false, false, &cl);
    printf("CreateCustomList %d, init message %d for this list %d\n", (int)err, ldef_init, cl && ldef_list == cl);
    LSetCell("x", 1, c00, cl);
    short xoff = -1, xlen = -1;
    if (cl) LGetCellDataLocation(&xoff, &xlen, c00, cl);
    printf("LSetCell draws: %d, row %d, length %d, offset matches %d, selected %d\n", ldef_draws > 0, ldef_draw_row,
           ldef_len, ldef_offset == xoff, ldef_selected);
    printf("in the LDEF: list port current %d, clip is the cell %d, rect is LRect's %d\n", ldef_port_ok, ldef_clip_ok,
           ldef_rect_ok);
    LSetSelect(true, c00, cl);
    printf("LSetSelect sends lHiliteMsg (decision) %d, selected %d\n", ldef_hilites > 0, ldef_selected);
    LDraw(c01, cl);
    printf("LDraw (0,1): row %d, length %d\n", ldef_draw_row, ldef_len);
    LSetDrawingMode(false, cl);
    int draws = ldef_draws;
    LSetCell("y", 1, c02, cl);
    printf("no drawing while the drawing mode is off %d\n", ldef_draws == draws);
    LSetDrawingMode(true, cl);
    ldef_row0_draws = ldef_row2_draws = 0;
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, 20, 152, 120, 168);
    LUpdate(rgn, cl);
    DisposeRgn(rgn);
    printf("LUpdate over row 2 draws row 2 %d, not row 0 %d\n", ldef_row2_draws > 0, ldef_row0_draws == 0);
    LDispose(cl);
    printf("LDispose sends lCloseMsg %d\n", ldef_closes);
    err = RegisterListDefinition(300, &spec);
    ldef_init = 0;
    ListHandle rl = LNew(&view3, &data3, size, 300, w, false, false, false, false);
    printf("RegisterListDefinition %d, LNew with LDEF 300 %d, init %d\n", (int)err, rl != NULL, ldef_init);
    if (rl) LDispose(rl);
    printf("LNew with an unregistered LDEF 301 NULL %d\n", LNew(&view3, &data3, size, 301, w, false, false, false, false) == NULL);
    ListDefSpec text_spec = {kListDefStandardTextType, {NULL}}, icon_spec = {kListDefStandardIconType, {NULL}};
    ListHandle tl = NULL, il = NULL;
    OSStatus terr = CreateCustomList(&view3, &data3, size, &text_spec, w, false, false, false, false, &tl);
    OSStatus ierr = CreateCustomList(&view3, &data3, size, &icon_spec, w, false, false, false, false, &il);
    printf("standard text list %d %d, standard icon list %d %d\n", (int)terr, tl != NULL, (int)ierr, il != NULL);

    GWorldPtr gw = qd_world(64, 64, 32), gw2 = qd_world(64, 64, 32);
    Rect iview = {0, 0, 64, 64};
    ListBounds idata = {0, 0, 1, 1};
    Point isize = {64, 64};
    ListHandle icons = NULL;
    CreateCustomList(&iview, &idata, isize, &icon_spec, w, false, false, false, false, &icons);
    if (icons && gw && gw2) {
        SetListPort(icons, gw);
        LSetDrawingMode(true, icons);
        IconSuiteRef suite = NULL;
        NewIconSuite(&suite);
        Handle black = NewHandle(256);
        memset(*black, 0xFF, 256);
        AddIconToSuite(black, suite, 'ICN#');
        int size = icon_cell(icons, gw, (Handle)suite, "Suite");
        printf("icon cell data %d bytes\n", size);
        icon_row("suite icon, row 7 ", gw, 7);
        icon_row("suite icon, row 8 ", gw, 8);
        icon_row("suite icon, row 39", gw, 39);
        icon_row("suite icon, row 40", gw, 40);
        Rect at = {8, 16, 40, 48};
        SetGWorld(gw2, NULL);
        qd_fill(gw2, 0xFFFFFF);
        PlotIconSuite(&at, kAlignNone, kTransformNone, suite);
        int same = 1;
        for (int y = 8; y < 40; ++y)
            for (int x = 16; x < 48; ++x) same &= qd_rgb(gw, x, y) == qd_rgb(gw2, x, y);
        printf("the cell's icon is PlotIconSuite's %d\n", same);

        Handle fam = NewHandleClear(8 + 8 + 256);
        unsigned char *f = (unsigned char *)*fam;
        memcpy(f, "icns", 4);
        put32(f + 4, 8 + 8 + 256);
        memcpy(f + 8, "ICN#", 4);
        put32(f + 12, 8 + 256);
        for (int row = 0; row < 32; ++row) {
            f[16 + row * 4] = f[16 + row * 4 + 1] = 0xFF;
            memset(f + 16 + 128 + row * 4, 0xFF, 4);
        }
        IconRef ref = NULL;
        OSErr rerr = RegisterIconRefFromIconFamily('S32L', 'lst1', (IconFamilyHandle)fam, &ref);
        icon_cell(icons, gw, (Handle)ref, "Ref");
        printf("IconRef registered %d\n", (int)rerr);
        icon_row("IconRef icon (decision), row 8 ", gw, 8);
        icon_row("IconRef icon (decision), row 20", gw, 20);
        SetGWorld(gw2, NULL);
        qd_fill(gw2, 0xFFFFFF);
        PlotIconRef(&at, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, ref);
        same = 1;
        for (int y = 8; y < 40; ++y)
            for (int x = 16; x < 48; ++x) same &= qd_rgb(gw, x, y) == qd_rgb(gw2, x, y);
        printf("the cell's icon is PlotIconRef's %d\n", same);
        SetGWorld((CGrafPtr)GetWindowPort(w), NULL);
        LDispose(icons);
        if (ref) UnregisterIconRef('S32L', 'lst1');
        if (ref) ReleaseIconRef(ref);
        DisposeIconSuite(suite, true);
        DisposeHandle(fam);
    } else {
        printf("no icon list\n");
    }
    if (tl) LDispose(tl);
    if (il) LDispose(il);

    if (l) LDispose(l);
    if (l2) LDispose(l2);
    DisposeWindow(w);
    printf("done\n");
    return 0;
}
