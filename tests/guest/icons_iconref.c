// sdk: 10.6
/* Icon Services: IconRefs, their registry and reference counts, drawing into QuickDraw ports and
   Core Graphics contexts, hit testing, composites, overrides, variants, data queries, files and
   folders, system icons and the compatibility calls. docs/specs/icons.md, Phase 3. Expected output
   written from the documentation:
   - IconsCore.h and Icons.h (10.6 SDK): GetIconRefOwners ("A valid IconRef always has at least one
     owner"), AcquireIconRef/ReleaseIconRef, RegisterIconRefFromIconFamily ("increments the reference
     count"), RegisterIconRefFromIconFile ("If the creator is kSystemIconsCreator and the iconType is
     0, a new IconRef is always returned. Otherwise, if the creator and type have already been
     registered, the previously registered IconRef is returned"), GetIconRef ("for a registered
     icon"), UnregisterIconRef ("If some clients are using this iconRef, then the IconRef will be
     removed when the last user calls ReleaseIconRef"), IsIconRefComposite ("If it isn't a composite,
     backgroundIconRef and foreGroundIconRef will be 0"), GetIconRefVariant (an icon ref "which may
     be the same as the input icon ref" and a transform), GetIconRefFromTypeInfo ("Returns generic
     document icon in case if all parameters are zeroes"), IconRefContainsCGPoint,
     IconRefIntersectsCGRect, IconRefToHIShape, the PlotIconRefFlags.
   - Icon Services and Utilities Reference (2007) and its deprecation appendix: invalidIconRefErr
     (-2580) for "Any subsequent attempt to use the IconRef"; PlotIconRef "similar to ...
     PlotIconSuite"; PtInIconRef, RectInIconRef and IconRefToRgn use "the icon's black-and-white
     mask"; FlushIconRefs and FlushIconRefsByVolume "do nothing in Mac OS X"; GetIconSizesFromIconRef;
     SetCustomIconsEnabled/GetCustomIconsEnabled.
   - Obtaining and Using Icons With Icon Services (2003): "Two or more files that have the same file
     type and creator and do not provide custom icons will use the same IconRef".
   - Decisions in docs/specs/icons.md: IconRefs are the runtime's records; the registry holds one
     reference; the system and file icons come from the host; IconRefContainsCGPoint puts the icon's
     top row at the rectangle's maximum y, IconRefIntersectsCGRect and IconRefToHIShape at its minimum
     y, as the host's own calls do; PlotIconRefInContext draws upright in
     flipped and unflipped contexts; variants and composite parts are returned without a reference;
     the transforms of open and drop variants without their own data; invalidComponentID for an
     invalid component; nsvErr for an unknown volume. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include "qd_check.h"

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v;
}

/* An 'icns' family holding one 'ICN#'; `quadrant` gives the black 8 x 8 square inside the top-left
   16 x 16 mask, otherwise a black square filling the whole 32 x 32 mask. */
static Handle family(int quadrant, size_t extra)
{
    Handle h = NewHandleClear((Size)(8 + 8 + 256 + extra));
    unsigned char *p = (unsigned char *)*h;
    memcpy(p, "icns", 4);
    put32(p + 4, 8 + 8 + 256);
    memcpy(p + 8, "ICN#", 4);
    put32(p + 12, 8 + 256);
    for (int row = 0; row < 32; ++row) {
        if (quadrant) {
            if (row < 8) p[16 + row * 4] = 0xFF;
            if (row < 16) p[16 + 128 + row * 4] = p[16 + 128 + row * 4 + 1] = 0xFF;
        } else {
            memset(p + 16 + row * 4, 0xFF, 4);
            memset(p + 16 + 128 + row * 4, 0xFF, 4);
        }
    }
    return h;
}

static unsigned owners(IconRef r)
{
    UInt16 n = 0;
    OSErr err = GetIconRefOwners(r, &n);
    return err ? 0xFFFFu : n;
}

