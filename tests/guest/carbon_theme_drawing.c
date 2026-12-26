// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

enum { WIDE = 240, HIGH = 120 };

static GWorldPtr world;
static CGContextRef context;
static unsigned char pixels[HIGH][WIDE * 4];
static int calls;

static void clear(void)
{
    Rect all = {0, 0, HIGH, WIDE};
    RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF}, black = {0, 0, 0};
    RGBForeColor(&black);
    RGBBackColor(&white);
    EraseRect(&all);
    memset(pixels, 0xFF, sizeof(pixels));
}

static void classic(const char *name, OSStatus err)
{
    int marks = 0;
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    PixMapHandle map = GetGWorldPixMap(world);
    const char *base = GetPixBaseAddr(map);
    int row = GetPixRowBytes(map);
    for (int v = 0; v < HIGH; ++v)
        for (int h = 0; h < WIDE; ++h) {
            const unsigned char *p = (const unsigned char *)base + v * row + h * 4;
            marks += p[1] != 0xFF || p[2] != 0xFF || p[3] != 0xFF;
        }
    printf("%s %d %s\n", name, (int)err, marks ? "drawn" : "blank");
    clear();
}

static void quartz(const char *name, OSStatus err)
{
    int marks = 0;
    CGContextFlush(context);
    for (int v = 0; v < HIGH; ++v)
        for (int h = 0; h < WIDE; ++h)
            marks += pixels[v][h * 4] != 0xFF || pixels[v][h * 4 + 1] != 0xFF || pixels[v][h * 4 + 2] != 0xFF;
    printf("%s %d %s\n", name, (int)err, marks ? "drawn" : "blank");
    clear();
}

static void erase(const Rect *bounds, UInt32 data, SInt16 depth, Boolean colour) { ++calls; }
static void item(const Rect *bounds, SInt16 depth, Boolean colour, UInt32 data) { ++calls; }
static void label(const Rect *bounds, ThemeButtonKind kind, const ThemeButtonDrawInfo *info, UInt32 data, SInt16 depth, Boolean colour) { ++calls; }
static void tab_title(const Rect *bounds, ThemeTabStyle style, ThemeTabDirection direction, SInt16 depth, Boolean colour, UInt32 data) { ++calls; }
static void title(const Rect *bounds, SInt16 depth, Boolean colour, UInt32 data) { ++calls; }

static void called(const char *name)
{
    printf("  %s called %d\n", name, calls);
    calls = 0;
}

