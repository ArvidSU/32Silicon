// sdk: 10.6
// ColorSync colour worlds: NCWNewColorWorld, CMGetCWInfo, CWMatchColors, CWCheckColors,
// CWMatchBitmap, CWCheckBitmap, CWConcatColorWorld, CWMatchPixMap and
// CGColorSpaceCreateWithPlatformColorSpace on a CMProfileRef. The two test profiles share
// their colorant matrix and white point and differ only in their curves (gamma 1.0 and 2.0),
// so a match from the first to the second takes each component to its square root
// (ICC.1:2001-04, the matrix/TRC model). Expected results come from the ColorSync Manager
// Reference (NCWNewColorWorld with NULL for the system profile; CMGetCWInfo's cmmCount;
// CWMatchColors in place; CWCheckColors' zeroed bit buffer, leftmost bit first; CWMatchBitmap
// in place with a NULL destination, cmInvalidColorSpace when a bitmap's space does not match
// its profile; CWCheckBitmap's cmGamutResult1Space result; CWConcatColorWorld's
// CMConcatProfileSet; "CWMatchPixMap ... the source and destination profiles' data color
// spaces must be RGB"), Technical Note TN2035 (only the Apple CMM on Mac OS X 10.4 and later),
// and CGColorSpace.h ("For MacOS X, ref should be a CMProfileRef"). Results are compared within
// the tolerance docs/specs/colorsync.md gives (Phase 2).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "colorsync_check.h"

static CMProfileRef open_profile(const char *name, unsigned long model, double gamma)
{
    unsigned long size = 0;
    CMProfileLocation loc;
    CMProfileRef prof = NULL;
    memset(&loc, 0, sizeof(loc));
    loc.locType = cmPtrBasedProfile;
    loc.u.ptrLoc.p = (Ptr)cs_profile(name, 'S32t', model, gamma, &size);
    return CMOpenProfile(&prof, &loc) == noErr ? prof : NULL;
}

static const char *near_ok(long v, long want, long tol)
{
    return cs_near(v, want, tol) ? "ok" : "wrong";
}

