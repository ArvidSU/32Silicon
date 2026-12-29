#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "hid_pads.h"
#include "../log.h"

#import <Foundation/Foundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <mach/mach_time.h>
#include <math.h>
#include <objc/runtime.h>
#include <pthread.h>

/* The programs that run here know pads by vendor and product, from tables that end around 2014, and a pad that is not in the
   table does nothing in most of them. A pad made later is therefore shown to every program as the wired Xbox 360 controller of
   the 360Controller driver, which was how Macs had an Xbox pad then: same identity, elements and reports. */

enum { MOST_PADS = 32, MOST_ELEMENTS = 256, MOST_EVENTS = 1024, MOST_REPORTS = 64, LONGEST_REPORT = 512 };

struct layout {
    struct pad_element *elements;
    int count;
    int numbered;
    uint32_t longest[3];
};

struct pad_state {
    int16_t lx, ly, rx, ry;
    uint8_t lt, rt;
    uint16_t buttons;
};

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, LS = 0x40, RS = 0x80, LB = 0x100, RB = 0x200, GUIDE = 0x400,
       A_BUTTON = 0x1000, B_BUTTON = 0x2000, X_BUTTON = 0x4000, Y_BUTTON = 0x8000 };

enum family { FAMILY_OTHER, FAMILY_XBOX, FAMILY_SONY };

struct pad {
    const void *object;
    int gone, translated, opened;
    NSMutableDictionary *properties;
    struct layout layout;
    int32_t *values;
    uint64_t *times;
    NSObject **shown;
    uint8_t last[LONGEST_REPORT];
    CFIndex last_length;
    enum family family;
    struct layout source;
    struct pad_state state;
    IOHIDDeviceRef host;
    uint8_t host_report[LONGEST_REPORT];
    const struct test_pad *test;
    struct pad_state pressed;
};

