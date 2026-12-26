#import "carbon_ui.h"
#include "cf.h"
#include "fonts.h"
#include "window.h"

#import <AppKit/AppKit.h>
#include <CoreText/CoreText.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    FONT_CLASS = 'font', PANEL_CLOSED = 1, SELECTION = 2,
    STYLE_ATSUI = 'astl', STYLE_QD = 'qstl', STYLE_CT = 'ctfd', ATSU_FONT_TAG = 261, ATSU_SIZE_TAG = 262,
};

static int headless_visible;
static uint32_t panel_target;
static NSFont *selected;

static uint32_t guest_call(const char *name, uint32_t *args, unsigned n)
{
    uint32_t fn = bridge_lookup(name);
    return fn ? (uint32_t)cpu_call(fn, args, n) : 0;
}

static void run_on_main(void (^block)(void))
{
    if ([NSThread isMainThread]) block();
    else dispatch_sync(dispatch_get_main_queue(), block);
}

static void send_font_event(uint32_t kind, NSFont *font)
{
    uint32_t event = carbon_event_create(FONT_CLASS, kind, nil);
    if (font) {
        CTFontRef ct = (CTFontRef)font;
        uint32_t ats = (uint32_t)CTFontGetPlatformFont(ct, NULL);
        int32_t size = (int32_t)lround([font pointSize] * 65536.0);
        int16_t qd_size = (int16_t)lround([font pointSize]);
        carbon_event_set_param(event, 'auid', typeUInt32, 4, &ats);
        carbon_event_set_param(event, 'ausz', typeFixed, 4, &size);
        uint32_t out = gcalloc(1, 4);
        uint32_t args[3] = {ats, out, out + 2};
        if (ats && guest_call("_FMGetFontFamilyInstanceFromFont", args, 3) == noErr) {
            int16_t family = (int16_t)gr16(out), style = (int16_t)gr16(out + 2);
            carbon_event_set_param(event, 'fmfm', typeSInt16, 2, &family);
            carbon_event_set_param(event, 'fmst', typeSInt16, 2, &style);
        }
        gfree(out);
        carbon_event_set_param(event, 'fmsz', typeSInt16, 2, &qd_size);
        CTFontDescriptorRef d = CTFontCopyFontDescriptor(ct);
        if (d) {
            uint32_t g = cf_give(d);
            carbon_event_set_param(event, 'ctfd', typeCFTypeRef, 4, &g);
        }
    }
    uint32_t target = panel_target ? panel_target : carbon_application_target();
    carbon_send(event, target, 0);
    carbon_event_release(event);
}

@interface S32FontPanelClient : NSObject
@end

@implementation S32FontPanelClient
- (void)changeFont:(id)sender
{
    NSFont *base = selected ? selected : [NSFont systemFontOfSize:12];
    NSFont *font = [sender convertFont:base];
    [selected release];
    selected = [font retain];
    send_font_event(SELECTION, font);
}

- (void)panelClosed:(NSNotification *)note
{
    send_font_event(PANEL_CLOSED, nil);
}
@end

static S32FontPanelClient *client;

static void ensure_client(void)
{
    if (client) return;
    client = [[S32FontPanelClient alloc] init];
    NSFontManager *fm = [NSFontManager sharedFontManager];
    [fm setTarget:client];
    [fm setAction:@selector(changeFont:)];
    [[NSNotificationCenter defaultCenter] addObserver:client selector:@selector(panelClosed:)
                                                 name:NSWindowWillCloseNotification
                                               object:[fm fontPanel:YES]];
}

BRIDGE(b_FPIsFontPanelVisible)
{
    if (s32_headless()) {
        R32(c, headless_visible);
        return;
    }
    __block BOOL visible = NO;
    run_on_main(^{
        NSFontPanel *p = [[NSFontManager sharedFontManager] fontPanel:NO];
        visible = p && [p isVisible];
    });
    R32(c, visible);
}

BRIDGE(b_FPShowHideFontPanel)
{
    if (s32_headless()) {
        headless_visible = !headless_visible;
        R32(c, noErr);
        return;
    }
    run_on_main(^{
        ensure_client();
        NSFontManager *fm = [NSFontManager sharedFontManager];
        NSFontPanel *p = [fm fontPanel:YES];
        if ([p isVisible]) [p orderOut:nil];
        else {
            if (selected) [fm setSelectedFont:selected isMultiple:NO];
            [fm orderFrontFontPanel:nil];
        }
    });
    R32(c, noErr);
}

