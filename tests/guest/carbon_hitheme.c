// sdk: 10.6
// Drawing with the theme (HITheme.h, Appearance.h): menu backgrounds, text boxes and tracks are drawn
// inside their rectangles, text goes to the side asked for and tells when it was truncated, the
// background bounds of buttons, the Core Text font of each theme font, the items of GetTheme and the
// brushes SetThemeWindowBackground takes. The look itself differs from system to system, so only the
// places that are drawn are checked.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

enum { SIDE = 200 };
static unsigned char pixels[SIDE][SIDE][4];
static CGContextRef cg;

static Rect drawn(int least)
{
    Rect r = {SIDE, SIDE, 0, 0};
    for (short y = 0; y < SIDE; ++y) {
        for (short x = 0; x < SIDE; ++x) {
            if (pixels[y][x][3] < least) continue;
            if (x < r.left) r.left = x;
            if (x >= r.right) r.right = x + 1;
            if (y < r.top) r.top = y;
            if (y >= r.bottom) r.bottom = y + 1;
        }
    }
    memset(pixels, 0, sizeof(pixels));
    return r;
}

static const char *place(int start, int end, int low, int high)
{
    int before = start - low, after = high - end;
    if (start >= end) return "nothing";
    return before - after > 20 ? "end" : after - before > 20 ? "start" : "middle";
}

static void menus(void)
{
    HIRect r = {{20, 30}, {120, 100}};
    for (ThemeMenuType type = 0; type < 4; ++type) {
        HIThemeMenuDrawInfo info = {kHIThemeMenuDrawInfoVersionZero, type};
        OSStatus e = HIThemeDrawMenuBackground(&r, &info, cg, kHIThemeOrientationNormal);
        Rect d = drawn(32);
        printf("menu %d: %d", type, (int)e);
        if (!e)
            printf(", full width %d, reaches the top %d and bottom %d, a few rows more at most %d", d.left == 20 && d.right == 140,
                   d.top <= 70, d.bottom >= 170, d.top >= 60 && d.bottom <= 180);
        printf("\n");
    }
    HIThemeMenuDrawInfo info = {kHIThemeMenuDrawInfoVersionZero, kThemeMenuTypePullDown};
    printf("no rectangle %d no info %d\n", (int)HIThemeDrawMenuBackground(NULL, &info, cg, 0),
           (int)HIThemeDrawMenuBackground(&r, NULL, cg, 0));
    drawn(32);
}

static void texts(void)
{
    static const char *across[] = {"left", "centre", "right"}, *down[] = {"top", "centre", "bottom"};
    HIRect box = {{20, 20}, {160, 160}};
    CGContextSetRGBFillColor(cg, 1, 0, 0, 1);
    for (int h = 0; h < 3; ++h) {
        for (int v = 0; v < 3; ++v) {
            HIThemeTextInfo info = {.version = 0, .state = kThemeStateActive, .fontID = kThemeSystemFont,
                                    .horizontalFlushness = h, .verticalFlushness = v};
            OSStatus e = HIThemeDrawTextBox(CFSTR("Hello"), &box, &info, cg, kHIThemeOrientationInverted);
            Rect d = drawn(32);
            printf("text %s %s: %d", across[h], down[v], (int)e);
            printf(" %s", place(d.left, d.right, 20, 180));
            printf(" from the left, %s from the top\n", place(d.top, d.bottom, 20, 180));
        }
    }
    HIThemeTextInfo info = {.version = 0, .state = kThemeStateActive, .fontID = kThemeSystemFont};
    HIThemeDrawTextBox(CFSTR("Hello"), &box, &info, cg, kHIThemeOrientationNormal);
    Rect d = drawn(32);
    printf("the other orientation %s\n", place(d.top, d.bottom, 20, 180));
    printf("empty %d", (int)HIThemeDrawTextBox(CFSTR(""), &box, &info, cg, 0));
    d = drawn(32);
    printf(" draws %d, no text %d\n", d.right > d.left, (int)HIThemeDrawTextBox(NULL, &box, &info, cg, 0));
    box.size.width = 60;
    for (int truncate = 0; truncate < 3; ++truncate) {
        info.truncationPosition = truncate ? kHIThemeTextTruncationEnd : kHIThemeTextTruncationNone;
        info.truncationMaxLines = 1;
        info.truncationHappened = false;
        HIThemeDrawTextBox(truncate == 2 ? CFSTR("Hello") : CFSTR("Hello there my old friends"), &box, &info, cg, 0);
        d = drawn(32);
        printf("%s: lines %d, inside %d, truncated %d\n", truncate == 2 ? "short" : truncate ? "truncated" : "wrapped",
               (d.bottom - d.top) / 20 + 1 > 1 ? 2 : 1, d.left >= 18 && d.right <= 82, info.truncationHappened);
    }
    info.version = 7;
    printf("another version %d\n", (int)HIThemeDrawTextBox(CFSTR("Hello"), &box, &info, cg, 0));
}

