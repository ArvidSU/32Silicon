// sdk: 10.6
// The Menu Manager's model: menus, items and their fields, enabling, command IDs and searches,
// properties, multiple attributes at once, submenus, copies, size and retain counts, and the
// application menu (docs/specs/carbon-menus.md, Phase 1). Expected results come from
// documentation only:
// - Menus.h (10.6 SDK): CreateNewMenu ("Zero is a valid menu ID"), SetMenuTitleWithCFString ("If
//   the string is mutable, modifying the string after calling SetMenuTitleWithCFString will have
//   no effect"), InsertMenuItemTextWithCFString ("If inAfterItem is greater than the number of
//   items in the menu, the item is inserted at the end"), the MenuItemAttributes, SetMenuItemCommandKey
//   (a virtual keycode "also automatically sets the kMenuItemAttrUseVirtualKey item attribute"; the
//   metavalues set the glyph), SetMenuCommandMark ("only the low byte of this character will be
//   used"), SetMenuItemHierarchicalMenu ("The Menu Manager will increment the refcount of the
//   submenu"), CopyMenuItems, DeleteMenuItems, CopyMenuItemData and the MenuItemDataFlags ("If both
//   kMenuItemDataText and kMenuItemCFString are set … return only that text format"; "If the caller
//   requests data that does not exist … the corresponding bit in the whichData field will be
//   cleared"), DisableAllMenuItems/EnableAllMenuItems/MenuHasEnabledItems, CountMenuItemsWithCommandID
//   and GetIndMenuItemWithCommandID (searching submenus), InvalidateMenuSize/IsMenuSizeInvalid,
//   HIMenuCopyParents, SetMenuTitleIcon, GetMenuRetainCount/RetainMenu/ReleaseMenu, the result
//   codes menuItemNotFoundErr, menuInvalidErr, menuPropertyNotFoundErr.
// - Menu Manager Reference (Carbon): IsMenuItemEnabled ("ignores the enable state of the menu";
//   "even those with item numbers greater than 31"), EnableMenuItem, DisableMenuItemIcon,
//   CheckMenuItem, DisposeMenu ("identical to ReleaseMenu"), SetMenuItemModifiers ("By default, the
//   Command key is always specified"), GetMenuItemPropertyAttributes, CopyMenuItems ("you cannot
//   specify an index value greater than the number of items in the destination menu").
// - Inside Macintosh: Macintosh Toolbox Essentials, EnableItem with item 0 ("enables the menu title
//   and all items in the menu that were not previously individually disabled"), SetItemMark
//   (checkMark $12).
// - Carbon Menus guide and QA1079: the application menu's Quit and Preferences items, reached with
//   command IDs from NULL; Preferences must be enabled with EnableMenuCommand.
// - Decisions in docs/specs/carbon-menus.md: the glyph table, depth-first command searches, 19-point
//   items, the application menu's items (Preferences 1, Quit 7, Preferences disabled), partial
//   property copies.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_check.h"

static char a[256], b[256];