struct pad_client {
    struct pad_client *next;
    enum pad_client_kind kind;
    const void *owner;
    struct pad *pad;
    CFArrayRef match, match_values;
    int matching, open;
    uint64_t told;
    struct iokit_target *targets[PAD_CALLBACKS];
    NSMutableArray *values, *reports;
    CFRunLoopSourceRef source;
    CFMutableArrayRef loops;
    uint32_t buffer;
    CFIndex buffer_size, depth;
    uint8_t wanted[MOST_ELEMENTS];
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t arrived = PTHREAD_COND_INITIALIZER;
static struct pad *pads[MOST_PADS];
static int pad_count;
static struct pad_client *clients;

@interface S32PadDevice : NSObject { @public struct pad *pad; } @end
@interface S32PadElement : NSObject { @public struct pad_element *element; } @end
@interface S32PadValue : NSObject { @public struct pad_element *element; uint64_t time; NSData *bytes; } @end
@interface S32PadReport : NSObject { @public struct pad *pad; NSData *bytes; } @end
@interface S32PadQueue : NSObject { @public struct pad_client *client; } @end

@implementation S32PadDevice @end
@implementation S32PadElement @end
@implementation S32PadValue
- (void)dealloc { [bytes release]; [super dealloc]; }
@end
@implementation S32PadReport
- (void)dealloc { [bytes release]; [super dealloc]; }
@end

static id pad_kind(const void *object, Class kind)
{
    return object && !cf_is_tagged(object) && [(id)object isKindOfClass:kind] ? (id)object : nil;
}

struct pad *pad_of(const void *object)
{
    S32PadDevice *d = pad_kind(object, [S32PadDevice class]);
    return d ? d->pad : NULL;
}

struct pad_element *pad_element_of(const void *object)
{
    S32PadElement *e = pad_kind(object, [S32PadElement class]);
    return e ? e->element : NULL;
}

int pad_is_value(const void *object) { return pad_kind(object, [S32PadValue class]) != nil; }

struct pad_client *pad_queue_of(const void *object)
{
    S32PadQueue *q = pad_kind(object, [S32PadQueue class]);
    return q ? q->client : NULL;
}

uint32_t pad_type_id(const void *object)
{
    if (!pad_count || !object || cf_is_tagged(object)) return 0;
    Class kind = object_getClass((id)object);
    if (kind == [S32PadDevice class]) return (uint32_t)IOHIDDeviceGetTypeID();
    if (kind == [S32PadElement class]) return (uint32_t)IOHIDElementGetTypeID();
    if (kind == [S32PadValue class]) return (uint32_t)IOHIDValueGetTypeID();
    if (kind == [S32PadQueue class]) return (uint32_t)IOHIDQueueGetTypeID();
    return 0;
}

/* Report descriptors */

struct globals {
    uint32_t page, report, size, count, unit;
    int32_t logical_min, logical_max, physical_min, physical_max, unit_exponent;
};

static struct pad_element *add_element(struct layout *l, const struct globals *g, int parent)
{
    if (l->count == MOST_ELEMENTS) return NULL;
    struct pad_element *e = &l->elements[l->count++];
    e->cookie = (uint32_t)l->count;
    e->parent = parent;
    e->report = g->report;
    return e;
}

static void add_fields(struct layout *l, const struct globals *g, int kind, uint32_t flags, const uint32_t *usages, int usage_count,
                       int parent, uint32_t offset)
{
    int together = usage_count == 1 && g->count > 1;
    if ((flags & 1) || !usage_count) return;
    for (uint32_t k = 0; k < (together ? 1 : g->count); ++k) {
        struct pad_element *e = add_element(l, g, parent);
        if (!e) return;
        uint32_t usage = usages[k < (uint32_t)usage_count ? (int)k : usage_count - 1];
        e->page = usage >> 16 ? usage >> 16 : g->page;
        e->usage = usage & 0xffff;
        e->size = g->size;
        e->count = together ? g->count : 1;
        e->offset = offset + k * g->size;
        e->flags = flags;
        e->unit = g->unit;
        e->unit_exponent = g->unit_exponent;
        e->logical_min = g->logical_min;
        e->logical_max = g->logical_max;
        int scaled = g->physical_min || g->physical_max;
        e->physical_min = scaled ? g->physical_min : g->logical_min;
        e->physical_max = scaled ? g->physical_max : g->logical_max;
        e->type = kind == 1   ? kIOHIDElementTypeOutput
                  : kind == 2 ? kIOHIDElementTypeFeature
                  : g->size == 1 || e->page == kHIDPage_Button ? kIOHIDElementTypeInput_Button
                                                                : kIOHIDElementTypeInput_Misc;
    }
}

static void read_layout(struct layout *l, const uint8_t *bytes, size_t length)
{
    struct globals g = {0}, stack[8];
    uint32_t usages[MOST_ELEMENTS], first = 0, offsets[3][256] = {{0}};
    int usage_count = 0, depth = 0, parent = -1;
    free(l->elements);
    memset(l, 0, sizeof(*l));
    l->elements = calloc(MOST_ELEMENTS, sizeof(*l->elements));
    for (size_t at = 0; at < length;) {
        uint8_t item = bytes[at++];
        size_t size = item & 3;
        if (size == 3) size = 4;
        if (item == 0xfe || at + size > length) break;
        uint32_t u = 0;
        for (size_t k = 0; k < size; ++k) u |= (uint32_t)bytes[at + k] << 8 * k;
        int32_t s = size == 1 ? (int8_t)u : size == 2 ? (int16_t)u : (int32_t)u;
        at += size;
        switch (item & 0xfc) {
        case 0x04: g.page = u; break;
        case 0x14: g.logical_min = s; break;
        case 0x24: g.logical_max = g.logical_min >= 0 ? (int32_t)u : s; break;
        case 0x34: g.physical_min = s; break;
        case 0x44: g.physical_max = g.physical_min >= 0 ? (int32_t)u : s; break;
        case 0x54: g.unit_exponent = s; break;
        case 0x64: g.unit = u; break;
        case 0x74: g.size = u; break;
        case 0x84: g.report = u & 0xff; l->numbered = 1; break;
        case 0x94: g.count = u; break;
        case 0xa4: if (depth < 8) stack[depth++] = g; break;
        case 0xb4: if (depth) g = stack[--depth]; break;
        case 0x08: if (usage_count < MOST_ELEMENTS) usages[usage_count++] = u; break;
        case 0x18: first = u; break;
        case 0x28:
            for (uint32_t k = first; k <= u && usage_count < MOST_ELEMENTS; ++k) usages[usage_count++] = k;
            break;
        case 0xa0: {
            struct pad_element *e = add_element(l, &g, parent);
            if (!e) return;
            uint32_t usage = usage_count ? usages[0] : 0;
            e->type = kIOHIDElementTypeCollection;
            e->collection = u;
            e->page = usage >> 16 ? usage >> 16 : g.page;
            e->usage = usage & 0xffff;
            parent = l->count - 1;
            break;
        }
        case 0xc0: if (parent >= 0) parent = l->elements[parent].parent; break;
        case 0x80:
        case 0x90:
        case 0xb0: {
            int kind = (item & 0xfc) == 0x80 ? 0 : (item & 0xfc) == 0x90 ? 1 : 2;
            uint32_t *offset = &offsets[kind][g.report];
            if (g.size > 32 || g.count > 8 * LONGEST_REPORT) return;
            add_fields(l, &g, kind, u, usages, usage_count, parent, *offset);
            *offset += g.size * g.count;
            uint32_t whole = (*offset + 7) / 8 + (g.report != 0);
            if (whole > l->longest[kind]) l->longest[kind] = whole;
            break;
        }
        }
        if (!(item & 0x0c)) {
            usage_count = 0;
            first = 0;
        }
    }
}

static uint32_t bits_at(const uint8_t *bytes, uint32_t offset, uint32_t size)
{
    uint32_t v = 0;
    for (uint32_t k = 0; k < size; ++k) v |= (uint32_t)(bytes[(offset + k) >> 3] >> ((offset + k) & 7) & 1) << k;
    return v;
}

static int in_report(const struct layout *l, const struct pad_element *e, const uint8_t *report, CFIndex length)
{
    if (e->type > kIOHIDElementTypeInput_ScanCodes) return 0;
    if (l->numbered && report[0] != e->report) return 0;
    return (CFIndex)((e->offset + e->size * e->count + 7) / 8) + (l->numbered != 0) <= length;
}

static int32_t integer_of(const struct pad_element *e, uint32_t v)
{
    if (e->logical_min < 0 && e->size < 32 && v >> (e->size - 1)) v |= ~0u << e->size;
    return (int32_t)v;
}

static int32_t field_value(const struct layout *l, const struct pad_element *e, const uint8_t *report)
{
    return integer_of(e, bits_at(report + (l->numbered != 0), e->offset, e->size));
}

/* Pads */

static NSNumber *number(CFTypeRef value)
{
    return value && CFGetTypeID(value) == CFNumberGetTypeID() ? (NSNumber *)value : nil;
}

static void make_objects(struct pad *p)
{
    struct layout *l = &p->layout;
    p->values = calloc((size_t)l->count, sizeof(*p->values));
    p->times = calloc((size_t)l->count, sizeof(*p->times));
    p->shown = calloc((size_t)l->count, sizeof(*p->shown));
    for (int k = 0; k < l->count; ++k) {
        S32PadElement *e = [[S32PadElement alloc] init];
        e->element = &l->elements[k];
        l->elements[k].object = e;
        l->elements[k].pad = p;
    }
    S32PadDevice *d = [[S32PadDevice alloc] init];
    d->pad = p;
    p->object = d;
    const struct pad_element *top = &l->elements[0];
    p->properties[@kIOHIDPrimaryUsagePageKey] = @(top->page);
    p->properties[@kIOHIDPrimaryUsageKey] = @(top->usage);
    p->properties[@kIOHIDDeviceUsagePairsKey] = @[ @{ @kIOHIDDeviceUsagePageKey : @(top->page), @kIOHIDDeviceUsageKey : @(top->usage) } ];
    p->properties[@kIOHIDMaxInputReportSizeKey] = @(l->longest[0]);
    p->properties[@kIOHIDMaxOutputReportSizeKey] = @(l->longest[1]);
    p->properties[@kIOHIDMaxFeatureReportSizeKey] = @(l->longest[2]);
}

static const uint8_t wired_360[] = {
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01,
    0x05, 0x01, 0x09, 0x3a, 0xa1, 0x02, 0x75, 0x08, 0x95, 0x02, 0x81, 0x01,
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x05, 0x09, 0x95, 0x0b,
    0x09, 0x0c, 0x09, 0x0d, 0x09, 0x0e, 0x09, 0x0f, 0x09, 0x09, 0x09, 0x0a, 0x09, 0x07, 0x09, 0x08, 0x09, 0x05, 0x09, 0x06, 0x09, 0x0b,
    0x81, 0x02, 0x95, 0x01, 0x81, 0x01, 0x95, 0x04, 0x19, 0x01, 0x29, 0x04, 0x81, 0x02,
    0x05, 0x01, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x02, 0x09, 0x32, 0x09, 0x35, 0x81, 0x02,
    0x16, 0x00, 0x80, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02,
    0x09, 0x01, 0xa1, 0x00, 0x09, 0x30, 0x09, 0x31, 0x81, 0x02, 0xc0,
    0x09, 0x01, 0xa1, 0x00, 0x09, 0x33, 0x09, 0x34, 0x81, 0x02, 0xc0,
    0x75, 0x08, 0x95, 0x06, 0x81, 0x01, 0xc0, 0xc0,
};

static enum family family_of(int vendor, int product)
{
    static const uint16_t xbox[] = {0x02e0, 0x02fd, 0x0b05, 0x0b0c, 0x0b13, 0x0b20, 0x0b21, 0x0b22};
    static const uint16_t sony[] = {0x09cc, 0x0ba0, 0x0ce6, 0x0df2};
    for (size_t k = 0; vendor == 0x045e && k < sizeof(xbox) / sizeof(*xbox); ++k) {
        if (product == xbox[k]) return FAMILY_XBOX;
    }
    for (size_t k = 0; vendor == 0x054c && k < sizeof(sony) / sizeof(*sony); ++k) {
        if (product == sony[k]) return FAMILY_SONY;
    }
    return FAMILY_OTHER;
}

static int translating(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("S32_PADS");
        on = !(e && !strcmp(e, "real"));
    }
    return on;
}

