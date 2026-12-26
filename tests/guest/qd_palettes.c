// sdk: 10.6
// The Palette Manager as 256-colour games use it: a palette attached to a window or a GWorld, activated, animated.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static RGBColor red = {0xffff, 0, 0}, green = {0, 0xffff, 0}, blue = {0, 0, 0xffff}, white = {0xffff, 0xffff, 0xffff},
                grey = {0x8080, 0x8080, 0x8080};

static void show(const char *label, PaletteHandle p)
{
    printf("%s:", label);
    if (!p) {
        printf(" none\n");
        return;
    }
    printf(" entries %d", (*p)->pmEntries);
    for (int i = 0; i < (*p)->pmEntries && i < 5; ++i) {
        RGBColor c = {1, 2, 3};
        short usage = -1, tolerance = -1;
        GetEntryColor(p, i, &c);
        GetEntryUsage(p, i, &usage, &tolerance);
        printf(" | %02x %02x %02x %x %x", c.red & 0xff, c.green & 0xff, c.blue & 0xff, usage, tolerance);
    }
    printf("\n");
}

static void fore(const char *label)
{
    RGBColor f = {1, 2, 3}, b = {1, 2, 3};
    GetForeColor(&f);
    GetBackColor(&b);
    printf("%s: fore %04x %04x %04x back %04x %04x %04x\n", label, f.red, f.green, f.blue, b.red, b.green, b.blue);
}

static void reset(void)
{
    RGBColor k = {0, 0, 0};
    RGBForeColor(&k);
    RGBBackColor(&white);
}

static CTabHandle table_of(const RGBColor *c, int n)
{
    CTabHandle t = (CTabHandle)NewHandleClear(sizeof(ColorTable) + (n - 1) * sizeof(ColorSpec));
    (*t)->ctSeed = GetCTSeed();
    (*t)->ctSize = n - 1;
    for (int i = 0; i < n; ++i) {
        (*t)->ctTable[i].value = i;
        (*t)->ctTable[i].rgb = c[i];
    }
    return t;
}

