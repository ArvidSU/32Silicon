// sdk: 10.6
// The classic Menu Manager calls: Pascal titles and items, AppendMenu and InsertMenuItem
// metacharacters, the keyboard-equivalent field and submenus by ID, icons and text encodings, the
// current menu list with its regular and hierarchical portions, menu bar handles, the root menu and
// the menu bar's invalid flag (docs/specs/carbon-menus.md, Phase 1). Expected results come from
// documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials ch. 3: "Adding Items to a Menu" (the
//   metacharacter table; the examples 'Undo/Z;-;Cut/X;Copy/C;Paste/V' and, through Listing 3-13,
//   "(^2!=Everything<B/E", "disabled, has an icon with resource ID 258 (2 + 256), and has the '='
//   character as a marking character; the style of the text is Bold, and ... Command-E"; InsertMenuItem
//   "inserts the items in the reverse of their order"); AppendMenu (";" or Return separate items;
//   "<" "followed by one or more of the characters B, I, U, O, and S"); InsertMenu ("If the number in
//   the beforeID parameter is 0 (or it isn't the ID of any menu in the menu list), InsertMenu adds
//   the new menu after all others"; "If the menu is already in the current menu list ... does
//   nothing"; -1 for the submenu portion); DeleteMenu ("first checks the submenu portion");
//   GetMenuHandle; GetItemMark and SetItemMark with submenus; SetItemCmd ($1B, $1C); GetItemIcon;
//   SetMenuItemText ("does not recognize any metacharacters").
// - Menu Manager Reference and its deprecation appendix: AppendMenuItemText and InsertMenuItemText
//   (without metacharacters), SetMenuItemTextEncoding ("If a menu item has a command code of 0x1C
//   ... the values in the menu item's command key and icon ID fields are cleared and replaced"),
//   GetMenuItemHierarchicalMenu ("will fail to return the item's submenu ... when the submenu is
//   specified by menu ID, but the submenu is not currently inserted"), InsertMenu and SetMenuBar and
//   ClearMenuBar and DeleteMenu with reference counts, GetMenuBar, DuplicateMenuBar, DisposeMenuBar,
//   AcquireRootMenu and SetRootMenu (the hierarchical menulist kept with the root), InvalMenuBar
//   ("most Menu Manager calls that affect the menu bar call InvalMenuBar"), DrawMenuBar.
// - Menus.h: MenuBarHeader ("lastMenu: Offset in bytes from the start of the header to the last
//   menu"), MenuBarMenu, HMenuBarHeader, HMenuBarMenu, IsMenuBarInvalid.
// - Decisions in docs/specs/carbon-menus.md: '^' takes one character minus '0'; characters that do
//   not convert to Mac Roman become '?'; a handle icon replaces the icon number; GetMBarHeight is 22
//   headless (with docs/specs/carbon-windows.md).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_check.h"

static char a[512];

static void keys(const char *label, MenuRef m)
{
    printf("%s", label);
    for (MenuItemIndex i = 1; i <= CountMenuItems(m); ++i) {
        CharParameter c = 0;
        GetItemCmd(m, i, &c);
        printf(" %d", c);
    }
    printf("\n");
}