static void tracks(void)
{
    static const struct {
        const char *name;
        ThemeTrackKind kind;
    } kinds[] = {{"scroll bar", kThemeMediumScrollBar},
                 {"slider", kThemeMediumSlider},
                 {"small slider", kThemeSmallSlider},
                 {"progress bar", kThemeMediumProgressBar},
                 {"unknown", 99}};
    for (int k = 0; k < 5; ++k) {
        for (int across = 0; across < 2; ++across) {
            HIThemeTrackDrawInfo info;
            memset(&info, 0, sizeof(info));
            info.kind = kinds[k].kind;
            info.bounds = across ? CGRectMake(20, 90, 160, 16) : CGRectMake(90, 20, 16, 160);
            info.max = 100;
            info.value = 50;
            info.attributes = (across ? kThemeTrackHorizontal : 0) | kThemeTrackShowThumb;
            info.enableState = kThemeTrackActive;
            if (!k) info.trackInfo.scrollbar.viewsize = 30;
            OSStatus e = HIThemeDrawTrack(&info, NULL, cg, kHIThemeOrientationNormal);
            Rect d = drawn(1);
            printf("%s %s: %d", kinds[k].name, across ? "across" : "down", (int)e);
            if (!e) {
                int length = across ? d.right - d.left : d.bottom - d.top, width = across ? d.bottom - d.top : d.right - d.left;
                printf(", whole length %d, within the width %d", length >= 154 && length <= 160, width > 0 && width <= 20);
            }
            printf("\n");
        }
    }
}

static void buttons(void)
{
    HIRect in = {{50, 60}, {80, 20}};
    printf("button backgrounds\n");
    for (ThemeButtonKind kind = 0; kind <= 30; ++kind) {
        HIThemeButtonDrawInfo info = {.version = 0, .state = kThemeStateActive, .kind = kind};
        HIRect r = {{0, 0}, {0, 0}};
        OSStatus e = HIThemeGetButtonBackgroundBounds(&in, &info, &r);
        printf("  %d: %d, %.0f %.0f %.0f %.0f\n", kind, (int)e, r.origin.x, r.origin.y, r.size.width, r.size.height);
    }
}

static void fonts(void)
{
    static const ThemeFontID ids[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 200, 1000};
    printf("fonts");
    for (size_t k = 0; k < sizeof(ids) / sizeof(*ids); ++k) printf(" %d:%d", ids[k], (int)HIThemeGetUIFontType(ids[k]));
    printf("\n");
}

static void theme(void)
{
    static const CollectionTag tags[] = {kThemeNameTag, kThemeVariantNameTag};
    Collection c = NewCollection();
    printf("theme %d", (int)GetTheme(c));
    printf(" items %d\n", (int)CountCollectionItems(c));
    for (int k = 0; k < 2; ++k) {
        Str255 s = "";
        SInt32 size = sizeof(s);
        OSErr e = GetCollectionItem(c, tags[k], 0, &size, s);
        printf("  text %d size %d: %.*s\n", e, (int)size, s[0], s + 1);
    }
    RGBColor stored = {1, 2, 3}, brush = {4, 5, 6};
    SInt32 size = sizeof(stored);
    GetCollectionItem(c, kThemeHighlightColorTag, 0, &size, &stored);
    GetThemeBrushAsColor(kThemeBrushPrimaryHighlightColor, 32, true, &brush);
    printf("  highlight colour size %d, the brush's %d\n", (int)size, !memcmp(&stored, &brush, sizeof(brush)));
    ThemeScrollBarArrowStyle arrows = 77, now = 0;
    size = sizeof(arrows);
    GetCollectionItem(c, kThemeScrollBarArrowStyleTag, 0, &size, &arrows);
    GetThemeScrollBarArrowStyle(&now);
    printf("  arrows size %d, the same style %d\n", (int)size, arrows == now);
    ThemeScrollBarThumbStyle thumb = 77, thumb_now = 0;
    size = sizeof(thumb);
    GetCollectionItem(c, kThemeScrollBarThumbStyleTag, 0, &size, &thumb);
    GetThemeScrollBarThumbStyle(&thumb_now);
    printf("  thumb size %d, the same style %d\n", (int)size, thumb == thumb_now);
    size = 0;
    printf("  tint %d\n", GetCollectionItem(c, kThemeVariantBaseTintTag, 0, &size, NULL));
    DisposeCollection(c);
}

static void backgrounds(void)
{
    WindowRef w = NULL;
    Rect r = {100, 100, 300, 400};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &w);
    printf("background: dialog %d document %d black %d\n", (int)SetThemeWindowBackground(w, kThemeBrushDialogBackgroundActive, true),
           (int)SetThemeWindowBackground(w, kThemeBrushDocumentWindowBackground, false),
           (int)SetThemeWindowBackground(w, kThemeBrushBlack, true));
    printf("  no brush %d %d %d no window %d\n", (int)SetThemeWindowBackground(w, 0, true),
           (int)SetThemeWindowBackground(w, 60, true), (int)SetThemeWindowBackground(w, -6, true),
           (int)SetThemeWindowBackground(NULL, kThemeBrushBlack, true));
}

int main(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    cg = CGBitmapContextCreate(pixels, SIDE, SIDE, 8, SIDE * 4, rgb, kCGImageAlphaPremultipliedLast);
    menus();
    texts();
    tracks();
    buttons();
    fonts();
    theme();
    backgrounds();
    return 0;
}
