#import <AppKit/AppKit.h>

#include "bridge.h"
#include "panels.h"
#include "window.h"
#include "../log.h"

#include <math.h>

void carbon_ui_ensure_app(void);

static int32_t fix_ratio(int32_t a, int32_t b)
{
    double r = 65536.0 * a / b;
    return (int32_t)(r < 0 ? -floor(-r + 0.5) : floor(r + 0.5));
}

static int32_t hue_of(int32_t r, int32_t g, int32_t b, int32_t max, int32_t delta)
{
    if (!delta) return 0;
    int64_t x;
    if (r == max) {
        x = fix_ratio(g - b, delta);
    } else if (g == max) {
        x = 2 * 65536 + fix_ratio(b - r, delta);
    } else {
        x = 4 * 65536 + fix_ratio(r - g, delta);
    }
    int64_t h = x / 6;
    return (int32_t)(h < 0 ? h + 65536 : h);
}

static uint16_t pin(int64_t v) { return (uint16_t)(v > 65535 ? 65535 : v < 0 ? 0 : v); }

static void read_rgb(uint32_t p, int32_t c[3])
{
    for (int k = 0; k < 3; ++k) c[k] = gr16(p + 2 * (uint32_t)k);
}

static void write3(uint32_t p, const uint16_t c[3])
{
    for (int k = 0; k < 3; ++k) gw16(p + 2 * (uint32_t)k, c[k]);
}

BRIDGE(b_Fix2SmallFract)
{
    uint32_t f = A(c, 0);
    R32(c, (int32_t)f > 0xFFFF ? 0xFFFF : f & 0xFFFF);
}

BRIDGE(b_SmallFract2Fix) { R32(c, A(c, 0) & 0xFFFF); }

static void complement(struct gcall *c)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int32_t in[3];
    read_rgb(A(c, 0), in);
    uint16_t out[3] = {(uint16_t)(65535 - in[0]), (uint16_t)(65535 - in[1]), (uint16_t)(65535 - in[2])};
    write3(A(c, 1), out);
}

BRIDGE(b_CMY2RGB) { complement(c); }
BRIDGE(b_RGB2CMY) { complement(c); }

BRIDGE(b_RGB2HSV)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int32_t v[3];
    read_rgb(A(c, 0), v);
    int32_t max = fmax(v[0], fmax(v[1], v[2])), min = fmin(v[0], fmin(v[1], v[2])), delta = max - min;
    uint16_t out[3];
    out[0] = (uint16_t)hue_of(v[0], v[1], v[2], max, delta);
    out[1] = max ? pin(((int64_t)65536 * delta + max / 2) / max) : 0;
    out[2] = (uint16_t)max;
    write3(A(c, 1), out);
}

static int64_t fixed_mul(int64_t a, int64_t b) { return (a * b + 0x8000) >> 16; }

static void from_sector(uint32_t out, int32_t hue, int64_t top, int64_t bottom)
{
    int64_t part = fixed_mul(top - bottom, (6 * (int64_t)hue) & 0xFFFF);
    int64_t other = fixed_mul(top - bottom, 0x10000 - ((6 * (int64_t)hue) & 0xFFFF));
    uint16_t v = pin(top), p = pin(bottom), q = pin(top - part), t = pin(top - other);
    const uint16_t table[6][3] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
    write3(out, table[(6 * hue) >> 16]);
}

BRIDGE(b_HSV2RGB)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int32_t hsv[3];
    read_rgb(A(c, 0), hsv);
    from_sector(A(c, 1), hsv[0], hsv[2], hsv[2] - fixed_mul(hsv[2], hsv[1]));
}

BRIDGE(b_RGB2HSL)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int32_t v[3];
    read_rgb(A(c, 0), v);
    int32_t max = fmax(v[0], fmax(v[1], v[2])), min = fmin(v[0], fmin(v[1], v[2])), delta = max - min;
    uint16_t out[3];
    out[0] = (uint16_t)hue_of(v[0], v[1], v[2], max, delta);
    if (!delta) out[1] = 0;
    else if (max + min <= 65535) out[1] = pin(fix_ratio(delta, max + min));
    else out[1] = pin(fix_ratio(delta, 131072 - max - min));
    out[2] = (uint16_t)((max + min) / 2);
    write3(A(c, 1), out);
}