static struct pad *new_pad(const uint8_t *descriptor, size_t length, NSDictionary *identity, enum family family)
{
    struct pad *p = calloc(1, sizeof(*p));
    p->family = family;
    p->translated = family != FAMILY_OTHER && translating();
    if (p->translated) {
        read_layout(&p->source, descriptor, length);
        read_layout(&p->layout, wired_360, sizeof(wired_360));
        uint32_t location = [identity[@kIOHIDLocationIDKey] unsignedIntValue];
        p->properties = [@{
            @kIOHIDTransportKey : @"USB", @kIOHIDVendorIDKey : @0x045e, @kIOHIDProductIDKey : @0x028e,
            @kIOHIDManufacturerKey : @"\u00a9Microsoft Corporation", @kIOHIDProductKey : @"Controller",
            @kIOHIDCountryCodeKey : @0, @kIOHIDLocationIDKey : @(location ? location : 0x53320000u + (uint32_t)pad_count),
            @kIOHIDReportDescriptorKey : [NSData dataWithBytes:wired_360 length:sizeof(wired_360)],
        } mutableCopy];
    } else {
        read_layout(&p->layout, descriptor, length);
        p->properties = [identity mutableCopy];
        p->properties[@kIOHIDReportDescriptorKey] = [NSData dataWithBytes:descriptor length:length];
    }
    make_objects(p);
    return p;
}

static NSData *new_wired_report(const struct pad_state *s)
{
    uint8_t r[20] = {0, 20, (uint8_t)s->buttons, (uint8_t)(s->buttons >> 8), s->lt, s->rt};
    const int16_t axes[4] = {s->lx, s->ly, s->rx, s->ry};
    for (int k = 0; k < 4; ++k) {
        r[6 + 2 * k] = (uint8_t)axes[k];
        r[7 + 2 * k] = (uint8_t)((uint16_t)axes[k] >> 8);
    }
    return [[NSData alloc] initWithBytes:r length:sizeof(r)];
}

static int32_t onto(const struct pad_element *e, int32_t v, int32_t low, int32_t high)
{
    if (e->logical_max <= e->logical_min) return low;
    double part = (double)(v - e->logical_min) / (e->logical_max - e->logical_min);
    return low + (int32_t)lround(fmin(fmax(part, 0), 1) * (high - low));
}

static uint16_t hat_buttons(int32_t step)
{
    static const uint8_t around[8] = {UP, UP | RIGHT, RIGHT, DOWN | RIGHT, DOWN, DOWN | LEFT, LEFT, UP | LEFT};
    return step >= 0 && step < 8 ? around[step] : 0;
}

static int has_usage(const struct layout *l, uint32_t page, uint32_t usage)
{
    for (int k = 0; k < l->count; ++k) {
        if (l->elements[k].page == page && l->elements[k].usage == usage) return 1;
    }
    return 0;
}

static void set_button(struct pad_state *s, uint16_t button, int32_t down)
{
    s->buttons = down ? s->buttons | button : s->buttons & ~button;
}

static uint16_t button_named(enum family family, int sequential, uint32_t usage)
{
    static const uint16_t gapped[16] = {0, A_BUTTON, B_BUTTON, 0, X_BUTTON, Y_BUTTON, 0, LB, RB, 0, 0, BACK, START, GUIDE, LS, RS};
    static const uint16_t close[16] = {0, A_BUTTON, B_BUTTON, X_BUTTON, Y_BUTTON, LB, RB, BACK, START, LS, RS};
    static const uint16_t sony[16] = {0, X_BUTTON, A_BUTTON, B_BUTTON, Y_BUTTON, LB, RB, 0, 0, BACK, START, LS, RS, GUIDE};
    return usage < 16 ? (family == FAMILY_SONY ? sony : sequential ? close : gapped)[usage] : 0;
}

static void decode_fields(const struct pad *p, struct pad_state *s, const uint8_t *report, CFIndex length)
{
    const struct layout *l = &p->source;
    int sony = p->family == FAMILY_SONY;
    int second = !sony && has_usage(l, kHIDPage_GenericDesktop, kHIDUsage_GD_Rx);
    for (int k = 0; k < l->count; ++k) {
        const struct pad_element *e = &l->elements[k];
        if (!in_report(l, e, report, length)) continue;
        int32_t v = field_value(l, e, report);
        int16_t stick = (int16_t)onto(e, v, -32768, 32767);
        uint8_t pull = (uint8_t)onto(e, v, 0, 255);
        if (e->page == kHIDPage_GenericDesktop) switch (e->usage) {
        case kHIDUsage_GD_X: s->lx = stick; break;
        case kHIDUsage_GD_Y: s->ly = stick; break;
        case kHIDUsage_GD_Z: if (second) s->lt = pull; else s->rx = stick; break;
        case kHIDUsage_GD_Rz: if (second) s->rt = pull; else s->ry = stick; break;
        case kHIDUsage_GD_Rx: if (sony) s->lt = pull; else s->rx = stick; break;
        case kHIDUsage_GD_Ry: if (sony) s->rt = pull; else s->ry = stick; break;
        case kHIDUsage_GD_Hatswitch: s->buttons = (s->buttons & ~15) | hat_buttons(v - e->logical_min); break;
        case kHIDUsage_GD_SystemMainMenu: set_button(s, GUIDE, v); break;
        }
        else if (e->page == kHIDPage_Simulation && e->usage == kHIDUsage_Sim_Brake) s->lt = pull;
        else if (e->page == kHIDPage_Simulation && e->usage == kHIDUsage_Sim_Accelerator) s->rt = pull;
        else if (e->page == kHIDPage_Consumer && e->usage == kHIDUsage_Csmr_ACBack) set_button(s, BACK, v);
        else if (e->page == kHIDPage_Consumer && e->usage == kHIDUsage_Csmr_ACHome) set_button(s, GUIDE, v);
        else if (e->page == kHIDPage_Button) {
            uint16_t button = button_named(p->family, second, e->usage);
            if (button) set_button(s, button, v);
        }
    }
}

/* Once a host has asked for them, Sony's pads send their full reports over Bluetooth, which the descriptor calls vendor data. */
static int decode_full(const struct pad *p, struct pad_state *s, const uint8_t *report, CFIndex length)
{
    if (p->family != FAMILY_SONY || length < 13) return 0;
    const uint8_t *sticks, *pulls, *buttons;
    if (report[0] == 0x31) sticks = report + 2, pulls = report + 6, buttons = report + 9;
    else if (report[0] == 0x11) sticks = report + 3, buttons = report + 7, pulls = report + 10;
    else return 0;
    int16_t *axes[4] = {&s->lx, &s->ly, &s->rx, &s->ry};
    for (int k = 0; k < 4; ++k) *axes[k] = (int16_t)(sticks[k] * 257 - 32768);
    s->lt = pulls[0];
    s->rt = pulls[1];
    uint32_t held = (uint32_t)(buttons[0] >> 4 | buttons[1] << 4 | (buttons[2] & 3) << 12);
    s->buttons = hat_buttons(buttons[0] & 15);
    for (uint32_t k = 0; k < 14; ++k) {
        if (held >> k & 1) s->buttons |= button_named(FAMILY_SONY, 0, k + 1);
    }
    return 1;
}

/* Clients */

static int number_differs(NSDictionary *match, NSString *key, uint32_t value)
{
    NSNumber *n = number((CFTypeRef)match[key]);
    return n && [n unsignedIntValue] != value;
}

