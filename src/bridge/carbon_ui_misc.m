#import "carbon_ui.h"
#include "carbon_files.h"
#include "cf.h"

#include "../log.h"

enum {
    TS_PREVIOUS = -1,
    TS_NORMAL = 0,
    TS_NEXT = 1,
    DOM_CANNOT = 0, DOM_NATIVE = 1,
    NO_TRANSLATION_PATH = -3030,
    SM_ROMAN = 0,
};

@interface S32AXElement : NSObject
@property(nonatomic) uint32_t object;
@property(nonatomic) uint64_t identifier;
@end

@implementation S32AXElement
- (BOOL)isEqual:(id)other
{
    if (![other isKindOfClass:[S32AXElement class]]) return NO;
    S32AXElement *e = other;
    return e.object == self.object && e.identifier == self.identifier;
}
- (NSUInteger)hash { return self.object ^ (NSUInteger)(self.identifier * 2654435761u); }
- (NSString *)description { return [NSString stringWithFormat:@"<AXUIElement %08x/%llu>", self.object, self.identifier]; }
@end

static S32AXElement *element_of(uint32_t ref)
{
    if (!ref || !handle_is(ref)) return nil;
    const void *host = s32_cf_from_guest(ref);
    if (!host || cf_is_tagged(host)) return nil;
    id object = (id)host;
    return [object isKindOfClass:[S32AXElement class]] ? object : nil;
}

static uint64_t arg64(struct gcall *c, unsigned i) { return (uint64_t)A(c, i) | (uint64_t)A(c, i + 1) << 32; }

BRIDGE(b_HIObjectIsAccessibilityIgnored)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    R32(c, o && o->accessibility_ignored);
}

BRIDGE(b_HIObjectSetAccessibilityIgnored)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (o) o->accessibility_ignored = (uint8_t)A(c, 1) != 0;
    R32(c, o ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_AXUIElementCreateWithHIObjectAndIdentifier)
{
    if (!hiobject_live(A(c, 0))) {
        R32(c, 0);
        return;
    }
    S32AXElement *e = [[S32AXElement alloc] init];
    e.object = A(c, 0);
    e.identifier = arg64(c, 1);
    R32(c, s32_cf_to_guest(e));
}

BRIDGE(b_AXUIElementGetHIObject)
{
    S32AXElement *e = element_of(A(c, 0));
    R32(c, e ? e.object : 0);
}

BRIDGE(b_AXUIElementGetIdentifier)
{
    S32AXElement *e = element_of(A(c, 0));
    uint64_t id = e ? e.identifier : 0;
    if (A(c, 1)) memcpy(AP(c, 1), &id, 8);
}

static NSMutableDictionary *accessibility_records(void)
{
    static NSMutableDictionary *records;
    if (!records) records = [[NSMutableDictionary alloc] init];
    return records;
}

static NSMutableDictionary *record_for(uint32_t object)
{
    NSNumber *key = @(object);
    NSMutableDictionary *r = [accessibility_records() objectForKey:key];
    if (!r) {
        r = [NSMutableDictionary dictionary];
        [accessibility_records() setObject:r forKey:key];
    }
    return r;
}

static id host_value(uint32_t ref)
{
    const void *v = ref ? s32_cf_from_guest(ref) : NULL;
    return v ? (id)v : [NSNull null];
}