BRIDGE(b_HSL2RGB)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int32_t hsl[3];
    read_rgb(A(c, 0), hsl);
    int64_t l = hsl[2], ls = fixed_mul(l, hsl[1]), top = l <= 0x8000 ? l + ls : l + hsl[1] - ls;
    from_sector(A(c, 1), hsl[0], top, 2 * l - top);
}

@interface S32ColorEnd : NSObject {
@public
    NSModalResponse code;
    uint32_t proc, data, color;
}
@end

@implementation S32ColorEnd
- (void)ok:(id)sender { [NSApp stopModalWithCode:NSModalResponseOK]; }
- (void)cancel:(id)sender { [NSApp stopModalWithCode:NSModalResponseCancel]; }
- (void)changed:(NSNotification *)note
{
    if (!proc || !color) return;
    NSColor *c = [[(NSColorPanel *)[note object] color] colorUsingColorSpace:[NSColorSpace deviceRGBColorSpace]];
    if (!c) return;
    uint16_t rgb[3] = {(uint16_t)lround([c redComponent] * 65535), (uint16_t)lround([c greenComponent] * 65535),
                       (uint16_t)lround([c blueComponent] * 65535)};
    write3(color + 4, rgb);
    uint32_t args[2] = {data, color};
    cpu_call(proc, args, 2);
}
@end

static void script_answered(struct panel_waiter *w)
{
    *(int *)w->context = 1;
    [NSApp abortModal];
}

static int run_panel(const uint16_t in[3], uint32_t prompt, uint32_t proc, uint32_t data, uint32_t color, uint16_t out[3],
                     struct panel_answer *scripted)
{
    carbon_ui_ensure_app();
    @autoreleasepool {
        NSColorPanel *panel = [NSColorPanel sharedColorPanel];
        [panel setColor:[NSColor colorWithDeviceRed:in[0] / 65535.0 green:in[1] / 65535.0 blue:in[2] / 65535.0 alpha:1]];
        if (prompt && gr8(prompt)) {
            CFStringRef title = CFStringCreateWithPascalString(NULL, gp(prompt), kCFStringEncodingMacRoman);
            if (title) {
                [panel setTitle:(NSString *)title];
                CFRelease(title);
            }
        }
        S32ColorEnd *end = [[S32ColorEnd alloc] init];
        end->proc = proc;
        end->data = data;
        end->color = color;
        NSView *accessory = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 40)];
        NSButton *cancel = [NSButton buttonWithTitle:@"Cancel" target:end action:@selector(cancel:)];
        NSButton *ok = [NSButton buttonWithTitle:@"OK" target:end action:@selector(ok:)];
        [cancel setFrame:NSMakeRect(20, 6, 80, 28)];
        [ok setFrame:NSMakeRect(104, 6, 80, 28)];
        [ok setKeyEquivalent:@"\r"];
        [accessory addSubview:cancel];
        [accessory addSubview:ok];
        NSView *old = [panel accessoryView];
        [panel setAccessoryView:accessory];
        [[NSNotificationCenter defaultCenter] addObserver:end selector:@selector(changed:)
                                                     name:NSColorPanelColorDidChangeNotification object:panel];
        int answered = 0;
        struct panel_waiter w;
        memset(&w, 0, sizeof(w));
        w.kind = "the colour picker";
        w.answered = script_answered;
        w.context = &answered;
        if (panel_script_pending()) panel_waiter_add(&w);
        NSModalResponse r = [NSApp runModalForWindow:panel];
        panel_waiter_remove(&w);
        [[NSNotificationCenter defaultCenter] removeObserver:end];
        [panel setAccessoryView:old];
        [panel orderOut:nil];
        int accepted = 0;
        if (answered) {
            *scripted = w.answer;
            accepted = -1;
        } else if (r == NSModalResponseOK) {
            NSColor *c = [[panel color] colorUsingColorSpace:[NSColorSpace deviceRGBColorSpace]];
            out[0] = (uint16_t)lround([c redComponent] * 65535);
            out[1] = (uint16_t)lround([c greenComponent] * 65535);
            out[2] = (uint16_t)lround([c blueComponent] * 65535);
            accepted = 1;
        }
        [accessory release];
        [end release];
        return accepted;
    }
}

