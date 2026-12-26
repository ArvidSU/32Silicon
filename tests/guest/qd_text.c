#include <stdio.h>
#include <stdlib.h>
#include "qt_decls.h"

extern void TextFont(short font);
extern void TextFace(short face);
extern void TextSize(short size);
extern void TextMode(short mode);
extern void GetFNum(ConstStr255Param name, short *family);
extern void GetFontName(short family, Str255 name);
extern FMFontFamily FMGetFontFamilyFromName(ConstStr255Param name);
extern OSStatus FMGetFontFromFontFamilyInstance(FMFontFamily family, FMFontStyle style, FMFont *font,
                                                FMFontStyle *intrinsic);
extern OSStatus FMGetFontFamilyInstanceFromFont(FMFont font, FMFontFamily *family, FMFontStyle *style);
extern ATSFontRef FMGetATSFontRefFromFont(FMFont font);
extern FMFont FMGetFontFromATSFontRef(ATSFontRef font);
extern OSStatus ATSFontGetPostScriptName(ATSFontRef font, OptionBits options, CFStringRef *name);
extern void GetFontInfo(FontInfo *info);
extern short StringWidth(ConstStr255Param s);
extern short TextWidth(const void *text, short first, short count);
extern short CharWidth(short ch);
extern short StdTxMeas(short count, const void *text, Point *numer, Point *denom, FontInfo *info);
extern Boolean IsOutline(Point numer, Point denom);
extern void SetFractEnable(Boolean enable);
extern Boolean LMGetFractEnable(void);
extern Boolean GetOutlinePreferred(void);
extern void SetOutlinePreferred(Boolean preferred);
extern void MoveTo(short h, short v);
extern void Move(short dh, short dv);
extern void GetPen(Point *pt);
extern void DrawString(ConstStr255Param s);
extern void DrawChar(short ch);
extern OSErr OutlineMetrics(short count, const void *text, Point numer, Point denom, short *yMax, short *yMin,
                            Fixed *advances, Fixed *bearings, Rect *bounds);

enum { WIDTH = 200, HEIGHT = 60, BOLD = 1 };

static const unsigned char *P(const char *text)
{
    static unsigned char buffers[4][256];
    static int next;
    unsigned char *b = buffers[next++ & 3];
    size_t n = strlen(text);
    b[0] = (unsigned char)n;
    memcpy(b + 1, text, n);
    return b;
}

static GWorldPtr world;
static unsigned char *pixels;
static long row_bytes;

static int red_at(int x, int y)
{
    return pixels[y * row_bytes + 4 * x + 1];
}

static void clear(void)
{
    Rect all = {0, 0, HEIGHT, WIDTH};
    RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF}, black = {0, 0, 0};
    RGBBackColor(&white);
    EraseRect(&all);
    RGBForeColor(&black);
}

static void count_ink(int left, int top, int right, int bottom, int *inside, int *outside)
{
    *inside = *outside = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            int in = x >= left && x < right && y >= top && y < bottom;
            if (in && red_at(x, y) < 200) ++*inside;
            if (!in && red_at(x, y) < 250) ++*outside;
        }
}