BRIDGE(b_HIObjectOverrideAccessibilityContainment)
{
    if (!hiobject_live(A(c, 0))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    [record_for(A(c, 0)) setObject:@[host_value(A(c, 1)), host_value(A(c, 2)), host_value(A(c, 3))] forKey:@"containment"];
    R32(c, noErr);
}

BRIDGE(b_HIObjectSetAuxiliaryAccessibilityAttribute)
{
    CFTypeRef name = s32_cf_from_guest(A(c, 3));
    if (!hiobject_live(A(c, 0)) || !name || CFGetTypeID(name) != CFStringGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    NSString *key = [NSString stringWithFormat:@"%llu:%@", arg64(c, 1), name];
    NSMutableDictionary *r = record_for(A(c, 0));
    if (A(c, 4)) [r setObject:host_value(A(c, 4)) forKey:key];
    else [r removeObjectForKey:key];
    R32(c, noErr);
}

BRIDGE(b_AXNotificationHIObjectNotify) {}

BRIDGE(b_HICopyAccessibilityRoleDescription)
{
    id role = (id)s32_cf_from_guest(A(c, 0)), subrole = (id)s32_cf_from_guest(A(c, 1));
    if (![role isKindOfClass:[NSString class]]) {
        R32(c, 0);
        return;
    }
    NSString *text = NSAccessibilityRoleDescription(role, [subrole isKindOfClass:[NSString class]] ? subrole : nil);
    R32(c, text ? cf_give(CFStringCreateCopy(NULL, (CFStringRef)text)) : 0);
}

BRIDGE(b_HICopyAccessibilityActionDescription)
{
    id action = (id)s32_cf_from_guest(A(c, 0));
    NSString *text = [action isKindOfClass:[NSString class]] ? NSAccessibilityActionDescription(action) : nil;
    R32(c, text ? cf_give(CFStringCreateCopy(NULL, (CFStringRef)text)) : 0);
}

static uint32_t double_click_ticks(void)
{
    uint32_t fn = bridge_lookup("_GetDblTime");
    uint32_t ticks = fn ? (uint32_t)cpu_call(fn, NULL, 0) : 30;
    return ticks ? ticks : 30;
}

BRIDGE(b_TypeSelectClear)
{
    if (!A(c, 0)) return;
    gw32(A(c, 0), 0);
    gw16(A(c, 0) + 4, SM_ROMAN);
    gw8(A(c, 0) + 6, 0);
}

BRIDGE(b_TypeSelectNewKey)
{
    uint32_t e = A(c, 0), tsr = A(c, 1);
    if (!e || !tsr) {
        R32(c, 0);
        return;
    }
    uint16_t what = gr16(e);
    uint8_t ch = (uint8_t)(gr32(e + 2) & 0xFF);
    uint32_t when = gr32(e + 6);
    uint16_t modifiers = gr16(e + 14);
    if ((what != keyDown && what != autoKey) || (modifiers & cmdKey) || ch == 0x0D || ch == 0x03 || ch == 0x09 || ch == 0x1B ||
        (ch >= 0x1C && ch <= 0x1F)) {
        R32(c, 0);
        return;
    }
    uint32_t last = gr32(tsr);
    uint8_t n = gr8(tsr + 6);
    if (when - last > 2 * double_click_ticks()) n = 0;
    if (n < 63) {
        gw8(tsr + 7 + n, ch);
        ++n;
    }
    gw8(tsr + 6, n);
    gw32(tsr, when);
    R32(c, 1);
}

static CFStringRef pascal_string(const uint8_t *p)
{
    return CFStringCreateWithPascalString(NULL, p, kCFStringEncodingMacRoman);
}

static int compare_prefix(CFStringRef keys, CFStringRef item)
{
    CFIndex n = CFStringGetLength(keys), m = CFStringGetLength(item);
    CFStringRef head = CFStringCreateWithSubstring(NULL, item, CFRangeMake(0, n < m ? n : m));
    CFComparisonResult r = CFStringCompare(keys, head, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive);
    CFRelease(head);
    return r == kCFCompareLessThan ? -1 : r == kCFCompareGreaterThan ? 1 : 0;
}

static CFStringRef keystrokes(uint32_t tsr)
{
    uint8_t p[64];
    p[0] = gr8(tsr + 6) > 63 ? 63 : gr8(tsr + 6);
    memcpy(p + 1, g2h(tsr + 7), p[0]);
    return pascal_string(p);
}

BRIDGE(b_TypeSelectFindItem)
{
    uint32_t tsr = A(c, 0), proc = A(c, 3), data = A(c, 4);
    int16_t count = (int16_t)A(c, 1), mode = (int16_t)A(c, 2);
    if (!tsr || !proc || count <= 0) {
        R32(c, (uint32_t)-1);
        return;
    }
    CFStringRef keys = keystrokes(tsr);
    uint32_t cells = gcalloc(1, 8);
    int prefix = -1, after = -1;
    CFStringRef after_name = NULL;
    for (int16_t k = 0; k < count; ++k) {
        gw32(cells, 0);
        gw32(cells + 4, 0);
        uint32_t args[4] = {(uint32_t)(uint16_t)k, cells, cells + 4, data};
        if (!((uint32_t)cpu_call(proc, args, 4) & 0xFF) || !gr32(cells + 4)) continue;
        CFStringRef name = pascal_string(g2h(gr32(cells + 4)));
        if (!name) continue;
        int order = compare_prefix(keys, name);
        if (order == 0 && prefix < 0) prefix = k;
        if (order <= 0 && (!after_name || CFStringCompare(name, after_name, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive) ==
                                              kCFCompareLessThan)) {
            if (after_name) CFRelease(after_name);
            after_name = CFRetain(name);
            after = k;
        }
        CFRelease(name);
    }
    gfree(cells);
    if (after_name) CFRelease(after_name);
    CFRelease(keys);
    int found = prefix >= 0 ? prefix : after;
    if (found >= 0 && mode == TS_NEXT) found = found + 1 < count ? found + 1 : -1;
    if (found >= 0 && mode == TS_PREVIOUS) found = found > 0 ? found - 1 : -1;
    R32(c, (uint32_t)(int32_t)found);
}

BRIDGE(b_TypeSelectCompare)
{
    if (!A(c, 0) || !A(c, 2)) {
        R32(c, 0);
        return;
    }
    CFStringRef keys = keystrokes(A(c, 0)), item = pascal_string(g2h(A(c, 2)));
    int r = item && CFStringGetLength(keys)
                ? (int)CFStringCompare(keys, item, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive)
                : 1;
    if (item) CFRelease(item);
    CFRelease(keys);
    R32(c, (uint32_t)(int32_t)r);
}

static uint32_t document_type(const char *path)
{
    NSString *p = @(path);
    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:p error:NULL];
    uint32_t type = [[attrs objectForKey:NSFileHFSTypeCode] unsignedIntValue];
    if (type || ![[p pathExtension] length]) return type;
    CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, (CFStringRef)[p pathExtension], NULL);
    CFStringRef ostype = uti ? UTTypeCopyPreferredTagWithClass(uti, kUTTagClassOSType) : NULL;
    if (ostype) type = UTGetOSTypeFromString(ostype);
    if (ostype) CFRelease(ostype);
    if (uti) CFRelease(uti);
    return type;
}

