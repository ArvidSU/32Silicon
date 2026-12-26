// sdk: 10.6
// Menus decoded from an Interface Builder Carbon nib (docs/specs/carbon-menus.md, Phase 2, "Nib
// menus"; docs/specs/carbon-ui.md, "Nibs"). The program writes a small nib bundle under TMPDIR, in
// the archive format today's loader reads (objects.xib with IBCarbonMenu and IBCarbonMenuItem
// objects, their title, items, keyEquivalent, keyEquivalentModifier, command, separator and submenu
// keys, and the nameTable), and loads it. Expected results come from documentation only:
// - Carbon Menus guide, "Creating Menus From a Nib file": SetMenuBarFromNib "automatically sets the
//   menu bar you specified to be visible"; the Application element is the application menu; "the
//   system automatically adds additional menu items to the end of the Application menu at run time
//   (Services, Hide, Hide Others, Show All, and Quit)"; the Info panel's Menu Key, modifier
//   checkboxes and Command fields correspond to SetMenuItemCommandKey and SetMenuItemCommandID.
// - IBCarbonRuntime.h: CreateMenuFromNib, CreateMenuBarFromNib (a menu bar handle for SetMenuBar).
// - Menus.h: the menu bar handle layout, kMenuItemAttrSeparator, kMenuShiftModifier.
// - Decisions in docs/specs/carbon-menus.md: the archive's AppKit modifier mask maps to Menu Manager
//   modifiers; the first menu is the guest part of the application menu and keeps its own items;
//   command keys are uppercase, as on 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "carbon_menus_check.h"

static const char *archive =
    "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
    "<object class=\"NSIBObjectData\">\n"
    "<string name=\"targetFramework\">IBCarbonFramework</string>\n"
    "<object name=\"rootObject\" class=\"NSCustomObject\" id=\"1\"></object>\n"
    "<array count=\"2\" name=\"allObjects\">\n"
    "<object class=\"IBCarbonMenu\" id=\"29\"><string name=\"title\">main</string>\n"
    " <array count=\"2\" name=\"items\">\n"
    "  <object class=\"IBCarbonMenuItem\" id=\"30\"><string name=\"title\">Test</string>\n"
    "   <object name=\"submenu\" class=\"IBCarbonMenu\" id=\"31\"><string name=\"title\">Test</string>\n"
    "    <array count=\"1\" name=\"items\">\n"
    "     <object class=\"IBCarbonMenuItem\" id=\"32\"><string name=\"title\">About Test</string>"
    "<ostype name=\"command\">abou</ostype></object>\n"
    "    </array></object></object>\n"
    "  <object class=\"IBCarbonMenuItem\" id=\"40\"><string name=\"title\">File</string>\n"
    "   <object name=\"submenu\" class=\"IBCarbonMenu\" id=\"41\"><string name=\"title\">File</string>\n"
    "    <array count=\"4\" name=\"items\">\n"
    "     <object class=\"IBCarbonMenuItem\" id=\"42\"><string name=\"title\">Open\xE2\x80\xA6</string>"
    "<string name=\"keyEquivalent\">o</string><ostype name=\"command\">open</ostype></object>\n"
    "     <object class=\"IBCarbonMenuItem\" id=\"43\"><boolean name=\"separator\">TRUE</boolean></object>\n"
    "     <object class=\"IBCarbonMenuItem\" id=\"44\"><string name=\"title\">Save As\xE2\x80\xA6</string>"
    "<string name=\"keyEquivalent\">s</string><int name=\"keyEquivalentModifier\">1179648</int>"
    "<ostype name=\"command\">svas</ostype></object>\n"
    "     <object class=\"IBCarbonMenuItem\" id=\"45\"><string name=\"title\">Recent</string>\n"
    "      <object name=\"submenu\" class=\"IBCarbonMenu\" id=\"46\"><string name=\"title\">Recent</string>\n"
    "       <array count=\"1\" name=\"items\"><object class=\"IBCarbonMenuItem\" id=\"47\">"
    "<string name=\"title\">Clear</string><ostype name=\"command\">CLRm</ostype></object></array>\n"
    "      </object></object>\n"
    "    </array></object></object>\n"
    " </array></object>\n"
    "<object class=\"IBCarbonMenu\" id=\"50\"><string name=\"title\">Context</string>\n"
    " <array count=\"1\" name=\"items\"><object class=\"IBCarbonMenuItem\" id=\"51\"><string name=\"title\">Info</string>"
    "<ostype name=\"command\">INFO</ostype></object></array></object>\n"
    "</array>\n"
    "<dictionary count=\"2\" name=\"nameTable\">\n"
    " <string>MenuBar</string><reference idRef=\"29\"/>\n"
    " <string>Context</string><reference idRef=\"50\"/>\n"
    "</dictionary>\n"
    "</object>\n";