static int device_matches(struct pad *p, NSDictionary *match)
{
    static NSString *const same[] = {@kIOHIDTransportKey, @kIOHIDVendorIDKey, @kIOHIDProductIDKey, @kIOHIDVersionNumberKey,
                                     @kIOHIDManufacturerKey, @kIOHIDProductKey, @kIOHIDSerialNumberKey, @kIOHIDLocationIDKey,
                                     @kIOHIDCountryCodeKey, @kIOHIDPrimaryUsagePageKey, @kIOHIDPrimaryUsageKey};
    if (![match isKindOfClass:[NSDictionary class]]) return 0;
    for (size_t k = 0; k < sizeof(same) / sizeof(*same); ++k) {
        id wanted = match[same[k]];
        if (wanted && ![wanted isEqual:p->properties[same[k]]]) return 0;
    }
    NSArray *pairs = match[@kIOHIDDeviceUsagePairsKey];
    if (!pairs) pairs = @[ match ];
    if (![pairs isKindOfClass:[NSArray class]]) return 0;
    const struct pad_element *top = &p->layout.elements[0];
    for (NSDictionary *pair in pairs) {
        if ([pair isKindOfClass:[NSDictionary class]] && !number_differs(pair, @kIOHIDDeviceUsagePageKey, top->page) &&
            !number_differs(pair, @kIOHIDDeviceUsageKey, top->usage))
            return 1;
    }
    return 0;
}

static int element_matches(const struct pad_element *e, NSDictionary *m)
{
    if (![m isKindOfClass:[NSDictionary class]]) return 0;
    const struct { NSString *key; int64_t value; } fields[] = {
        {@kIOHIDElementCookieKey, e->cookie}, {@kIOHIDElementTypeKey, e->type}, {@kIOHIDElementCollectionTypeKey, e->collection},
        {@kIOHIDElementUsagePageKey, e->page}, {@kIOHIDElementUsageKey, e->usage}, {@kIOHIDElementMinKey, e->logical_min},
        {@kIOHIDElementMaxKey, e->logical_max}, {@kIOHIDElementScaledMinKey, e->physical_min},
        {@kIOHIDElementScaledMaxKey, e->physical_max}, {@kIOHIDElementSizeKey, e->size * e->count},
        {@kIOHIDElementReportSizeKey, e->size}, {@kIOHIDElementReportCountKey, e->count}, {@kIOHIDElementReportIDKey, e->report},
        {@kIOHIDElementUnitKey, e->unit}, {@kIOHIDElementUnitExponentKey, e->unit_exponent},
        {@kIOHIDElementIsRelativeKey, e->flags >> 2 & 1}, {@kIOHIDElementIsWrappingKey, e->flags >> 3 & 1},
        {@kIOHIDElementIsNonLinearKey, e->flags >> 4 & 1}, {@kIOHIDElementHasPreferredStateKey, !(e->flags >> 5 & 1)},
        {@kIOHIDElementHasNullStateKey, e->flags >> 6 & 1}, {@kIOHIDElementIsArrayKey, 0},
    };
    for (size_t k = 0; k < sizeof(fields) / sizeof(*fields); ++k) {
        NSNumber *n = m[fields[k].key];
        if (n && [n isKindOfClass:[NSNumber class]] && [n longLongValue] != fields[k].value) return 0;
    }
    NSNumber *low = m[@kIOHIDElementUsageMinKey], *high = m[@kIOHIDElementUsageMaxKey];
    return !(low && e->usage < [low unsignedIntValue]) && !(high && e->usage > [high unsignedIntValue]);
}

static int client_has(struct pad_client *c, struct pad *p)
{
    if (c->kind != PAD_MANAGER) return c->pad == p;
    if (!c->matching) return 0;
    if (!c->match) return 1;
    for (NSDictionary *d in (NSArray *)c->match) {
        if (device_matches(p, d)) return 1;
    }
    return 0;
}

static int client_wants(struct pad_client *c, const struct pad_element *e)
{
    if (c->kind == PAD_QUEUE) return c->wanted[e->cookie - 1];
    if (!c->match_values) return 1;
    for (NSDictionary *d in (NSArray *)c->match_values) {
        if (element_matches(e, d)) return 1;
    }
    return 0;
}

static void signal_client(struct pad_client *c)
{
    if (!c->source) {
        for (struct pad_client *m = clients; c->kind == PAD_DEVICE && m; m = m->next) {
            if (m->kind == PAD_MANAGER && m->source && client_has(m, c->pad)) signal_client(m);
        }
        return;
    }
    CFRunLoopSourceSignal(c->source);
    for (CFIndex k = 0; k < CFArrayGetCount(c->loops); ++k) CFRunLoopWakeUp((CFRunLoopRef)CFArrayGetValueAtIndex(c->loops, k));
}

static int pad_open(struct pad *p)
{
    for (struct pad_client *c = clients; c && !p->opened; c = c->next) {
        if (c->kind == PAD_MANAGER && c->open && client_has(c, p)) return 1;
    }
    return p->opened;
}

static void push_value(struct pad_client *c, S32PadValue *v)
{
    if (c->kind == PAD_QUEUE) {
        if ((CFIndex)[c->values count] < c->depth) [c->values addObject:v];
        return;
    }
    if ([c->values count] >= MOST_EVENTS) {
        NSUInteger k = [c->values indexOfObjectPassingTest:^BOOL(S32PadValue *old, NSUInteger i, BOOL *stop) { return old->element == v->element; }];
        [c->values removeObjectAtIndex:k == NSNotFound ? 0 : k];
    }
    [c->values addObject:v];
}

static S32PadValue *new_value(struct pad_element *e, uint64_t time, const uint8_t *bytes, size_t length)
{
    S32PadValue *v = [[S32PadValue alloc] init];
    v->element = e;
    v->time = time;
    v->bytes = [[NSData alloc] initWithBytes:bytes length:length];
    return v;
}

static size_t element_length(const struct pad_element *e) { return (e->size * e->count + 7) / 8; }

static void report_came(struct pad *p, const uint8_t *report, CFIndex length)
{
    if (length <= 0 || length > LONGEST_REPORT) return;
    uint64_t now = mach_absolute_time();
    S32PadReport *r = [[S32PadReport alloc] init];
    r->pad = p;
    r->bytes = [[NSData alloc] initWithBytes:report length:(NSUInteger)length];
    pthread_mutex_lock(&lock);
    int open = pad_open(p);
    for (struct pad_client *c = clients; c && open; c = c->next) {
        if (!c->targets[PAD_REPORT] || !client_has(c, p)) continue;
        if ([c->reports count] >= MOST_REPORTS) [c->reports removeObjectAtIndex:0];
        [c->reports addObject:r];
        signal_client(c);
    }
    for (int k = 0; k < p->layout.count; ++k) {
        struct pad_element *e = &p->layout.elements[k];
        if (!in_report(&p->layout, e, report, length) || e->size * e->count > 32) continue;
        int32_t v = field_value(&p->layout, e, report);
        if (v == p->values[k]) continue;
        p->values[k] = v;
        p->times[k] = now;
        S32PadValue *value = new_value(e, now, (const uint8_t *)&v, element_length(e));
        for (struct pad_client *c = clients; c && open; c = c->next) {
            if (!(c->kind == PAD_QUEUE ? c->open : c->targets[PAD_VALUE] != NULL) || !client_has(c, p) || !client_wants(c, e)) continue;
            push_value(c, value);
            signal_client(c);
        }
        [value release];
    }
    memcpy(p->last, report, (size_t)length);
    p->last_length = length;
    pthread_cond_broadcast(&arrived);
    pthread_mutex_unlock(&lock);
    [r release];
}

static void raw_report(struct pad *p, const uint8_t *report, CFIndex length)
{
    if (length <= 0 || length > LONGEST_REPORT) return;
    if (!p->translated) {
        report_came(p, report, length);
        return;
    }
    struct pad_state next = p->state;
    if (!decode_full(p, &next, report, length)) decode_fields(p, &next, report, length);
    if (!memcmp(&next, &p->state, sizeof(next))) return;
    p->state = next;
    NSData *r = new_wired_report(&next);
    report_came(p, [r bytes], (CFIndex)[r length]);
    [r release];
}