static NSFont *font_for(uint32_t ats, double size)
{
    if (!ats || size <= 0) return nil;
    CTFontRef f = CTFontCreateWithPlatformFont((ATSFontRef)ats, size, NULL, NULL);
    return f ? [(NSFont *)f autorelease] : nil;
}

static NSFont *atsui_font(uint32_t style)
{
    uint32_t buf = gcalloc(1, 8);
    uint32_t a[5] = {style, ATSU_FONT_TAG, 4, buf, 0};
    uint32_t b[5] = {style, ATSU_SIZE_TAG, 4, buf + 4, 0};
    guest_call("_ATSUGetAttribute", a, 5);
    guest_call("_ATSUGetAttribute", b, 5);
    uint32_t ats = gr32(buf);
    double size = (int32_t)gr32(buf + 4) / 65536.0;
    gfree(buf);
    return font_for(ats, size > 0 ? size : 12);
}

static NSFont *qd_font(uint32_t rec)
{
    uint32_t out = gcalloc(1, 4);
    uint32_t args[3] = {(uint32_t)(int16_t)gr16(rec + 4), (uint32_t)(int16_t)gr16(rec + 6), out};
    uint32_t err = guest_call("_FMGetFontFromFontFamilyInstance", args, 3);
    uint32_t ats = err == noErr ? gr32(out) : 0;
    gfree(out);
    int16_t size = (int16_t)gr16(rec + 8);
    return font_for(ats, size > 0 ? size : 12);
}

BRIDGE(b_SetFontInfoForSelection)
{
    uint32_t type = A(c, 0), count = A(c, 1), styles = A(c, 2);
    if (count && !styles) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (type != STYLE_ATSUI && type != STYLE_QD && type != STYLE_CT) {
        R32(c, noErr);
        return;
    }
    panel_target = A(c, 3);
    NSFont *font = nil;
    if (count && type == STYLE_ATSUI) font = atsui_font(gr32(styles));
    else if (count && type == STYLE_QD) font = qd_font(styles);
    else if (count && type == STYLE_CT) {
        CFTypeRef d = s32_cf_from_guest(gr32(styles));
        if (d && CFGetTypeID(d) == CTFontDescriptorGetTypeID()) {
            CTFontRef f = s32_font_described((CTFontDescriptorRef)d, 0);
            font = f ? [(NSFont *)f autorelease] : nil;
        }
    }
    [selected release];
    selected = [font retain];
    if (!s32_headless() && font) run_on_main(^{
        ensure_client();
        [[NSFontManager sharedFontManager] setSelectedFont:font isMultiple:count > 1];
    });
    R32(c, noErr);
}

static NSFontCollection *collection_named(NSString *name, NSFontCollectionVisibility *where)
{
    NSFontCollectionVisibility order[3] = {NSFontCollectionVisibilityProcess, NSFontCollectionVisibilityUser,
                                           NSFontCollectionVisibilityComputer};
    for (int k = 0; k < 3; ++k) {
        NSFontCollection *c = [NSFontCollection fontCollectionWithName:name visibility:order[k]];
        if (c) {
            if (where) *where = order[k];
            return c;
        }
    }
    return nil;
}

static NSString *string_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == CFStringGetTypeID() ? (NSString *)o : nil;
}

static NSFontDescriptor *descriptor_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == CTFontDescriptorGetTypeID() ? (NSFontDescriptor *)o : nil;
}

static NSFontCollectionVisibility new_visibility(void)
{
    return s32_headless() ? NSFontCollectionVisibilityProcess : NSFontCollectionVisibilityUser;
}

BRIDGE(b_FCCopyCollectionNames)
{
    @autoreleasepool {
        NSArray *names = [NSFontCollection allFontCollectionNames];
        R32(c, names ? cf_give(CFArrayCreateCopy(NULL, (CFArrayRef)names)) : 0);
    }
}

