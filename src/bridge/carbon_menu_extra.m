#import "carbon_menus.h"
#include "fonts.h"

#include "../log.h"

enum { FM_DEFAULT_OPTIONS = 0, SCRIPT_ROMAN = 0, SCRIPT_ALL = -3 };

static uint32_t guest(const char *name, const uint32_t *args, int n)
{
    uint32_t fn = bridge_lookup(name);
    return fn ? (uint32_t)cpu_call(fn, args, (unsigned)n) : 0;
}

struct name_entry {
    CFStringRef name;
    int16_t family;
    int16_t style;
};

static CFComparisonResult compare_names(const struct name_entry *a, const struct name_entry *b)
{
    CFComparisonResult r = CFStringCompare(a->name, b->name, kCFCompareCaseInsensitive);
    return r != kCFCompareEqualTo ? r : CFStringCompare(a->name, b->name, 0);
}

static int sort_entries(const void *a, const void *b) { return (int)compare_names(a, b); }

static CFStringRef roman(const uint8_t *p) { return CFStringCreateWithBytes(NULL, p + 1, p[0], kCFStringEncodingMacRoman, false); }

static int font_families(struct name_entry **out, int filter)
{
    *out = NULL;
    uint32_t it = gcalloc(1, 64), family = gcalloc(1, 4), name = gcalloc(1, 256);
    uint32_t args[4] = {0, 0, FM_DEFAULT_OPTIONS, it};
    int n = 0, capacity = 0;
    if (guest("_FMCreateFontFamilyIterator", args, 4) == noErr) {
        uint32_t next[2] = {it, family};
        while ((int32_t)guest("_FMGetNextFontFamily", next, 2) == noErr) {
            int16_t f = (int16_t)gr16(family);
            uint32_t get[2] = {(uint32_t)(int32_t)f, name};
            gw8(name, 0);
            guest("_FMGetFontFamilyName", get, 2);
            const uint8_t *p = gp(name);
            if (!p[0] || p[1] == '.' || (filter && p[1] == '%')) continue;
            if (n == capacity) {
                capacity = capacity ? capacity * 2 : 64;
                *out = realloc(*out, (size_t)capacity * sizeof(**out));
            }
            CFStringRef s = roman(p);
            (*out)[n].name = s ? s : CFStringCreateCopy(NULL, CFSTR(""));
            (*out)[n].family = f;
            (*out)[n].style = 0;
            ++n;
        }
        guest("_FMDisposeFontFamilyIterator", &it, 1);
    }
    gfree(it);
    gfree(family);
    gfree(name);
    if (n) qsort(*out, (size_t)n, sizeof(**out), sort_entries);
    return n;
}

static int resource_names(uint32_t type, struct name_entry **out)
{
    *out = NULL;
    uint32_t off = 0;
    guest("_SetResLoad", &off, 1);
    int16_t count = (int16_t)guest("_CountResources", &type, 1);
    uint32_t id = gcalloc(1, 2), rtype = gcalloc(1, 4), name = gcalloc(1, 256);
    int n = 0;
    if (count > 0) *out = calloc((size_t)count, sizeof(**out));
    for (int k = 1; k <= count; ++k) {
        uint32_t args[2] = {type, (uint32_t)k};
        uint32_t h = guest("_GetIndResource", args, 2);
        if (!h) continue;
        gw8(name, 0);
        uint32_t info[4] = {h, id, rtype, name};
        guest("_GetResInfo", info, 4);
        const uint8_t *p = gp(name);
        if (!p[0] || p[1] == '.' || p[1] == '%') continue;
        CFStringRef s = roman(p);
        if (!s) continue;
        int dup = 0;
        for (int j = 0; j < n && !dup; ++j) dup = CFStringCompare((*out)[j].name, s, 0) == kCFCompareEqualTo;
        if (dup) {
            CFRelease(s);
            continue;
        }
        (*out)[n].name = s;
        (*out)[n].family = 0;
        (*out)[n].style = 0;
        ++n;
    }
    gfree(id);
    gfree(rtype);
    gfree(name);
    uint32_t on = 1;
    guest("_SetResLoad", &on, 1);
    if (n) qsort(*out, (size_t)n, sizeof(**out), sort_entries);
    return n;
}