static void quickdraw(void)
{
    static const Rect box = {30, 40, 70, 200}, line = {40, 40, 43, 200}, bar = {20, 20, 35, 220};
    ThemeButtonDrawInfo info = {kThemeStateActive, kThemeButtonOn, kThemeAdornmentNone};
    Point origin = {40, 50};
    Rect r = {0, 0, 0, 0};
    classic("button", DrawThemeButton(&box, kThemePushButton, &info, NULL, NewThemeEraseUPP((ThemeEraseProcPtr)erase), NewThemeButtonDrawUPP((ThemeButtonDrawProcPtr)label), 5));
    called("erase and label");
    classic("chasing arrows", DrawThemeChasingArrows(&box, 3, kThemeStateActive, NULL, 0));
    classic("edit frame", DrawThemeEditTextFrame(&box, kThemeStateActive));
    classic("focus", DrawThemeFocusRect(&box, true));
    classic("no focus", DrawThemeFocusRect(&box, false));
    RgnHandle rgn = NewRgn();
    RectRgn(rgn, &box);
    classic("focus region", DrawThemeFocusRegion(rgn, true));
    classic("generic well", DrawThemeGenericWell(&box, kThemeStateActive, true));
    classic("list frame", DrawThemeListBoxFrame(&box, kThemeStateActive));
    classic("menu background", DrawThemeMenuBackground(&box, kThemeMenuTypePullDown));
    classic("menu bar", DrawThemeMenuBarBackground(&bar, kThemeMenuBarNormal, 0));
    classic("selected item", DrawThemeMenuItem(&box, &line, 30, 70, kThemeMenuSelected, kThemeMenuItemPlain, NewMenuItemDrawingUPP((MenuItemDrawingProcPtr)item), 0));
    called("item");
    classic("menu separator", DrawThemeMenuSeparator(&line));
    classic("menu title", DrawThemeMenuTitle(&bar, &bar, kThemeMenuSelected, 0, NewMenuTitleDrawingUPP((MenuTitleDrawingProcPtr)item), 0));
    called("title");
    classic("modeless frame", DrawThemeModelessDialogFrame(&box, kThemeStateActive));
    classic("popup arrow", DrawThemePopupArrow(&box, kThemeArrowDown, kThemeArrow9pt, kThemeStateActive, NULL, 0));
    classic("primary group", DrawThemePrimaryGroup(&box, kThemeStateActive));
    classic("secondary group", DrawThemeSecondaryGroup(&box, kThemeStateActive));
    classic("separator", DrawThemeSeparator(&line, kThemeStateActive));
    classic("scroll arrows", DrawThemeScrollBarArrows(&bar, kThemeTrackActive, 0, true, &r));
    classic("scroll delimiters", DrawThemeScrollBarDelimiters(kThemeDocumentWindow, &box, kThemeStateActive, 0));
    classic("grow box", DrawThemeStandaloneGrowBox(origin, kThemeGrowRight | kThemeGrowDown, false, kThemeStateActive));
    classic("no grow box", DrawThemeStandaloneNoGrowBox(origin, kThemeGrowRight | kThemeGrowDown, false, kThemeStateActive));
    classic("tab", DrawThemeTab(&box, kThemeTabFront, kThemeTabNorth, NewThemeTabTitleDrawUPP((ThemeTabTitleDrawProcPtr)tab_title), 0));
    called("tab title");
    classic("tab pane", DrawThemeTabPane(&box, kThemeStateActive));
    classic("tick mark", DrawThemeTickMark(&line, kThemeStateActive));
    classic("window header", DrawThemeWindowHeader(&box, kThemeStateActive));
    classic("list header", DrawThemeWindowListViewHeader(&box, kThemeStateActive));
    ThemeWindowMetrics metrics = {sizeof(metrics), 16, 60, 0, 0, 0};
    classic("window frame", DrawThemeWindowFrame(kThemeDocumentWindow, &box, kThemeStateActive, &metrics, kThemeWindowHasCloseBox | kThemeWindowHasTitleText,
                                                 NewWindowTitleDrawingUPP((WindowTitleDrawingProcPtr)title), 0));
    called("window title");
    classic("close widget", DrawThemeTitleBarWidget(kThemeDocumentWindow, &box, kThemeStateActive, &metrics, kThemeWindowHasCloseBox, kThemeWidgetCloseBox));
    ThemeTrackDrawInfo track;
    memset(&track, 0, sizeof(track));
    track.kind = kThemeMediumSlider;
    track.bounds = box;
    track.max = 100;
    track.value = 50;
    track.attributes = kThemeTrackHorizontal | kThemeTrackShowThumb;
    track.enableState = kThemeTrackActive;
    classic("track", DrawThemeTrack(&track, NULL, NULL, 0));
    classic("tick marks", DrawThemeTrackTickMarks(&track, 5, NULL, 0));
    printf("apply background %d\n", (int)ApplyThemeBackground(kThemeBackgroundPlacard, &box, kThemeStateActive, 32, true));
    ThemeDrawingState state = NULL;
    GetThemeDrawingState(&state);
    printf("dispose state %d\n", (int)DisposeThemeDrawingState(state));
    ZoomRects(&box, &line, 2, kZoomNoAcceleration);
    DisposeRgn(rgn);
}