static int answer_color(const struct panel_answer *a, const uint16_t in[3], uint16_t out[3])
{
    if (a->kind == PANEL_COLOR) {
        memcpy(out, a->rgb, 6);
        return 1;
    }
    if (a->kind == PANEL_OK) {
        memcpy(out, in, 6);
        return 1;
    }
    if (a->kind != PANEL_CANCEL) panel_unfit("the colour picker", a);
    return 0;
}

static int pick(const uint16_t in[3], uint32_t prompt, uint32_t proc, uint32_t data, uint32_t color, uint16_t out[3],
                int *proc_called)
{
    *proc_called = 0;
    struct panel_answer a;
    if (s32_headless()) {
        if (!panel_next("the colour picker", &a, NULL)) return 0;
        int ok = answer_color(&a, in, out);
        panel_free(&a);
        return ok;
    }
    memset(&a, 0, sizeof(a));
    int r = run_panel(in, prompt, proc, data, color, out, &a);
    if (r < 0) {
        r = answer_color(&a, in, out);
        panel_free(&a);
        return r;
    }
    *proc_called = r == 1 && proc;
    return r;
}

static void pick_info(struct gcall *c, int nversion)
{
    uint32_t info = A(c, 0);
    if (!info || (nversion && gr8(info + 311) != 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint16_t in[3], out[3];
    for (int k = 0; k < 3; ++k) in[k] = gr16(info + 4 + 2 * (uint32_t)k);
    uint32_t proc = gr32(info + 34), data = gr32(info + 38);
    int called = 0;
    int ok = pick(in, info + 42, proc, data, info, out, &called);
    gw8(info + 310, (uint8_t)ok);
    if (ok) {
        write3(info + 4, out);
        if (proc && !called) {
            uint32_t args[2] = {data, info};
            cpu_call(proc, args, 2);
        }
    }
    R32(c, noErr);
}

BRIDGE(b_PickColor) { pick_info(c, 0); }
BRIDGE(b_NPickColor) { pick_info(c, 1); }

BRIDGE(b_GetColor)
{
    uint16_t in[3] = {0, 0, 0}, out[3];
    if (A(c, 2))
        for (int k = 0; k < 3; ++k) in[k] = gr16(A(c, 2) + 2 * (uint32_t)k);
    int called = 0;
    int ok = pick(in, A(c, 1), 0, 0, 0, out, &called);
    if (ok && A(c, 3)) write3(A(c, 3), out);
    R32(c, (uint32_t)ok);
}

static const struct bridge_def defs[] = {
    BFN("_Fix2SmallFract", b_Fix2SmallFract),
    BFN("_SmallFract2Fix", b_SmallFract2Fix),
    BFN("_CMY2RGB", b_CMY2RGB),
    BFN("_RGB2CMY", b_RGB2CMY),
    BFN("_HSL2RGB", b_HSL2RGB),
    BFN("_RGB2HSL", b_RGB2HSL),
    BFN("_HSV2RGB", b_HSV2RGB),
    BFN("_RGB2HSV", b_RGB2HSV),
    BFN("_PickColor", b_PickColor),
    BFN("_NPickColor", b_NPickColor),
    BFN("_GetColor", b_GetColor),
    BFN("_NewColorChangedUPP", bridge_upp_new),
    BFN("_NewNColorChangedUPP", bridge_upp_new),
    BFN("_NewUserEventUPP", bridge_upp_new),
    BFN("_DisposeColorChangedUPP", bridge_upp_dispose),
    BFN("_DisposeNColorChangedUPP", bridge_upp_dispose),
    BFN("_DisposeUserEventUPP", bridge_upp_dispose),
    BFN("_InvokeColorChangedUPP", bridge_upp_invoke2),
    BFN("_InvokeNColorChangedUPP", bridge_upp_invoke2),
    BFN("_InvokeUserEventUPP", bridge_upp_invoke1),
};

void bridge_color_picker_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