static void free_entries(struct name_entry *list, int n)
{
    for (int k = 0; k < n; ++k) CFRelease(list[k].name);
    free(list);
}

static int insert_names(struct menu *m, const struct name_entry *list, int n, int after, int fonts)
{
    if (after > m->nitems) after = m->nitems;
    for (int k = 0; k < n; ++k) {
        struct mitem *it = menu_insert_text(m, after + k, list[k].name);
        if (fonts) {
            it->font_menu = 1;
            it->family = list[k].family;
            it->face_style = 0;
        }
    }
    return n;
}

static void insert_res_menu(struct menu *m, uint32_t type, int after)
{
    struct name_entry *list = NULL;
    int n;
    if (type == 'DRVR') return;
    if (type == 'FONT' || type == 'FOND') n = font_families(&list, 1);
    else n = resource_names(type, &list);
    insert_names(m, list, n, after, type == 'FONT' || type == 'FOND');
    free_entries(list, n);
}

BRIDGE(b_AppendResMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (m) insert_res_menu(m, A(c, 1), m->nitems);
}

BRIDGE(b_InsertResMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (m) insert_res_menu(m, A(c, 1), (uint16_t)A(c, 2));
}

static void insert_font_res(struct menu *m, int after, int16_t script)
{
    if (script != SCRIPT_ROMAN && script != SCRIPT_ALL) return;
    insert_res_menu(m, 'FOND', after);
}

BRIDGE(b_InsertFontResMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (m) insert_font_res(m, (uint16_t)A(c, 1), (int16_t)A(c, 2));
}

BRIDGE(b_InsertIntlResMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (!m) return;
    uint32_t type = A(c, 1);
    if (type == 'FONT' || type == 'FOND') insert_font_res(m, (uint16_t)A(c, 2), (int16_t)A(c, 3));
    else insert_res_menu(m, type, (uint16_t)A(c, 2));
}

static CFStringRef face_name(uint32_t font, int16_t style)
{
    CTFontRef ct = s32_font_create(font, 12, 0);
    CFStringRef name = ct ? CTFontCopyName(ct, kCTFontStyleNameKey) : NULL;
    if (ct) CFRelease(ct);
    if (name && CFStringGetLength(name)) return name;
    if (name) CFRelease(name);
    const char *text = (style & bold) && (style & italic) ? "Bold Italic" : (style & bold) ? "Bold" : (style & italic) ? "Italic" : "Regular";
    return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

static int build_faces(struct menu *sub, int16_t family)
{
    uint32_t it = gcalloc(1, 64), font = gcalloc(1, 4), style = gcalloc(1, 2), size = gcalloc(1, 2);
    uint32_t args[2] = {(uint32_t)(int32_t)family, it};
    int n = 0;
    if ((int32_t)guest("_FMCreateFontFamilyInstanceIterator", args, 2) == noErr) {
        uint32_t next[4] = {it, font, style, size};
        while ((int32_t)guest("_FMGetNextFontFamilyInstance", next, 4) == noErr) {
            int16_t s = (int16_t)gr16(style);
            if (sub) {
                CFStringRef name = face_name(gr32(font), s);
                int index = menu_append(sub, name, 0, 0);
                CFRelease(name);
                struct mitem *item = menu_item(sub, (uint32_t)index);
                item->font_menu = 1;
                item->family = family;
                item->face_style = s;
            }
            ++n;
        }
        guest("_FMDisposeFontFamilyInstanceIterator", &it, 1);
    }
    gfree(it);
    gfree(font);
    gfree(style);
    gfree(size);
    return n;
}

static int create_font_menu(struct menu *m, int after, int16_t first_id, uint32_t options)
{
    struct name_entry *list = NULL;
    int n = font_families(&list, 0);
    insert_names(m, list, n, after, 1);
    int submenus = 0;
    if (options & kHierarchicalFontMenuOption) {
        for (int k = 0; k < n; ++k) {
            if (build_faces(NULL, list[k].family) <= 1) continue;
            struct menu *sub = menu_new((int16_t)(first_id + submenus), 0);
            menu_set_title(sub, list[k].name);
            build_faces(sub, list[k].family);
            menu_insert(sub, kInsertHierarchicalMenu);
            struct mitem *it = menu_item(m, (uint32_t)(after + k + 1));
            if (it) menu_set_sub_id(it, sub->id);
            menu_release(sub);
            ++submenus;
        }
    }
    free_entries(list, n);
    m->font_generation = guest("_FMGetGeneration", NULL, 0);
    m->font_first_id = first_id;
    m->font_options = (int)options;
    m->font_submenus = submenus;
    return submenus;
}

BRIDGE(b_CreateStandardFontMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (!m) {
        R32(c, (uint32_t)menuInvalidErr);
        return;
    }
    int count = create_font_menu(m, (uint16_t)A(c, 1), (int16_t)A(c, 2), A(c, 3));
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)count);
    R32(c, noErr);
}

