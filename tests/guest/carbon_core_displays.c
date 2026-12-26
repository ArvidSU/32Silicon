// sdk: 10.6
// The Display Manager (Displays.h). Expected results come from the Carbon Display Manager
// Reference (DMGetFirstScreenDevice returns the first screen GDevice, DMGetNextScreenDevice
// returns NULL after the last one, DMGetDisplayIDByGDevice and DMGetGDeviceByDisplayID
// return kDMDisplayNotFoundErr when nothing matches and failToMain is false, "You are not
// allowed to disable the last remaining display. Doing so will simply re-enable it.",
// DMCanMirrorNow needs exactly two displays, DMSetDisplayMode with mode 0 keeps the
// current mode and with a depth of 0 keeps the current depth), the error list in
// MacErrors.h (kDMWrongNumberOfDisplays, kDMMirroringNotOn, kDMMainDisplayCannotMoveErr),
// and the message numbers in Displays.h (kDMNotifyInstalled, kDMNotifyPrep,
// kDMNotifyEvent, kDMNotifyRemoved). Values that depend on the machine (the display's
// size, the number of modes) are checked against the CGDirectDisplay calls the runtime
// already provides. The mode switch is the runtime's emulated one; nothing reaches the
// host display. See docs/specs/carbon-core.md, Phase 3.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

struct mode_seen {
    int count;
    UInt32 first_id;
    long width, height;
    int depths;
    UInt32 max_depth_mode;
    int named;
    UInt32 match_id;
    long want_w, want_h;
};

static void mode_proc(void *data, DMListIndexType index, DMDisplayModeListEntryPtr entry)
{
    struct mode_seen *seen = data;
    ++seen->count;
    if (!entry || !entry->displayModeResolutionInfo) return;
    VDResolutionInfoPtr res = entry->displayModeResolutionInfo;
    if (index == 0) {
        seen->first_id = res->csDisplayModeID;
        seen->width = (long)res->csHorizontalPixels;
        seen->height = (long)res->csVerticalLines;
        seen->depths = entry->displayModeDepthBlockInfo ? (int)entry->displayModeDepthBlockInfo->depthBlockCount : -1;
        seen->max_depth_mode = res->csMaxDepthMode;
        seen->named = entry->displayModeName && entry->displayModeName[0] > 0;
    }
    if ((long)res->csHorizontalPixels == seen->want_w && (long)res->csVerticalLines == seen->want_h)
        seen->match_id = res->csDisplayModeID;
}

static int messages[32], message_count;
static void *last_user;

static void notify(void *user, short message, void *data)
{
    (void)data;
    last_user = user;
    if (message_count < 32) messages[message_count++] = message;
}

static void show_messages(const char *label)
{
    printf("%s:", label);
    for (int k = 0; k < message_count; ++k) printf(" %d", messages[k]);
    printf("\n");
    message_count = 0;
}