static void connect_pad(struct pad *p, int connected)
{
    pthread_mutex_lock(&lock);
    p->gone = !connected;
    memset(&p->state, 0, sizeof(p->state));
    memset(p->values, 0, (size_t)p->layout.count * sizeof(*p->values));
    for (struct pad_client *c = clients; c; c = c->next) {
        if (client_has(c, p)) signal_client(c);
    }
    pthread_mutex_unlock(&lock);
}

static void add_pad(struct pad *p)
{
    pthread_mutex_lock(&lock);
    if (pad_count < MOST_PADS) {
        pads[pad_count++] = p;
    }
    pthread_mutex_unlock(&lock);
    connect_pad(p, 1);
}

static struct pad *next_notice(struct pad_client *c, int gone)
{
    for (int k = 0; k < pad_count; ++k) {
        uint64_t bit = UINT64_C(1) << k;
        if (!client_has(c, pads[k]) || pads[k]->gone != gone || ((c->told & bit) != 0) != gone) continue;
        c->told ^= bit;
        return pads[k];
    }
    return NULL;
}

static void drain(struct pad_client *c)
{
    struct pad *p;
    for (int gone = 0; gone < 2; ++gone) {
        for (;;) {
            pthread_mutex_lock(&lock);
            p = next_notice(c, gone);
            struct iokit_target *t = c->targets[gone ? PAD_LOST : PAD_FOUND];
            pthread_mutex_unlock(&lock);
            if (!p) break;
            if (t) pads_call(t, gone ? PAD_LOST : PAD_FOUND, c->owner, c->kind == PAD_MANAGER ? p->object : NULL);
        }
        if (gone) break;
        for (;;) {
            pthread_mutex_lock(&lock);
            S32PadReport *r = [c->reports count] ? [c->reports[0] retain] : nil;
            if (r) [c->reports removeObjectAtIndex:0];
            struct iokit_target *t = c->targets[PAD_REPORT];
            uint32_t buffer = c->buffer;
            CFIndex size = c->buffer_size;
            pthread_mutex_unlock(&lock);
            if (!r) break;
            if (t) pads_call_report(t, r->pad->object, r->pad->layout.numbered ? *(const uint8_t *)[r->bytes bytes] : 0, buffer, size,
                                    [r->bytes bytes], (CFIndex)[r->bytes length]);
            [r release];
        }
        if (c->kind == PAD_QUEUE) {
            pthread_mutex_lock(&lock);
            struct iokit_target *t = [c->values count] ? c->targets[PAD_AVAILABLE] : NULL;
            pthread_mutex_unlock(&lock);
            if (t) pads_call(t, PAD_AVAILABLE, c->owner, NULL);
            continue;
        }
        for (;;) {
            pthread_mutex_lock(&lock);
            S32PadValue *v = [c->values count] ? [c->values[0] retain] : nil;
            if (v) [c->values removeObjectAtIndex:0];
            struct iokit_target *t = c->targets[PAD_VALUE];
            pthread_mutex_unlock(&lock);
            if (!v) break;
            if (t) pads_call(t, PAD_VALUE, v->element->pad->object, v);
            [v release];
        }
    }
}

static void client_perform(void *info)
{
    struct pad_client *c = info;
    id owner = [(id)c->owner retain];
    drain(c);
    for (int k = 0; c->kind == PAD_MANAGER && k < pad_count; ++k) {
        struct pad_client *d = pads_client(pads[k]->object, PAD_DEVICE, 0);
        if (d && !d->source && client_has(c, d->pad)) drain(d);
    }
    [owner release];
}

struct pad_client *pads_client(const void *owner, enum pad_client_kind kind, int create)
{
    pthread_mutex_lock(&lock);
    struct pad_client *c = clients;
    while (c && c->owner != owner) c = c->next;
    if (!c && create && (c = calloc(1, sizeof(*c)))) {
        c->kind = kind;
        c->owner = kind == PAD_MANAGER ? CFRetain(owner) : owner;
        c->pad = pad_of(owner);
        c->values = [[NSMutableArray alloc] init];
        c->reports = [[NSMutableArray alloc] init];
        c->loops = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        c->next = clients;
        clients = c;
    }
    pthread_mutex_unlock(&lock);
    return c;
}

@implementation S32PadQueue
- (void)dealloc
{
    pthread_mutex_lock(&lock);
    struct pad_client **at = &clients;
    while (*at && *at != client) at = &(*at)->next;
    if (*at) *at = client->next;
    pthread_mutex_unlock(&lock);
    if (client->source) {
        CFRunLoopSourceInvalidate(client->source);
        CFRelease(client->source);
    }
    [client->values release];
    [client->reports release];
    CFRelease(client->loops);
    free(client);
    [super dealloc];
}
@end

static void replace_array(CFArrayRef *slot, CFArrayRef with)
{
    CFArrayRef old = *slot;
    *slot = with ? CFArrayCreateCopy(NULL, with) : NULL;
    if (old) CFRelease(old);
}

void pads_client_match(struct pad_client *c, CFArrayRef dictionaries)
{
    pthread_mutex_lock(&lock);
    replace_array(&c->match, dictionaries);
    c->matching = 1;
    c->told = 0;
    signal_client(c);
    pthread_mutex_unlock(&lock);
}

void pads_client_match_values(struct pad_client *c, CFArrayRef dictionaries)
{
    pthread_mutex_lock(&lock);
    replace_array(&c->match_values, dictionaries);
    pthread_mutex_unlock(&lock);
}

void pads_client_callback(struct pad_client *c, enum pad_callback kind, struct iokit_target *target)
{
    pthread_mutex_lock(&lock);
    c->targets[kind] = target;
    pthread_mutex_unlock(&lock);
}

void pads_client_buffer(struct pad_client *c, uint32_t buffer, CFIndex size)
{
    pthread_mutex_lock(&lock);
    c->buffer = buffer;
    c->buffer_size = size;
    pthread_mutex_unlock(&lock);
}

void pads_client_open(struct pad_client *c, int open)
{
    pthread_mutex_lock(&lock);
    c->open = open;
    if (c->kind == PAD_DEVICE) c->pad->opened = open;
    if (!open) {
        [c->values removeAllObjects];
        [c->reports removeAllObjects];
    }
    pthread_mutex_unlock(&lock);
}

void pads_client_schedule(struct pad_client *c, CFRunLoopRef loop, CFStringRef mode, int on)
{
    pthread_mutex_lock(&lock);
    if (!c->source) {
        CFRunLoopSourceContext context = {.info = c, .perform = client_perform};
        c->source = CFRunLoopSourceCreate(NULL, 0, &context);
    }
    CFIndex at = CFArrayGetFirstIndexOfValue(c->loops, CFRangeMake(0, CFArrayGetCount(c->loops)), loop);
    if (on) {
        CFRunLoopAddSource(loop, c->source, mode);
        if (at < 0) CFArrayAppendValue(c->loops, loop);
        signal_client(c);
    } else {
        CFRunLoopRemoveSource(loop, c->source, mode);
    }
    pthread_mutex_unlock(&lock);
}

CFSetRef pads_copy_devices(struct pad_client *c, CFSetRef host)
{
    NSMutableSet *all = [[NSMutableSet alloc] init];
    for (id d in (NSSet *)host) {
        if (!pads_replace((IOHIDDeviceRef)d)) [all addObject:d];
    }
    pthread_mutex_lock(&lock);
    for (int k = 0; c && k < pad_count; ++k) {
        if (!pads[k]->gone && client_has(c, pads[k])) [all addObject:(id)pads[k]->object];
    }
    pthread_mutex_unlock(&lock);
    if ([all count]) return (CFSetRef)all;
    [all release];
    return host ? CFSetCreate(NULL, NULL, 0, &kCFTypeSetCallBacks) : NULL;
}