BRIDGE(b_UpdateStandardFontMenu)
{
    struct menu *m = menu_from_ref(A(c, 0));
    if (!m) {
        R32(c, (uint32_t)menuInvalidErr);
        return;
    }
    int made = 0;
    for (int k = 1; k <= m->nitems && !made; ++k) made = menu_item(m, (uint32_t)k)->font_menu;
    if (!made) {
        R32(c, (uint32_t)menuPropertyNotFoundErr);
        return;
    }
    uint32_t generation = guest("_FMGetGeneration", NULL, 0);
    if (generation != m->font_generation) {
        int at = -1;
        for (int k = m->nitems; k >= 1; --k) {
            struct mitem *it = menu_item(m, (uint32_t)k);
            if (!it->font_menu) continue;
            if (it->has_sub_id) menu_delete_id(it->sub_id);
            menu_delete_item(m, k);
            at = k - 1;
        }
        if (at >= 0) create_font_menu(m, at, m->font_first_id, (uint32_t)m->font_options);
    }
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)m->font_submenus);
    R32(c, noErr);
}

BRIDGE(b_GetFontFamilyFromMenuSelection)
{
    struct menu *m = menu_from_ref(A(c, 0));
    struct mitem *it = m ? menu_item(m, A(c, 1)) : NULL;
    if (!A(c, 2) || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!m || (!it && A(c, 1))) {
        R32(c, (uint32_t)(m ? paramErr : menuInvalidErr));
        return;
    }
    int16_t family = kInvalidFontFamily, style = 0;
    if (!it) {
        family = kInvalidFontFamily;
    } else if (it->font_menu) {
        family = (int16_t)it->family;
        style = it->face_style;
    } else {
        uint32_t name = gcalloc(1, 256);
        CFStringRef text = menu_copy_item_text(m, it);
        CFIndex used = 0;
        CFStringGetBytes(text, CFRangeMake(0, CFStringGetLength(text)), kCFStringEncodingMacRoman, '?', false, gp(name + 1), 255,
                         &used);
        gw8(name, (uint8_t)used);
        CFRelease(text);
        family = (int16_t)guest("_FMGetFontFamilyFromName", &name, 1);
        gfree(name);
    }
    gw16(A(c, 2), (uint16_t)family);
    gw16(A(c, 3), (uint16_t)style);
    R32(c, noErr);
}

BRIDGE(b_IsShowContextualMenuClick)
{
    const uint8_t *r = A(c, 0) ? AP(c, 0) : NULL;
    uint16_t what = 0, modifiers = 0;
    if (r) {
        memcpy(&what, r, 2);
        memcpy(&modifiers, r + 14, 2);
    }
    R32(c, (uint32_t)(r && what == mouseDown && (modifiers & (controlKey | cmdKey)) == controlKey));
}

BRIDGE(b_IsShowContextualMenuEvent)
{
    uint16_t button = 0;
    uint32_t modifiers = 0;
    uint32_t e = A(c, 0);
    int ok = e && carbon_event_get_param(e, kEventParamMouseButton, typeMouseButton, 2, &button) &&
             carbon_event_get_param(e, kEventParamKeyModifiers, typeUInt32, 4, &modifiers);
    R32(c, (uint32_t)(ok && (button == kEventMouseButtonSecondary || (button == kEventMouseButtonPrimary && (modifiers & controlKey)))));
}