int main(void)
{
    CMProfileRef linear = open_profile("SCP Linear", 'lin1', 1.0), square = open_profile("SCP Square", 'gam2', 2.0);
    printf("profiles: %s\n", linear && square ? "opened" : "missing");
    CMWorldRef cw = NULL;
    CMError e = NCWNewColorWorld(&cw, linear, square);
    printf("color world: %ld %s\n", (long)e, cw ? "made" : "none");
    CMCWInfoRecord info;
    memset(&info, 0, sizeof(info));
    e = cw ? CMGetCWInfo(cw, &info) : -1;
    unsigned long cmm = info.cmmCount ? (unsigned long)info.cmmInfo[0].CMMType : 0;
    printf("color world info: %ld %lu CMM '%c%c%c%c'\n", (long)e, (unsigned long)info.cmmCount, (char)(cmm >> 24),
           (char)(cmm >> 16), (char)(cmm >> 8), (char)cmm);

    CMColor colors[3];
    memset(colors, 0, sizeof(colors));
    colors[0].rgb.red = colors[0].rgb.green = colors[0].rgb.blue = 16384;
    colors[1].rgb.red = colors[1].rgb.green = colors[1].rgb.blue = 65535;
    e = cw ? CWMatchColors(cw, colors, 3) : -1;
    printf("match colors: %ld grey %s white %s black %s\n", (long)e, near_ok(colors[0].rgb.green, 32768, 512),
           near_ok(colors[1].rgb.green, 65535, 256), near_ok(colors[2].rgb.green, 0, 256));
    UInt8 bits[1] = {0};
    e = cw ? CWCheckColors(cw, colors, 3, bits) : -1;
    printf("check colors: %ld bits %02x\n", (long)e, bits[0]);

    unsigned char rgb[6] = {64, 64, 64, 255, 0, 0};
    CMBitmap bm = {(char *)rgb, 2, 1, 6, 24, cmRGB24Space, 0, 0};
    e = cw ? CWMatchBitmap(cw, &bm, NULL, NULL, NULL) : -1;
    printf("match bitmap in place: %ld grey %s red %s %s %s\n", (long)e, near_ok(rgb[1], 128, 3), near_ok(rgb[3], 255, 3),
           near_ok(rgb[4], 0, 3), near_ok(rgb[5], 0, 3));
    unsigned char src[3] = {64, 64, 64}, wide[8];
    memset(wide, 0xee, sizeof(wide));
    CMBitmap in = {(char *)src, 1, 1, 3, 24, cmRGB24Space, 0, 0};
    CMBitmap out = {(char *)wide, 1, 1, 4, 32, cmARGB32Space, 0, 0};
    e = cw ? CWMatchBitmap(cw, &in, NULL, NULL, &out) : -1;
    printf("match bitmap to ARGB: %ld grey %s\n", (long)e, near_ok(wide[2], 128, 3));
    unsigned char cmyk[4] = {0};
    CMBitmap wrong = {(char *)cmyk, 1, 1, 4, 32, cmCMYK32Space, 0, 0};
    e = cw ? CWMatchBitmap(cw, &wrong, NULL, NULL, NULL) : -1;
    printf("bitmap in the wrong space: %ld\n", (long)e);
    unsigned char flags[4] = {0};
    CMBitmap result = {(char *)flags, 2, 1, 4, 1, cmGamutResult1Space, 0, 0};
    rgb[0] = rgb[1] = rgb[2] = 64;
    e = cw ? CWCheckBitmap(cw, &bm, NULL, NULL, &result) : -1;
    printf("check bitmap: %ld bits %02x\n", (long)e, flags[0]);

    Rect r;
    SetRect(&r, 0, 0, 2, 2);
    GWorldPtr gw = NULL;
    NewGWorld(&gw, 32, &r, NULL, NULL, 0);
    PixMapHandle pm = gw ? GetGWorldPixMap(gw) : NULL;
    if (pm) {
        LockPixels(pm);
        unsigned char *p = (unsigned char *)GetPixBaseAddr(pm);
        p[0] = 0xff, p[1] = 64, p[2] = 64, p[3] = 64;
        e = cw ? CWMatchPixMap(cw, *pm, NULL, NULL) : -1;
        printf("match pixmap: %ld grey %s alpha %02x\n", (long)e, near_ok(p[2], 128, 3), p[0]);
        UnlockPixels(pm);
    }

    CMConcatProfileSet *set = calloc(1, sizeof(CMConcatProfileSet) + sizeof(CMProfileRef));
    set->keyIndex = 0;
    set->count = 2;
    set->profileSet[0] = linear;
    set->profileSet[1] = square;
    CMWorldRef cw2 = NULL;
    e = CWConcatColorWorld(&cw2, set);
    memset(colors, 0, sizeof(colors));
    colors[0].rgb.red = colors[0].rgb.green = colors[0].rgb.blue = 16384;
    if (cw2) CWMatchColors(cw2, colors, 1);
    printf("concatenated world: %ld grey %s\n", (long)e, near_ok(colors[0].rgb.green, 32768, 512));
    if (cw2) CWDisposeColorWorld(cw2);
    set->count = 0;
    cw2 = NULL;
    e = CWConcatColorWorld(&cw2, set);
    printf("concatenate nothing: %ld\n", (long)e);
    CMWorldRef sys = NULL;
    e = NCWNewColorWorld(&sys, NULL, NULL);
    printf("system to system world: %ld %s\n", (long)e, sys ? "made" : "none");
    if (sys) CWDisposeColorWorld(sys);
    if (cw) CWDisposeColorWorld(cw);

    CGColorSpaceRef space = linear ? CGColorSpaceCreateWithPlatformColorSpace(linear) : NULL;
    printf("platform colour space: %d components\n", space ? (int)CGColorSpaceGetNumberOfComponents(space) : 0);
    if (space) CGColorSpaceRelease(space);
    if (linear) CMCloseProfile(linear);
    if (square) CMCloseProfile(square);
    return 0;
}
