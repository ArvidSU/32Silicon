// sdk: 10.6
/* Icons read from resources: 'ICON', 'cicn', 'SICN', icon families by resource ID, icon suites from
   resources, regions and hit tests by ID, and IconRefs registered from or overridden by a resource
   file. docs/specs/icons.md, Phases 1 to 3. Expected output written from the documentation:
   - Inside Macintosh: More Macintosh Toolbox (1993), ch. 5: GetIcon (NIL when missing), PlotIcon
     ("uses the QuickDraw procedure CopyBits with the srcCopy transfer mode"), PlotIconHandle,
     GetCIcon and the CIcon record (iconMaskData holds "the icon's mask data followed by the icon's
     bitmap data"), PlotCIcon (draws "Only pixels with 1s in corresponding positions in the iconMask
     field", "uses the bounds field of iconPMap as the source rectangle", stretches to fit),
     PlotCIconHandle ("doesn't honor the current foreground and background colors"), PlotSICNHandle
     (one member, or two "the second of which is a mask for the first"), GetIconSuite (the selector,
     resource handles), DisposeIconSuite (does not release resource handles), PlotIconID (the member
     for the rectangle and depth; resNotFound, noMaskFoundErr), IconIDToRgn, PtInIconID, RectInIconID.
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 4: the 'cicn' resource (pixel map, mask
     bitmap, bitmap, mask data, bitmap data, colour table, pixel data); srcCopy colorizing
     (d = f(1-s) + b s) in ch. 4 Table 4-1.
   - Icon Services and Utilities Reference deprecation appendix: RegisterIconRefFromResource
     ("This value must be non-zero"; "Icon Services searches 'icns' resources before searching other
     icon resources"), OverrideIconRefFromResource, RemoveIconRefOverride; noSuchIconErr -2581.
   - Decisions in docs/specs/icons.md: the CIcon handle size (sizeof(CIcon) - 2 + mask and bitmap
     data), a 128-byte 'ICON' drawn with a full mask by PlotIconHandle, noMaskFoundErr for shorter
     handles, paramErr for NULL handles, resNotFound when an ID names no family member, regions
     emptied on failure, files the Resource Manager already has open staying open. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include "../qd_check.h"

static void row(const char *label, GWorldPtr gw, int y, int x0, int w)
{
    printf("%s ", label);
    for (int x = x0; x < x0 + w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static unsigned pixel_index(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int depth = (*pm)->pixelSize;
    unsigned char *line = (unsigned char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm);
    int bit = x * depth;
    return (line[bit / 8] >> (8 - depth - bit % 8)) & ((1u << depth) - 1);
}

static void fill_indexed(GWorldPtr gw, int value)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int h = (*pm)->bounds.bottom - (*pm)->bounds.top;
    for (int y = 0; y < h; ++y) memset((char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm), value, GetPixRowBytes(pm));
}

static int same_rgb(GWorldPtr gw, int x, int y, RGBColor c)
{
    unsigned char *p = qd_pixel(gw, x, y);
    return p[1] == c.red >> 8 && p[2] == c.green >> 8 && p[3] == c.blue >> 8;
}

static OSErr plot_ref(GWorldPtr gw, IconRef ref)
{
    Rect r = {0, 0, 32, 32};
    SetGWorld(gw, NULL);
    qd_fill(gw, 0x00FF00);
    return PlotIconRef(&r, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, ref);
}

int main(void)
{
    GWorldPtr big = qd_world(32, 32, 32), small = qd_world(8, 8, 32), sixteen = qd_world(16, 16, 32);
    GWorldPtr eight = qd_world(32, 32, 8), four = qd_world(32, 32, 4), one = qd_world(32, 32, 1);
    if (!big || !small || !sixteen || !eight || !four || !one) {
        printf("no gworld\n");
        return 0;
    }
    Rect r32 = {0, 0, 32, 32}, r16 = {0, 0, 16, 16};

    Handle icon = GetIcon(129);
    printf("icon %d size %ld missing %d\n", icon != NULL, icon ? (long)GetHandleSize(icon) : 0L, GetIcon(999) == NULL);
    SetGWorld(big, NULL);
    qd_fill(big, 0x00FF00);
    qd_fore(0xFFFF, 0, 0);
    if (icon) PlotIcon(&r32, icon);
    row("plot icon  2", big, 2, 0, 32);
    row("plot icon 20", big, 20, 0, 32);
    qd_fill(big, 0x00FF00);
    printf("plot icon handle %d\n", icon ? PlotIconHandle(&r32, kAlignNone, kTransformNone, icon) : -1);
    qd_fore(0, 0, 0);
    row("handle  2", big, 2, 0, 32);
    Handle tiny = NewHandleClear(64);
    printf("handle short %d null %d\n", PlotIconHandle(&r32, kAlignNone, kTransformNone, tiny),
           PlotIconHandle(&r32, kAlignNone, kTransformNone, NULL));

    CIconHandle cicn = GetCIcon(130);
    printf("cicn %d size %ld missing %d\n", cicn != NULL, cicn ? (long)GetHandleSize((Handle)cicn) : 0L, GetCIcon(999) == NULL);
    CIcon zero_icon;
    memset(&zero_icon, 0, sizeof(zero_icon));
    {
        CIconPtr p = cicn ? *cicn : &zero_icon;
        printf("cicn bounds %d %d %d %d row bytes %d depth %d mask %d bitmap %d data %ld\n", p->iconPMap.bounds.top,
               p->iconPMap.bounds.left, p->iconPMap.bounds.bottom, p->iconPMap.bounds.right, p->iconPMap.rowBytes & 0x3FFF,
               p->iconPMap.pixelSize, p->iconMask.rowBytes, p->iconBMap.rowBytes,
               p->iconData ? (long)GetHandleSize(p->iconData) : 0L);
        CTabHandle t = p->iconPMap.pmTable;
        const unsigned char *m = (const unsigned char *)p->iconMaskData;
        printf("cicn table %d red %04x %04x %04x mask data %02x %02x\n", t ? (*t)->ctSize : -1,
               t ? (*t)->ctTable[1].rgb.red : 0, t ? (*t)->ctTable[1].rgb.green : 0, t ? (*t)->ctTable[1].rgb.blue : 0,
               m[0], m[1]);
    }
    SetGWorld(small, NULL);
    Rect at = {2, 2, 6, 6}, all = {0, 0, 8, 8};
    qd_fill(small, 0x00FF00);
    if (cicn) PlotCIcon(&at, cicn);
    printf("plot cicn\n");
    for (int y = 2; y < 6; ++y) {
        char label[16];
        snprintf(label, sizeof(label), "cicn %d", y);
        row(label, small, y, 2, 4);
    }
    qd_fill(small, 0x00FF00);
    qd_fore(0, 0, 0xFFFF);
    if (cicn) PlotCIcon(&at, cicn);
    printf("cicn colours\n");
    row("coloured 2", small, 2, 2, 4);
    row("coloured 4", small, 4, 2, 4);
    qd_fill(small, 0x00FF00);
    printf("cicn handle %d\n", cicn ? PlotCIconHandle(&at, kAlignNone, kTransformNone, cicn) : -1);
    row("handle colours 2", small, 2, 2, 4);
    qd_fore(0, 0, 0);
    qd_fill(small, 0x00FF00);
    printf("cicn doubled %d\n", cicn ? PlotCIconHandle(&all, kAlignNone, kTransformNone, cicn) : -1);
    row("doubled 0", small, 0, 0, 8);
    row("doubled 7", small, 7, 0, 8);
    printf("cicn null %d\n", PlotCIconHandle(&at, kAlignNone, kTransformNone, NULL));
    if (cicn) DisposeCIcon(cicn);

    Handle sicn = GetResource('SICN', 131);
    SetGWorld(sixteen, NULL);
    qd_fill(sixteen, 0x00FF00);
    printf("sicn %d\n", sicn ? PlotSICNHandle(&r16, kAlignNone, kTransformNone, sicn) : -1);
    row("sicn 1", sixteen, 1, 0, 16);
    row("sicn 10", sixteen, 10, 0, 16);
    row("sicn 14", sixteen, 14, 0, 16);

    IconSuiteRef suite = NULL;
    OSErr err = GetIconSuite(&suite, 128, kSelectorAllAvailableData);
    Handle icn = NULL, ics8 = NULL, icm = (Handle)1;
    GetIconFromSuite(&icn, suite, 'ICN#');
    GetIconFromSuite(&ics8, suite, 'ics8');
    OSErr no_mini = GetIconFromSuite(&icm, suite, 'icm#');
    printf("suite %d ICN# %d resource %d ics8 %d icm# %d\n", err, icn != NULL, icn ? (HGetState(icn) & 0x20) != 0 : 0,
           ics8 != NULL, no_mini);
    IconSuiteRef large = NULL;
    err = GetIconSuite(&large, 128, kSelectorLarge1Bit);
    Handle l8 = (Handle)1;
    printf("suite large1 %d icl8 %d\n", err, GetIconFromSuite(&l8, large, 'icl8'));
    IconSuiteRef missing = NULL;
    err = GetIconSuite(&missing, 999, kSelectorAllAvailableData);
    SetGWorld(big, NULL);
    printf("suite missing %d plot %d\n", err, PlotIconSuite(&r32, kAlignNone, kTransformNone, missing));
    err = DisposeIconSuite(suite, true);
    Handle again = GetResource('ICN#', 128);
    printf("dispose %d resource kept %ld\n", err, again ? (long)GetHandleSize(again) : 0L);

    CTabHandle table = GetCTable(8);
    RGBColor e23 = {0, 0, 0}, e47 = {0, 0, 0};
    if (table) e23 = (*table)->ctTable[0x23].rgb, e47 = (*table)->ctTable[0x47].rgb;
    qd_fill(big, 0x00FF00);
    err = PlotIconID(&r32, kAlignNone, kTransformNone, 128);
    printf("plot id %d icl8 %d\n", err, same_rgb(big, 2, 2, e23));
    qd_fill(big, 0x00FF00);
    err = PlotIconID(&r16, kAlignNone, kTransformNone, 128);
    printf("plot id small %d ics8 %d\n", err, same_rgb(big, 2, 2, e47));
    SetGWorld(eight, NULL);
    fill_indexed(eight, 0);
    err = PlotIconID(&r32, kAlignNone, kTransformNone, 128);
    printf("plot id 8-bit %d index %u\n", err, pixel_index(eight, 2, 2));
    SetGWorld(four, NULL);
    fill_indexed(four, 0);
    err = PlotIconID(&r32, kAlignNone, kTransformNone, 128);
    printf("plot id 4-bit %d index %u\n", err, pixel_index(four, 2, 2));
    SetGWorld(one, NULL);
    fill_indexed(one, 0);
    err = PlotIconID(&r32, kAlignNone, kTransformNone, 128);
    printf("plot id 1-bit %d bit %u\n", err, pixel_index(one, 2, 2));
    SetGWorld(big, NULL);
    printf("plot id no mask %d\n", PlotIconID(&r32, kAlignNone, kTransformNone, 140));
    printf("plot id missing %d\n", PlotIconID(&r32, kAlignNone, kTransformNone, 999));

    RgnHandle rgn = NewRgn();
    Rect b = {0, 0, 0, 0};
    err = IconIDToRgn(rgn, &r32, kAlignNone, 128);
    GetRegionBounds(rgn, &b);
    printf("id region %d bounds %d %d %d %d\n", err, b.top, b.left, b.bottom, b.right);
    err = IconIDToRgn(rgn, &r16, kAlignNone, 128);
    GetRegionBounds(rgn, &b);
    printf("id region small %d bounds %d %d %d %d\n", err, b.top, b.left, b.bottom, b.right);
    SetRectRgn(rgn, 1, 1, 4, 4);
    err = IconIDToRgn(rgn, &r32, kAlignNone, 999);
    printf("id region missing %d empty %d\n", err, EmptyRgn(rgn));
    Point in = {2, 2}, out = {2, 20};
    printf("pt id %d %d\n", PtInIconID(in, &r32, kAlignNone, 133), PtInIconID(out, &r32, kAlignNone, 133));
    Rect hit = {10, 10, 20, 20}, miss = {16, 16, 30, 30};
    printf("rect id %d %d\n", RectInIconID(&hit, &r32, kAlignNone, 133), RectInIconID(&miss, &r32, kAlignNone, 133));

    FSSpec spec;
    memset(&spec, 0, sizeof(spec));
    char path[1024] = "";
    CFURLRef url = CFBundleCopyResourceURL(CFBundleGetMainBundle(), CFSTR("app_icons_resources"), CFSTR("rsrc"), NULL);
    FSRef ref;
    err = url && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof(path)) ? noErr : fnfErr;
    err = err ? err : FSPathMakeRef((const UInt8 *)path, &ref, NULL);
    err = err ? err : FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    printf("spec %d\n", err);
    IconRef registered = NULL;
    err = RegisterIconRefFromResource('S32T', 'res1', &spec, 132, &registered);
    printf("register resource %d valid %d\n", err, IsValidIconRef(registered));
    plot_ref(big, registered);
    row("icns preferred  2", big, 2, 0, 20);
    IconRef zero = (IconRef)1, none = (IconRef)1;
    printf("register zero id %d\n", RegisterIconRefFromResource('S32T', 'res2', &spec, 0, &zero));
    printf("register missing %d\n", RegisterIconRefFromResource('S32T', 'res3', &spec, 999, &none));
    printf("override %d\n", OverrideIconRefFromResource(registered, &spec, 133));
    plot_ref(big, registered);
    row("overridden  2", big, 2, 0, 20);
    printf("remove override %d\n", RemoveIconRefOverride(registered));
    plot_ref(big, registered);
    row("restored  2", big, 2, 0, 20);
    Handle still = GetIcon(129);
    printf("resources still open %d\n", still != NULL);
    UnregisterIconRef('S32T', 'res1');
    ReleaseIconRef(registered);
    printf("done\n");
    return 0;
}