BRIDGE(b_ContextualMenuSelect)
{
    struct menu *m = A(c, 0) ? menu_from_ref(A(c, 0)) : NULL;
    uint32_t point = A(c, 1), help_type = A(c, 3);
    const uint8_t *help = A(c, 4) ? AP(c, 4) : NULL;
    uint32_t type_out = A(c, 6), id_out = A(c, 7), item_out = A(c, 8);
    if (type_out) gw32(type_out, kCMNothingSelected);
    int with_help = help_type == kCMHelpItemOtherHelp && help && help[0];
    if (menu_session() || (A(c, 0) && !m) || (!m && !with_help)) {
        R32(c, (uint32_t)userCanceledErr);
        return;
    }
    int temporary = !m;
    if (temporary) m = menu_new(0, 0);
    int added = 0;
    if (with_help) {
        CFStringRef text = CFStringCreateWithBytes(NULL, help + 1, help[0], kCFStringEncodingMacRoman, false);
        int separate = m->nitems > 0;
        menu_insert_text(m, 0, text ? text : CFSTR(""));
        if (text) CFRelease(text);
        if (separate) menu_insert_text(m, 1, CFSTR(""))->attributes = kMenuItemAttrSeparator;
        added = 1 + separate;
        for (int k = 1; k <= added; ++k) menu_item(m, (uint32_t)k)->temporary = 1;
    }
    uint32_t ref = m->ref;
    int help_chosen = 0;
    int32_t result = menu_pop_up(m, (int16_t)(point & 0xFFFF), (int16_t)(point >> 16), 1, SESSION_CONTEXT, &help_chosen);
    if (help_chosen) result = 0;
    if ((m = menu_from_ref(ref))) {
        for (int k = m->nitems; k >= 1; --k) {
            if (menu_item(m, (uint32_t)k)->temporary) menu_delete_item(m, k);
        }
        if (temporary) menu_release(m);
    }
    if (help_chosen) {
        if (type_out) gw32(type_out, kCMShowHelpSelected);
        R32(c, noErr);
        return;
    }
    if (!result) {
        R32(c, (uint32_t)userCanceledErr);
        return;
    }
    if (type_out) gw32(type_out, kCMMenuItemSelected);
    if (id_out) gw16(id_out, (uint16_t)(result >> 16));
    if (item_out) gw16(item_out, (uint16_t)((result & 0xFFFF) - added));
    R32(c, noErr);
}

BRIDGE(b_CMUnimp) { R32(c, (uint32_t)unimpErr); }
BRIDGE(b_CMNothing) { (void)c; }
BRIDGE(b_InitContextualMenus) { R32(c, noErr); }
BRIDGE(b_ProcessIsContextualMenuClient) { R32(c, 1); }

static const struct bridge_def defs[] = {
    BFN("_AppendResMenu", b_AppendResMenu),
    BFN("_InsertResMenu", b_InsertResMenu),
    BFN("_InsertFontResMenu", b_InsertFontResMenu),
    BFN("_InsertIntlResMenu", b_InsertIntlResMenu),
    BFN("_CreateStandardFontMenu", b_CreateStandardFontMenu),
    BFN("_UpdateStandardFontMenu", b_UpdateStandardFontMenu),
    BFN("_GetFontFamilyFromMenuSelection", b_GetFontFamilyFromMenuSelection),
    BFN("_IsShowContextualMenuClick", b_IsShowContextualMenuClick),
    BFN("_IsShowContextualMenuEvent", b_IsShowContextualMenuEvent),
    BFN("_ContextualMenuSelect", b_ContextualMenuSelect),
    BFN("_CMPluginExamineContext", b_CMUnimp),
    BFN("_CMPluginHandleSelection", b_CMUnimp),
    BFN("_CMPluginPostMenuCleanup", b_CMNothing),
    BFN("_InitContextualMenus", b_InitContextualMenus),
    BFN("_ProcessIsContextualMenuClient", b_ProcessIsContextualMenuClient),
};

void menu_extra_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