int main(void)
{
    GDHandle main_device = GetMainDevice();
    GDHandle first = DMGetFirstScreenDevice(dmOnlyActiveDisplays);
    printf("first screen is the main device %d, the device list %d\n", first == main_device, first == GetDeviceList());
    printf("first of all displays %d, next %s\n", DMGetFirstScreenDevice(dmAllDisplays) == main_device,
           DMGetNextScreenDevice(first, dmOnlyActiveDisplays) ? "set" : "NULL");
    GDHandle mirrored = (GDHandle)1;
    OSErr err = DMGetNextMirroredDevice(first, &mirrored);
    printf("next mirrored %d %s\n", err, mirrored ? "set" : "NULL");

    DisplayIDType id = 0;
    err = DMGetDisplayIDByGDevice(main_device, &id, false);
    printf("display id %d is the main CG display %d\n", err, id == CGMainDisplayID());
    GDHandle back = NULL;
    err = DMGetGDeviceByDisplayID(id, &back, false);
    printf("device by id %d same %d\n", err, back == main_device);
    back = (GDHandle)1;
    err = DMGetGDeviceByDisplayID(0x7ffffff0, &back, false);
    printf("unknown id %d\n", err);
    err = DMGetGDeviceByDisplayID(0x7ffffff0, &back, true);
    printf("unknown id failing to main %d %d\n", err, back == main_device);
    GDevice fake;
    memset(&fake, 0, sizeof(fake));
    GDevice *fake_ptr = &fake;
    id = 1;
    err = DMGetDisplayIDByGDevice(&fake_ptr, &id, false);
    printf("unknown device %d\n", err);
    err = DMGetDisplayIDByGDevice(&fake_ptr, &id, true);
    printf("unknown device failing to main %d %d\n", err, id == CGMainDisplayID());

    CGDirectDisplayID cg = CGMainDisplayID();
    long width = (long)CGDisplayPixelsWide(cg), height = (long)CGDisplayPixelsHigh(cg);
    Rect r = (*main_device)->gdRect;
    printf("gdRect matches the display %d\n", r.left == 0 && r.top == 0 && r.right == width && r.bottom == height);

    DMListIndexType count = 0;
    DMListType list = NULL;
    err = DMNewDisplayModeList(cg, 0, 0, &count, &list);
    CFArrayRef modes = CGDisplayAvailableModes(cg);
    CFIndex cg_count = modes ? CFArrayGetCount(modes) : 0;
    long sizes = 0;
    for (CFIndex k = 0; k < cg_count; ++k) {
        CFDictionaryRef m = CFArrayGetValueAtIndex(modes, k);
        long w = 0, h = 0, bpp = 0;
        CFNumberGetValue(CFDictionaryGetValue(m, kCGDisplayWidth), kCFNumberLongType, &w);
        CFNumberGetValue(CFDictionaryGetValue(m, kCGDisplayHeight), kCFNumberLongType, &h);
        CFNumberGetValue(CFDictionaryGetValue(m, kCGDisplayBitsPerPixel), kCFNumberLongType, &bpp);
        if (bpp == 32) ++sizes;
    }
    printf("mode list %d count is the CG sizes %d list set %d\n", err, (long)count == sizes, list != NULL);
    struct mode_seen seen;
    memset(&seen, 0, sizeof(seen));
    seen.want_w = width;
    seen.want_h = height;
    DMDisplayModeListIteratorUPP upp = NewDMDisplayModeListIteratorUPP(mode_proc);
    for (DMListIndexType k = 0; k < count; ++k) DMGetIndexedDisplayModeFromList(list, k, 0, upp, &seen);
    printf("iterated %d, first id %d, first size %ldx%ld, depths %d, max depth mode %u, named %d\n",
           seen.count == (int)count, seen.first_id == 1, seen.width, seen.height, seen.depths,
           (unsigned)seen.max_depth_mode, seen.named);
    printf("past the end %d\n", DMGetIndexedDisplayModeFromList(list, count, 0, upp, &seen));
    VDSwitchInfoRec info;
    memset(&info, 0xff, sizeof(info));
    err = DMGetDisplayMode(main_device, &info);
    printf("current mode %d is in the list %d depth mode %u page %u\n", err, info.csData == seen.match_id,
           (unsigned)info.csMode, (unsigned)info.csPage);
    UInt32 flags = 99;
    Boolean ok = false;
    err = DMCheckDisplayMode(main_device, seen.first_id, 32, &flags, 0, &ok);
    printf("check first mode %d ok %d no confirm %d depth available %d\n", err, ok, (int)(flags & 1),
           (int)((flags >> kDepthNotAvailableBit) & 1) == 0);
    err = DMCheckDisplayMode(main_device, seen.first_id, 24, &flags, 0, &ok);
    printf("check 24 bits %d ok %d depth not available %d\n", err, ok, (int)((flags >> kDepthNotAvailableBit) & 1));
    err = DMCheckDisplayMode(main_device, 0x7ffffff0, 32, &flags, 0, &ok);
    printf("check unknown mode %d ok %d\n", err, ok);

    message_count = 0;
    DMExtendedNotificationUPP note = NewDMExtendedNotificationUPP(notify);
    err = DMRegisterExtendedNotifyProc(note, (void *)0x42, 0, NULL);
    printf("register %d user %p ", err, last_user);
    show_messages("messages");

    UInt32 depth = 16;
    err = DMSetDisplayMode(main_device, seen.first_id, &depth, 0, NULL);
    printf("set first mode %d depth mode %u, CG size %dx%d bpp %d\n", err, (unsigned)depth,
           (int)CGDisplayPixelsWide(cg) == (int)seen.width, (int)CGDisplayPixelsHigh(cg) == (int)seen.height,
           (int)CGDisplayBitsPerPixel(cg));
    r = (*main_device)->gdRect;
    printf("gdRect follows %d\n", r.right == seen.width && r.bottom == seen.height);
    show_messages("after the switch");
    Handle state = NULL;
    err = DMBeginConfigureDisplays(&state);
    printf("begin %d state %s\n", err, state ? "set" : "NULL");
    depth = 0;
    err = DMSetDisplayMode(main_device, seen.match_id, &depth, 0, state);
    printf("set back inside a configuration %d depth kept %u, ", err, (unsigned)depth);
    show_messages("messages so far");
    err = DMEndConfigureDisplays(state);
    printf("end %d, size restored %d %d, bpp %d\n", err, (int)CGDisplayPixelsWide(cg) == (int)width,
           (int)CGDisplayPixelsHigh(cg) == (int)height, (int)CGDisplayBitsPerPixel(cg));
    show_messages("after the end");
    depth = 32;
    err = DMSetDisplayMode(main_device, 0, &depth, 0, NULL);
    printf("mode 0 keeps the mode %d, depth mode %u, bpp %d\n", err, (unsigned)depth, (int)CGDisplayBitsPerPixel(cg));
    show_messages("depth change");
    printf("set unknown mode %d\n", DMSetDisplayMode(main_device, 0x7ffffff0, &depth, 0, NULL));
    printf("dispose list %d\n", DMDisposeList(list));

    Boolean on = true, can = true, capable = true;
    err = DMIsMirroringOn(&on);
    OSErr err2 = DMCanMirrorNow(&can);
    OSErr err3 = DMQDIsMirroringCapable(&capable);
    printf("mirroring %d %d, can %d %d, capable %d %d\n", err, on, err2, can, err3, capable);
    printf("mirror %d unmirror %d\n", DMMirrorDevices(main_device, main_device, NULL), DMUnmirrorDevice(main_device, NULL));
    printf("block %d unblock %d\n", DMBlockMirroring(), DMUnblockMirroring());
    printf("main display %d move %d\n", DMSetMainDisplay(main_device, NULL), DMMoveDisplay(main_device, 10, 10, NULL));
    err = DMDisableDisplay(main_device, NULL);
    printf("disable the last display %d, still first %d\n", err, DMGetFirstScreenDevice(dmOnlyActiveDisplays) == main_device);
    printf("enable %d\n", DMEnableDisplay(main_device, NULL));
    show_messages("configuration calls");

    RgnHandle desk = NULL;
    err = DMGetDeskRegion(&desk);
    Rect bounds = {0, 0, 0, 0};
    if (desk) GetRegionBounds(desk, &bounds);
    printf("desk region %d bounds match %d\n", err, bounds.right == width && bounds.bottom == height);
    Rect area = {0, 0, 10, 10};
    DMDrawDesktopRect(&area);
    DMDrawDesktopRegion(desk);
    printf("save prefs %d resolve %d\n", DMSaveScreenPrefs(0, 0, 0), DMResolveDisplayComponents());

    Str255 name;
    name[0] = 0;
    err = DMGetNameByAVID(CGMainDisplayID(), 0, name);
    printf("name %d named %d\n", err, name[0] > 0);
    printf("name of an unknown display %d\n", DMGetNameByAVID(0x7ffffff0, 0, name));
    Boolean enabled = false, change = true;
    err = DMGetEnableByAVID(CGMainDisplayID(), &enabled, &change);
    printf("enable by avid %d enabled %d can change %d\n", err, enabled, change);
    AVPowerStateRec power;
    memset(&power, 0xff, sizeof(power));
    err = DMGetAVPowerState(CGMainDisplayID(), &power, 0);
    printf("power %d state %u\n", err, (unsigned)power.powerState);
    DMListIndexType panels = 99;
    DMListType panel_list = NULL;
    err = DMNewAVPanelList(CGMainDisplayID(), kAnyPanelType, 0, 0, 0, &panels, &panel_list);
    printf("panels %d count %u\n", err, (unsigned)panels);
    if (panel_list) DMDisposeList(panel_list);
    Component component = (Component)1;
    err = DMGetDisplayComponent(main_device, &component);
    printf("display component %d %s\n", err, component ? "set" : "NULL");
    PicHandle pict = (PicHandle)1;
    Handle icons = (Handle)1;
    AVLocationRec where;
    err = DMGetGraphicInfoByAVID(CGMainDisplayID(), &pict, &icons, &where);
    printf("graphic info %d %s %s\n", err, pict ? "set" : "NULL", icons ? "set" : "NULL");

    err = DMRemoveExtendedNotifyProc(note, (void *)0x42, NULL, 0);
    printf("remove notify %d ", err);
    show_messages("messages");
    return 0;
}
