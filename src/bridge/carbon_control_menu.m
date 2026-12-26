#import "carbon_controls.h"

static uint32_t call(const char *name, const uint32_t *args, int n, int *ok) { return ctl_guest_call(name, args, n, ok); }

int ctl_menu_valid(uint32_t menu)
{
    if (!menu) return 0;
    int ok = 0;
    uint32_t valid = call("_IsValidMenu", &menu, 1, &ok);
    if (ok) return (uint8_t)valid != 0;
    struct hiobject *o = hiobject_live(menu);
    return o && o->kind == HI_MENU;
}

int ctl_menu_count(uint32_t menu)
{
    if (!ctl_menu_valid(menu)) return 0;
    int ok = 0;
    uint32_t n = call("_CountMenuItems", &menu, 1, &ok);
    return ok ? (int)(uint16_t)n : 0;
}

CFStringRef ctl_menu_item_text(uint32_t menu, int item)
{
    if (!ctl_menu_valid(menu)) return NULL;
    uint32_t slot = gcalloc(1, 4);
    uint32_t args[3] = {menu, (uint32_t)item, slot};
    int ok = 0;
    int32_t status = (int32_t)call("_CopyMenuItemTextAsCFString", args, 3, &ok);
    CFStringRef text = ok && status == noErr && gr32(slot) ? (CFStringRef)s32_cf_from_guest(gr32(slot)) : NULL;
    gfree(slot);
    return text;
}

int16_t ctl_menu_id(uint32_t menu)
{
    if (!ctl_menu_valid(menu)) return 0;
    int ok = 0;
    uint32_t id = call("_GetMenuID", &menu, 1, &ok);
    return ok ? (int16_t)id : 0;
}

uint32_t ctl_menu_for_id(int16_t id)
{
    uint32_t arg = (uint32_t)(int32_t)id;
    int ok = 0;
    uint32_t menu = call("_GetMenuHandle", &arg, 1, &ok);
    if (ok && menu) return menu;
    menu = call("_GetMenu", &arg, 1, &ok);
    return ok ? menu : 0;
}

uint32_t ctl_menu_item_command(uint32_t menu, int item)
{
    if (!ctl_menu_valid(menu)) return 0;
    uint32_t slot = gcalloc(1, 4);
    uint32_t args[3] = {menu, (uint32_t)item, slot};
    int ok = 0;
    int32_t status = (int32_t)call("_GetMenuItemCommandID", args, 3, &ok);
    uint32_t command = ok && status == noErr ? gr32(slot) : 0;
    gfree(slot);
    return command;
}

void ctl_menu_check(uint32_t menu, int item, int on)
{
    if (!ctl_menu_valid(menu)) return;
    uint32_t args[3] = {menu, (uint32_t)item, (uint32_t)(on != 0)};
    int ok = 0;
    call("_CheckMenuItem", args, 3, &ok);
}

int ctl_menu_pop_up(uint32_t menu, CGPoint top_left, int item, int16_t *menu_id, int16_t *chosen)
{
    *menu_id = 0;
    *chosen = 0;
    if (!ctl_menu_valid(menu)) return 0;
    uint32_t args[4] = {menu, (uint32_t)(int32_t)lround(top_left.y), (uint32_t)(int32_t)lround(top_left.x), (uint32_t)item};
    int ok = 0;
    uint32_t result = call("_PopUpMenuSelect", args, 4, &ok);
    if (!ok) return 0;
    *menu_id = (int16_t)(result >> 16);
    *chosen = (int16_t)(result & 0xFFFF);
    return *chosen != 0;
}

void ctl_menu_retain(uint32_t menu)
{
    if (!ctl_menu_valid(menu)) return;
    int ok = 0;
    call("_RetainMenu", &menu, 1, &ok);
}

void ctl_menu_release(uint32_t menu)
{
    if (!ctl_menu_valid(menu)) return;
    int ok = 0;
    call("_ReleaseMenu", &menu, 1, &ok);
}