BRIDGE(b_CanDocBeOpened)
{
    char path[PATH_MAX];
    int native = 0;
    if (A(c, 0) && s32_spec_path(A(c, 0), path, sizeof(path)) == noErr) {
        uint32_t type = document_type(path);
        for (uint32_t list = A(c, 3); list && gr32(list) && !native; list += 4) native = gr32(list) == type;
    }
    if (A(c, 5)) gw16(A(c, 5), native ? DOM_NATIVE : DOM_CANNOT);
    R32(c, noErr);
}

BRIDGE(b_GetFileTypesThatAppCanNativelyOpen)
{
    uint32_t out = A(c, 2);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int n = 0;
    CFBundleRef bundle = cf_main_bundle();
    CFTypeRef types = bundle ? CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("CFBundleDocumentTypes")) : NULL;
    if (types && CFGetTypeID(types) == CFArrayGetTypeID()) {
        for (CFIndex k = 0; k < CFArrayGetCount(types); ++k) {
            CFTypeRef entry = CFArrayGetValueAtIndex(types, k);
            if (CFGetTypeID(entry) != CFDictionaryGetTypeID()) continue;
            CFTypeRef codes = CFDictionaryGetValue(entry, CFSTR("CFBundleTypeOSTypes"));
            if (!codes || CFGetTypeID(codes) != CFArrayGetTypeID()) continue;
            for (CFIndex j = 0; j < CFArrayGetCount(codes) && n < 63; ++j) {
                CFTypeRef code = CFArrayGetValueAtIndex(codes, j);
                if (CFGetTypeID(code) != CFStringGetTypeID()) continue;
                uint32_t value = UTGetOSTypeFromString(code);
                if (value && value != '****') gw32(out + 4 * (uint32_t)n++, value);
            }
        }
    }
    gw32(out + 4 * (uint32_t)n, 0);
    R32(c, noErr);
}

BRIDGE(b_TranslateFile) { R32(c, (uint32_t)paramErr); }

