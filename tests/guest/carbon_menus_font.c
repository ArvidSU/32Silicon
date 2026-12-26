// sdk: 10.6
// Fonts and commands of menus and items (Menus.h): HIMenuSetFont and HIMenuCopyFont for a menu, an item
// and a submenu, how they change the size of the menu, and SetMenuItemCommandID with the searches that
// use the commands. Sizes are compared with each other, since the menu font differs between systems.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static MenuRef new_menu(MenuID id)
{
    MenuRef m = NULL;
    CreateNewMenu(id, 0, &m);
    AppendMenuItemTextWithCFString(m, CFSTR("First item"), 0, 'abcd', NULL);
    AppendMenuItemTextWithCFString(m, CFSTR("Second"), 0, 0, NULL);
    return m;
}

static int height(MenuRef m)
{
    CalcMenuSize(m);
    return GetMenuHeight(m);
}

static int width(MenuRef m)
{
    CalcMenuSize(m);
    return GetMenuWidth(m);
}

static void copied(const char *label, MenuRef m, MenuItemIndex item, CTFontRef expected)
{
    CTFontRef font = (CTFontRef)1;
    OSStatus e = HIMenuCopyFont(m, item, &font);
    printf("  %s: %d %s\n", label, (int)e,
           font == (CTFontRef)1 ? "untouched" : !font ? "none" : font == expected ? "the same font" : "another font");
}

static void fonts(void)
{
    CTFontRef big = CTFontCreateWithName(CFSTR("Times-Roman"), 36, NULL);
    CTFontRef small = CTFontCreateWithName(CFSTR("Times-Roman"), 9, NULL);
    MenuRef m = new_menu(128);
    int plain = height(m), wide = width(m);
    copied("new menu", m, 0, NULL);
    copied("new item", m, 1, NULL);

    printf("menu font %d", (int)HIMenuSetFont(m, 0, big));
    printf(" invalidates the size %d", IsMenuSizeInvalid(m));
    printf(" higher %d wider %d\n", height(m) > plain + 20, width(m) > wide + 20);
    copied("menu", m, 0, big);
    copied("item", m, 1, big);
    SInt16 family = 77;
    UInt16 size = 77;
    printf("  GetMenuFont %d", (int)GetMenuFont(m, &family, &size));
    printf(" family %d size %d\n", family, size);
    printf("item font %d", (int)HIMenuSetFont(m, 1, small));
    printf(" invalidates the size %d\n", IsMenuSizeInvalid(m));
    copied("menu", m, 0, big);
    copied("item", m, 1, small);
    copied("other item", m, 2, big);
    int both = height(m);
    printf("remove the menu font %d", (int)HIMenuSetFont(m, 0, NULL));
    printf(" lower %d\n", height(m) < both - 10);
    copied("menu", m, 0, big);
    copied("item", m, 1, small);
    printf("remove the item font %d", (int)HIMenuSetFont(m, 1, NULL));
    printf(" as at first %d %d\n", height(m) == plain, width(m) == wide);
    copied("item", m, 1, small);

    printf("item only %d", (int)HIMenuSetFont(m, 2, big));
    printf(" higher %d\n", height(m) > plain + 10);
    MenuRef copy = NULL;
    printf("duplicate %d\n", (int)DuplicateMenu(m, &copy));
    copied("its item", copy, 2, big);
    HIMenuSetFont(m, 0, small);
    DuplicateMenu(m, &copy);
    copied("its menu", copy, 0, small);
    HIMenuSetFont(m, 0, NULL);

    MenuRef outer = new_menu(129), inner = new_menu(130);
    SetMenuItemHierarchicalMenu(outer, 1, inner);
    int before = height(inner);
    HIMenuSetFont(outer, 0, big);
    InvalidateMenuSize(inner);
    printf("submenu: higher with the font of its parent %d\n", height(inner) > before + 20);
    copied("submenu", inner, 0, big);

    printf("wrong item %d %d wrong menu %d %d\n", (int)HIMenuSetFont(m, 9, big), (int)HIMenuCopyFont(m, 9, &big),
           (int)HIMenuSetFont(NULL, 0, small), (int)HIMenuCopyFont(NULL, 0, &small));
}

static void command(const char *label, MenuRef m, MenuItemIndex item)
{
    MenuCommand c = 7;
    OSStatus e = GetMenuItemCommandID(m, item, &c);
    printf("  %s: %d %x\n", label, (int)e, (int)c);
}

static void find(MenuRef in, MenuCommand c, UInt32 which)
{
    MenuRef m = NULL;
    MenuItemIndex item = 77;
    OSStatus e = GetIndMenuItemWithCommandID(in, c, which, &m, &item);
    printf("  search %d: %d menu %d item %d\n", (int)which, (int)e, m ? GetMenuID(m) : -1, item);
}

static void commands(void)
{
    MenuRef m = new_menu(140);
    printf("commands\n");
    command("first", m, 1);
    command("second", m, 2);
    printf("  set %d\n", (int)SetMenuItemCommandID(m, 2, 'wxyz'));
    command("second", m, 2);
    printf("  on the menu %d past the end %d without a menu %d\n", (int)SetMenuItemCommandID(m, 0, 'zero'),
           (int)SetMenuItemCommandID(m, 9, 'nine'), (int)SetMenuItemCommandID(NULL, 1, 'none'));
    command("menu", m, 0);
    command("past the end", m, 9);
    find(NULL, 'wxyz', 1);
    InsertMenu(m, 0);
    find(NULL, 'wxyz', 1);
    find(m, 'wxyz', 1);
    find(m, 'wxyz', 2);
    printf("  count %d", (int)CountMenuItemsWithCommandID(m, 'wxyz'));
    SetMenuItemCommandID(m, 1, 'wxyz');
    printf(" then %d\n", (int)CountMenuItemsWithCommandID(m, 'wxyz'));
    find(m, 'wxyz', 2);
    DisableMenuCommand(NULL, 'wxyz');
    printf("  both disabled %d %d\n", !IsMenuItemEnabled(m, 1), !IsMenuItemEnabled(m, 2));
    SetMenuItemCommandID(m, 1, 0);
    EnableMenuCommand(NULL, 'wxyz');
    printf("  only the second enabled %d %d\n", IsMenuItemEnabled(m, 1), IsMenuItemEnabled(m, 2));
    printf("  count %d\n", (int)CountMenuItemsWithCommandID(m, 'wxyz'));
}

int main(void)
{
    fonts();
    commands();
    return 0;
}