int main(void)
{
    Rect bounds = {0, 0, HEIGHT, WIDTH};
    if (NewGWorld(&world, 32, &bounds, NULL, NULL, 0) || !world) {
        printf("no gworld\n");
        return 1;
    }
    PixMapHandle map = GetGWorldPixMap(world);
    LockPixels(map);
    pixels = (unsigned char *)GetPixBaseAddr(map);
    row_bytes = GetPixRowBytes(map) & 0x3FFF;
    SetGWorld(world, NULL);
    clear();

    short geneva = 0;
    GetFNum(P("Geneva"), &geneva);
    Str255 name;
    GetFontName(geneva, name);
    printf("geneva %d, name %.*s, by name %d\n", geneva, name[0], (const char *)name + 1,
           FMGetFontFamilyFromName(P("geneva")) == geneva);
    printf("unknown family %d\n", FMGetFontFamilyFromName(P("No Such Font S32")));

    TextFont(geneva);
    TextSize(12);
    TextFace(0);
    FontInfo info;
    GetFontInfo(&info);
    int line = info.ascent + info.descent + info.leading;
    printf("font info positive %d, line in range %d, widest %d\n", info.ascent > 0 && info.descent > 0,
           line >= 10 && line <= 20, info.widMax >= CharWidth('W'));

    short width = StringWidth(P("Hello"));
    int sum = 0;
    for (const char *p = "Hello"; *p; ++p) sum += CharWidth(*p);
    Point numer = {1, 1}, denom = {1, 1};
    FontInfo measured;
    short std = StdTxMeas(5, "Hello", &numer, &denom, &measured);
    printf("width positive %d, text width %d, char sum %d, std %d, std info %d, scale kept %d\n", width > 0,
           TextWidth("xHello", 1, 5) == width, sum == width, std == width,
           measured.ascent == info.ascent && measured.descent == info.descent && measured.widMax == info.widMax,
           numer.h == 1 && numer.v == 1 && denom.h == 1 && denom.v == 1);

    TextSize(24);
    short big = StringWidth(P("Hello"));
    TextSize(12);
    TextFace(BOLD);
    short bold = StringWidth(P("Hello"));
    TextFace(0);
    printf("24 points about double %d, bold not narrower %d\n", big * 10 >= width * 18 && big * 10 <= width * 22,
           bold >= width);

    printf("outline %d\n", IsOutline(numer, denom) != 0);
    printf("fract %d", LMGetFractEnable() != 0);
    SetFractEnable(1);
    printf(" %d", LMGetFractEnable() != 0);
    short fract = StringWidth(P("Hello"));
    SetFractEnable(0);
    printf(" %d, fractional width close %d\n", LMGetFractEnable() != 0, abs(fract - width) <= 3);
    printf("outline preferred %d", GetOutlinePreferred() != 0);
    SetOutlinePreferred(1);
    printf(" %d\n", GetOutlinePreferred() != 0);
    SetOutlinePreferred(0);

    Point pen;
    MoveTo(10, 40);
    GetPen(&pen);
    printf("pen %d %d", pen.h, pen.v);
    Move(5, -2);
    GetPen(&pen);
    printf(", moved %d %d\n", pen.h, pen.v);

    short hi = StringWidth(P("Hi"));
    MoveTo(10, 40);
    DrawString(P("Hi"));
    GetPen(&pen);
    printf("after draw string %d %d\n", pen.h == 10 + hi, pen.v);
    int inside, outside;
    count_ink(10 - 1, 40 - info.ascent - 1, 10 + hi + 2, 40 + info.descent + 2, &inside, &outside);
    printf("ink inside %d, outside %d\n", inside > 10, outside);

    MoveTo(100, 40);
    DrawChar('A');
    GetPen(&pen);
    printf("after draw char %d\n", pen.h == 100 + CharWidth('A'));

    short y_max = 0, y_min = 0;
    Fixed advances[2] = {0, 0};
    OSErr err = OutlineMetrics(2, "Hi", numer, denom, &y_max, &y_min, advances, NULL, NULL);
    printf("outline metrics %d, top %d, advances %d\n", err, y_max > 0 && y_max <= info.ascent + 1,
           abs((int)((advances[0] + advances[1] + 0x8000) >> 16) - hi) <= 1);

    FMFont font = 0;
    FMFontStyle intrinsic = -1;
    err = FMGetFontFromFontFamilyInstance(geneva, 0, &font, &intrinsic);
    FMFontFamily family = 0;
    FMFontStyle style = -1;
    OSStatus back = FMGetFontFamilyInstanceFromFont(font, &family, &style);
    printf("font %d %d, intrinsic %d, back %d %d %d\n", (int)err, font != 0, intrinsic, (int)back, family == geneva,
           style);
    ATSFontRef ref = FMGetATSFontRefFromFont(font);
    CFStringRef postscript = NULL;
    OSStatus named = ATSFontGetPostScriptName(ref, 0, &postscript);
    char ps[64] = "";
    if (postscript) CFStringGetCString(postscript, ps, sizeof(ps), kCFStringEncodingUTF8);
    printf("ats ref %d, same font %d, postscript %d %s\n", ref != 0, FMGetFontFromATSFontRef(ref) == font, (int)named,
           ps);
    return 0;
}