BRIDGE(b_ExtendFileTypeList)
{
    int16_t n = (int16_t)A(c, 1);
    if (n < 0 || (n && (!A(c, 0) || !A(c, 2)))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (n) memmove(AP(c, 2), AP(c, 0), (size_t)n * 4);
    if (A(c, 3)) gw16(A(c, 3), (uint16_t)n);
    R32(c, noErr);
}

BRIDGE(b_GetDocumentKindString)
{
    uint32_t out = A(c, 3);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw8(out, 0);
    CFStringRef kind = NULL;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    OSStatus err = LSCopyKindStringForTypeInfo(A(c, 1), A(c, 2), NULL, &kind);
#pragma clang diagnostic pop
    if (err != noErr || !kind) {
        R32(c, (uint32_t)fnfErr);
        return;
    }
    char bytes[256];
    CFIndex used = 0;
    CFStringGetBytes(kind, CFRangeMake(0, CFStringGetLength(kind)), kCFStringEncodingMacRoman, '?', false, (UInt8 *)bytes, 63, &used);
    CFRelease(kind);
    gw8(out, (uint8_t)used);
    memcpy(g2h(out + 1), bytes, (size_t)used);
    R32(c, noErr);
}

BRIDGE(b_GetFileTranslationPaths) { R32(c, 0); }
BRIDGE(b_NoTranslationPath) { R32(c, (uint32_t)NO_TRANSLATION_PATH); }

BRIDGE(b_GetTranslationExtensionName)
{
    if (A(c, 1)) gw8(A(c, 1), 0);
    R32(c, (uint32_t)paramErr);
}

BRIDGE(b_TranslateScrap) { R32(c, (uint32_t)(A(c, 0) ? noTranslationPathErr : paramErr)); }

BRIDGE(b_SetTranslationAdvertisement) { R32(c, noErr); }

BRIDGE(b_UpdateTranslationProgress)
{
    if (A(c, 2)) gw8(A(c, 2), 0);
    R32(c, noErr);
}

#define WINDOW_ARG(name, index)                         \
    struct cwindow *name = carbon_window(A(c, index));  \
    if (!name) {                                        \
        R32(c, (uint32_t)errInvalidWindowRef);          \
        return;                                         \
    }

BRIDGE(b_HIWindowCopyColorSpace)
{
    struct cwindow *w = carbon_window(A(c, 0));
    if (!w) {
        R32(c, 0);
        return;
    }
    CGColorSpaceRef space = w->color_space ? CGColorSpaceRetain(w->color_space) : CGDisplayCopyColorSpace(CGMainDisplayID());
    if (!space) space = CGColorSpaceCreateDeviceRGB();
    R32(c, s32_cf_to_guest(space));
}

BRIDGE(b_HIWindowSetColorSpace)
{
    WINDOW_ARG(w, 0);
    CGColorSpaceRef space = (CGColorSpaceRef)s32_cf_from_guest(A(c, 1));
    if (space && CFGetTypeID(space) != CGColorSpaceGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFDataRef profile = space ? CGColorSpaceCopyICCData(space) : NULL;
    if (!profile) {
        R32(c, (uint32_t)-4209);
        return;
    }
    CFRelease(profile);
    CGColorSpaceRetain(space);
    if (w->color_space) CGColorSpaceRelease(w->color_space);
    w->color_space = space;
    if (!s32_headless() && w->ns) [w->ns setColorSpace:space ? [[[NSColorSpace alloc] initWithCGColorSpace:space] autorelease] : nil];
    R32(c, noErr);
}

BRIDGE(b_HIWindowGetContentBorderThickness)
{
    struct cwindow *w = carbon_window(A(c, 1));
    float m[4] = {w ? w->border[0] : 0, 0, w ? w->border[1] : 0, 0};
    if (A(c, 0)) memcpy(AP(c, 0), m, sizeof(m));
    c->pop = 4;
    R32(c, A(c, 0));
}

BRIDGE(b_HIWindowSetContentBorderThickness)
{
    WINDOW_ARG(w, 0);
    float m[4] = {0, 0, 0, 0};
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    memcpy(m, AP(c, 1), sizeof(m));
    if (m[1] != 0 || m[3] != 0 || m[0] < 0 || m[2] < 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    w->border[0] = m[0];
    w->border[1] = m[2];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    int textured = w->ns && ([w->ns styleMask] & NSWindowStyleMaskTexturedBackground);
#pragma clang diagnostic pop
    if (!s32_headless() && textured) {
        [w->ns setContentBorderThickness:m[0] forEdge:NSRectEdgeMaxY];
        [w->ns setContentBorderThickness:m[2] forEdge:NSRectEdgeMinY];
    }
    R32(c, noErr);
}

BRIDGE(b_HIWindowGetAvailability)
{
    WINDOW_ARG(w, 0);
    if (A(c, 1)) gw32(A(c, 1), w->availability);
    R32(c, noErr);
}

BRIDGE(b_HIWindowChangeAvailability)
{
    WINDOW_ARG(w, 0);
    w->availability = (w->availability | A(c, 1)) & ~A(c, 2);
    R32(c, noErr);
}

BRIDGE(b_HIWindowGetBackingLocation)
{
    struct cwindow *w = carbon_window(A(c, 0));
    if (A(c, 1)) gw32(A(c, 1), w ? w->backing : kHIWindowBackingLocationDefault);
    R32(c, kHIWindowBackingLocationMainMemory);
}

BRIDGE(b_HIWindowSetBackingLocation)
{
    WINDOW_ARG(w, 0);
    if (A(c, 1) > kHIWindowBackingLocationMainMemory) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    w->backing = A(c, 1);
    R32(c, noErr);
}

BRIDGE(b_HIWindowGetDepth)
{
    struct cwindow *w = carbon_window(A(c, 0));
    R32(c, w ? w->depth : kHIWindowDepthInvalid);
}

BRIDGE(b_HIWindowSetDepth)
{
    WINDOW_ARG(w, 0);
    if (A(c, 1) < kHIWindowDepth32Bit || A(c, 1) > kHIWindowDepthFloat) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    w->depth = A(c, 1);
    R32(c, noErr);
}

BRIDGE(b_HIWindowGetSharingType)
{
    struct cwindow *w = carbon_window(A(c, 0));
    R32(c, w ? w->sharing : kHIWindowSharingNone);
}

BRIDGE(b_HIWindowSetSharingType)
{
    WINDOW_ARG(w, 0);
    if (A(c, 1) > kHIWindowSharingReadWrite) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    w->sharing = A(c, 1);
    if (!s32_headless() && w->ns) [w->ns setSharingType:(NSWindowSharingType)A(c, 1)];
    R32(c, noErr);
}

BRIDGE(b_HIWindowInvalidateShadow)
{
    WINDOW_ARG(w, 0);
    if (!s32_headless() && w->ns) [w->ns invalidateShadow];
    R32(c, noErr);
}

BRIDGE(b_HIWindowIsOnActiveSpace) { R32(c, carbon_window(A(c, 0)) != NULL); }

struct hotkey_mode {
    uint32_t token;
    uint32_t mode;
};
static struct hotkey_mode *hotkey_modes;
static int nhotkey_modes;
static uint32_t next_hotkey_token = 0x484B0001;

BRIDGE(b_PushSymbolicHotKeyMode)
{
    hotkey_modes = realloc(hotkey_modes, (size_t)(nhotkey_modes + 1) * sizeof(*hotkey_modes));
    hotkey_modes[nhotkey_modes++] = (struct hotkey_mode){next_hotkey_token, A(c, 0)};
    R32(c, next_hotkey_token++);
}

BRIDGE(b_PopSymbolicHotKeyMode)
{
    for (int k = 0; k < nhotkey_modes; ++k) {
        if (hotkey_modes[k].token != A(c, 0)) continue;
        memmove(hotkey_modes + k, hotkey_modes + k + 1, (size_t)(nhotkey_modes - k - 1) * sizeof(*hotkey_modes));
        --nhotkey_modes;
        return;
    }
}

BRIDGE(b_GetSymbolicHotKeyMode) { R32(c, nhotkey_modes ? hotkey_modes[nhotkey_modes - 1].mode : 0); }

BRIDGE(b_CopySymbolicHotKeys)
{
    CFArrayRef keys = NULL;
    OSStatus status = CopySymbolicHotKeys(&keys);
    if (A(c, 0)) gw32(A(c, 0), status == noErr && keys ? cf_give(keys) : 0);
    R32(c, (uint32_t)status);
}

BRIDGE(b_CreateTypeStringWithOSType)
{
    CFStringRef s = UTCreateStringForOSType(A(c, 0));
    R32(c, s ? cf_give(s) : 0);
}

BRIDGE(b_HIDictionaryWindowShow)
{
    if (s32_headless()) return;
    CFTypeRef text = s32_cf_from_guest(A(c, 1));
    if (!text) return;
    float origin[2];
    memcpy(origin, &c->args[5], 8);
    CGAffineTransform t = CGAffineTransformIdentity, *tp = NULL;
    if (A(c, 8)) {
        float f[6];
        memcpy(f, g2h(A(c, 8)), sizeof(f));
        t = CGAffineTransformMake(f[0], f[1], f[2], f[3], f[4], f[5]);
        tp = &t;
    }
    HIDictionaryWindowShow((DCSDictionaryRef)s32_cf_from_guest(A(c, 0)), text, CFRangeMake((CFIndex)A(c, 2), (CFIndex)A(c, 3)),
                           (CTFontRef)s32_cf_from_guest(A(c, 4)), CGPointMake(origin[0], origin[1]), (uint8_t)A(c, 7), tp);
}

BRIDGE(b_HISearchWindowShow)
{
    if (s32_headless()) {
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)HISearchWindowShow((CFStringRef)s32_cf_from_guest(A(c, 0)), A(c, 1)));
}

BRIDGE(b_CopyServicesMenuCommandKeys)
{
    if (A(c, 0)) gw32(A(c, 0), cf_give(CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks)));
    R32(c, noErr);
}

BRIDGE(b_GetApplicationScript) { R32(c, SM_ROMAN); }

static void print_rect(FILE *out, const int16_t r[4]) { fprintf(out, "(%d, %d, %d, %d)", r[0], r[1], r[2], r[3]); }

static void describe_window(FILE *out, struct cwindow *w)
{
    char title[256] = "";
    if (w->title) CFStringGetCString(w->title, title, sizeof(title), kCFStringEncodingUTF8);
    int16_t s[4];
    carbon_window_structure(w, s);
    fprintf(out, "window %08x \"%s\" class %u attributes %#llx %s%s%s content ", w->ref, title, w->window_class,
            (unsigned long long)w->attributes, w->visible ? "visible" : "hidden", w->ref == carbon_active_window() ? " active" : "",
            w->collapsed ? " collapsed" : "");
    print_rect(out, w->guest);
    fprintf(out, " structure ");
    print_rect(out, s);
    fprintf(out, " group %08x\n", w->group ? w->group->ref : 0);
}

BRIDGE(b_DebugPrintWindow)
{
    struct cwindow *w = carbon_window(A(c, 0));
    if (w) describe_window(stderr, w);
    else fprintf(stderr, "window %08x: not a window\n", A(c, 0));
}

BRIDGE(b_DebugPrintWindowList)
{
    for (struct cwindow *w = carbon_windows(); w; w = w->next) {
        if (!w->disposed) describe_window(stderr, w);
    }
}

static void describe_group(FILE *out, struct cgroup *g, int depth)
{
    char name[256] = "";
    if (g->name) CFStringGetCString(g->name, name, sizeof(name), kCFStringEncodingUTF8);
    fprintf(out, "%*sgroup %08x \"%s\" attributes %#x refs %d level %d%s\n", depth * 2, "", g->ref, name, g->attributes, g->refs,
            g->level[0], g->class_group ? " (class group)" : "");
    for (int k = 0; k < g->nitems; ++k) {
        if (g->items[k].is_group) describe_group(out, g->items[k].p, depth + 1);
        else {
            struct cwindow *w = g->items[k].p;
            fprintf(out, "%*swindow %08x\n", depth * 2 + 2, "", w->ref);
        }
    }
}

BRIDGE(b_DebugPrintWindowGroup)
{
    struct cgroup *g = carbon_group(A(c, 0));
    if (g) describe_group(stderr, g, 0);
    else fprintf(stderr, "group %08x: not a window group\n", A(c, 0));
}

BRIDGE(b_DebugPrintAllWindowGroups)
{
    struct cgroup *root = carbon_root_group();
    if (root) describe_group(stderr, root, 0);
}

static int32_t view_value(uint32_t ref)
{
    uint32_t fn = bridge_lookup("_GetControl32BitValue");
    return fn ? (int32_t)cpu_call(fn, &ref, 1) : 0;
}

static void describe_view(FILE *out, struct hiobject *o, int depth)
{
    struct cview *v = o->family;
    char cls[256] = "";
    if (o->cls && o->cls->id) CFStringGetCString(o->cls->id, cls, sizeof(cls), kCFStringEncodingUTF8);
    char sig[5] = {(char)(v->signature >> 24), (char)(v->signature >> 16), (char)(v->signature >> 8), (char)v->signature, 0};
    for (int k = 0; k < 4; ++k) {
        if (!sig[k]) sig[k] = ' ';
    }
    fprintf(out, "%*sview %08x %s id '%s' %d frame (%.0f, %.0f, %.0f, %.0f) value %d %s\n", depth * 2, "", o->ref, cls, sig, v->id,
            v->frame.origin.x, v->frame.origin.y, v->frame.size.width, v->frame.size.height, view_value(o->ref),
            v->visible ? "visible" : "hidden");
    for (int k = 0; k < v->nsubviews; ++k) describe_view(out, v->subviews[k], depth + 1);
}

BRIDGE(b_DumpControlHierarchy)
{
    struct cwindow *w = carbon_window(A(c, 0));
    char path[PATH_MAX];
    if (!w) {
        R32(c, (uint32_t)errInvalidWindowRef);
        return;
    }
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t status = s32_spec_path(A(c, 1), path, sizeof(path));
    if (status != noErr && status != fnfErr) {
        R32(c, (uint32_t)(int32_t)status);
        return;
    }
    FILE *out = fopen(path, "w");
    if (!out) {
        R32(c, (uint32_t)ioErr);
        return;
    }
    describe_window(out, w);
    if (w->root_view) describe_view(out, w->root_view, 1);
    fclose(out);
    R32(c, noErr);
}

BRIDGE(b_DebugPrintControlHierarchy)
{
    struct cwindow *w = carbon_window(A(c, 0));
    if (!w) {
        fprintf(stderr, "window %08x: not a window\n", A(c, 0));
        return;
    }
    describe_window(stderr, w);
    if (w->root_view) describe_view(stderr, w->root_view, 1);
}

BRIDGE(b_DebugPrintControl)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (o && o->kind == HI_VIEW) describe_view(stderr, o, 0);
    else fprintf(stderr, "control %08x: not a control\n", A(c, 0));
}