static void row(const char *label, GWorldPtr gw, int y, int x0, int w)
{
    printf("%s ", label);
    for (int x = x0; x < x0 + w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static OSErr plot(GWorldPtr gw, IconRef ref, short transform)
{
    Rect r = {0, 0, 32, 32};
    SetGWorld(gw, NULL);
    qd_fill(gw, 0x00FF00);
    return PlotIconRef(&r, kAlignNone, transform, kIconServicesNormalUsageFlag, ref);
}

static void elements(const char *label, Handle f)
{
    printf("%s elements:", label);
    if (f && *f) {
        const unsigned char *p = (const unsigned char *)*f;
        unsigned long total = be32(p + 4), at = 8;
        while (at + 8 <= total && at + 8 <= (unsigned long)GetHandleSize(f)) {
            unsigned long size = be32(p + at + 4);
            printf(" %c%c%c%c", p[at], p[at + 1], p[at + 2], p[at + 3]);
            if (size < 8) break;
            at += size;
        }
    }
    printf("\n");
}

static CGContextRef context(unsigned char *pixels, int flipped)
{
    memset(pixels, 0, 32 * 32 * 4);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(pixels, 32, 32, 8, 128, space, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    if (c && flipped) {
        CGContextTranslateCTM(c, 0, 32);
        CGContextScaleCTM(c, 1, -1);
    }
    return c;
}

static void rgba(const char *label, const unsigned char *pixels, int x, int y)
{
    const unsigned char *p = pixels + 4 * (32 * y + x);
    printf("%s %02x%02x%02x/%02x\n", label, p[0], p[1], p[2], p[3]);
}

static int spec_in_tmp(const char *name, FSSpec *spec, char *path, long *dir_id, short *volume)
{
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    FSRef dir;
    FSCatalogInfo info;
    snprintf(path, 1024, "%s%s%s", tmp, tmp[strlen(tmp) - 1] == '/' ? "" : "/", name);
    if (FSPathMakeRef((const UInt8 *)tmp, &dir, NULL)) return -1;
    if (FSGetCatalogInfo(&dir, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, NULL, NULL)) return -1;
    if (dir_id) *dir_id = (long)info.nodeID;
    if (volume) *volume = info.volume;
    Str255 pname;
    pname[0] = (unsigned char)strlen(name);
    memcpy(pname + 1, name, pname[0]);
    return FSMakeFSSpec(info.volume, (long)info.nodeID, pname, spec);
}

int main(void)
{
    GWorldPtr gw = qd_world(32, 32, 32), gw2 = qd_world(32, 32, 32);
    if (!gw || !gw2) {
        printf("no gworld\n");
        return 0;
    }
    Handle fam = family(1, 0), square = family(0, 0);

    IconRef ref = NULL, again = NULL, found = NULL;
    OSErr err = RegisterIconRefFromIconFamily('S32T', 'fam1', (IconFamilyHandle)fam, &ref);
    printf("register %d valid %d owners %u\n", err, IsValidIconRef(ref), owners(ref));
    err = RegisterIconRefFromIconFamily('S32T', 'fam1', (IconFamilyHandle)square, &again);
    printf("register again %d same %d owners %u\n", err, again == ref, owners(ref));
    err = GetIconRef(kOnSystemDisk, 'S32T', 'fam1', &found);
    printf("get registered %d same %d owners %u\n", err, found == ref, owners(ref));
    ReleaseIconRef(again);
    ReleaseIconRef(found);
    printf("released two owners %u\n", owners(ref));
    OSErr acquired = AcquireIconRef(ref);
    unsigned up = owners(ref);
    OSErr released = ReleaseIconRef(ref);
    printf("acquire %d owners %u release %d owners %u\n", acquired, up, released, owners(ref));

    printf("plot %d\n", plot(gw, ref, kTransformNone));
    row("plot  2", gw, 2, 0, 20);
    row("plot 20", gw, 20, 0, 20);
    IconSuiteRef suite = NULL;
    IconFamilyToIconSuite((IconFamilyHandle)fam, kSelectorAllAvailableData, &suite);
    Rect r32 = {0, 0, 32, 32};
    SetGWorld(gw2, NULL);
    qd_fill(gw2, 0x00FF00);
    PlotIconSuite(&r32, kAlignNone, kTransformNone, suite);
    int same = 1;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) same = same && qd_rgb(gw, x, y) == qd_rgb(gw2, x, y);
    printf("same pixels as the suite %d\n", same && suite != NULL);
    plot(gw, ref, kTransformSelected);
    printf("selected %06lx %06lx\n", qd_rgb(gw, 2, 2), qd_rgb(gw, 10, 2));

    Point in = {2, 2}, out = {2, 20};
    printf("pt %d %d\n", PtInIconRef(&in, &r32, kAlignNone, 0, ref), PtInIconRef(&out, &r32, kAlignNone, 0, ref));
    Rect hit = {10, 10, 20, 20}, miss = {16, 16, 30, 30};
    printf("rect %d %d\n", RectInIconRef(&hit, &r32, kAlignNone, 0, ref), RectInIconRef(&miss, &r32, kAlignNone, 0, ref));
    RgnHandle rgn = NewRgn();
    Rect b = {0, 0, 0, 0};
    err = IconRefToRgn(rgn, &r32, kAlignRight, 0, ref);
    GetRegionBounds(rgn, &b);
    printf("region %d bounds %d %d %d %d\n", err, b.top, b.left, b.bottom, b.right);
    CGRect cr = CGRectMake(0, 0, 32, 32), ct = CGRectMake(10, 2, 4, 4), cm = CGRectMake(20, 2, 4, 4);
    CGPoint top = CGPointMake(2, 2), low = CGPointMake(2, 30);
    printf("cg point %d %d\n", IconRefContainsCGPoint(&top, &cr, kAlignNone, 0, ref), IconRefContainsCGPoint(&low, &cr, kAlignNone, 0, ref));
    printf("cg rect %d %d\n", IconRefIntersectsCGRect(&ct, &cr, kAlignNone, 0, ref), IconRefIntersectsCGRect(&cm, &cr, kAlignNone, 0, ref));
    HIShapeRef shape = IconRefToHIShape(&cr, kAlignNone, 0, ref);
    CGRect sb = CGRectZero;
    if (shape) HIShapeGetBounds(shape, &sb);
    printf("shape %d bounds %g %g %g %g\n", shape != NULL, sb.origin.x, sb.origin.y, sb.size.width, sb.size.height);
    if (shape) CFRelease(shape);

    unsigned char pixels[32 * 32 * 4];
    CGContextRef cg = context(pixels, 0);
    err = PlotIconRefInContext(cg, &cr, kAlignNone, kTransformNone, NULL, kPlotIconRefNormalFlags, ref);
    printf("context %d\n", err);
    rgba(" black", pixels, 2, 2);
    rgba(" white", pixels, 10, 2);
    rgba(" outside", pixels, 20, 2);
    if (cg) CGContextRelease(cg);
    cg = context(pixels, 1);
    PlotIconRefInContext(cg, &cr, kAlignNone, kTransformNone, NULL, kPlotIconRefNormalFlags, ref);
    rgba(" flipped black", pixels, 2, 2);
    rgba(" flipped below", pixels, 2, 20);
    if (cg) CGContextRelease(cg);
    cg = context(pixels, 0);
    PlotIconRefInContext(cg, &cr, kAlignNone, kTransformNone, NULL, kPlotIconRefNoImage, ref);
    rgba(" no image white", pixels, 10, 2);
    if (cg) CGContextRelease(cg);
    cg = context(pixels, 0);
    PlotIconRefInContext(cg, &cr, kAlignNone, kTransformNone, NULL, kPlotIconRefNoMask, ref);
    rgba(" no mask outside", pixels, 20, 2);
    if (cg) CGContextRelease(cg);
    cg = context(pixels, 0);
    RGBColor red = {0xFFFF, 0, 0};
    PlotIconRefInContext(cg, &cr, kAlignNone, kTransformLabel1, &red, kPlotIconRefNormalFlags, ref);
    rgba(" label colour", pixels, 2, 2);
    if (cg) CGContextRelease(cg);

    IconRef bg = NULL;
    GetIconRefFromIconFamilyPtr((IconFamilyResource *)*square, GetHandleSize(square), &bg);
    printf("from family ptr valid %d owners %u\n", IsValidIconRef(bg), owners(bg));
    IconRef shortref = (IconRef)1;
    printf("from short family %d\n", (int)GetIconRefFromIconFamilyPtr((IconFamilyResource *)*square, 4, &shortref));
    IconRef comp = NULL, part1 = (IconRef)1, part2 = (IconRef)1;
    err = CompositeIconRef(bg, ref, &comp);
    printf("composite %d owners %u %u %u\n", err, owners(comp), owners(bg), owners(ref));
    err = IsIconRefComposite(comp, &part1, &part2);
    printf("is composite %d %d %d owners %u %u\n", err, part1 == bg, part2 == ref, owners(bg), owners(ref));
    part1 = part2 = (IconRef)1;
    err = IsIconRefComposite(ref, &part1, &part2);
    printf("not composite %d %d %d\n", err, part1 == NULL, part2 == NULL);
    plot(gw, comp, kTransformNone);
    row("composite  2", gw, 2, 0, 20);
    ReleaseIconRef(comp);
    printf("composite released owners %u %u\n", owners(bg), owners(ref));

    printf("override %d\n", OverrideIconRef(ref, bg));
    plot(gw, ref, kTransformNone);
    row("overridden  2", gw, 2, 0, 20);
    printf("remove override %d\n", RemoveIconRefOverride(ref));
    plot(gw, ref, kTransformNone);
    row("restored  2", gw, 2, 0, 20);

    IconTransformType t = 99;
    IconRef v = GetIconRefVariant(ref, kOpenIconVariant, &t);
    printf("open variant same %d transform %d\n", v == ref, t);
    t = 99;
    v = GetIconRefVariant(ref, kDropIconVariant, &t);
    printf("drop variant same %d transform %d\n", v == ref, t);
    t = 99;
    v = GetIconRefVariant(ref, kTileIconVariant, &t);
    printf("tile variant same %d transform %d owners %u\n", v == ref, t, owners(ref));
    Handle with_open = family(1, 8 + 8 + 256);
    unsigned char *p = (unsigned char *)*with_open;
    put32(p + 4, 8 + 8 + 256 + 8 + 8 + 256);
    unsigned char *e = p + 8 + 8 + 256;
    memcpy(e, "open", 4);
    put32(e + 4, 8 + 8 + 256);
    memcpy(e + 8, "ICN#", 4);
    put32(e + 12, 8 + 256);
    memset(e + 16, 0xFF, 256);
    IconRef opener = NULL;
    RegisterIconRefFromIconFamily('S32T', 'open', (IconFamilyHandle)with_open, &opener);
    t = 99;
    v = GetIconRefVariant(opener, kOpenIconVariant, &t);
    printf("own open variant other %d transform %d valid %d\n", v != opener && v != NULL, t, IsValidIconRef(v));
    plot(gw, v, kTransformNone);
    row("open variant  2", gw, 2, 0, 20);
    IconRef v2 = GetIconRefVariant(opener, kOpenIconVariant, &t);
    printf("variant again same %d\n", v2 == v);

    printf("available %d %d %d\n", IsDataAvailableInIconRef('ICN#', ref), IsDataAvailableInIconRef('icl8', ref),
           IsDataAvailableInIconRef('il32', ref));
    IconSelectorValue sizes = 0x77;
    err = GetIconSizesFromIconRef(kSelectorAllAvailableData, &sizes, 0, ref);
    printf("sizes %d %08lx\n", err, (unsigned long)sizes);
    IconFamilyHandle back = NULL;
    err = IconRefToIconFamily(ref, kSelectorAllAvailableData, &back);
    printf("to family %d\n", err);
    elements("to family", (Handle)back);
    back = (IconFamilyHandle)1;
    err = IconRefToIconFamily(ref, kSelectorSmall1Bit, &back);
    printf("to family small %d null %d\n", err, back == NULL);
    printf("mask empty %d\n", IsIconRefMaskEmpty(ref));
    printf("update %d\n", UpdateIconRef(ref));

    FSSpec spec;
    char path[1024];
    long dir_id = 0;
    short volume = 0;
    spec_in_tmp("typed.file", &spec, path, &dir_id, &volume);
    FSpCreate(&spec, 'S32T', 'fam1', smSystemScript);
    IconRef from_file = NULL;
    SInt16 label = 99;
    err = GetIconRefFromFile(&spec, &from_file, &label);
    unsigned with_file = owners(ref);
    printf("from file %d registered %d label %d owners %u\n", err, from_file == ref, label, with_file);
    ReleaseIconRef(from_file);
    FSRef file_ref;
    FSpMakeFSRef(&spec, &file_ref);
    IconRef from_info = NULL;
    err = GetIconRefFromFileInfo(&file_ref, 0, NULL, 0, NULL, kIconServicesNormalUsageFlag, &from_info, NULL);
    printf("from file info %d registered %d\n", err, from_info == ref);
    ReleaseIconRef(from_info);
    FSSpec plain;
    spec_in_tmp("plain.txt", &plain, path, NULL, NULL);
    FSpCreate(&plain, 'ttxt', 'TEXT', smSystemScript);
    IconRef text_icon = NULL;
    label = 99;
    err = GetIconRefFromFile(&plain, &text_icon, &label);
    printf("plain file %d valid %d label %d\n", err, IsValidIconRef(text_icon), label);
    IconRef folder = NULL;
    err = GetIconRefFromFolder(volume, 0, dir_id, 0, 0, &folder);
    printf("folder %d valid %d\n", err, IsValidIconRef(folder));
    FSSpec absent;
    spec_in_tmp("absent.file", &absent, path, NULL, NULL);
    IconRef none = (IconRef)1;
    printf("missing file %d\n", GetIconRefFromFile(&absent, &none, &label));

    Boolean enabled = false;
    err = GetCustomIconsEnabled(volume, &enabled);
    printf("custom icons %d enabled %d\n", err, enabled);
    err = SetCustomIconsEnabled(volume, false);
    GetCustomIconsEnabled(volume, &enabled);
    printf("custom icons off %d enabled %d\n", err, enabled);
    SetCustomIconsEnabled(volume, true);
    printf("custom icons bad volume %d\n", GetCustomIconsEnabled(999, &enabled));
    printf("flush %d %d\n", FlushIconRefs('S32T', 'fam1'), FlushIconRefsByVolume(volume));

    IconRef help = NULL, help2 = NULL;
    err = GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertCautionIcon, &help);
    printf("caution %d valid %d owners %u\n", err, IsValidIconRef(help), owners(help));
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertCautionIcon, &help2);
    printf("caution again same %d owners %u\n", help2 == help, owners(help));
    plot(gw, help, kTransformNone);
    int drew = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) drew += qd_rgb(gw, x, y) != 0x00FF00;
    printf("caution drew %d mask empty %d\n", drew > 0, IsIconRefMaskEmpty(help));
    back = NULL;
    IconRefToIconFamily(help, kSelectorLarge1Bit | kSelectorLarge32Bit | kSelectorLarge8BitMask, &back);
    elements("caution family", (Handle)back);
    IconRef doc = NULL, info = NULL;
    GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericDocumentIcon, &doc);
    err = GetIconRefFromTypeInfo(0, 0, NULL, NULL, kIconServicesNormalUsageFlag, &info);
    printf("no type info %d is the document icon %d\n", err, info == doc && doc != NULL);
    IconRef comp_icon = (IconRef)1;
    printf("bad component %d\n", (int)GetIconRefFromComponent((Component)0x12345678, &comp_icon));

    FSSpec icns_spec;
    char icns_path[1024];
    spec_in_tmp("reg.icns", &icns_spec, icns_path, NULL, NULL);
    WriteIconFile((IconFamilyHandle)fam, &icns_spec);
    IconRef from_icns = NULL, sys1 = NULL, sys2 = NULL;
    err = RegisterIconRefFromIconFile('S32T', 'file', &icns_spec, &from_icns);
    plot(gw, from_icns, kTransformNone);
    printf("icon file %d valid %d\n", err, IsValidIconRef(from_icns));
    row("icon file  2", gw, 2, 0, 20);
    RegisterIconRefFromIconFile(kSystemIconsCreator, 0, &icns_spec, &sys1);
    RegisterIconRefFromIconFile(kSystemIconsCreator, 0, &icns_spec, &sys2);
    printf("system zero type new each time %d\n", sys1 != NULL && sys2 != NULL && sys1 != sys2);
    FSRef icns_ref;
    FSpMakeFSRef(&icns_spec, &icns_ref);
    IconRef from_fsref = NULL;
    err = RegisterIconRefFromFSRef('S32T', 'fsrf', &icns_ref, &from_fsref);
    printf("fsref %d valid %d\n", err, IsValidIconRef(from_fsref));
    IconFamilyHandle read = NULL;
    err = ReadIconFromFSRef(&icns_ref, &read);
    printf("read fsref %d size %ld\n", err, read ? (long)GetHandleSize((Handle)read) : 0L);

    while (owners(ref) > 2) ReleaseIconRef(ref);
    if (owners(ref) < 2) AcquireIconRef(ref);
    err = UnregisterIconRef('S32T', 'fam1');
    IconRef after = NULL;
    GetIconRef(kOnSystemDisk, 'S32T', 'fam1', &after);
    printf("unregister %d still found while in use %d\n", err, after == ref);
    while (IsValidIconRef(ref)) ReleaseIconRef(ref);
    Boolean still = IsValidIconRef(ref);
    OSErr stale = AcquireIconRef(ref);
    UInt16 stale_count = 0;
    printf("last release valid %d acquire %d owners %d\n", still, stale, (int)GetIconRefOwners(ref, &stale_count));
    printf("null %d %d %d\n", IsValidIconRef(NULL), AcquireIconRef(NULL), ReleaseIconRef(NULL));
    UInt16 n = 5;
    printf("null owners %d %u\n", GetIconRefOwners(NULL, &n), n);
    printf("done\n");
    return 0;
}