static char a[512];

static int write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fputs(text, f);
    fclose(f);
    return 1;
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    char base[400], path[512];
    snprintf(base, sizeof(base), "%s%smenus.bundle", tmp ? tmp : "/tmp", tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/");
    mkdir(base, 0755);
    snprintf(path, sizeof(path), "%s/Contents", base);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Resources", base);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Resources/Menus.nib", base);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Info.plist", base);
    int wrote = write_file(path, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                                 "<key>CFBundleIdentifier</key><string>com.example.s32.menus</string></dict></plist>\n");
    snprintf(path, sizeof(path), "%s/Contents/Resources/Menus.nib/objects.xib", base);
    wrote &= write_file(path, archive);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)base, (CFIndex)strlen(base), true);
    CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
    IBNibRef nib = NULL;
    OSStatus err = CreateNibReferenceWithCFBundle(bundle, CFSTR("Menus"), &nib);
    printf("wrote %d, create nib %d\n", wrote, (int)err);
    err = SetMenuBarFromNib(nib, CFSTR("MenuBar"));
    printf("set menu bar from nib %d\n", (int)err);

    MenuRef test = mc_top(1), file = mc_top(2);
    printf("root menus %d, titles %s %s\n", mc_top_count(), mc_title(test, a, 128), mc_title(file, a + 128, 128));
    MenuCommand command = 0;
    char code[5];
    GetMenuItemCommandID(test, 1, &command);
    printf("application part: %s items %d, about command %s\n", mc_title(test, a, sizeof(a)), CountMenuItems(test),
           mc_fourcc(command, code));
    printf("file: items %d, first %s\n", CountMenuItems(file), mc_item_text(file, 1, a, sizeof(a)));
    UInt16 key = 0;
    UInt8 modifiers = 0xFF;
    command = 0;
    GetMenuItemCommandKey(file, 1, false, &key);
    GetMenuItemModifiers(file, 1, &modifiers);
    GetMenuItemCommandID(file, 1, &command);
    printf("open: key %d modifiers %d command %s\n", key, modifiers, mc_fourcc(command, code));
    MenuItemAttributes attributes = 0;
    GetMenuItemAttributes(file, 2, &attributes);
    printf("separator attribute %d\n", (attributes & kMenuItemAttrSeparator) != 0);
    key = 0;
    modifiers = 0xFF;
    command = 0;
    GetMenuItemCommandKey(file, 3, false, &key);
    GetMenuItemModifiers(file, 3, &modifiers);
    GetMenuItemCommandID(file, 3, &command);
    printf("save as: %s key %d modifiers %d command %s\n", mc_item_text(file, 3, a, sizeof(a)), key, modifiers,
           mc_fourcc(command, code));
    MenuRef recent = NULL, found = NULL;
    MenuItemIndex index = 0;
    GetMenuItemHierarchicalMenu(file, 4, &recent);
    OSStatus fe = GetIndMenuItemWithCommandID(NULL, 'CLRm', 1, &found, &index);
    printf("recent: submenu %s items %d, clear found %d same %d item %d\n", mc_title(recent, a, sizeof(a)),
           CountMenuItems(recent), (int)fe, found && found == recent, index);
    MenuRef app = NULL;
    OSStatus qe = GetIndMenuItemWithCommandID(NULL, kHICommandQuit, 1, &app, &index);
    printf("quit in the application menu %d, not the first menu %d\n", (int)qe, app && app != test);

    MenuRef context = NULL;
    err = CreateMenuFromNib(nib, CFSTR("Context"), &context);
    command = 0;
    GetMenuItemCommandID(context, 1, &command);
    printf("context menu %d: title %s items %d command %s\n", (int)err, mc_title(context, a, sizeof(a)),
           CountMenuItems(context), mc_fourcc(command, code));
    Handle bar = NULL;
    err = CreateMenuBarFromNib(nib, CFSTR("MenuBar"), &bar);
    printf("menu bar from nib %d, handle size %ld\n", (int)err, bar ? (long)GetHandleSize(bar) : -1);
    if (nib) DisposeNibReference(nib);
    return 0;
}