int main(void)
{
    // Pascal titles and the documented AppendMenu and InsertMenuItem examples.
    MenuRef e = NewMenu(130, mc_p("Edit"));
    Str255 title;
    title[0] = 1;
    title[1] = '?';
    StringPtr got = GetMenuTitle(e, title);
    printf("new menu valid %d, id %d, title %.*s, returned the buffer %d\n", IsValidMenu(e), e ? GetMenuID(e) : -1,
           title[0], title + 1, got == title);
    AppendMenu(e, mc_p("Undo/Z;-;Cut/X;Copy/C;Paste/V"));
    printf("append: %d items %s\n", CountMenuItems(e), mc_texts(e, a, sizeof(a)));
    keys("append keys", e);
    MenuRef e2 = NewMenu(131, mc_p("Edit2"));
    InsertMenuItem(e2, mc_p("Paste/V;Copy/C;Cut/X;-;Undo/Z"), 0);
    printf("insert: %d items %s\n", CountMenuItems(e2), mc_texts(e2, a, sizeof(a)));
    keys("insert keys", e2);

    MenuRef x = NewMenu(132, mc_p("Meta"));
    AppendMenu(x, mc_p("(^2!=Everything<B/E"));
    CharParameter mark = 0, key = 0;
    short icon = 0;
    Style style = 0;
    GetItemMark(x, 1, &mark);
    GetItemCmd(x, 1, &key);
    GetItemIcon(x, 1, &icon);
    GetItemStyle(x, 1, &style);
    printf("everything: text %s, enabled %d, icon %d, mark %d, style %d, key %d\n", mc_item_text(x, 1, a, sizeof(a)),
           IsMenuItemEnabled(x, 1), icon, mark, style, key);
    AppendMenu(x, mc_p("Styled<BIU"));
    style = 0;
    GetItemStyle(x, 2, &style);
    printf("styled: text %s, style %d\n", mc_item_text(x, 2, a, sizeof(a)), style);
    AppendMenu(x, mc_p("Two\rLines"));
    InsertMenuItem(x, mc_p("First"), 0);
    InsertMenuItem(x, mc_p("End"), 99);
    AppendMenuItemText(x, mc_p("(Literal/X"));
    InsertMenuItemText(x, mc_p("<Lit"), 1);
    printf("items %s\n", mc_texts(x, a, sizeof(a)));
    key = -1;
    GetItemCmd(x, 8, &key);
    printf("literal enabled %d, key %d\n", IsMenuItemEnabled(x, 8), key);

    // Pascal item text and Mac Roman.
    SetMenuItemText(x, 1, mc_p("Caf\x8E/Q"));
    Str255 text;
    GetMenuItemText(x, 1, text);
    key = -1;
    GetItemCmd(x, 1, &key);
    printf("pascal text %s, length %d, last byte %02x, key %d\n", mc_item_text(x, 1, a, sizeof(a)), text[0],
           text[0] ? text[text[0]] : 0, key);
    CFStringRef wide = CFStringCreateWithCString(NULL, "A\xE6\x97\xA5", kCFStringEncodingUTF8);
    SetMenuItemTextWithCFString(x, 1, wide);
    CFRelease(wide);
    text[0] = 0;
    GetMenuItemText(x, 1, text);
    printf("unconvertible text %.*s\n", text[0], text + 1);
    SetMenuTitle(e, mc_p("Edits"));
    printf("title %s\n", mc_title(e, a, sizeof(a)));

    // The keyboard-equivalent field, submenus by ID, icons and the 0x1C encoding.
    MenuRef h = NewMenu(133, mc_p("Hier"));
    AppendMenu(h, mc_p("More"));
    SetItemMark(h, 1, 200);
    SetItemCmd(h, 1, hMenuCmd);
    MenuID hid = 0;
    MenuRef sub = (MenuRef)1;
    mark = 0;
    key = 0;
    GetMenuItemHierarchicalID(h, 1, &hid);
    GetItemMark(h, 1, &mark);
    GetItemCmd(h, 1, &key);
    OSStatus se = GetMenuItemHierarchicalMenu(h, 1, &sub);
    printf("hier id %d, mark %d, cmd %d, menu %d NULL %d\n", hid, mark, key, (int)se, sub == NULL);
    MenuRef s200 = NewMenu(200, mc_p("Sub"));
    InsertMenu(s200, kInsertHierarchicalMenu);
    sub = NULL;
    GetMenuItemHierarchicalMenu(h, 1, &sub);
    SetItemMark(h, 1, 201);
    hid = 0;
    GetMenuItemHierarchicalID(h, 1, &hid);
    printf("inserted submenu found %d, new mark sets id %d\n", sub && sub == s200, hid);
    SetItemCmd(h, 1, 'K');
    hid = -1;
    key = 0;
    GetMenuItemHierarchicalID(h, 1, &hid);
    GetItemCmd(h, 1, &key);
    printf("key replaces submenu: id %d, cmd %d\n", hid, key);
    SetMenuItemHierarchicalID(h, 1, 200);
    key = 0;
    GetItemCmd(h, 1, &key);
    SetMenuItemHierarchicalID(h, 1, 0);
    CharParameter key2 = -1;
    GetItemCmd(h, 1, &key2);
    printf("hierarchical id: cmd %d, removed cmd %d\n", key, key2);
    SetItemIcon(h, 1, 5);
    icon = 0;
    GetItemIcon(h, 1, &icon);
    UInt8 type = 99;
    Handle handle = NULL;
    SetMenuItemIconHandle(h, 1, kMenuSystemIconSelectorType, (Handle)'help');
    GetMenuItemIconHandle(h, 1, &type, &handle);
    short icon2 = -1;
    GetItemIcon(h, 1, &icon2);
    OSStatus badType = SetMenuItemIconHandle(h, 1, 12, NULL);
    printf("icon %d, handle type %d value %08x, icon number after %d, bad type %d\n", icon, type, (unsigned)handle, icon2,
           (int)badType);
    SetItemCmd(h, 1, 0x1C);
    SetItemIcon(h, 1, 1);
    TextEncoding enc = 99;
    GetMenuItemTextEncoding(h, 1, &enc);
    icon = -1;
    GetItemIcon(h, 1, &icon);
    printf("encoding through 0x1C %u, icon %d\n", (unsigned)enc, icon);
    SetMenuItemTextEncoding(h, 1, 0);
    key = -1;
    icon = -1;
    enc = 99;
    GetItemCmd(h, 1, &key);
    GetItemIcon(h, 1, &icon);
    GetMenuItemTextEncoding(h, 1, &enc);
    printf("set encoding: cmd %d, icon %d, encoding %u\n", key, icon, (unsigned)enc);

    // The current menu list.
    DeleteMenu(200);
    MenuRef ma = NewMenu(1, mc_p("A")), mb = NewMenu(2, mc_p("B")), mcm = NewMenu(3, mc_p("C"));
    DrawMenuBar();
    int invalid0 = IsMenuBarInvalid(NULL);
    InsertMenu(ma, 0);
    int invalid1 = IsMenuBarInvalid(NULL);
    DrawMenuBar();
    int invalid2 = IsMenuBarInvalid(NULL);
    InsertMenu(mcm, 0);
    InsertMenu(mb, 3);
    InsertMenu(ma, 0);
    printf("invalid %d, after insert %d, after draw %d\n", invalid0, invalid1, invalid2);
    printf("menu bar: %d menus, titles %s %s %s, retain %ld\n", mc_top_count(), mc_title(mc_top(1), a, 64),
           mc_title(mc_top(2), a + 64, 64), mc_title(mc_top(3), a + 128, 64), mc_retain(ma));
    MenuRef root = AcquireRootMenu();
    printf("root item text %s\n", mc_item_text(root, 2, a, sizeof(a)));
    ReleaseMenu(root);
    MenuRef md = NewMenu(2, mc_p("Hier2"));
    InsertMenu(md, kInsertHierarchicalMenu);
    InsertMenu(md, kInsertHierarchicalMenu);
    printf("handle 2 is B %d, handle 99 NULL %d, hierarchical retain %ld\n", GetMenuHandle(2) == mb && mb,
           GetMenuHandle(99) == NULL, mc_retain(md));
    DeleteMenu(2);
    int afterFirst = GetMenuHandle(2) == mb && mb;
    long mdRetain = mc_retain(md);
    DeleteMenu(2);
    printf("delete 2: B still there %d, hierarchical retain %ld; again: %d menus, handle 2 NULL %d\n", afterFirst,
           mdRetain, mc_top_count(), GetMenuHandle(2) == NULL);
    InsertMenu(e, kInsertHierarchicalMenu);
    Handle bar = GetMenuBar();
    MenuBarHeader *header = bar ? (MenuBarHeader *)*bar : NULL;
    MenuBarMenu *first = header ? (MenuBarMenu *)(header + 1) : NULL;
    HMenuBarHeader *hheader = header ? (HMenuBarHeader *)((char *)header + 6 + header->lastMenu) : NULL;
    HMenuBarMenu *hfirst = hheader ? (HMenuBarMenu *)(hheader + 1) : NULL;
    printf("menu bar handle size %ld, last menu %d, first A %d, left %d, last hierarchical %d, hierarchical Edits %d\n",
           bar ? (long)GetHandleSize(bar) : -1, header ? header->lastMenu : -1, first && first->menu == ma,
           first ? first->menuLeft : -1, hheader ? hheader->lastHMenu : -1, hfirst && hfirst->menu == e);
    printf("retain with handle %ld\n", mc_retain(ma));
    ClearMenuBar();
    printf("cleared: %d menus, handle 1 NULL %d, retain %ld\n", mc_top_count(), GetMenuHandle(1) == NULL, mc_retain(ma));
    DrawMenuBar();
    SetMenuBar(bar);
    printf("restored: %d menus, handle 1 is A %d, handle 130 is Edits %d, retain %ld, invalid %d\n", mc_top_count(),
           GetMenuHandle(1) == ma && ma, GetMenuHandle(130) == e && e, mc_retain(ma), IsMenuBarInvalid(NULL));
    Handle copy = NULL;
    OSStatus de = DuplicateMenuBar(bar, &copy);
    long withCopy = mc_retain(ma);
    OSStatus d1 = DisposeMenuBar(copy);
    long afterCopy = mc_retain(ma);
    OSStatus d2 = DisposeMenuBar(bar);
    printf("duplicate %d retain %ld, dispose %d retain %ld, dispose %d retain %ld, NULL %d\n", (int)de, withCopy, (int)d1,
           afterCopy, (int)d2, mc_retain(ma), (int)DisposeMenuBar(NULL));

    // The root menu.
    root = AcquireRootMenu();
    long rootRetain = mc_retain(root);
    AcquireRootMenu();
    rootRetain = mc_retain(root) - rootRetain;
    ReleaseMenu(root);
    MenuRef fresh = NewMenu(9, mc_p("Fresh"));
    SetRootMenu(fresh);
    MenuRef now = AcquireRootMenu();
    printf("acquired root retained %ld more, new root %d, menus %d, handle 1 NULL %d, handle 130 NULL %d\n", rootRetain,
           now == fresh && fresh, mc_top_count(), GetMenuHandle(1) == NULL, GetMenuHandle(130) == NULL);
    ReleaseMenu(now);
    SetRootMenu(root);
    printf("old root: menus %d, handle 1 is A %d, handle 130 is Edits %d, new root retain %ld\n", mc_top_count(),
           GetMenuHandle(1) == ma && ma, GetMenuHandle(130) == e && e, mc_retain(fresh));
    ReleaseMenu(root);
    printf("menu bar height %d\n", GetMBarHeight());
    return 0;
}