BRIDGE(b_DebugPrintDialogInfo)
{
    struct cwindow *w = carbon_window(A(c, 0));
    if (w) {
        fprintf(stderr, "dialog %08x default item %08x cancel item %08x\n", w->ref, w->default_button, w->cancel_button);
        describe_window(stderr, w);
    } else {
        fprintf(stderr, "dialog %08x: not a dialog\n", A(c, 0));
    }
}

BRIDGE(b_DebugPrintMenu) { fprintf(stderr, "menu %08x\n", A(c, 0)); }
BRIDGE(b_DebugPrintMenuItem) { fprintf(stderr, "menu %08x item %u\n", A(c, 0), A(c, 1) & 0xFFFF); }
BRIDGE(b_DebugPrintMenuList) { fprintf(stderr, "menu list\n"); }
BRIDGE(b_DebugFlash) {}
BRIDGE(b_HIViewFlashDirtyArea) { R32(c, noErr); }

static const struct bridge_def defs[] = {
    BFN("_HIObjectIsAccessibilityIgnored", b_HIObjectIsAccessibilityIgnored),
    BFN("_HIObjectSetAccessibilityIgnored", b_HIObjectSetAccessibilityIgnored),
    BFN("_AXUIElementCreateWithHIObjectAndIdentifier", b_AXUIElementCreateWithHIObjectAndIdentifier),
    BFN("_AXUIElementGetHIObject", b_AXUIElementGetHIObject),
    BFN("_AXUIElementGetIdentifier", b_AXUIElementGetIdentifier),
    BFN("_HIObjectOverrideAccessibilityContainment", b_HIObjectOverrideAccessibilityContainment),
    BFN("_HIObjectSetAuxiliaryAccessibilityAttribute", b_HIObjectSetAuxiliaryAccessibilityAttribute),
    BFN("_AXNotificationHIObjectNotify", b_AXNotificationHIObjectNotify),
    BFN("_HICopyAccessibilityRoleDescription", b_HICopyAccessibilityRoleDescription),
    BFN("_HICopyAccessibilityActionDescription", b_HICopyAccessibilityActionDescription),
    BFN("_TypeSelectClear", b_TypeSelectClear),
    BFN("_TypeSelectNewKey", b_TypeSelectNewKey),
    BFN("_TypeSelectFindItem", b_TypeSelectFindItem),
    BFN("_TypeSelectCompare", b_TypeSelectCompare),
    BFN("_CanDocBeOpened", b_CanDocBeOpened),
    BFN("_GetFileTypesThatAppCanNativelyOpen", b_GetFileTypesThatAppCanNativelyOpen),
    BFN("_ExtendFileTypeList", b_ExtendFileTypeList),
    BFN("_GetDocumentKindString", b_GetDocumentKindString),
    BFN("_GetFileTranslationPaths", b_GetFileTranslationPaths),
    BFN("_GetPathFromTranslationDialog", b_NoTranslationPath),
    BFN("_GetTranslationExtensionName", b_GetTranslationExtensionName),
    BFN("_TranslateFile", b_TranslateFile),
    BFN("_TranslateScrap", b_TranslateScrap),
    BFN("_SetTranslationAdvertisement", b_SetTranslationAdvertisement),
    BFN("_UpdateTranslationProgress", b_UpdateTranslationProgress),
    BFN("_HIWindowCopyColorSpace", b_HIWindowCopyColorSpace),
    BFN("_HIWindowSetColorSpace", b_HIWindowSetColorSpace),
    BFN("_HIWindowGetContentBorderThickness", b_HIWindowGetContentBorderThickness),
    BFN("_HIWindowSetContentBorderThickness", b_HIWindowSetContentBorderThickness),
    BFN("_HIWindowGetAvailability", b_HIWindowGetAvailability),
    BFN("_HIWindowChangeAvailability", b_HIWindowChangeAvailability),
    BFN("_HIWindowGetBackingLocation", b_HIWindowGetBackingLocation),
    BFN("_HIWindowSetBackingLocation", b_HIWindowSetBackingLocation),
    BFN("_HIWindowGetDepth", b_HIWindowGetDepth),
    BFN("_HIWindowSetDepth", b_HIWindowSetDepth),
    BFN("_HIWindowGetSharingType", b_HIWindowGetSharingType),
    BFN("_HIWindowSetSharingType", b_HIWindowSetSharingType),
    BFN("_HIWindowInvalidateShadow", b_HIWindowInvalidateShadow),
    BFN("_HIWindowIsOnActiveSpace", b_HIWindowIsOnActiveSpace),
    BFN("_PushSymbolicHotKeyMode", b_PushSymbolicHotKeyMode),
    BFN("_PopSymbolicHotKeyMode", b_PopSymbolicHotKeyMode),
    BFN("_GetSymbolicHotKeyMode", b_GetSymbolicHotKeyMode),
    BFN("_CopySymbolicHotKeys", b_CopySymbolicHotKeys),
    BFN("_CreateTypeStringWithOSType", b_CreateTypeStringWithOSType),
    BFN("_HIDictionaryWindowShow", b_HIDictionaryWindowShow),
    BFN("_HISearchWindowShow", b_HISearchWindowShow),
    BFN("_CopyServicesMenuCommandKeys", b_CopyServicesMenuCommandKeys),
    BFN("_GetApplicationScript", b_GetApplicationScript),
    BFN("_DebugPrintWindow", b_DebugPrintWindow),
    BFN("_DebugPrintWindowList", b_DebugPrintWindowList),
    BFN("_DebugPrintWindowGroup", b_DebugPrintWindowGroup),
    BFN("_DebugPrintAllWindowGroups", b_DebugPrintAllWindowGroups),
    BFN("_DebugPrintControl", b_DebugPrintControl),
    BFN("_DebugPrintControlHierarchy", b_DebugPrintControlHierarchy),
    BFN("_DumpControlHierarchy", b_DumpControlHierarchy),
    BFN("_DebugPrintDialogInfo", b_DebugPrintDialogInfo),
    BFN("_DebugPrintMenu", b_DebugPrintMenu),
    BFN("_DebugPrintMenuItem", b_DebugPrintMenuItem),
    BFN("_DebugPrintMenuList", b_DebugPrintMenuList),
    BFN("_DebugFlashWindowUpdateRgn", b_DebugFlash),
    BFN("_DebugFlashWindowVisRgn", b_DebugFlash),
    BFN("_HIViewFlashDirtyArea", b_HIViewFlashDirtyArea),
    BFN("_NewAEFilterUPP", bridge_upp_new),
    BFN("_NewAEIdleUPP", bridge_upp_new),
    BFN("_DisposeAEFilterUPP", bridge_upp_dispose),
    BFN("_DisposeAEIdleUPP", bridge_upp_dispose),
    BFN("_InvokeAEFilterUPP", bridge_upp_invoke4),
    BFN("_InvokeAEIdleUPP", bridge_upp_invoke3),
    BFN("_NewIndexToStringUPP", bridge_upp_new),
    BFN("_DisposeIndexToStringUPP", bridge_upp_dispose),
    BFN("_InvokeIndexToStringUPP", bridge_upp_invoke4),
    BFN("_NewGetScrapDataUPP", bridge_upp_new),
    BFN("_DisposeGetScrapDataUPP", bridge_upp_dispose),
    BFN("_InvokeGetScrapDataUPP", bridge_upp_invoke3),
};

void bridge_carbon_ui_misc_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