BRIDGE(b_FCCopyFontDescriptorsInCollection)
{
    @autoreleasepool {
        NSString *name = string_arg(c, 0);
        NSFontCollection *col = name ? collection_named(name, NULL) : nil;
        NSArray *list = col ? [col matchingDescriptors] : nil;
        R32(c, [list count] ? cf_give(CFArrayCreateCopy(NULL, (CFArrayRef)list)) : 0);
    }
}

BRIDGE(b_FCAddCollection)
{
    @autoreleasepool {
        NSString *name = string_arg(c, 0);
        if (!name || ![name length]) {
            R32(c, (uint32_t)paramErr);
            return;
        }
        if (collection_named(name, NULL)) {
            R32(c, noErr);
            return;
        }
        NSFontCollection *col = [NSFontCollection fontCollectionWithDescriptors:@[]];
        BOOL ok = [NSFontCollection showFontCollection:col withName:name visibility:new_visibility() error:NULL];
        R32(c, ok ? noErr : (uint32_t)paramErr);
    }
}

BRIDGE(b_FCRemoveCollection)
{
    @autoreleasepool {
        NSString *name = string_arg(c, 0);
        NSFontCollectionVisibility where;
        if (!name || !collection_named(name, &where) || where == NSFontCollectionVisibilityComputer) {
            R32(c, (uint32_t)(name ? coreFoundationUnknownErr : paramErr));
            return;
        }
        BOOL ok = [NSFontCollection hideFontCollectionWithName:name visibility:where error:NULL];
        R32(c, ok ? noErr : (uint32_t)paramErr);
    }
}

static void change_collection(struct gcall *c, int add)
{
    @autoreleasepool {
        NSFontDescriptor *d = descriptor_arg(c, 0);
        NSString *name = string_arg(c, 1);
        NSFontCollectionVisibility where;
        NSFontCollection *col = name ? collection_named(name, &where) : nil;
        if (!d || !col || where == NSFontCollectionVisibilityComputer) {
            R32(c, (uint32_t)paramErr);
            return;
        }
        NSMutableFontCollection *m = [[col mutableCopy] autorelease];
        if (add) [m addQueryForDescriptors:@[d]];
        else [m removeQueryForDescriptors:@[d]];
        BOOL ok = [NSFontCollection showFontCollection:m withName:name visibility:where error:NULL];
        R32(c, ok ? noErr : (uint32_t)paramErr);
    }
}

BRIDGE(b_FCAddFontDescriptorToCollection) { change_collection(c, 1); }
BRIDGE(b_FCRemoveFontDescriptorFromCollection) { change_collection(c, 0); }

BRIDGE(b_FCFontDescriptorCreateWithFontAttributes)
{
    CFTypeRef d = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    R32(c, d && CFGetTypeID(d) == CFDictionaryGetTypeID()
               ? cf_give(CTFontDescriptorCreateWithAttributes((CFDictionaryRef)d))
               : 0);
}

BRIDGE(b_FCFontDescriptorCreateWithName)
{
    NSString *name = string_arg(c, 0);
    R32(c, name ? cf_give(CTFontDescriptorCreateWithNameAndSize((CFStringRef)name, AF(c, 1))) : 0);
}

static const struct bridge_def defs[] = {
    BFN("_FPIsFontPanelVisible", b_FPIsFontPanelVisible),
    BFN("_FPShowHideFontPanel", b_FPShowHideFontPanel),
    BFN("_SetFontInfoForSelection", b_SetFontInfoForSelection),
    BFN("_FCCopyCollectionNames", b_FCCopyCollectionNames),
    BFN("_FCCopyFontDescriptorsInCollection", b_FCCopyFontDescriptorsInCollection),
    BFN("_FCAddCollection", b_FCAddCollection),
    BFN("_FCRemoveCollection", b_FCRemoveCollection),
    BFN("_FCAddFontDescriptorToCollection", b_FCAddFontDescriptorToCollection),
    BFN("_FCRemoveFontDescriptorFromCollection", b_FCRemoveFontDescriptorFromCollection),
    BFN("_FCFontDescriptorCreateWithFontAttributes", b_FCFontDescriptorCreateWithFontAttributes),
    BFN("_FCFontDescriptorCreateWithName", b_FCFontDescriptorCreateWithName),
};

void font_panel_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