int main(void)
{
    // Creation and titles.
    MenuRef m = NULL;
    OSStatus err = CreateNewMenu(128, kMenuAttrExcludesMarkColumn, &m);
    MenuAttributes attributes = 0xFFFFFFFF;
    GetMenuAttributes(m, &attributes);
    printf("create %d, valid %d, id %d, attributes %08x, items %d\n", (int)err, IsValidMenu(m), m ? GetMenuID(m) : -1,
           (unsigned)attributes, CountMenuItems(m));
    SetMenuTitleWithCFString(m, CFSTR("File"));
    printf("title %s\n", mc_title(m, a, sizeof(a)));
    CFMutableStringRef mutable = CFStringCreateMutable(NULL, 0);
    CFStringAppend(mutable, CFSTR("Edit"));
    SetMenuTitleWithCFString(m, mutable);
    CFStringAppend(mutable, CFSTR("X"));
    printf("title after changing the mutable string %s\n", mc_title(m, a, sizeof(a)));
    CFRelease(mutable);
    ChangeMenuAttributes(m, kMenuAttrAutoDisable, kMenuAttrExcludesMarkColumn);
    attributes = 0xFFFFFFFF;
    GetMenuAttributes(m, &attributes);
    printf("changed attributes %08x, excludes mark %d\n", (unsigned)attributes, GetMenuExcludesMarkColumn(m));
    SetMenuExcludesMarkColumn(m, true);
    attributes = 0xFFFFFFFF;
    GetMenuAttributes(m, &attributes);
    SetMenuID(m, 200);
    printf("attributes %08x, id %d\n", (unsigned)attributes, GetMenuID(m));
    UInt32 iconType = 99;
    void *icon = (void *)1;
    OSStatus e1 = SetMenuTitleIcon(m, kMenuNoIcon, (void *)1), e2 = SetMenuTitleIcon(m, 77, NULL);
    OSStatus e3 = GetMenuTitleIcon(m, &iconType, &icon);
    printf("title icon errors %d %d, get %d type %u icon %d\n", (int)e1, (int)e2, (int)e3, (unsigned)iconType,
           icon == NULL);

    // Items with CFString text, attributes and command IDs.
    MenuRef f = mc_menu(129, "File");
    mc_add(f, "Open", 'open');
    mc_add(f, "Close", 'clos');
    MenuItemIndex added = 0;
    AppendMenuItemTextWithCFString(f, CFSTR("Revert"), kMenuItemAttrDisabled, 'rvrt', &added);
    printf("items %d, new index %d\n", CountMenuItems(f), added);
    InsertMenuItemTextWithCFString(f, CFSTR("New"), 0, 0, 'new ');
    InsertMenuItemTextWithCFString(f, CFSTR("Quit"), 99, 0, 'quit');
    InsertMenuItemTextWithCFString(f, CFSTR("Save"), 3, 0, 'save');
    printf("texts %s\n", mc_texts(f, a, sizeof(a)));
    b[0] = 0;
    for (MenuItemIndex i = 1; i <= CountMenuItems(f); ++i) {
        MenuCommand c = 0;
        char code[5];
        GetMenuItemCommandID(f, i, &c);
        strcat(b, i > 1 ? "," : "");
        strcat(b, mc_fourcc(c, code));
    }
    printf("commands %s\n", b[0] ? b : "(none)");
    CFStringRef s = NULL;
    MenuCommand c = 0;
    OSStatus x1 = CopyMenuItemTextAsCFString(f, 0, &s), x2 = CopyMenuItemTextAsCFString(f, 7, &s);
    OSStatus x3 = GetMenuItemCommandID(NULL, 1, &c);
    printf("errors %d %d %d, valid NULL %d\n", (int)x1, (int)x2, (int)x3, IsValidMenu(NULL));

    // Enabling: items, the menu itself, icons.
    MenuItemAttributes ia = 0;
    GetMenuItemAttributes(f, 5, &ia);
    printf("revert enabled %d, disabled attribute %d\n", IsMenuItemEnabled(f, 5), (ia & kMenuItemAttrDisabled) != 0);
    EnableMenuItem(f, 5);
    ia = 0xFFFFFFFF;
    GetMenuItemAttributes(f, 5, &ia);
    printf("enable revert: enabled %d, disabled attribute %d\n", IsMenuItemEnabled(f, 5),
           (ia & kMenuItemAttrDisabled) != 0);
    DisableMenuItem(f, 3);
    DisableMenuItem(f, 0);
    printf("menu disabled: menu %d, open %d, close %d\n", IsMenuItemEnabled(f, 0), IsMenuItemEnabled(f, 2),
           IsMenuItemEnabled(f, 3));
    EnableMenuItem(f, 0);
    printf("menu enabled: menu %d, open %d, close %d\n", IsMenuItemEnabled(f, 0), IsMenuItemEnabled(f, 2),
           IsMenuItemEnabled(f, 3));
    DisableMenuItemIcon(f, 2);
    ia = 0;
    GetMenuItemAttributes(f, 2, &ia);
    printf("icon disabled: icon %d, item %d, attribute %d\n", IsMenuItemIconEnabled(f, 2), IsMenuItemEnabled(f, 2),
           (ia & kMenuItemAttrIconDisabled) != 0);
    EnableMenuItemIcon(f, 2);
    printf("icon enabled %d\n", IsMenuItemIconEnabled(f, 2));
    ChangeMenuItemAttributes(f, 1, kMenuItemAttrDynamic | kMenuItemAttrHidden, kMenuItemAttrHidden);
    ia = 0;
    GetMenuItemAttributes(f, 1, &ia);
    printf("item attributes %08x\n", (unsigned)ia);
    ChangeMenuItemAttributes(f, 1, 0, kMenuItemAttrDynamic);

    MenuRef big = mc_menu(130, "Big");
    for (int k = 1; k <= 40; ++k) {
        char t[8];
        snprintf(t, sizeof(t), "I%d", k);
        mc_add(big, t, 0);
    }
    DisableMenuItem(big, 40);
    printf("items %d, item 40 enabled %d, item 39 enabled %d\n", CountMenuItems(big), IsMenuItemEnabled(big, 40),
           IsMenuItemEnabled(big, 39));
    DisableAllMenuItems(big);
    printf("all disabled: any enabled %d, menu enabled %d, item 1 enabled %d\n", MenuHasEnabledItems(big),
           IsMenuItemEnabled(big, 0), IsMenuItemEnabled(big, 1));
    EnableAllMenuItems(big);
    printf("all enabled: any enabled %d, item 40 enabled %d\n", MenuHasEnabledItems(big), IsMenuItemEnabled(big, 40));
    DisableMenuItem(big, 0);
    printf("menu disabled: any enabled %d\n", MenuHasEnabledItems(big));

    // Marks, styles, keys, modifiers and the other fields.
    CharParameter mark = -1;
    CheckMenuItem(f, 1, true);
    GetItemMark(f, 1, &mark);
    CharParameter unchecked = -1;
    CheckMenuItem(f, 1, false);
    GetItemMark(f, 1, &unchecked);
    printf("check mark %d, unchecked %d\n", mark, unchecked);
    SetItemMark(f, 2, '*');
    mark = -1;
    GetItemMark(f, 2, &mark);
    SetMenuCommandMark(f, 'save', 0x0141);
    CharParameter m4 = -1;
    UniChar um = 0;
    GetItemMark(f, 4, &m4);
    GetMenuCommandMark(f, 'save', &um);
    OSStatus missing = GetMenuCommandMark(f, 'none', &um);
    printf("mark %d, command mark %d %d, missing command %d\n", mark, m4, um, (int)missing);
    Style style = 0;
    SetItemStyle(f, 2, bold | italic);
    GetItemStyle(f, 2, &style);
    printf("style %d\n", style);
    UInt16 key = 0;
    CharParameter cmd = 0;
    SetMenuItemCommandKey(f, 2, false, 'O');
    GetMenuItemCommandKey(f, 2, false, &key);
    GetItemCmd(f, 2, &cmd);
    ia = 0;
    GetMenuItemAttributes(f, 2, &ia);
    printf("key %d, item cmd %d, virtual %d\n", key, cmd, (ia & kMenuItemAttrUseVirtualKey) != 0);
    SetMenuItemCommandKey(f, 3, true, 0x0D);
    key = 0;
    GetMenuItemCommandKey(f, 3, true, &key);
    ia = 0;
    GetMenuItemAttributes(f, 3, &ia);
    printf("virtual key %d, attribute %d\n", key, (ia & kMenuItemAttrUseVirtualKey) != 0);
    SInt16 glyph = -1;
    SetMenuItemCommandKey(f, 4, false, kReturnCharCode);
    GetMenuItemKeyGlyph(f, 4, &glyph);
    printf("return glyph %d\n", glyph);
    SetMenuItemCommandKey(f, 4, false, 0xF708);
    key = 0;
    glyph = -1;
    GetMenuItemCommandKey(f, 4, false, &key);
    GetMenuItemKeyGlyph(f, 4, &glyph);
    printf("F5 key %d, glyph %d\n", key, glyph);
    UInt8 modifiers = 0xFF, defaults = 0xFF;
    SetMenuItemModifiers(f, 2, kMenuShiftModifier | kMenuOptionModifier);
    GetMenuItemModifiers(f, 2, &modifiers);
    GetMenuItemModifiers(f, 1, &defaults);
    SetMenuItemKeyGlyph(f, 2, kMenuCommandGlyph);
    glyph = -1;
    GetMenuItemKeyGlyph(f, 2, &glyph);
    printf("modifiers %d, default %d, glyph %d\n", modifiers, defaults, glyph);
    UInt32 indent = 0;
    URefCon refcon = 0;
    SInt16 font = 0;
    TextEncoding encoding = 99;
    SetMenuItemIndent(f, 2, 3);
    SetMenuItemRefCon(f, 2, (URefCon)0x12345678);
    SetMenuItemFontID(f, 2, 21);
    GetMenuItemIndent(f, 2, &indent);
    GetMenuItemRefCon(f, 2, &refcon);
    GetMenuItemFontID(f, 2, &font);
    GetMenuItemTextEncoding(f, 2, &encoding);
    printf("indent %u, refcon %08x, font %d, encoding %u\n", (unsigned)indent, (unsigned)refcon, font,
           (unsigned)encoding);
    SInt16 menuFont = -1;
    UInt16 menuSize = 99;
    GetMenuFont(f, &menuFont, &menuSize);
    printf("menu font %d %d", menuFont, menuSize);
    SetMenuFont(f, 3, 10);
    GetMenuFont(f, &menuFont, &menuSize);
    printf(", set %d %d\n", menuFont, menuSize);
    CTFontRef ctfont = (CTFontRef)1;
    CFAttributedStringRef attributed = (CFAttributedStringRef)1;
    OSStatus fe = HIMenuCopyFont(f, 0, &ctfont), ae = HIMenuCopyAttributedItemText(f, 1, &attributed);
    printf("font %d none %d, attributed text %d none %d\n", (int)fe, ctfont == NULL, (int)ae, attributed == NULL);

    // Submenus and searches by command ID.
    MenuRef sub = mc_menu(0, "Sub");
    mc_add(sub, "A", 'cmdA');
    mc_add(sub, "B", 'save');
    mc_add(sub, "C", 'cmdC');
    MenuRef got = NULL;
    MenuID hierID = -1;
    OSStatus attach = SetMenuItemHierarchicalMenu(f, 2, sub);
    GetMenuItemHierarchicalMenu(f, 2, &got);
    GetMenuItemHierarchicalID(f, 2, &hierID);
    cmd = 0;
    GetItemCmd(f, 2, &cmd);
    printf("submenu attached %d, same %d, id %d, item cmd %d, retain %ld\n", (int)attach, got && got == sub, hierID, cmd,
           mc_retain(sub));
    printf("save count %u\n", (unsigned)CountMenuItemsWithCommandID(f, 'save'));
    MenuRef found1 = NULL, found2 = NULL;
    MenuItemIndex i1 = 0, i2 = 0, i3 = 0;
    GetIndMenuItemWithCommandID(f, 'save', 1, &found1, &i1);
    GetIndMenuItemWithCommandID(f, 'save', 2, &found2, &i2);
    OSStatus third = GetIndMenuItemWithCommandID(f, 'save', 3, NULL, &i3);
    printf("save 1: sub %d item %d, save 2: file %d item %d, save 3 %d\n", found1 && found1 == sub, i1,
           found2 && found2 == f, i2, (int)third);
    DisableMenuCommand(f, 'cmdC');
    int subC = IsMenuItemEnabled(sub, 3), byCommand = IsMenuCommandEnabled(f, 'cmdC');
    EnableMenuCommand(f, 'cmdC');
    printf("command C: disabled %d %d, enabled %d, unknown %d\n", subC, byCommand, IsMenuCommandEnabled(f, 'cmdC'),
           IsMenuCommandEnabled(f, 'none'));
    UInt32 value = 0x11223344, back = 0;
    ByteCount size = 0, actual = 0;
    OSStatus p1 = SetMenuCommandProperty(f, 'cmdA', 'Test', 'prop', sizeof(value), &value);
    GetMenuItemProperty(sub, 1, 'Test', 'prop', sizeof(back), &actual, &back);
    GetMenuCommandPropertySize(f, 'cmdA', 'Test', 'prop', &size);
    OSStatus p2 = RemoveMenuCommandProperty(f, 'cmdA', 'Test', 'prop');
    OSStatus p3 = GetMenuItemPropertySize(sub, 1, 'Test', 'prop', &size);
    OSStatus p4 = GetMenuCommandProperty(f, 'none', 'Test', 'prop', sizeof(back), NULL, &back);
    printf("command property %d, item value %08x, removed %d, after %d, unknown command %d\n", (int)p1, (unsigned)back,
           (int)p2, (int)p3, (int)p4);

    // Item properties, item 0 being the menu itself.
    char bytes[8] = {0};
    OptionBits pa = 99, pb = 99;
    OSStatus q1 = SetMenuItemProperty(f, 0, 'Test', 'menu', 6, "abcdef");
    size = 0;
    GetMenuItemPropertySize(f, 0, 'Test', 'menu', &size);
    actual = 0;
    OSStatus q2 = GetMenuItemProperty(f, 0, 'Test', 'menu', 3, &actual, bytes);
    GetMenuItemPropertyAttributes(f, 0, 'Test', 'menu', &pa);
    ChangeMenuItemPropertyAttributes(f, 0, 'Test', 'menu', kMenuPropertyPersistent, 0);
    GetMenuItemPropertyAttributes(f, 0, 'Test', 'menu', &pb);
    OSStatus q3 = RemoveMenuItemProperty(f, 0, 'Test', 'menu'), q4 = RemoveMenuItemProperty(f, 0, 'Test', 'menu');
    OSStatus q5 = GetMenuItemProperty(f, 0, 'Test', 'menu', 3, &actual, bytes);
    OSStatus q6 = SetMenuItemProperty(f, 9, 'Test', 'menu', 1, "x");
    printf("menu property %d, size %lu, partial %d %lu %.3s, attributes %u then %u\n", (int)q1, (unsigned long)size,
           (int)q2, (unsigned long)actual, bytes, (unsigned)pa, (unsigned)pb);
    printf("removed %d then %d, get missing %d, bad item %d\n", (int)q3, (int)q4, (int)q5, (int)q6);

    // Multiple attributes at once.
    MenuRef d = mc_menu(300, "Data");
    mc_add(d, "Alpha", 'alph');
    SetMenuItemCommandKey(d, 1, false, 'A');
    CheckMenuItem(d, 1, true);
    SetMenuItemIndent(d, 1, 2);
    DisableMenuItem(d, 1);
    Str255 ptext;
    MenuItemDataRec data;
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataCmdKey | kMenuItemDataMark | kMenuItemDataCommandID | kMenuItemDataEnabled |
                     kMenuItemDataSubmenuHandle | kMenuItemDataIndent | kMenuItemDataCFString | kMenuItemDataText;
    data.text = ptext;
    data.enabled = true;
    err = CopyMenuItemData(d, 1, false, &data);
    printf("copy data %d, flags %08x, key %d, mark %d, command %s, enabled %d, indent %u", (int)err,
           (unsigned)data.whichData, data.cmdKey, data.mark, mc_fourcc(data.cmdID, b), data.enabled,
           (unsigned)data.indent);
    mc_cstring(data.cfText, a, sizeof(a));
    printf(", text %s\n", a);
    if (data.cfText) CFRelease(data.cfText);
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataRefcon;
    data.refcon = (URefCon)7;
    SetMenuItemData(d, 0, false, &data);
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataEnabled | kMenuItemDataRefcon | kMenuItemDataMark;
    err = CopyMenuItemData(d, 0, false, &data);
    printf("menu data %d, flags %08x, enabled %d, refcon %u\n", (int)err, (unsigned)data.whichData, data.enabled,
           (unsigned)data.refcon);
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataCFString | kMenuItemDataCommandID;
    data.cfText = CFSTR("Beta");
    data.cmdID = 'beta';
    SetMenuItemData(d, 1, false, &data);
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataMark;
    data.mark = 'x';
    OSStatus byID = SetMenuItemData(d, 'beta', true, &data);
    mark = -1;
    GetItemMark(d, 1, &mark);
    memset(&data, 0, sizeof(data));
    data.whichData = kMenuItemDataIndent;
    OSStatus copyByID = CopyMenuItemData(d, 'beta', true, &data);
    OSStatus copyNone = CopyMenuItemData(d, 'none', true, &data);
    printf("set data: text %s, set by command %d mark %d, copy by command %d indent %u, unknown %d\n",
           mc_item_text(d, 1, a, sizeof(a)), (int)byID, mark, (int)copyByID, (unsigned)data.indent, (int)copyNone);

    // Copies of menus and items.
    MenuRef dup = NULL;
    err = DuplicateMenu(f, &dup);
    got = NULL;
    GetMenuItemHierarchicalMenu(dup, 2, &got);
    CFArrayRef parents = NULL;
    HIMenuCopyParents(sub, &parents);
    printf("duplicate %d, different %d, id %d, items %d, texts %s, submenu shared %d, retain %ld, parents %ld\n",
           (int)err, dup && dup != f, dup ? GetMenuID(dup) : -1, CountMenuItems(dup), mc_texts(dup, a, sizeof(a)),
           got && got == sub, mc_retain(sub), parents ? (long)CFArrayGetCount(parents) : -1);
    if (parents) CFRelease(parents);
    OSStatus c1 = CopyMenuItems(f, 1, 2, d, 0), c2 = CopyMenuItems(f, 1, 1, d, 9), c3 = CopyMenuItems(f, 6, 3, d, 0);
    printf("copied %d, items %s, retain %ld, errors %d %d\n", (int)c1, mc_texts(d, a, sizeof(a)), mc_retain(sub),
           (int)c2, (int)c3);
    OSStatus r1 = DeleteMenuItems(dup, 5, 10), r2 = DeleteMenuItems(dup, 9, 1);
    UInt16 afterDelete = CountMenuItems(dup);
    DeleteMenuItem(dup, 0);
    UInt16 afterZero = CountMenuItems(dup);
    DeleteMenuItem(dup, 2);
    printf("delete items %d, count %d, past end %d, delete 0 count %d, delete submenu item: %s, retain %ld\n", (int)r1,
           afterDelete, (int)r2, afterZero, mc_texts(dup, a, sizeof(a)), mc_retain(sub));

    // Size.
    MenuRef z = mc_menu(400, "Size");
    mc_add(z, "One", 0);
    mc_add(z, "Two", 0);
    mc_add(z, "Three", 0);
    int invalid0 = IsMenuSizeInvalid(z);
    CalcMenuSize(z);
    printf("size invalid %d then %d, height %d, width positive %d\n", invalid0, IsMenuSizeInvalid(z), GetMenuHeight(z),
           GetMenuWidth(z) > 0);
    ChangeMenuItemAttributes(z, 2, kMenuItemAttrHidden, 0);
    int invalid1 = IsMenuSizeInvalid(z);
    CalcMenuSize(z);
    printf("hidden item: invalid %d, height %d\n", invalid1, GetMenuHeight(z));
    SetMenuWidth(z, 300);
    int width = GetMenuWidth(z), invalid2 = IsMenuSizeInvalid(z);
    SetMenuHeight(z, -1);
    int invalid3 = IsMenuSizeInvalid(z);
    CalcMenuSize(z);
    InvalidateMenuSize(z);
    printf("set width %d invalid %d, height -1 invalid %d, invalidated %d\n", width, invalid2, invalid3,
           IsMenuSizeInvalid(z));

    // Retain counts.
    MenuRef r = mc_menu(500, "Retain");
    long n1 = mc_retain(r);
    RetainMenu(r);
    long n2 = mc_retain(r);
    if (r) CFRetain(r);
    long n3 = mc_retain(r), n4 = r ? (long)CFGetRetainCount(r) : -1;
    ReleaseMenu(r);
    long n5 = mc_retain(r);
    if (r) CFRelease(r);
    long n6 = mc_retain(r);
    DisposeMenu(r);
    printf("retain %ld %ld %ld %ld %ld %ld, valid after dispose %d\n", n1, n2, n3, n4, n5, n6, IsValidMenu(r));

    // The application menu.
    MenuRef app = NULL, prefsMenu = NULL;
    MenuItemIndex quit = 0, prefs = 0;
    OSStatus qe = GetIndMenuItemWithCommandID(NULL, kHICommandQuit, 1, &app, &quit);
    OSStatus pe = GetIndMenuItemWithCommandID(NULL, kHICommandPreferences, 1, &prefsMenu, &prefs);
    printf("root items %d, application menu items %d\n", mc_top_count(), app ? CountMenuItems(app) : -1);
    printf("quit found %d, item %d, enabled %d; preferences found %d, item %d, same menu %d, enabled %d\n", (int)qe, quit,
           app ? IsMenuItemEnabled(app, quit) : -1, (int)pe, prefs, prefsMenu && prefsMenu == app,
           prefsMenu ? IsMenuItemEnabled(prefsMenu, prefs) : -1);
    EnableMenuCommand(NULL, kHICommandPreferences);
    key = 0;
    GetMenuItemCommandKey(app, 3, false, &key);
    printf("preferences enabled %d, hide key %d\n", IsMenuCommandEnabled(NULL, kHICommandPreferences), key);
    DisableMenuCommand(NULL, kHICommandQuit);
    int quitOff = IsMenuCommandEnabled(NULL, kHICommandQuit);
    EnableMenuCommand(NULL, kHICommandQuit);
    printf("quit disabled %d, enabled %d\n", quitOff, IsMenuCommandEnabled(NULL, kHICommandQuit));
    return 0;
}
