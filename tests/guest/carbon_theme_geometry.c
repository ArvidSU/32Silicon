// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void rect(const char *name, OSStatus err, const Rect *r)
{
    printf("%s %d (%d,%d %dx%d)\n", name, (int)err, r->left, r->top, r->right - r->left, r->bottom - r->top);
}

static void hirect(const char *name, OSStatus err, HIRect r)
{
    printf("%s %d (%.1f,%.1f %.1fx%.1f)\n", name, (int)err, (double)r.origin.x, (double)r.origin.y, (double)r.size.width, (double)r.size.height);
}

static void shape(const char *name, OSStatus err, HIShapeRef s)
{
    CGRect r = CGRectZero;
    if (s) {
        HIShapeGetBounds(s, &r);
        CFRelease(s);
    }
    printf("%s%s", s ? "" : "no shape ", "");
    hirect(name, err, r);
}

static void region(const char *name, OSStatus err, RgnHandle rgn)
{
    Rect r;
    GetRegionBounds(rgn, &r);
    rect(name, err, &r);
    SetEmptyRgn(rgn);
}

static const Rect box = {20, 30, 60, 230};
static const HIRect hibox = {{30, 20}, {200, 40}};

static void buttons(void)
{
    static const struct {
        const char *name;
        ThemeButtonKind kind;
    } kinds[] = {{"push", kThemePushButton}, {"check", kThemeCheckBox}, {"radio", kThemeRadioButton}, {"bevel", kThemeBevelButton},
                 {"arrow", kThemeArrowButton}, {"popup", kThemePopupButton}, {"triangle", kThemeDisclosureButton},
                 {"round", kThemeRoundedBevelButton}, {"header", kThemeListHeaderButton}};
    RgnHandle rgn = NewRgn();
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(*kinds); ++k) {
        ThemeButtonDrawInfo info = {kThemeStateActive, kThemeButtonOff, kThemeAdornmentNone};
        Rect r = {0, 0, 0, 0};
        printf("%s ", kinds[k].name);
        rect("background", GetThemeButtonBackgroundBounds(&box, kinds[k].kind, &info, &r), &r);
        memset(&r, 0, sizeof(r));
        rect(" content", GetThemeButtonContentBounds(&box, kinds[k].kind, &info, &r), &r);
        region(" region", GetThemeButtonRegion(&box, kinds[k].kind, &info, rgn), rgn);
        HIThemeButtonDrawInfo hi = {0, kThemeStateActive, kinds[k].kind, kThemeButtonOff, kThemeAdornmentNone};
        HIRect h = CGRectZero;
        hirect(" hi content", HIThemeGetButtonContentBounds(&hibox, &hi, &h), h);
        HIShapeRef s = NULL;
        shape(" hi shape", HIThemeGetButtonShape(&hibox, &hi, &s), s);
    }
    DisposeRgn(rgn);
}

static void menus(void)
{
    SInt16 height = 0, width = 0;
    printf("separator %d", (int)GetThemeMenuSeparatorHeight(&height));
    printf(" %d title extra %d", height, (int)GetThemeMenuTitleExtra(&width, false));
    printf(" %d squished %d", width, (int)GetThemeMenuTitleExtra(&width, true));
    printf(" %d\n", width);
    static const ThemeMenuItemType types[] = {kThemeMenuItemPlain, kThemeMenuItemHierarchical, kThemeMenuItemScrollUpArrow, kThemeMenuItemScrollDownArrow,
                                              kThemeMenuItemAtTop, kThemeMenuItemAtBottom, kThemeMenuItemHasIcon};
    for (unsigned k = 0; k < sizeof(types) / sizeof(*types); ++k) {
        int err = GetThemeMenuItemExtra(types[k], &height, &width);
        printf("item %x %d %dx%d;", (unsigned)types[k], err, width, height);
    }
    printf("\n");
    RgnHandle rgn = NewRgn();
    region("menu region", GetThemeMenuBackgroundRegion(&box, kThemeMenuTypePopUp, rgn), rgn);
    HIThemeMenuDrawInfo info = {0, kThemeMenuTypePullDown};
    HIShapeRef s = NULL;
    shape("menu shape", HIThemeGetMenuBackgroundShape(&hibox, &info, &s), s);
    DisposeRgn(rgn);
}

static void tabs(void)
{
    RgnHandle rgn = NewRgn();
    for (int direction = 0; direction < 4; ++direction) {
        printf("tab %d ", direction);
        region("region", GetThemeTabRegion(&box, kThemeTabFront, direction, rgn), rgn);
        HIThemeTabDrawInfo info = {0, kThemeTabNonFront, direction, kHIThemeTabSizeNormal, kHIThemeTabAdornmentNone};
        HIShapeRef s = NULL;
        shape(" shape", HIThemeGetTabShape(&hibox, &info, &s), s);
        s = NULL;
        shape(" drawn", HIThemeGetTabDrawShape(&hibox, &info, &s), s);
        HIRect pane = {{30, 20}, {200, 140}};
        s = NULL;
        shape(" pane drawn", HIThemeGetTabPaneDrawShape(&pane, direction, kHIThemeTabSizeNormal, &s), s);
        s = NULL;
        shape(" pane content", HIThemeGetTabPaneContentShape(&pane, direction, kHIThemeTabSizeNormal, &s), s);
    }
    DisposeRgn(rgn);
}

