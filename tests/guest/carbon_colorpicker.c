// sdk: 10.6
// The colour picker headless: SmallFract and the colour model conversions, PickColor, NPickColor
// and GetColor answered through S32_PANEL_ANSWERS, which the runtime reads when each panel would be
// shown (docs/specs/carbon-text-browser.md, Phase 5, Correction 1). Expected results come from
// documentation:
// - Inside Macintosh Volume V, "The Color Picker Package" (V-171 to V-177): "The hue value for red
//   is 0; green is 21,845; blue is 43,690"; Figure 1, where RGB (57344, 40960, 8192) shows as hue
//   7281, saturation 56174, brightness 57344; "A SmallFract value is the fractional part of a Fixed
//   number, which is the low-order word"; GetColor returns true when the user clicks OK.
// - Color Picker Manager Reference (2004, 2009): "Note that CMY and RGB colors are complementary";
//   GetColor ("True if the user clicks the OK button; false if the user clicks the Cancel button",
//   outColor "set to the last color that the user picked"); PickColor ("returns true in the
//   newColorChosen field and the user's selected color in the theColor field").
// - ColorPicker.h (10.6): "The Color Picker on OS X uses the Cocoa NSColorPanel"; NColorPickerInfo
//   reserved "Must be 0"; the UPP calls are macros in C, so the test calls them through their
//   addresses.
// - Lion 10.7.5: Fix2SmallFract pins values above 0xFFFF and takes the low word of the others; the
//   HSV and HSL formulas in fixed point (lightness of pure colours 32767).
// - Decisions in the specification: the panel answer grammar (color:R,G,B with decimal or
//   0x components, ok, cancel; anything else and no answer cancel); the colour proc is called once
//   with the chosen colour; NPickColor with reserved set is paramErr.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int proc_calls;
static long proc_data;
static RGBColor proc_color;

static void color_proc(SInt32 userData, PMColor *newColor)
{
    proc_calls++;
    proc_data = userData;
    proc_color.red = newColor->color.rgb.red;
    proc_color.green = newColor->color.rgb.green;
    proc_color.blue = newColor->color.rgb.blue;
}

static void ncolor_proc(SRefCon userData, NPMColor *newColor)
{
    proc_calls++;
    proc_data = (long)userData;
    proc_color.red = newColor->color.rgb.red;
    proc_color.green = newColor->color.rgb.green;
    proc_color.blue = newColor->color.rgb.blue;
}

static Boolean event_proc(EventRecord *event)
{
    return event && event->what == nullEvent;
}

static void hsv(const char *label, unsigned short r, unsigned short g, unsigned short b)
{
    RGBColor c = {r, g, b};
    HSVColor h = {1, 1, 1};
    RGB2HSV(&c, &h);
    printf("%s %u %u %u\n", label, h.hue, h.saturation, h.value);
}

static void hsl(const char *label, unsigned short r, unsigned short g, unsigned short b)
{
    RGBColor c = {r, g, b};
    HSLColor h = {1, 1, 1};
    RGB2HSL(&c, &h);
    printf("%s %u %u %u\n", label, h.hue, h.saturation, h.lightness);
}

static void from_hsv(const char *label, unsigned short hue, unsigned short s, unsigned short v)
{
    HSVColor h = {hue, s, v};
    RGBColor c = {1, 1, 1};
    HSV2RGB(&h, &c);
    printf("%s %u %u %u\n", label, c.red, c.green, c.blue);
}

static void from_hsl(const char *label, unsigned short hue, unsigned short s, unsigned short l)
{
    HSLColor h = {hue, s, l};
    RGBColor c = {1, 1, 1};
    HSL2RGB(&h, &c);
    printf("%s %u %u %u\n", label, c.red, c.green, c.blue);
}

static OSErr pick(const char *answer, ColorPickerInfo *info)
{
    if (answer)
        setenv("S32_PANEL_ANSWERS", answer, 1);
    else
        unsetenv("S32_PANEL_ANSWERS");
    memset(info, 0, sizeof(*info));
    info->theColor.color.rgb.red = 100;
    info->theColor.color.rgb.green = 200;
    info->theColor.color.rgb.blue = 300;
    info->colorProc = (ColorChangedUPP)color_proc;
    info->colorProcData = 77;
    info->newColorChosen = true;
    proc_calls = 0;
    proc_data = 0;
    memset(&proc_color, 0, sizeof(proc_color));
    return PickColor(info);
}

static void print_pick(const char *label, OSErr e, const ColorPickerInfo *info)
{
    printf("%s %d chosen %d color %u %u %u proc %d %ld %u %u %u\n", label, (int)e, info->newColorChosen,
           info->theColor.color.rgb.red, info->theColor.color.rgb.green, info->theColor.color.rgb.blue, proc_calls,
           proc_data, proc_color.red, proc_color.green, proc_color.blue);
}