/* Devices, elements and values */

const void *pad_object(struct pad *p) { return p->object; }
CFTypeRef pad_property(struct pad *p, CFStringRef key) { return (CFTypeRef)p->properties[(NSString *)key]; }
void pad_set_property(struct pad *p, CFStringRef key, CFTypeRef value) { p->properties[(NSString *)key] = (id)value; }

int pad_conforms(struct pad *p, uint32_t page, uint32_t usage)
{
    return p->layout.elements[0].page == page && p->layout.elements[0].usage == usage;
}

CFArrayRef pad_copy_elements(struct pad *p, CFDictionaryRef matching)
{
    NSMutableArray *found = [[NSMutableArray alloc] init];
    for (int k = 0; k < p->layout.count; ++k) {
        if (!matching || element_matches(&p->layout.elements[k], (NSDictionary *)matching)) [found addObject:(id)p->layout.elements[k].object];
    }
    return (CFArrayRef)found;
}

IOReturn pad_get_report(struct pad *p, uint32_t type, uint32_t report, uint8_t *bytes, CFIndex *length)
{
    IOReturn r = kIOReturnUnsupported;
    pthread_mutex_lock(&lock);
    if (type == kIOHIDReportTypeInput && p->last_length && (p->layout.numbered ? p->last[0] : 0) == report) {
        r = p->last_length <= *length ? kIOReturnSuccess : kIOReturnOverrun;
        if (r == kIOReturnSuccess) memcpy(bytes, p->last, (size_t)p->last_length);
        *length = p->last_length;
    }
    pthread_mutex_unlock(&lock);
    return r;
}

/* Stays valid until the element has another value, as IOKit's does. */
const void *pad_current_value(struct pad_element *e)
{
    if (e->type > kIOHIDElementTypeInput_ScanCodes || e->size * e->count > 32) return NULL;
    pthread_mutex_lock(&lock);
    int k = (int)e->cookie - 1;
    S32PadValue *old = (S32PadValue *)e->pad->shown[k], *now = old;
    if (!old || old->time != e->pad->times[k] || pad_value_integer(old) != e->pad->values[k]) {
        now = new_value(e, e->pad->times[k], (const uint8_t *)&e->pad->values[k], element_length(e));
        e->pad->shown[k] = now;
    } else {
        old = nil;
    }
    pthread_mutex_unlock(&lock);
    [old release];
    return now;
}

const void *pad_element_parent(struct pad_element *e) { return e->parent < 0 ? NULL : e->pad->layout.elements[e->parent].object; }

CFArrayRef pad_element_children(struct pad_element *e)
{
    if (e->type != kIOHIDElementTypeCollection) return NULL;
    static char key;
    NSMutableArray *children = objc_getAssociatedObject((id)e->object, &key);
    if (children) return (CFArrayRef)children;
    children = [NSMutableArray array];
    for (int k = 0; k < e->pad->layout.count; ++k) {
        if (e->pad->layout.elements[k].parent == (int)e->cookie - 1) [children addObject:(id)e->pad->layout.elements[k].object];
    }
    objc_setAssociatedObject((id)e->object, &key, children, OBJC_ASSOCIATION_RETAIN);
    return (CFArrayRef)children;
}

const void *pad_value_create(struct pad_element *e, uint64_t time, const uint8_t *bytes, CFIndex length)
{
    return new_value(e, time, bytes, (size_t)length);
}

const void *pad_value_create_integer(struct pad_element *e, uint64_t time, int32_t integer)
{
    size_t length = element_length(e);
    return new_value(e, time, (const uint8_t *)&integer, length < 4 ? length : 4);
}

struct pad_element *pad_value_element(const void *value) { return ((S32PadValue *)value)->element; }
uint64_t pad_value_time(const void *value) { return ((S32PadValue *)value)->time; }
CFDataRef pad_value_bytes(const void *value) { return (CFDataRef)((S32PadValue *)value)->bytes; }

int32_t pad_value_integer(const void *value)
{
    S32PadValue *v = (S32PadValue *)value;
    uint32_t bits = 0;
    [v->bytes getBytes:&bits length:MIN([v->bytes length], sizeof(bits))];
    if (v->element->size < 32 && v->element->count == 1) bits &= (1u << v->element->size) - 1;
    return integer_of(v->element, bits);
}

static double calibration(struct pad_element *e, CFStringRef key)
{
    NSNumber *n = e->properties ? number(CFDictionaryGetValue(e->properties, key)) : nil;
    return [n doubleValue];
}

double pad_value_scaled(const void *value, uint32_t scale)
{
    struct pad_element *e = pad_value_element(value);
    double v = pad_value_integer(value), low = e->logical_min, high = e->logical_max, to_low = e->physical_min, to_high = e->physical_max;
    double step = 0;
    if (scale == kIOHIDValueScaleTypeCalibrated && e->properties) {
        double from = calibration(e, CFSTR(kIOHIDElementCalibrationMinKey)), to = calibration(e, CFSTR(kIOHIDElementCalibrationMaxKey));
        to_low = from != to ? from : -1;
        to_high = from != to ? to : 1;
        from = calibration(e, CFSTR(kIOHIDElementCalibrationSaturationMinKey));
        to = calibration(e, CFSTR(kIOHIDElementCalibrationSaturationMaxKey));
        if (from != to) {
            if (v <= from) return to_low;
            if (v >= to) return to_high;
            low = from;
            high = to;
        }
        from = calibration(e, CFSTR(kIOHIDElementCalibrationDeadZoneMinKey));
        to = calibration(e, CFSTR(kIOHIDElementCalibrationDeadZoneMaxKey));
        if (from != to) {
            double middle = to_low + (to_high - to_low) / 2;
            if (v < from) high = from, to_high = middle;
            else if (v > to) low = to, to_low = middle;
            else return middle;
        }
        step = calibration(e, CFSTR(kIOHIDElementCalibrationGranularityKey));
    }
    double result = high == low ? to_low : (v - low) * (to_high - to_low) / (high - low) + to_low;
    return step ? step * (double)llround(result / step) : result;
}

/* Queues */

const void *pad_queue_create(struct pad *p, CFIndex depth)
{
    S32PadQueue *q = [[S32PadQueue alloc] init];
    q->client = pads_client(q, PAD_QUEUE, 1);
    q->client->pad = p;
    q->client->depth = depth;
    return q;
}

struct pad *pad_queue_pad(struct pad_client *q) { return q->pad; }

CFIndex pad_queue_depth(struct pad_client *q, CFIndex set)
{
    pthread_mutex_lock(&lock);
    if (set >= 0) q->depth = set;
    CFIndex depth = q->depth;
    pthread_mutex_unlock(&lock);
    return depth;
}

void pad_queue_element(struct pad_client *q, struct pad_element *e, int add)
{
    if (e->pad != q->pad) return;
    pthread_mutex_lock(&lock);
    q->wanted[e->cookie - 1] = (uint8_t)add;
    pthread_mutex_unlock(&lock);
}

int pad_queue_contains(struct pad_client *q, struct pad_element *e) { return e->pad == q->pad && q->wanted[e->cookie - 1]; }

