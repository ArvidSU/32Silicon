// sdk: 10.6
/* Icon families ('icns' data), their conversion to and from icon suites, icon files, icon caches,
   the Method calls and the icon UPPs. docs/specs/icons.md, Phases 1 and 2. Expected output written
   from the documentation:
   - IconStorage.h (10.6 SDK): IconFamilyResource and IconFamilyElement ("always big-endian",
     resourceSize the total size, elementSize the size of the element); the 'ic05' type "will be
     split into separate 24 bit RGB data and 8 bit mask"; the element sizes of Icons.r.
   - Icons.h: SetIconFamilyData ("The data is copied"; "compressed if needed"), GetIconFamilyData
     ("returned uncompressed"; "If no data of the requested type is present, the handle size will be
     set to 0"); IconFamilyToIconSuite, IconSuiteToIconFamily, ReadIconFile, WriteIconFile.
   - Icon Services and Utilities Reference (2007) and its deprecation appendix: IconFamilyToIconSuite
     and IconSuiteToIconFamily ("returns NULL if no appropriate icon data is found"), the selector
     constants, ReadIconFile, WriteIconFile, GetIconCacheData/SetIconCacheData/GetIconCacheProc/
     SetIconCacheProc (paramErr "must be a handle to an icon cache"), the UPP calls.
   - Inside Macintosh: More Macintosh Toolbox, ch. 5: MakeIconCache, LoadIconCache ("uses the same
     criteria as PlotIconSuite"; a later PlotIconSuite with no alignment uses LoadIconCache's),
     icon getter functions (called for "icon types not present in the icon cache"), PlotIconMethod,
     IconMethodToRgn, PtInIconMethod and RectInIconMethod (they ask for 'ICN#' or 'ics#' and "attempt
     to generate a mask" from other data).
   - Inside Macintosh: Imaging With QuickDraw, ch. 3: CalcMask, which generates a mask "where no
     path of white pixels reaches the rectangle's edge".
   - Decisions in docs/specs/icons.md: the order in which members are asked for (depth order within
     a size, then the size fallbacks), getter results kept in caches but not by the Method calls,
     elements replaced in place and appended at the end, the 'il32' alpha byte returned as 0xFF,
     noErr with NULL for conversions that find nothing, noIconDataAvailableErr for a file that is
     not an icon family, and a 128-byte 'ICON' answer turned into a mask with CalcMask. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "qd_check.h"

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static Handle bytes(Size n, int value)
{
    Handle h = NewHandle(n);
    if (h) memset(*h, value, (size_t)n);
    return h;
}

static void elements(const char *label, Handle family)
{
    printf("%s elements:", label);
    if (family && *family) {
        const unsigned char *p = (const unsigned char *)*family;
        unsigned long total = be32(p + 4), at = 8;
        while (at + 8 <= total && at + 8 <= (unsigned long)GetHandleSize(family)) {
            unsigned long size = be32(p + at + 4);
            printf(" %c%c%c%c", p[at], p[at + 1], p[at + 2], p[at + 3]);
            if (size < 8) break;
            at += size;
        }
    }
    printf("\n");
}

static Handle quadrant(void)
{
    Handle h = bytes(256, 0);
    for (int row = 0; row < 32; ++row) {
        if (row < 8) (*h)[row * 4] = (char)0xFF;
        if (row < 16) (*h)[128 + row * 4] = (*h)[128 + row * 4 + 1] = (char)0xFF;
    }
    return h;
}

static char seen[256];
static Handle supply, hollow;

static void note(ResType type)
{
    char t[6] = {' ', (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type, 0};
    if (strlen(seen) < sizeof(seen) - 6) strcat(seen, t);
}

static Handle getter(ResType type, void *data)
{
    (void)data;
    note(type);
    return type == 'ICN#' ? supply : NULL;
}

static Handle never(ResType type, void *data)
{
    (void)data;
    note(type);
    return NULL;
}

static Handle icon_getter(ResType type, void *data)
{
    (void)data;
    return type == 'ICN#' ? hollow : NULL;
}

static const char *asked(void) { return strstr(seen, "ICN#") ? "yes" : "no"; }

static int action_calls;
static OSErr upp_action(ResType type, Handle *icon, void *data)
{
    ++action_calls;
    return type == 'ICN#' && icon && data == (void *)0x42 ? 7 : 1;
}

static int getter_calls;
static Handle upp_getter(ResType type, void *data)
{
    ++getter_calls;
    return type == 'ics#' && data == (void *)0x43 ? supply : NULL;
}

static void row(const char *label, GWorldPtr gw, int y, int x0, int w)
{
    printf("%s ", label);
    for (int x = x0; x < x0 + w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static int spec_in_tmp(const char *name, FSSpec *spec, char *path)
{
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    FSRef dir;
    FSCatalogInfo info;
    snprintf(path, 1024, "%s%s%s", tmp, tmp[strlen(tmp) - 1] == '/' ? "" : "/", name);
    if (FSPathMakeRef((const UInt8 *)tmp, &dir, NULL)) return -1;
    if (FSGetCatalogInfo(&dir, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, NULL, NULL)) return -1;
    Str255 pname;
    pname[0] = (unsigned char)strlen(name);
    memcpy(pname + 1, name, pname[0]);
    return FSMakeFSSpec(info.volume, (long)info.nodeID, pname, spec);
}

int main(void)
{
    Handle family = NewHandle(8);
    unsigned char header[8] = {'i', 'c', 'n', 's', 0, 0, 0, 8};
    memcpy(*family, header, 8);
    IconFamilyHandle fam = (IconFamilyHandle)family;

    Handle icn = quadrant();
    OSErr err = SetIconFamilyData(fam, 'ICN#', icn);
    printf("set ICN# %d size %ld header %lu\n", err, (long)GetHandleSize(family), be32((unsigned char *)*family + 4));
    elements("after ICN#", family);
    printf("element size %lu\n", GetHandleSize(family) >= 16 ? be32((unsigned char *)*family + 12) : 0);
    Handle out = NewHandle(3);
    err = GetIconFamilyData(fam, 'ICN#', out);
    printf("get ICN# %d size %ld equal %d\n", err, (long)GetHandleSize(out),
           GetHandleSize(out) == 256 && !memcmp(*out, *icn, 256));
    err = GetIconFamilyData(fam, 'icl8', out);
    printf("get icl8 %d size %ld\n", err, (long)GetHandleSize(out));
    Handle black = bytes(256, 0xFF);
    err = SetIconFamilyData(fam, 'ICN#', black);
    printf("replace ICN# %d size %ld\n", err, (long)GetHandleSize(family));
    SetIconFamilyData(fam, 'ICN#', icn);

    Handle rgb = bytes(4096, 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            unsigned char *p = (unsigned char *)*rgb + 4 * (32 * y + x);
            p[1] = (unsigned char)(x * 8), p[2] = (unsigned char)(y * 8), p[3] = 0x55;
        }
    err = SetIconFamilyData(fam, 'il32', rgb);
    printf("set il32 %d\n", err);
    err = GetIconFamilyData(fam, 'il32', out);
    int same = GetHandleSize(out) == 4096;
    for (int k = 0; same && k < 1024; ++k)
        same = !memcmp((unsigned char *)*out + 4 * k + 1, (unsigned char *)*rgb + 4 * k + 1, 3);
    printf("get il32 %d size %ld rgb equal %d alpha byte %02x\n", err, (long)GetHandleSize(out), same,
           GetHandleSize(out) == 4096 ? (unsigned char)(*out)[0] : 0);

    Handle argb = bytes(4096, 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            unsigned char *p = (unsigned char *)*argb + 4 * (32 * y + x);
            p[0] = (unsigned char)(x < 16 ? 0xFF : 0x40), p[1] = 0x11, p[2] = (unsigned char)(x * 4), p[3] = (unsigned char)(y * 4);
        }
    err = SetIconFamilyData(fam, 'ic05', argb);
    printf("set ic05 %d\n", err);
    elements("after ic05", family);
    err = GetIconFamilyData(fam, 'l8mk', out);
    same = GetHandleSize(out) == 1024;
    for (int k = 0; same && k < 1024; ++k) same = (unsigned char)(*out)[k] == (unsigned char)(*argb)[4 * k];
    printf("get l8mk %d size %ld equal %d\n", err, (long)GetHandleSize(out), same);
    err = GetIconFamilyData(fam, 'ic05', out);
    printf("get ic05 %d size %ld equal %d\n", err, (long)GetHandleSize(out),
           GetHandleSize(out) == 4096 && !memcmp(*out, *argb, 4096));

    IconSuiteRef suite = NULL;
    err = IconFamilyToIconSuite(fam, kSelectorAllAvailableData, &suite);
    printf("to suite %d suite %d\n", err, suite != NULL);
    Handle a = NULL, b = NULL, c = NULL, d = (Handle)1;
    GetIconFromSuite(&a, suite, 'ICN#');
    GetIconFromSuite(&b, suite, 'il32');
    GetIconFromSuite(&c, suite, 'l8mk');
    OSErr none = GetIconFromSuite(&d, suite, 'icl8');
    printf("suite ICN# %ld il32 %ld l8mk %ld icl8 %d\n", a ? (long)GetHandleSize(a) : 0L, b ? (long)GetHandleSize(b) : 0L,
           c ? (long)GetHandleSize(c) : 0L, none);
    printf("suite il32 raw %d\n", b && GetHandleSize(b) == 4096 && (unsigned char)(*b)[4 * 3 + 2] == 3 * 4);
    IconSuiteRef large = NULL;
    err = IconFamilyToIconSuite(fam, kSelectorLarge1Bit, &large);
    a = NULL;
    GetIconFromSuite(&a, large, 'ICN#');
    printf("to suite large1 %d ICN# %d il32 %d\n", err, a != NULL, GetIconFromSuite(&b, large, 'il32'));
    IconSuiteRef small = (IconSuiteRef)1;
    err = IconFamilyToIconSuite(fam, kSelectorSmall1Bit, &small);
    printf("to suite small %d null %d\n", err, small == NULL);

    IconFamilyHandle back = NULL;
    err = IconSuiteToIconFamily(suite, kSelectorAllAvailableData, &back);
    printf("to family %d\n", err);
    elements("to family", (Handle)back);
    IconFamilyHandle masks = NULL;
    err = IconSuiteToIconFamily(suite, kSelectorLarge8BitMask, &masks);
    printf("to family mask %d\n", err);
    elements("to family mask", (Handle)masks);

    FSSpec spec, other, missing;
    char path[1024], other_path[1024], missing_path[1024];
    spec_in_tmp("fam.icns", &spec, path);
    spec_in_tmp("hello.txt", &other, other_path);
    spec_in_tmp("nothere.icns", &missing, missing_path);
    err = WriteIconFile(fam, &spec);
    struct stat st;
    memset(&st, 0, sizeof(st));
    stat(path, &st);
    printf("write %d file size equal %d\n", err, (long)st.st_size == (long)GetHandleSize(family));
    IconFamilyHandle read = NULL;
    err = ReadIconFile(&spec, &read);
    printf("read %d size equal %d bytes equal %d\n", err, read && GetHandleSize((Handle)read) == GetHandleSize(family),
           read && GetHandleSize((Handle)read) == GetHandleSize(family) &&
               !memcmp(*read, *family, (size_t)GetHandleSize(family)));
    FILE *f = fopen(other_path, "w");
    if (f) {
        fputs("hello world!", f);
        fclose(f);
    }
    spec_in_tmp("hello.txt", &other, other_path);
    IconFamilyHandle junk = NULL;
    printf("read not icns %d\n", ReadIconFile(&other, &junk));
    printf("read missing %d\n", ReadIconFile(&missing, &junk));

    GWorldPtr gw = qd_world(32, 32, 32);
    if (!gw) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    supply = quadrant();
    IconCacheRef cache = NULL;
    err = MakeIconCache(&cache, NewIconGetterUPP(getter), (void *)0x5678);
    printf("cache %d %d\n", err, cache != NULL);
    void *data = NULL;
    err = GetIconCacheData(cache, &data);
    printf("cache data %d %d\n", err, data == (void *)0x5678);
    IconGetterUPP proc = NULL;
    err = GetIconCacheProc(cache, &proc);
    printf("cache proc %d %d\n", err, proc == getter);
    err = SetIconCacheData(cache, (void *)0x9999);
    data = NULL;
    GetIconCacheData(cache, &data);
    printf("cache data set %d now %d\n", err, data == (void *)0x9999);
    printf("suite as cache %d %d\n", GetIconCacheData(suite, &data), SetIconCacheProc(suite, getter));
    Rect r32 = {0, 0, 32, 32}, r16 = {0, 0, 16, 16};
    qd_fill(gw, 0x00FF00);
    seen[0] = 0;
    err = PlotIconSuite(&r32, kAlignNone, kTransformNone, cache);
    printf("cache plot %d asked for ICN# %s\n", err, asked());
    row("cache  2", gw, 2, 0, 20);
    seen[0] = 0;
    err = PlotIconSuite(&r32, kAlignNone, kTransformNone, cache);
    printf("cache plot again %d asked for ICN# %s\n", err, asked());
    seen[0] = 0;
    err = LoadIconCache(&r16, kAlignNone, kTransformNone, cache);
    printf("load small %d asked for ICN# %s\n", err, asked());
    seen[0] = 0;
    err = LoadIconCache(&r32, kAlignRight, kTransformNone, cache);
    printf("load right %d asked for ICN# %s\n", err, asked());
    qd_fill(gw, 0x00FF00);
    PlotIconSuite(&r32, kAlignNone, kTransformNone, cache);
    row("cache right  2", gw, 2, 12, 20);
    IconFamilyHandle cached = NULL;
    err = IconSuiteToIconFamily(cache, kSelectorAllAvailableData, &cached);
    printf("cache to family %d\n", err);
    elements("cache to family", (Handle)cached);

    qd_fill(gw, 0x00FF00);
    seen[0] = 0;
    err = PlotIconMethod(&r32, kAlignNone, kTransformNone, NewIconGetterUPP(getter), NULL);
    printf("method plot %d asked for ICN# %s\n", err, asked());
    row("method  2", gw, 2, 0, 20);
    seen[0] = 0;
    PlotIconMethod(&r32, kAlignNone, kTransformNone, NewIconGetterUPP(getter), NULL);
    printf("method again asked for ICN# %s\n", asked());
    RgnHandle rgn = NewRgn();
    Rect bounds = {0, 0, 0, 0};
    seen[0] = 0;
    err = IconMethodToRgn(rgn, &r32, kAlignNone, NewIconGetterUPP(getter), NULL);
    GetRegionBounds(rgn, &bounds);
    printf("method region %d asked for ICN# %s bounds %d %d %d %d\n", err, asked(), bounds.top, bounds.left, bounds.bottom, bounds.right);
    Point in = {2, 2}, out_pt = {2, 20};
    seen[0] = 0;
    Boolean p1 = PtInIconMethod(in, &r32, kAlignNone, NewIconGetterUPP(getter), NULL);
    Boolean p2 = PtInIconMethod(out_pt, &r32, kAlignNone, NewIconGetterUPP(getter), NULL);
    printf("method pt %d %d asked for ICN# %s\n", p1, p2, asked());
    hollow = bytes(128, 0);
    for (int y = 4; y < 28; ++y)
        for (int x = 4; x < 28; ++x)
            if (y == 4 || y == 27 || x == 4 || x == 27) ((unsigned char *)*hollow)[y * 4 + x / 8] |= (unsigned char)(0x80 >> (x % 8));
    Point inside = {10, 10}, corner = {2, 2};
    printf("icon mask pt %d %d\n", PtInIconMethod(inside, &r32, kAlignNone, NewIconGetterUPP(icon_getter), NULL),
           PtInIconMethod(corner, &r32, kAlignNone, NewIconGetterUPP(icon_getter), NULL));
    Rect hit = {20, 20, 24, 24}, miss = {0, 0, 3, 30};
    printf("icon mask rect %d %d\n", RectInIconMethod(&hit, &r32, kAlignNone, NewIconGetterUPP(icon_getter), NULL),
           RectInIconMethod(&miss, &r32, kAlignNone, NewIconGetterUPP(icon_getter), NULL));
    seen[0] = 0;
    err = PlotIconMethod(&r32, kAlignNone, kTransformNone, NewIconGetterUPP(never), NULL);
    printf("method nothing %d asked for ICN# %s\n", err, asked());

    IconActionUPP action = (NewIconActionUPP)(upp_action);
    Handle h = NULL;
    OSErr result = action ? (InvokeIconActionUPP)('ICN#', &h, (void *)0x42, action) : 0;
    printf("upp action same %d invoke %d called %d\n", action == upp_action, result, action_calls);
    (DisposeIconActionUPP)(action);
    IconGetterUPP g = (NewIconGetterUPP)(upp_getter);
    Handle given = g ? (InvokeIconGetterUPP)('ics#', (void *)0x43, g) : NULL;
    printf("upp getter same %d invoke %d called %d\n", g == upp_getter, given == supply, getter_calls);
    (DisposeIconGetterUPP)(g);
    printf("done\n");
    return 0;
}