int main(void)
{
    InitPalettes();
    RGBColor list[4] = {red, green, blue, grey};
    CTabHandle colors = table_of(list, 4);
    PaletteHandle p = NewPalette(4, colors, pmTolerant, 0x1000);
    show("new", p);
    PaletteHandle more = NewPalette(6, colors, pmAnimated | pmExplicit, 0);
    show("more entries than colours", more);
    show("no colours", NewPalette(2, NULL, pmCourteous, 5));
    show("no entries", NewPalette(0, NULL, pmCourteous, 5));

    Rect r = {60, 60, 160, 260};
    WindowRef w = NULL, w2 = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w2);
    printf("window without one: %s\n", GetPalette(w) ? "a palette" : "none");
    printf("default: %s\n", GetPalette((WindowRef)-1) ? "a palette" : "none");
    SetPortWindowPort(w);
    reset();
    PmForeColor(1);
    PmBackColor(2);
    fore("no palette");
    printf("index without %d\n", (int)Entry2Index(1));

    SetPalette(w, p, true);
    printf("same %d other %d\n", GetPalette(w) == p, GetPalette(w2) != NULL);
    show("set with updates", GetPalette(w));
    SetPalette(w, p, false);
    show("set without", GetPalette(w));
    NSetPalette(w, p, pmBkUpdates);
    show("nset background", GetPalette(w));
    NSetPalette(w, p, pmAllUpdates);
    show("nset all", GetPalette(w));
    SetPaletteUpdates(p, pmFgUpdates);
    show("updates foreground", p);
    ActivatePalette(w);
    show("activated", GetPalette(w));
    ActivatePalette(NULL);

    reset();
    PmForeColor(0);
    PmBackColor(2);
    fore("entries 0 and 2");
    PmForeColor(3);
    fore("entry 3");
    PmForeColor(4);
    PmBackColor(-1);
    fore("out of range");

    AnimateEntry(w, 0, &white);
    show("animate a tolerant entry", p);
    SetEntryUsage(p, 1, pmAnimated, 0);
    AnimateEntry(w, 1, &white);
    show("animate an animated entry", p);
    AnimateEntry(w, 9, &white);
    AnimateEntry(w2, 0, &white);
    SetEntryUsage(p, 2, pmAnimated | pmExplicit, 0);
    AnimateEntry(w, 2, &grey);
    show("animated and explicit", p);
    ActivatePalette(w);
    reset();
    PmForeColor(1);
    fore("animated entry");

    RGBColor steps[4] = {{0x1111, 0x2222, 0x3333}, {0x4444, 0x5555, 0x6666}, {0x7777, 0x8888, 0x9999}, {0xaaaa, 0xbbbb, 0xcccc}};
    CTabHandle ramp = table_of(steps, 4);
    SetPalette(w2, more, true);
    AnimatePalette(w2, ramp, 1, 0, 2);
    show("animate from 1 to 0, two", more);
    AnimatePalette(w2, ramp, 0, 4, 5);
    show("past the end", more);
    printf("last %02x %02x\n", (*more)->pmInfo[4].ciRGB.blue & 0xff, (*more)->pmInfo[5].ciRGB.red & 0xff);
    CTab2Palette(colors, more, pmAnimated, 0);
    show("from a table", more);
    AnimatePalette(w2, ramp, 0, 1, 2);
    show("animate to 1, two", more);
    AnimatePalette(w2, ramp, 2, 0, 0);
    show("no entries", more);
    SetEntryUsage(more, 0, pmTolerant, 0);
    SetEntryUsage(more, 1, pmCourteous, 0);
    SetEntryUsage(more, 2, pmExplicit, 0);
    AnimatePalette(w2, ramp, 0, 0, 4);
    show("only one is animated", more);
    AnimatePalette(w, ramp, 0, 0, 4);
    show("the other window", p);

    SetPortWindowPort(w2);
    reset();
    PmForeColor(1);
    PmBackColor(0);
    fore("second window");
    SetPortWindowPort(w);
    PmForeColor(3);
    fore("first window");

    PaletteHandle d = NewPalette(2, colors, pmTolerant, 0);
    SetPalette((WindowRef)-1, d, true);
    printf("default is set %d, first window keeps its own %d\n", GetPalette((WindowRef)-1) == d, GetPalette(w) == p);
    SetPalette(w, NULL, false);
    printf("removed %d\n", GetPalette(w) == NULL);
    reset();
    PmForeColor(1);
    fore("falls back to the default");

    Rect gr = {0, 0, 8, 8};
    GWorldPtr g = NULL;
    NewGWorld(&g, 8, &gr, colors, NULL, 0);
    PixMapHandle pm = GetGWorldPixMap(g);
    LockPixels(pm);
    SetGWorld(g, NULL);
    unsigned char *at = (unsigned char *)GetPixBaseAddr(pm);
    PaletteHandle q = NewPalette(4, colors, pmTolerant, 0);
    SetPalette((WindowRef)-1, q, false);
    printf("index");
    for (int i = 0; i < 5; ++i) printf(" %d", (int)Entry2Index(i));
    printf("\n");
    reset();
    for (int i = 0; i < 4; ++i) {
        PmForeColor(i);
        MoveTo(i, 0);
        Line(0, 0);
    }
    printf("pixels %02x %02x %02x %02x\n", at[0], at[1], at[2], at[3]);
    for (int i = 0; i < 4; ++i) {
        SetEntryUsage(q, i, pmExplicit, 0);
        SetEntryColor(q, i, &list[3 - i]);
    }
    printf("explicit index");
    for (int i = 0; i < 5; ++i) printf(" %d", (int)Entry2Index(i));
    printf("\n");
    for (int i = 0; i < 4; ++i) {
        PmForeColor(3 - i);
        MoveTo(i, 1);
        Line(0, 0);
    }
    at += GetPixRowBytes(pm);
    printf("explicit pixels %02x %02x %02x %02x\n", at[0], at[1], at[2], at[3]);

    ColorSpec saved = {77, {1, 2, 3}};
    reset();
    PmForeColor(1);
    SaveFore(&saved);
    printf("saved %d %04x %04x %04x\n", saved.value, saved.rgb.red, saved.rgb.green, saved.rgb.blue);
    saved.value = 0;
    saved.rgb = green;
    RestoreFore(&saved);
    fore("restored 0");
    saved.value = 1;
    RestoreFore(&saved);
    fore("restored 1");
    PmForeColor(0);
    saved.value = 1;
    saved.rgb = blue;
    RestoreBack(&saved);
    fore("restored back 1");

    DisposePalette(q);
    RestoreDeviceClut(NULL);
    DisposeGWorld(g);
    DisposeWindow(w);
    DisposeWindow(w2);
    return 0;
}
