// sdk: 10.6
// Menus made from 'MENU', 'xmnu' and 'MBAR' resources (docs/specs/carbon-menus.md, Phase 1, and
// docs/specs/carbon-ui.md, "Resources"). The resources are in resources.txt, big-endian as on disk.
// Expected results come from documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials, "The Menu Resource" (pp. 3-151 to 3-154: menu
//   ID, placeholders, MDEF ID, enable flags with bit 0 for the menu and bits 1-31 for items 1-31,
//   "The Menu Manager automatically enables menu items greater than 31 when a menu is created"; per
//   item the text, icon number, keyboard equivalent or $1B/$1C, mark or submenu ID, style), "The Menu
//   Bar Resource" (p. 3-155), GetNewMBar, GetItemCmd ($1B submenu, $1C script code), GetItemIcon.
// - Menus.r: the 'xmnu' templates, versions 0 and 1 (command ID, modifiers, virtual key code,
//   attributes, text encoding with sysScript -1 and currScript -2 "use currScript for default",
//   refcon, indent, hierarchical menu ID, font ID, keyboard glyph).
// - Menu Manager Reference: GetMenu ("searches for an extended menu resource ... with the same
//   resource ID"; "In Carbon, the GetMenu function always returns a newly created MenuRef"; "If
//   GetMenu is unable to read the menu or menu definition function from the resource file, GetMenu
//   returns null"; unregistered MDEF IDs), GetNewMBar ("If GetNewMBar can't read the resource,
//   GetNewMBar returns NULL"), SetMenuBar, DisposeMenuBar, GetMenuItemHierarchicalMenu.
// - Decisions in docs/specs/carbon-menus.md: -1 and -2 encodings mean the application text encoding
//   (0); version 1 attributes are added; GetNewMBar fails as a whole when one 'MENU' is missing.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../carbon_menus_check.h"

static char a[256];

