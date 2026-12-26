/* Helpers shared by the carbon_menus_* and carbon_help_tags guest tests and the app_carbon_menus_*
   programs. No API declarations: the tests get those from the 10.6 SDK headers. Every helper copes
   with a NULL menu, so the tests run to completion while the Menu Manager is missing. */
#include <stdio.h>
#include <string.h>

static inline void mc_cstring(CFStringRef s, char *out, size_t size)
{
    strcpy(out, "(null)");
    if (s) CFStringGetCString(s, out, (CFIndex)size, kCFStringEncodingUTF8);
}

/* A Pascal string made from a C string, in one of eight rotating buffers (clang has no Pascal-string escapes). */
static inline ConstStringPtr mc_p(const char *text)
{
    static unsigned char buffers[8][256];
    static int next;
    unsigned char *b = buffers[next++ & 7];
    size_t n = strlen(text);
    if (n > 255) n = 255;
    b[0] = (unsigned char)n;
    memcpy(b + 1, text, n);
    return b;
}

static inline CFStringRef mc_string(const char *text)
{
    return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

static inline MenuRef mc_menu(MenuID id, const char *title)
{
    MenuRef m = NULL;
    if (CreateNewMenu(id, 0, &m) != noErr) return NULL;
    if (m && title) {
        CFStringRef s = mc_string(title);
        SetMenuTitleWithCFString(m, s);
        CFRelease(s);
    }
    return m;
}

static inline MenuItemIndex mc_add(MenuRef m, const char *text, MenuCommand command)
{
    MenuItemIndex index = 0;
    CFStringRef s = mc_string(text);
    AppendMenuItemTextWithCFString(m, s, 0, command, &index);
    CFRelease(s);
    return index;
}

/* The item's text in UTF-8, "(null)" when there is none. */
static inline const char *mc_item_text(MenuRef m, MenuItemIndex i, char *out, size_t size)
{
    CFStringRef s = NULL;
    CopyMenuItemTextAsCFString(m, i, &s);
    mc_cstring(s, out, size);
    if (s) CFRelease(s);
    return out;
}

static inline const char *mc_title(MenuRef m, char *out, size_t size)
{
    CFStringRef s = NULL;
    CopyMenuTitleAsCFString(m, &s);
    mc_cstring(s, out, size);
    if (s) CFRelease(s);
    return out;
}

/* Every item's text, comma separated. */
static inline const char *mc_texts(MenuRef m, char *out, size_t size)
{
    char one[64];
    out[0] = 0;
    for (MenuItemIndex i = 1; i <= CountMenuItems(m) && strlen(out) + 70 < size; ++i) {
        if (i > 1) strcat(out, ",");
        strcat(out, mc_item_text(m, i, one, sizeof(one)));
    }
    if (!out[0]) strcpy(out, "(none)");
    return out;
}

static inline const char *mc_fourcc(UInt32 code, char *out)
{
    for (int k = 0; k < 4; ++k) {
        char c = (char)(code >> (24 - 8 * k));
        out[k] = c >= 32 && c < 127 ? c : '.';
    }
    out[4] = 0;
    return out;
}

static inline long mc_retain(MenuRef m)
{
    return m ? (long)GetMenuRetainCount(m) : -1;
}

/* The menu in item i of the root menu (the i-th top-level menu), or NULL. */
static inline MenuRef mc_top(MenuItemIndex i)
{
    MenuRef root = AcquireRootMenu(), sub = NULL;
    if (!root) return NULL;
    GetMenuItemHierarchicalMenu(root, i, &sub);
    ReleaseMenu(root);
    return sub;
}

static inline UInt16 mc_top_count(void)
{
    MenuRef root = AcquireRootMenu();
    if (!root) return 0;
    UInt16 n = CountMenuItems(root);
    ReleaseMenu(root);
    return n;
}