const void *pad_queue_copy_next(struct pad_client *q, double timeout)
{
    struct timespec limit = {(time_t)timeout, (long)(fmod(timeout, 1) * 1e9)};
    pthread_mutex_lock(&lock);
    if (timeout > 0 && ![q->values count]) pthread_cond_timedwait_relative_np(&arrived, &lock, &limit);
    S32PadValue *v = [q->values count] ? [q->values[0] retain] : nil;
    if (v) [q->values removeObjectAtIndex:0];
    pthread_mutex_unlock(&lock);
    return v;
}

/* Pads for tests, made of the descriptors of real ones */

static const uint8_t xbox_series[] = {
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x09, 0x30, 0x09, 0x31, 0x15, 0x00, 0x27, 0xff,
    0xff, 0x00, 0x00, 0x95, 0x02, 0x75, 0x10, 0x81, 0x02, 0xc0, 0x09, 0x01, 0xa1, 0x00, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00,
    0x27, 0xff, 0xff, 0x00, 0x00, 0x95, 0x02, 0x75, 0x10, 0x81, 0x02, 0xc0, 0x05, 0x02, 0x09, 0xc5, 0x15, 0x00, 0x26, 0xff,
    0x03, 0x95, 0x01, 0x75, 0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0x05, 0x02, 0x09,
    0xc4, 0x15, 0x00, 0x26, 0xff, 0x03, 0x95, 0x01, 0x75, 0x0a, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x06, 0x95, 0x01,
    0x81, 0x03, 0x05, 0x01, 0x09, 0x39, 0x15, 0x01, 0x25, 0x08, 0x35, 0x00, 0x46, 0x3b, 0x01, 0x66, 0x14, 0x00, 0x75, 0x04,
    0x95, 0x01, 0x81, 0x42, 0x75, 0x04, 0x95, 0x01, 0x15, 0x00, 0x25, 0x00, 0x35, 0x00, 0x45, 0x00, 0x65, 0x00, 0x81, 0x03,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0f, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0f, 0x81, 0x02, 0x15, 0x00, 0x25, 0x00,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x03, 0x05, 0x0c, 0x0a, 0xb2, 0x00, 0x15, 0x00, 0x25, 0x01, 0x95, 0x01, 0x75, 0x01, 0x81,
    0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x07, 0x95, 0x01, 0x81, 0x03, 0x05, 0x0f, 0x09, 0x21, 0x85, 0x03, 0xa1, 0x02, 0x09,
    0x97, 0x15, 0x00, 0x25, 0x01, 0x75, 0x04, 0x95, 0x01, 0x91, 0x02, 0x15, 0x00, 0x25, 0x00, 0x75, 0x04, 0x95, 0x01, 0x91,
    0x03, 0x09, 0x70, 0x15, 0x00, 0x25, 0x64, 0x75, 0x08, 0x95, 0x04, 0x91, 0x02, 0x09, 0x50, 0x66, 0x01, 0x10, 0x55, 0x0e,
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0x09, 0xa7, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
    0x95, 0x01, 0x91, 0x02, 0x65, 0x00, 0x55, 0x00, 0x09, 0x7c, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91,
    0x02, 0xc0, 0xc0,
};

static const uint8_t dualsense[] = {
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xff,
    0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46, 0x3b, 0x01, 0x65, 0x14,
    0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0e, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
    0x95, 0x0e, 0x81, 0x02, 0x75, 0x06, 0x95, 0x01, 0x81, 0x01, 0x05, 0x01, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xff,
    0x00, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0x06, 0x00, 0xff, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x4d, 0x85,
    0x31, 0x09, 0x31, 0x91, 0x02, 0x09, 0x3b, 0x81, 0x02, 0xc0,
};

static const struct test_pad {
    const char *name;
    int vendor, product, version;
    const char *manufacturer, *title;
    const uint8_t *descriptor;
    size_t length;
} test_pads[] = {
    {"xbox", 0x045e, 0x0b13, 0x0509, "Microsoft", "Xbox Wireless Controller", xbox_series, sizeof(xbox_series)},
    {"dualsense", 0x054c, 0x0ce6, 0x0100, "Sony Interactive Entertainment", "DualSense Wireless Controller", dualsense, sizeof(dualsense)},
    {"wired360", 0x045e, 0x028e, 0, "\u00a9Microsoft Corporation", "Controller", wired_360, sizeof(wired_360)},
};

static void add_test_pads(const char *names)
{
    char *list = strdup(names), *rest = list;
    for (const char *name; (name = strsep(&rest, ","));) {
        for (size_t k = 0; k < sizeof(test_pads) / sizeof(*test_pads); ++k) {
            const struct test_pad *t = &test_pads[k];
            if (strcmp(t->name, name)) continue;
            NSMutableDictionary *identity = [@{
                @kIOHIDTransportKey : t->version ? @"Bluetooth" : @"USB", @kIOHIDVendorIDKey : @(t->vendor), @kIOHIDProductIDKey : @(t->product),
                @kIOHIDManufacturerKey : @(t->manufacturer), @kIOHIDProductKey : @(t->title), @kIOHIDCountryCodeKey : @0,
                @kIOHIDLocationIDKey : @(0x53320000u + (uint32_t)pad_count)
            } mutableCopy];
            if (t->version) identity[@kIOHIDVersionNumberKey] = @(t->version);
            struct pad *p = new_pad(t->descriptor, t->length, identity, family_of(t->vendor, t->product));
            p->test = t;
            add_pad(p);
            [identity release];
        }
    }
    free(list);
}

static struct pad *test_pad_at(uint32_t index)
{
    return index < (uint32_t)pad_count && pads[index]->test ? pads[index] : NULL;
}

int pads_test_report(uint32_t index, const uint8_t *bytes, CFIndex length)
{
    pads_start();
    struct pad *p = test_pad_at(index);
    if (p) raw_report(p, bytes, length);
    return p != NULL;
}

int pads_test_connect(uint32_t index, int connected)
{
    pads_start();
    struct pad *p = test_pad_at(index);
    if (p) connect_pad(p, connected);
    return p != NULL;
}

static int hat_step(uint16_t buttons)
{
    for (int k = 0; k < 8; ++k) {
        if ((buttons & 15) == hat_buttons(k)) return k;
    }
    return 8;
}

static void send_pressed(struct pad *p)
{
    const struct pad_state *s = &p->pressed;
    uint32_t held = 0;
    int sony = family_of(p->test->vendor, p->test->product) == FAMILY_SONY;
    for (uint32_t k = 1; k < 16; ++k) {
        uint16_t button = button_named(sony ? FAMILY_SONY : FAMILY_XBOX, 0, k);
        if (button && (s->buttons & button)) held |= 1u << (k - 1);
    }
    const int16_t axes[4] = {s->lx, s->ly, s->rx, s->ry};
    uint8_t r[20] = {1};
    if (p->test->descriptor == wired_360) {
        NSData *report = new_wired_report(s);
        raw_report(p, [report bytes], (CFIndex)[report length]);
        [report release];
    } else if (sony) {
        for (int k = 0; k < 4; ++k) r[1 + k] = (uint8_t)((axes[k] + 32768) >> 8);
        uint32_t bits = (uint32_t)hat_step(s->buttons) | held << 4;
        for (int k = 0; k < 3; ++k) r[5 + k] = (uint8_t)(bits >> 8 * k);
        r[8] = s->lt;
        r[9] = s->rt;
        raw_report(p, r, 10);
    } else {
        for (int k = 0; k < 4; ++k) {
            uint16_t v = (uint16_t)(axes[k] + 32768);
            r[1 + 2 * k] = (uint8_t)v;
            r[2 + 2 * k] = (uint8_t)(v >> 8);
        }
        uint16_t pulls[2] = {(uint16_t)(s->lt * 1023 / 255), (uint16_t)(s->rt * 1023 / 255)};
        memcpy(r + 9, pulls, sizeof(pulls));
        r[13] = (uint8_t)((hat_step(s->buttons) + 1) % 9);
        r[14] = (uint8_t)held;
        r[15] = (uint8_t)(held >> 8);
        raw_report(p, r, 17);
    }
}