static void hitheme(void)
{
    static const HIRect box = {{40, 30}, {160, 40}}, line = {{40, 40}, {160, 3}}, bar = {{20, 20}, {200, 15}};
    static const HIPoint origin = {50, 40};
    const HIThemeOrientation up = kHIThemeOrientationNormal;
    HIRect out;
#define DRAW(name, type, call, ...)                                                                                                        \
    do {                                                                                                                                  \
        type info = {0, __VA_ARGS__};                                                                                                     \
        quartz(name, call);                                                                                                               \
    } while (0)
    DRAW("background", HIThemeBackgroundDrawInfo, HIThemeDrawBackground(&box, &info, context, up), kThemeStateActive, kThemeBackgroundPlacard);
    DRAW("chasing arrows", HIThemeChasingArrowsDrawInfo, HIThemeDrawChasingArrows(&box, &info, context, up), kThemeStateActive, 3);
    quartz("focus", HIThemeDrawFocusRect(&box, true, context, up));
    DRAW("frame", HIThemeFrameDrawInfo, HIThemeDrawFrame(&box, &info, context, up), kHIThemeFrameTextFieldSquare, kThemeStateActive, false);
    DRAW("generic well", HIThemeButtonDrawInfo, HIThemeDrawGenericWell(&box, &info, context, up), kThemeStateActive, 0, 0, 0);
    DRAW("grabber", HIThemeGrabberDrawInfo, HIThemeDrawGrabber(&box, &info, context, up), kThemeStateActive);
    DRAW("group box", HIThemeGroupBoxDrawInfo, HIThemeDrawGroupBox(&box, &info, context, up), kThemeStateActive, kHIThemeGroupBoxKindPrimary);
    DRAW("grow box", HIThemeGrowBoxDrawInfo, HIThemeDrawGrowBox(&origin, &info, context, up), kThemeStateActive, kHIThemeGrowBoxKindNormal,
         kThemeGrowRight | kThemeGrowDown, kHIThemeGrowBoxSizeNormal);
    DRAW("header", HIThemeHeaderDrawInfo, HIThemeDrawHeader(&box, &info, context, up), kThemeStateActive, kHIThemeHeaderKindWindow);
    DRAW("menu bar", HIThemeMenuBarDrawInfo, HIThemeDrawMenuBarBackground(&bar, &info, context, up), kThemeMenuBarNormal, 0);
    DRAW("menu item", HIThemeMenuItemDrawInfo, HIThemeDrawMenuItem(&box, &bar, &info, context, up, &out), kThemeMenuItemPlain, kThemeMenuSelected);
    DRAW("menu separator", HIThemeMenuItemDrawInfo, HIThemeDrawMenuSeparator(&box, &line, &info, context, up), kThemeMenuItemPlain, kThemeMenuActive);
    DRAW("menu title", HIThemeMenuTitleDrawInfo, HIThemeDrawMenuTitle(&bar, &bar, &info, context, up, &out), kThemeMenuSelected, 0, 0);
    DRAW("splitter", HIThemeSplitterDrawInfo, HIThemeDrawPaneSplitter(&bar, &info, context, up), kThemeStateActive, kHIThemeSplitterAdornmentNone);
    DRAW("placard", HIThemePlacardDrawInfo, HIThemeDrawPlacard(&box, &info, context, up), kThemeStateActive);
    DRAW("popup arrow", HIThemePopupArrowDrawInfo, HIThemeDrawPopupArrow(&box, &info, context, up), kThemeStateActive, kThemeArrowDown, kThemeArrow9pt);
    DRAW("delimiters", HIThemeScrollBarDelimitersDrawInfo, HIThemeDrawScrollBarDelimiters(&box, &info, context, up), kThemeStateActive, kThemeDocumentWindow, 0);
    DRAW("separator", HIThemeSeparatorDrawInfo, HIThemeDrawSeparator(&line, &info, context, up), kThemeStateActive);
    DRAW("tab", HIThemeTabDrawInfo, HIThemeDrawTab(&box, &info, context, up, &out), kThemeTabFront, kThemeTabNorth, kHIThemeTabSizeNormal, 0);
    DRAW("tab pane", HIThemeTabPaneDrawInfo, HIThemeDrawTabPane(&box, &info, context, up), kThemeStateActive, kThemeTabNorth, kHIThemeTabSizeNormal);
    DRAW("tick mark", HIThemeTickMarkDrawInfo, HIThemeDrawTickMark(&line, &info, context, up), kThemeStateActive);
    DRAW("window frame", HIThemeWindowDrawInfo, HIThemeDrawWindowFrame(&box, &info, context, up, &out), kThemeStateActive, kThemeDocumentWindow,
         kThemeWindowHasCloseBox, 16, 60);
    DRAW("window widget", HIThemeWindowWidgetDrawInfo, HIThemeDrawTitleBarWidget(&box, &info, context, up), kThemeStateActive, kThemeWidgetCloseBox,
         kThemeStateActive, kThemeDocumentWindow, kThemeWindowHasCloseBox, 16, 60);
    HIThemeSegmentDrawInfo segment = {1, kThemeStateActive, kThemeButtonOn, kHIThemeSegmentSizeNormal, kHIThemeSegmentKindNormal, kHIThemeSegmentPositionOnly, 0};
    quartz("segment", HIThemeDrawSegment(&box, &segment, context, up));
    HIThemeTrackDrawInfo track;
    memset(&track, 0, sizeof(track));
    track.kind = kThemeMediumSlider;
    track.bounds = box;
    track.max = 100;
    track.attributes = kThemeTrackHorizontal | kThemeTrackShowThumb;
    track.enableState = kThemeTrackActive;
    quartz("tick marks", HIThemeDrawTrackTickMarks(&track, 5, context, up));
    HIThemeBackgroundDrawInfo back = {0, kThemeStateActive, kThemeBackgroundWindowHeader};
    OSStatus err = HIThemeApplyBackground(&box, &back, context, up);
    CGContextFillRect(context, box);
    quartz("applied background", err);
    err = HIThemeSetStroke(kThemeBrushBlack, NULL, context, up);
    CGContextStrokeRect(context, box);
    quartz("stroke", err);
    err = HIThemeSetTextFill(kThemeTextColorBlack, NULL, context, up);
    CGContextFillRect(context, box);
    quartz("text fill", err);
    CGContextSaveGState(context);
    err = HIThemeBeginFocus(context, kHIThemeFocusRingAbove, NULL);
    CGContextFillRect(context, box);
    printf("end focus %d\n", (int)HIThemeEndFocus(context));
    CGContextRestoreGState(context);
    quartz("focus group", err);
}

int main(void)
{
    Rect all = {0, 0, HIGH, WIDE};
    NewGWorld(&world, 32, &all, NULL, NULL, 0);
    SetGWorld(world, NULL);
    LockPixels(GetGWorldPixMap(world));
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    context = CGBitmapContextCreate(pixels, WIDE, HIGH, 8, WIDE * 4, space, kCGImageAlphaNoneSkipLast);
    CGContextTranslateCTM(context, 0, HIGH);
    CGContextScaleCTM(context, 1, -1);
    clear();
    quickdraw();
    hitheme();
    return 0;
}