int main(void)
{
    unsetenv("S32_PANEL_ANSWERS");
    printf("fix2small %04x %04x %04x %04x\n", Fix2SmallFract(0x8000), Fix2SmallFract(0), Fix2SmallFract(0x10000),
           Fix2SmallFract(-1));
    printf("small2fix %08lx %08lx\n", (unsigned long)SmallFract2Fix(0xFFFF), (unsigned long)SmallFract2Fix(0x1234));

    RGBColor rgb = {65535, 0, 4096};
    CMYColor cmy = {1, 1, 1};
    RGB2CMY(&rgb, &cmy);
    RGBColor back = {1, 1, 1};
    CMY2RGB(&cmy, &back);
    printf("cmy %u %u %u back %u %u %u\n", cmy.cyan, cmy.magenta, cmy.yellow, back.red, back.green, back.blue);

    hsv("hsv red", 65535, 0, 0);
    hsv("hsv green", 0, 65535, 0);
    hsv("hsv blue", 0, 0, 65535);
    hsv("hsv figure", 57344, 40960, 8192);
    hsv("hsv black", 0, 0, 0);
    hsv("hsv gray", 32768, 32768, 32768);
    from_hsv("rgb red", 0, 65535, 65535);
    from_hsv("rgb green", 21845, 65535, 65535);
    from_hsv("rgb blue", 43690, 65535, 65535);
    from_hsv("rgb gray", 12345, 0, 40000);
    hsl("hsl red", 65535, 0, 0);
    hsl("hsl blue", 0, 0, 65535);
    hsl("hsl white", 65535, 65535, 65535);
    hsl("hsl gray", 30000, 30000, 30000);
    hsl("hsl black", 0, 0, 0);
    from_hsl("rgb from hsl gray", 9999, 0, 30000);
    from_hsl("rgb from hsl white", 0, 65535, 65535);
    from_hsl("rgb from hsl black", 0, 65535, 0);

    ColorPickerInfo info;
    OSErr e = pick("color:1000,2000,3000", &info);
    print_pick("pick color", e, &info);
    e = pick("cancel", &info);
    print_pick("pick cancel", e, &info);
    e = pick(NULL, &info);
    print_pick("pick none", e, &info);
    e = pick("ok", &info);
    print_pick("pick ok", e, &info);
    e = pick("color:0xffff,0,0x8000", &info);
    print_pick("pick hex", e, &info);
    e = pick("/tmp/not-a-color", &info);
    print_pick("pick path", e, &info);
    e = pick("color:1,2,3;cancel", &info);
    print_pick("pick first", e, &info);
    const char *left = getenv("S32_PANEL_ANSWERS");
    printf("pick left %s\n", left && left[0] ? left : "(none)");
    printf("pick null %d\n", (int)PickColor(NULL));

    NColorPickerInfo n;
    memset(&n, 0, sizeof(n));
    n.reserved = 1;
    setenv("S32_PANEL_ANSWERS", "color:5,6,7", 1);
    printf("npick reserved %d", (int)NPickColor(&n));
    n.reserved = 0;
    n.theColor.color.rgb.red = 9;
    n.colorProc = (NColorChangedUPP)ncolor_proc;
    n.colorProcData = 88;
    proc_calls = 0;
    e = NPickColor(&n);
    printf(" npick %d chosen %d color %u %u %u proc %d %ld\n", (int)e, n.newColorChosen, n.theColor.color.rgb.red,
           n.theColor.color.rgb.green, n.theColor.color.rgb.blue, proc_calls, proc_data);

    RGBColor in = {10, 20, 30}, out = {1, 2, 3};
    Point where = {0, 0};
    setenv("S32_PANEL_ANSWERS", "color:4000,5000,6000", 1);
    Boolean ok = GetColor(where, (ConstStr255Param)"\005Color", &in, &out);
    printf("getcolor ok %d color %u %u %u\n", ok, out.red, out.green, out.blue);
    out.red = 1;
    out.green = 2;
    out.blue = 3;
    setenv("S32_PANEL_ANSWERS", "cancel", 1);
    ok = GetColor(where, (ConstStr255Param)"\005Color", &in, &out);
    printf("getcolor cancel %d color %u %u %u\n", ok, out.red, out.green, out.blue);
    setenv("S32_PANEL_ANSWERS", "ok", 1);
    ok = GetColor(where, (ConstStr255Param)"\005Color", &in, &out);
    printf("getcolor input %d color %u %u %u\n", ok, out.red, out.green, out.blue);

    printf("upp %d %d %d\n", (NewColorChangedUPP)(color_proc) == color_proc,
           (NewUserEventUPP)(event_proc) == event_proc, (NewNColorChangedUPP)(ncolor_proc) == ncolor_proc);
    EventRecord ev;
    memset(&ev, 0, sizeof(ev));
    ev.what = nullEvent;
    printf("invoke %d", (InvokeUserEventUPP)(&ev, event_proc) ? 1 : 0);
    PMColor pm;
    memset(&pm, 0, sizeof(pm));
    pm.color.rgb.red = 42;
    proc_calls = 0;
    (InvokeColorChangedUPP)(5, &pm, color_proc);
    printf(" color proc %d %ld %u\n", proc_calls, proc_data, proc_color.red);
    (DisposeColorChangedUPP)(color_proc);
    (DisposeUserEventUPP)(event_proc);
    left = getenv("S32_PANEL_ANSWERS");
    printf("answers left %s\n", left && left[0] ? left : "(none)");
    return 0;
}