static void track(const char *name, ThemeTrackKind kind, const Rect *bounds, ThemeTrackAttributes attributes)
{
    ThemeTrackDrawInfo info;
    memset(&info, 0, sizeof(info));
    info.kind = kind;
    info.bounds = *bounds;
    info.max = 100;
    info.value = 25;
    info.attributes = attributes;
    info.enableState = kThemeTrackActive;
    if (kind == kThemeMediumScrollBar || kind == kThemeSmallScrollBar)
        info.trackInfo.scrollbar.viewsize = 50;
    HIThemeTrackDrawInfo hi;
    memset(&hi, 0, sizeof(hi));
    hi.kind = kind;
    hi.bounds = CGRectMake(bounds->left, bounds->top, bounds->right - bounds->left, bounds->bottom - bounds->top);
    hi.max = 100;
    hi.value = 25;
    hi.attributes = attributes;
    hi.enableState = kThemeTrackActive;
    if (kind == kThemeMediumScrollBar || kind == kThemeSmallScrollBar)
        hi.trackInfo.scrollbar.viewsize = 50;
    Rect r = {0, 0, 0, 0};
    HIRect h = CGRectZero;
    RgnHandle rgn = NewRgn();
    printf("%s ", name);
    rect("bounds", GetThemeTrackBounds(&info, &r), &r);
    hirect(" hi bounds", HIThemeGetTrackBounds(&hi, &h), h);
    memset(&r, 0, sizeof(r));
    rect(" drag", GetThemeTrackDragRect(&info, &r), &r);
    h = CGRectZero;
    hirect(" hi drag", HIThemeGetTrackDragRect(&hi, &h), h);
    int err = GetThemeTrackThumbRgn(&info, rgn);
    SInt32 position = -1;
    int where = GetThemeTrackThumbPositionFromRegion(&info, rgn, &position);
    region(" thumb", err, rgn);
    HIShapeRef s = NULL;
    err = HIThemeGetTrackThumbShape(&hi, &s);
    CGRect thumb = CGRectZero;
    if (s)
        HIShapeGetBounds(s, &thumb);
    shape(" hi thumb", err, s);
    CGFloat relative = -1;
    printf(" position %d %d", where, (int)position);
    printf(" hi %d", (int)HIThemeGetTrackThumbPositionFromBounds(&hi, &thumb, &relative));
    printf(" %.1f\n", (double)relative);
    Point offset = {10, 10};
    HIPoint hioffset = {10, 10};
    SInt32 value = -1;
    printf(" from offset %d", (int)GetThemeTrackThumbPositionFromOffset(&info, offset, &position));
    printf(" %d hi %d", (int)position, (int)HIThemeGetTrackThumbPositionFromOffset(&hi, &hioffset, &relative));
    printf(" %.1f live %d", (double)relative, (int)GetThemeTrackLiveValue(&info, 40, &value));
    printf(" %d hi %d", (int)value, (int)HIThemeGetTrackLiveValue(&hi, 40, &value));
    printf(" %d\n", (int)value);
    ControlPartCode parts[8] = {0};
    UInt32 count = 0;
    printf(" parts %d", (int)HIThemeGetTrackParts(&hi, &count, 8, parts));
    printf(" count %u:", (unsigned)count);
    for (UInt32 k = 0; k < count && k < 8; ++k)
        printf(" %d", parts[k]);
    printf("\n");
    static const ControlPartCode codes[] = {kControlIndicatorPart, kControlPageUpPart, kControlPageDownPart, kControlUpButtonPart, kControlDownButtonPart};
    for (int k = 0; k < 5; ++k) {
        h = CGRectZero;
        printf(" part %d", codes[k]);
        hirect("", HIThemeGetTrackPartBounds(&hi, codes[k], &h), h);
    }
    printf(" hit:");
    for (int along = 2; along < 200; along += 28) {
        Point p = {(bounds->top + bounds->bottom) / 2, bounds->left + along};
        HIPoint hp = {p.h, p.v};
        AppearancePartCode part = 77;
        ControlPartCode hipart = 77;
        int hit = HitTestThemeTrack(&info, p, &part), hihit = HIThemeHitTestTrack(&hi, &hp, &hipart);
        printf(" %d,%d,%d,%d", hit, hit ? part : 0, hihit, hihit ? hipart : 0);
    }
    printf("\n");
    DisposeRgn(rgn);
}