int pads_test_press(const char *what, double seconds)
{
    static const struct { const char *name; uint16_t button; } names[] = {
        {"a", A_BUTTON}, {"b", B_BUTTON}, {"x", X_BUTTON}, {"y", Y_BUTTON}, {"lb", LB}, {"rb", RB}, {"back", BACK}, {"start", START},
        {"guide", GUIDE}, {"ls", LS}, {"rs", RS}, {"up", UP}, {"down", DOWN}, {"left", LEFT}, {"right", RIGHT}};
    pads_start();
    struct pad *p = test_pad_at(0);
    if (!p) return 0;
    const char *value = strchr(what, '=');
    size_t length = value ? (size_t)(value - what) : strlen(what);
    double amount = value ? atof(value + 1) : 1;
    int16_t *axis = NULL;
    uint8_t *pull = NULL;
    uint16_t button = 0;
    if (length == 2 && !strncmp(what, "lx", 2)) axis = &p->pressed.lx;
    else if (length == 2 && !strncmp(what, "ly", 2)) axis = &p->pressed.ly;
    else if (length == 2 && !strncmp(what, "rx", 2)) axis = &p->pressed.rx;
    else if (length == 2 && !strncmp(what, "ry", 2)) axis = &p->pressed.ry;
    else if (length == 2 && !strncmp(what, "lt", 2)) pull = &p->pressed.lt;
    else if (length == 2 && !strncmp(what, "rt", 2)) pull = &p->pressed.rt;
    for (size_t k = 0; k < sizeof(names) / sizeof(*names); ++k) {
        if (strlen(names[k].name) == length && !strncmp(what, names[k].name, length)) button = names[k].button;
    }
    if (!axis && !pull && !button) return 0;
    if (axis) *axis = (int16_t)lround(fmin(fmax(amount, -1), 1) * 32767);
    else if (pull) *pull = (uint8_t)lround(fmin(fmax(amount, 0), 1) * 255);
    else p->pressed.buttons |= button;
    send_pressed(p);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (axis) *axis = 0;
        else if (pull) *pull = 0;
        else p->pressed.buttons &= ~button;
        send_pressed(p);
    });
    return 1;
}

/* The pads connected to this Mac */

static const char replaced_key;

static int host_number(IOHIDDeviceRef d, const char *key)
{
    CFStringRef name = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    NSNumber *n = number(IOHIDDeviceGetProperty(d, name));
    CFRelease(name);
    return n ? [n intValue] : 0;
}

static enum family host_family(IOHIDDeviceRef d)
{
    NSNumber *known = objc_getAssociatedObject((id)d, &replaced_key);
    if (!known) {
        enum family f = family_of(host_number(d, kIOHIDVendorIDKey), host_number(d, kIOHIDProductIDKey));
        CFTypeRef descriptor = f ? IOHIDDeviceGetProperty(d, CFSTR(kIOHIDReportDescriptorKey)) : NULL;
        if (!descriptor || CFGetTypeID(descriptor) != CFDataGetTypeID()) f = FAMILY_OTHER;
        known = @(f);
        objc_setAssociatedObject((id)d, &replaced_key, known, OBJC_ASSOCIATION_RETAIN);
    }
    return (enum family)[known intValue];
}

static void host_report(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t report, uint8_t *bytes, CFIndex length)
{
    @autoreleasepool {
        if (result == kIOReturnSuccess && type == kIOHIDReportTypeInput) raw_report(context, bytes, length);
    }
}

static void show_host_pad(IOHIDDeviceRef d)
{
    enum family family = host_family(d);
    if (!family) return;
    struct pad *p = NULL;
    uint32_t location = (uint32_t)host_number(d, kIOHIDLocationIDKey);
    CFTypeRef serial = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDSerialNumberKey));
    for (int k = 0; k < pad_count && !p; ++k) {
        IOHIDDeviceRef old = pads[k]->host;
        if (!old) continue;
        if (old == d) return;
        CFTypeRef before = IOHIDDeviceGetProperty(old, CFSTR(kIOHIDSerialNumberKey));
        if (pads[k]->gone && serial && before && CFEqual(serial, before)) p = pads[k];
    }
    int again = p != NULL;
    if (!again) {
        if (pad_count == MOST_PADS) return;
        NSData *descriptor = (NSData *)IOHIDDeviceGetProperty(d, CFSTR(kIOHIDReportDescriptorKey));
        p = new_pad([descriptor bytes], [descriptor length], @{ @kIOHIDLocationIDKey : @(location) }, family);
    }
    IOHIDDeviceRef old = p->host;
    p->host = (IOHIDDeviceRef)CFRetain(d);
    if (old) CFRelease(old);
    IOHIDDeviceRegisterInputReportCallback(d, p->host_report, sizeof(p->host_report), host_report, p);
    if (again) connect_pad(p, 1);
    else add_pad(p);
    s32_warn("hid: the game pad %04x:%04x is shown to the program as a wired Xbox 360 controller (S32_PADS=real shows it as it is)",
             host_number(d, kIOHIDVendorIDKey), host_number(d, kIOHIDProductIDKey));
}

static void host_found(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    @autoreleasepool {
        show_host_pad(d);
    }
}

static void host_lost(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    for (int k = 0; k < pad_count; ++k) {
        if (pads[k]->host == d) connect_pad(pads[k], 0);
    }
}

static void *host_pads(void *manager)
{
    pthread_setname_np("32silicon pads");
    IOHIDManagerRegisterDeviceMatchingCallback(manager, host_found, NULL);
    IOHIDManagerRegisterDeviceRemovalCallback(manager, host_lost, NULL);
    IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOHIDManagerOpen(manager, kIOHIDOptionsTypeNone);
    for (;;) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1e9, false);
    return NULL;
}

static void find_pads(void)
{
    @autoreleasepool {
        const char *tests = getenv("S32_TEST_PADS");
        if (tests) add_test_pads(tests);
        if (iokit_refuses_devices() || !translating()) return;
        IOHIDManagerRef manager = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
        IOHIDManagerSetDeviceMatchingMultiple(manager, (CFArrayRef)@[
            @{ @kIOHIDDeviceUsagePageKey : @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey : @(kHIDUsage_GD_GamePad), @kIOHIDVendorIDKey : @0x045e },
            @{ @kIOHIDDeviceUsagePageKey : @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey : @(kHIDUsage_GD_GamePad), @kIOHIDVendorIDKey : @0x054c },
        ]);
        NSSet *now = (NSSet *)IOHIDManagerCopyDevices(manager);
        for (id d in now) show_host_pad((IOHIDDeviceRef)d);
        [now release];
        pthread_t thread;
        if (!pthread_create(&thread, NULL, host_pads, manager)) pthread_detach(thread);
    }
}

void pads_start(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, find_pads);
}

int pads_replace(IOHIDDeviceRef device)
{
    return translating() && !iokit_refuses_devices() && host_family(device) != FAMILY_OTHER;
}
