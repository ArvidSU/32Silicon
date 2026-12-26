// sdk: 10.6
// Menus of resource names (docs/specs/carbon-menus.md, Phase 4): AppendResMenu and InsertResMenu
// over the application's 'STR ' resources (named Gamma, Alpha, .Hidden, %Percent, Beta, a second
// Alpha, and one unnamed), font names for 'FOND', and nothing for 'DRVR'. Expected results come from
// documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials, AppendResMenu ("appends the names of found
//   resources in alphabetical order; it does not alphabetize items already in the menu"; "does not
//   add resources with names that begin with a period (.) or a percent sign (%)"; each item "appears
//   in the menu as an enabled item, without an icon or a mark, in the plain character style, and
//   without a keyboard equivalent"; it "calls ... SetResLoad (specifying TRUE ...) before
//   returning"), InsertResMenu ("inserts the names ... after the specified menu item"), "Adding
//   Fonts to a Menu".
// - Menu Manager Reference deprecation appendix: AppendResMenu and InsertResMenu (the same rules;
//   'DRVR' items are no longer needed, and Carbon supports no desk accessories).
// - docs/specs/text-drawing.md: the font family iterator.
// - Decisions in docs/specs/carbon-menus.md: unnamed resources are left out, each name is listed
//   once, 'FONT' and 'FOND' list the font families, 'DRVR' adds nothing. The names here sort the
//   same with or without case.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../carbon_menus_check.h"

static char a[512];

int main(void)
{
    MenuRef m = mc_menu(128, "Strings");
    mc_add(m, "Zulu", 0);
    SetResLoad(false);
    AppendResMenu(m, 'STR ');
    CharParameter key = -1, mark = -1;
    Style style = 99;
    GetItemCmd(m, 2, &key);
    GetItemMark(m, 2, &mark);
    GetItemStyle(m, 2, &style);
    printf("append: %s, enabled %d, key %d, mark %d, style %d, resource load %d\n", mc_texts(m, a, sizeof(a)),
           IsMenuItemEnabled(m, 2), key, mark, style, LMGetResLoad());

    MenuRef i = mc_menu(129, "Insert");
    mc_add(i, "One", 0);
    mc_add(i, "Two", 0);
    InsertResMenu(i, 'STR ', 1);
    printf("insert: %s\n", mc_texts(i, a, sizeof(a)));
    MenuRef e = mc_menu(130, "End");
    mc_add(e, "One", 0);
    InsertResMenu(e, 'TEST', 9);
    printf("insert past the end: %s\n", mc_texts(e, a, sizeof(a)));

    MenuRef d = mc_menu(131, "Apple");
    AppendResMenu(d, 'DRVR');
    printf("desk accessories: %d items\n", CountMenuItems(d));

    FMFontFamilyIterator it;
    FMFontFamily family;
    int families = 0;
    if (FMCreateFontFamilyIterator(NULL, NULL, kFMDefaultOptions, &it) == noErr) {
        while (FMGetNextFontFamily(&it, &family) == noErr) {
            Str255 name;
            name[0] = 0;
            FMGetFontFamilyName(family, name);
            if (name[0] && name[1] != '.' && name[1] != '%') families++;
        }
        FMDisposeFontFamilyIterator(&it);
    }
    MenuRef f = mc_menu(132, "Font");
    AppendResMenu(f, 'FOND');
    FMFontFamily chosen = kInvalidFontFamily;
    FMFontStyle fs = 99;
    OSStatus fe = GetFontFamilyFromMenuSelection(f, 1, &chosen, &fs);
    printf("fonts: items match families %d, selection %d family valid %d style %d\n",
           families > 0 && CountMenuItems(f) == families, (int)fe, chosen != kInvalidFontFamily, fs);
    return 0;
}