static void scrolling(void)
{
    static const Rect bar = {20, 30, 35, 230};
    Rect r = {0, 0, 0, 0};
    rect("scroll track", GetThemeScrollBarTrackRect(&bar, kThemeTrackActive, 0, true, &r), &r);
    HIScrollBarTrackInfo info = {0, kThemeTrackActive, 0, 50};
    HIRect h = CGRectZero, all = {{30, 20}, {200, 15}};
    hirect("hi scroll track", HIThemeGetScrollBarTrackRect(&all, &info, true, &h), h);
    for (int along = 5; along < 200; along += 38) {
        Point p = {27, 30 + along};
        HIPoint hp = {p.h, p.v};
        AppearancePartCode part = 77;
        ControlPartCode hipart = 77;
        int hit = HitTestThemeScrollBarArrows(&bar, kThemeTrackActive, 0, true, p, &r, &part);
        int hihit = HIThemeHitTestScrollBarArrows(&all, &info, true, &hp, &h, &hipart);
        printf(" %d,%d,%d,%d", hit, hit ? part : 0, hihit, hihit ? hipart : 0);
    }
    printf("\n");
}

static void windows(void)
{
    Rect content = {100, 100, 200, 300}, r = {0, 0, 0, 0};
    ThemeWindowMetrics metrics = {sizeof(metrics), 16, 60, 0, 0, 0};
    RgnHandle rgn = NewRgn();
    ThemeWindowAttributes all = kThemeWindowHasFullZoom | kThemeWindowHasCloseBox | kThemeWindowHasCollapseBox | kThemeWindowHasTitleText;
    HIRect hicontent = {{100, 100}, {200, 100}};
    HIThemeWindowDrawInfo info = {0, kThemeStateActive, kThemeDocumentWindow, all, 16, 60};
    static const struct {
        const char *name;
        int code;
    } codes[] = {{"title bar", kWindowTitleBarRgn}, {"close", kWindowCloseBoxRgn}, {"zoom", kWindowZoomBoxRgn},
                 {"collapse", kWindowCollapseBoxRgn}, {"structure", kWindowStructureRgn}, {"content", kWindowContentRgn}};
    for (unsigned k = 0; k < sizeof(codes) / sizeof(*codes); ++k) {
        region(codes[k].name, GetThemeWindowRegion(kThemeDocumentWindow, &content, kThemeStateActive, &metrics, all, codes[k].code, rgn), rgn);
        HIShapeRef s = NULL;
        shape(" hi", HIThemeGetWindowShape(&hicontent, &info, codes[k].code, &s), s);
    }
    static const Point points[] = {{150, 150}, {90, 200}, {10, 10}};
    for (int k = 0; k < 3; ++k) {
        AppearanceRegionCode code = 77;
        WindowRegionCode hicode = 77;
        HIPoint p = {points[k].h, points[k].v};
        int hit = GetThemeWindowRegionHit(kThemeDocumentWindow, &content, kThemeStateActive, &metrics, all, points[k], &code);
        int hihit = HIThemeGetWindowRegionHit(&hicontent, &info, &p, &hicode);
        printf("point %d: %d %d, %d %d\n", k, hit, hit ? code : 0, hihit, hihit ? hicode : 0);
    }
    Point origin = {50, 60};
    rect("grow box", GetThemeStandaloneGrowBoxBounds(origin, kThemeGrowRight | kThemeGrowDown, false, &r), &r);
    rect("small grow box", GetThemeStandaloneGrowBoxBounds(origin, kThemeGrowLeft | kThemeGrowUp, true, &r), &r);
    HIThemeGrowBoxDrawInfo grow = {0, kThemeStateActive, kHIThemeGrowBoxKindNormal, kThemeGrowRight | kThemeGrowDown, kHIThemeGrowBoxSizeNormal};
    HIPoint at = {60, 50};
    HIRect h = CGRectZero;
    hirect("hi grow box", HIThemeGetGrowBoxBounds(&at, &grow, &h), h);
    rect("text shadow", GetThemeTextShadowOutset(kThemeSystemFont, kThemeStateActive, &r), &r);
    ThemeTextColor colour = 77;
    static const ThemeBrush brushes[] = {kThemeBrushDocumentWindowBackground, kThemeBrushAlertBackgroundActive, kThemeBrushMenuBackgroundSelected, kThemeBrushBlack, kThemeBrushListViewBackground};
    printf("text for brushes");
    for (int k = 0; k < 5; ++k) {
        colour = 77;
        int err = HIThemeGetTextColorForThemeBrush(brushes[k], true, &colour);
        printf(" %d %d;", err, colour);
    }
    printf("\n");
    DisposeRgn(rgn);
}

int main(void)
{
    static const Rect bar = {20, 30, 35, 230}, slider = {20, 30, 45, 230};
    buttons();
    menus();
    tabs();
    track("scroll bar", kThemeMediumScrollBar, &bar, kThemeTrackHorizontal | kThemeTrackShowThumb);
    track("slider", kThemeMediumSlider, &slider, kThemeTrackHorizontal | kThemeTrackShowThumb);
    track("progress", kThemeMediumProgressBar, &bar, kThemeTrackHorizontal);
    scrolling();
    windows();
    return 0;
}