int main(void)
{
    MenuRef f = GetMenu(128);
    printf("menu 128: valid %d, id %d, title %s, items %d, menu enabled %d\n", IsValidMenu(f), f ? GetMenuID(f) : -1,
           mc_title(f, a, sizeof(a)), CountMenuItems(f), IsMenuItemEnabled(f, 0));

    CharParameter key = 0, mark = 0;
    short icon = 0;
    Style style = 0;
    MenuCommand command = 0;
    UInt8 modifiers = 0xFF;
    UInt16 vkey = 0;
    URefCon refcon = 0;
    UInt32 indent = 0;
    TextEncoding encoding = 99;
    MenuItemAttributes attributes = 0;
    char code[5];
    GetItemCmd(f, 1, &key);
    GetMenuItemCommandID(f, 1, &command);
    GetMenuItemModifiers(f, 1, &modifiers);
    GetMenuItemCommandKey(f, 1, true, &vkey);
    GetMenuItemAttributes(f, 1, &attributes);
    GetMenuItemRefCon(f, 1, &refcon);
    GetMenuItemIndent(f, 1, &indent);
    GetMenuItemTextEncoding(f, 1, &encoding);
    printf("item 1: %s key %d command %s modifiers %d vkey %d virtual %d refcon %08x indent %u encoding %u\n",
           mc_item_text(f, 1, a, sizeof(a)), key, mc_fourcc(command, code), modifiers, vkey,
           (attributes & kMenuItemAttrUseVirtualKey) != 0, (unsigned)refcon, (unsigned)indent, (unsigned)encoding);

    GetItemIcon(f, 2, &icon);
    GetItemMark(f, 2, &mark);
    GetItemStyle(f, 2, &style);
    printf("item 2: %s enabled %d icon %d mark %d style %d\n", mc_item_text(f, 2, a, sizeof(a)), IsMenuItemEnabled(f, 2),
           icon, mark, style);

    MenuID hier = 0;
    SInt16 font = 0;
    key = 0;
    command = 0;
    GetItemCmd(f, 3, &key);
    GetMenuItemHierarchicalID(f, 3, &hier);
    GetMenuItemCommandID(f, 3, &command);
    GetMenuItemFontID(f, 3, &font);
    printf("item 3: %s cmd %d submenu id %d command %s font %d\n", mc_item_text(f, 3, a, sizeof(a)), key, hier,
           mc_fourcc(command, code), font);
    printf("item 4: %s enabled %d\n", mc_item_text(f, 4, a, sizeof(a)), IsMenuItemEnabled(f, 4));

    key = 0;
    icon = 0;
    encoding = 99;
    GetItemCmd(f, 5, &key);
    GetItemIcon(f, 5, &icon);
    GetMenuItemTextEncoding(f, 5, &encoding);
    printf("item 5: %s cmd %d encoding %u icon %d\n", mc_item_text(f, 5, a, sizeof(a)), key, (unsigned)encoding, icon);

    SInt16 glyph = 0;
    key = 0;
    modifiers = 0xFF;
    attributes = 0;
    command = 0;
    GetItemCmd(f, 6, &key);
    GetMenuItemCommandID(f, 6, &command);
    GetMenuItemModifiers(f, 6, &modifiers);
    GetMenuItemKeyGlyph(f, 6, &glyph);
    GetMenuItemAttributes(f, 6, &attributes);
    printf("item 6: %s key %d command %s modifiers %d glyph %d include in matching %d\n", mc_item_text(f, 6, a, sizeof(a)),
           key, mc_fourcc(command, code), modifiers, glyph, (attributes & kMenuItemAttrIncludeInCmdKeyMatching) != 0);

    MenuRef again = GetMenu(128);
    printf("second GetMenu new %d, items %d\n", again && again != f, CountMenuItems(again));

    MenuRef s = GetMenu(129);
    modifiers = 0xFF;
    refcon = 0;
    command = 0;
    hier = 0;
    glyph = 0;
    encoding = 99;
    GetMenuItemCommandID(s, 1, &command);
    GetMenuItemModifiers(s, 1, &modifiers);
    GetMenuItemRefCon(s, 1, &refcon);
    GetMenuItemTextEncoding(s, 1, &encoding);
    printf("menu 129: items %d, alpha command %s modifiers %d refcon %08x encoding %u", CountMenuItems(s),
           mc_fourcc(command, code), modifiers, (unsigned)refcon, (unsigned)encoding);
    command = 0;
    GetMenuItemCommandID(s, 2, &command);
    GetMenuItemHierarchicalID(s, 2, &hier);
    GetMenuItemKeyGlyph(s, 2, &glyph);
    printf(", beta command %s submenu %d glyph %d\n", mc_fourcc(command, code), hier, glyph);

    MenuRef custom = GetMenu(130);
    MenuRef missing = GetMenu(999);
    OSErr resErr = ResError();
    printf("unregistered definition NULL %d, missing NULL %d, ResError %d\n", custom == NULL, missing == NULL, resErr);

    MenuRef many = GetMenu(131);
    printf("menu 131: id %d, items %d, item 31 enabled %d, item 32 enabled %d, item 33 enabled %d, menu %d\n",
           many ? GetMenuID(many) : -1, CountMenuItems(many), IsMenuItemEnabled(many, 31), IsMenuItemEnabled(many, 32),
           IsMenuItemEnabled(many, 33), IsMenuItemEnabled(many, 0));

    Handle bar = GetNewMBar(128);
    MenuBarHeader *header = bar ? (MenuBarHeader *)*bar : NULL;
    printf("mbar: size %ld, last menu %d, current menus %d\n", bar ? (long)GetHandleSize(bar) : -1,
           header ? header->lastMenu : -1, mc_top_count());
    SetMenuBar(bar);
    MenuRef file = GetMenuHandle(128), sub = GetMenuHandle(129);
    long withHandle = mc_retain(file);
    DisposeMenuBar(bar);
    printf("menu bar set: menus %d, 128 title %s, 129 items %d, retain %ld then %ld\n", mc_top_count(),
           mc_title(file, a, sizeof(a)), CountMenuItems(sub), withHandle, mc_retain(file));
    MenuRef viaID = NULL;
    GetMenuItemHierarchicalMenu(file, 3, &viaID);
    printf("submenu by id found %d\n", viaID && viaID == sub);
    printf("incomplete mbar NULL %d, menus unchanged %d\n", GetNewMBar(129) == NULL, mc_top_count());
    return 0;
}
