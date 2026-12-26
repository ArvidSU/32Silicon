// sdk: 10.6
// The standard view kinds of Phase 4: creation values, kinds, parts, tags and value changes under
// posted clicks (docs/specs/carbon-controls.md, "Standard kinds", Phase 4). Expected results come
// from documentation:
// - Inside Macintosh ch. 5, pop-up menus: after creation the value is the first item, the minimum 1
//   and the maximum the number of items.
// - HIPopupButton.h: CreatePopupButtonControl, kControlPopupButtonMenuRefTag; kControlKindPopupButton.
// - HIButtonViews.h: bevel button behaviours (toggles, sticky); the radio group ("As controls are
//   embedded into it, the group sets up its value, min, and max to represent the number of embedded
//   items. The current value of the control is the index of the sub-control that is the current
//   'on' radio button"); CreateRoundButtonControl; the kind codes.
// - HISlider.h: CreateSliderControl and the tick mark and orientation calls; HILittleArrows.h: the
//   increment tag and "the little arrows control does not actually ever change its own value";
//   HIView.h: kHIViewFeatureInvertsUpDownValueMeaning for little arrows.
// - HIProgressViews.h: the indeterminate tag; HIClockView.h: "Value is set to 0 after control is
//   created".
// - HITabbedView.h: tabs, the content rectangle and enabled flag tags, ControlTabInfoRecV1, clicking a
//   tab changes the value ("when a tab is clicked its value changes automatically", HIView.h).
// - HIDisclosureViews.h: the disclosure button's minimum and maximum; auto-toggling triangles; the
//   displays-title calls and the last-value tag.
// - HIContainerViews.h: group boxes embed controls; the title rectangle tag; user panes.
// - HISegmentedView.h: segment defaults ("momentary, no attributes, zero value, enabled, no
//   command, no label"), radio segments and the view's value.
// - HIComboBox.h: items, "it will be appended to the end of the list", "Will return paramErr if the
//   index is out of bounds"; HISearchField.h: attributes, the implicit search icon attribute, the
//   descriptive text; HIScrollView.h: "You must specify either a horizontal or a vertical scroll
//   bar. If neither is passed, an error is returned", auto-hide off by default, the scrollable
//   protocol (kEventScrollableGetInfo, kEventScrollableScrollTo) and HIScrollViewCanNavigate.
// - Decisions in docs/specs/carbon-controls.md: tabs start at 1; the scroll view's missing-option
//   error is paramErr; page navigation moves by the view size less a line; the last value of a triangle;
//   segment index errors.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"

static WindowRef win;

static ControlPartCode click(ControlRef c, Point at)
{
    Point g = cc_global(win, at);
    ui_press(g.h, g.v);
    ui_step(kEventMouseUp, g.h, g.v);
    ui_run();
    ControlPartCode part = HandleControlClick(c, at, 0, NULL);
    ui_end();
    return part;
}

static void values(const char *label, ControlRef c)
{
    printf("%s value %d min %d max %d\n", label, c ? (int)GetControl32BitValue(c) : -99,
           c ? (int)GetControl32BitMinimum(c) : -99, c ? (int)GetControl32BitMaximum(c) : -99);
}

static HIPoint scrolled_to = {-1, -1};

static OSStatus scrollable(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    if (GetEventKind(event) == kEventScrollableGetInfo) {
        HISize image = {100, 1000}, view = {100, 100}, line = {10, 10};
        HIPoint origin = {0, 0};
        SetEventParameter(event, kEventParamImageSize, typeHISize, sizeof(image), &image);
        SetEventParameter(event, kEventParamViewSize, typeHISize, sizeof(view), &view);
        SetEventParameter(event, kEventParamLineSize, typeHISize, sizeof(line), &line);
        SetEventParameter(event, kEventParamOrigin, typeHIPoint, sizeof(origin), &origin);
        return noErr;
    }
    GetEventParameter(event, kEventParamOrigin, typeHIPoint, NULL, sizeof(scrolled_to), NULL, &scrolled_to);
    return noErr;
}

int main(void)
{
    win = ui_window(kDocumentWindowClass, 0, 50, 50, 450, 650, 'W');
    ShowWindow(win);
    SetPortWindowPort(win);
    ui_ready();
    Rect r;

    MenuRef menu = NULL, two = NULL;
    CreateNewMenu(200, 0, &menu);
    AppendMenuItemTextWithCFString(menu, CFSTR("One"), 0, 0, NULL);
    AppendMenuItemTextWithCFString(menu, CFSTR("Two"), 0, 0, NULL);
    AppendMenuItemTextWithCFString(menu, CFSTR("Three"), 0, 0, NULL);
    InsertMenu(menu, kInsertHierarchicalMenu);
    ControlRef popup = NULL;
    SetRect(&r, 10, 10, 200, 30);
    CreatePopupButtonControl(win, &r, CFSTR("Pick:"), 200, false, -1, teFlushLeft, normal, &popup);
    cc_kind("pop-up button kind", popup);
    values("pop-up button", popup);
    MenuRef got_menu = NULL;
    if (popup) GetControlData(popup, 0, kControlPopupButtonMenuRefTag, sizeof(got_menu), &got_menu, NULL);
    printf("menu by tag %d, by accessor %d, menu ID %d\n", got_menu == menu, popup && GetControlPopupMenuHandle(popup) == menu,
           popup ? GetControlPopupMenuID(popup) : 0);
    CreateNewMenu(201, 0, &two);
    AppendMenuItemTextWithCFString(two, CFSTR("A"), 0, 0, NULL);
    AppendMenuItemTextWithCFString(two, CFSTR("B"), 0, 0, NULL);
    if (popup) {
        SetControl32BitValue(popup, 3);
        SetControlPopupMenuHandle(popup, two);
    }
    values("new menu: pop-up button", popup);

    ControlRef toggles = NULL, sticky = NULL;
    SetRect(&r, 10, 40, 60, 70);
    CreateBevelButtonControl(win, &r, CFSTR("T"), kControlBevelButtonNormalBevel, kControlBehaviorToggles, NULL, 0, 0, 0,
                             &toggles);
    SetRect(&r, 70, 40, 120, 70);
    CreateBevelButtonControl(win, &r, CFSTR("S"), kControlBevelButtonNormalBevel, kControlBehaviorSticky, NULL, 0, 0, 0,
                             &sticky);
    cc_kind("bevel button kind", toggles);
    click(toggles, cc_centre(toggles));
    printf("toggling bevel button: %d", toggles ? (int)GetControl32BitValue(toggles) : -1);
    click(toggles, cc_centre(toggles));
    printf(" then %d; sticky:", toggles ? (int)GetControl32BitValue(toggles) : -1);
    click(sticky, cc_centre(sticky));
    printf(" %d", sticky ? (int)GetControl32BitValue(sticky) : -1);
    click(sticky, cc_centre(sticky));
    printf(" then %d\n", sticky ? (int)GetControl32BitValue(sticky) : -1);

    ControlRef group = NULL, r1 = NULL, r2 = NULL;
    SetRect(&r, 10, 80, 150, 160);
    CreateRadioGroupControl(win, &r, &group);
    cc_kind("radio group kind", group);
    values("empty radio group", group);
    SetRect(&r, 20, 90, 140, 110);
    CreateRadioButtonControl(win, &r, CFSTR("First"), 0, false, &r1);
    SetRect(&r, 20, 120, 140, 140);
    CreateRadioButtonControl(win, &r, CFSTR("Second"), 0, false, &r2);
    EmbedControl(r1, group);
    EmbedControl(r2, group);
    values("radio group with two buttons", group);
    click(r2, cc_centre(r2));
    ControlRef chosen = NULL;
    if (group) GetIndexedSubControl(group, (UInt16)GetControl32BitValue(group), &chosen);
    printf("second clicked: group %d, first %d, second %d, indexed is the second %d\n",
           group ? (int)GetControl32BitValue(group) : -1, r1 ? (int)GetControl32BitValue(r1) : -1,
           r2 ? (int)GetControl32BitValue(r2) : -1, chosen != NULL && chosen == r2);
    if (group) SetControl32BitValue(group, 1);
    printf("group set to 1: first %d, second %d\n", r1 ? (int)GetControl32BitValue(r1) : -1,
           r2 ? (int)GetControl32BitValue(r2) : -1);

    ControlRef slider = NULL;
    SetRect(&r, 200, 40, 400, 70);
    CreateSliderControl(win, &r, 5, 0, 10, kControlSliderPointsDownOrRight, 3, false, NULL, &slider);
    cc_kind("slider kind", slider);
    values("slider", slider);
    printf("ticks %d, orientation %d\n", slider ? (int)HISliderGetTickMarkCount(slider) : -1,
           slider ? HISliderGetThumbOrientation(slider) : -1);
    if (slider) {
        HISliderSetTickMarkCount(slider, 5);
        HISliderSetThumbOrientation(slider, kControlSliderPointsUpOrLeft);
    }
    printf("changed: ticks %d, orientation %d\n", slider ? (int)HISliderGetTickMarkCount(slider) : -1,
           slider ? HISliderGetThumbOrientation(slider) : -1);
    Point thumb;
    if (cc_region_centre(slider, kControlIndicatorPart, &thumb)) {
        Point far = {thumb.v, (short)(thumb.h + 120)}, g = cc_global(win, far);
        Point from = cc_global(win, thumb);
        ui_press(from.h, from.v);
        ui_step(kEventMouseDragged, g.h, g.v);
        ui_step(kEventMouseUp, g.h, g.v);
        ui_run();
        TrackControl(slider, thumb, NULL);
        ui_end();
    }
    printf("slider thumb dragged past the end %d\n", slider ? (int)GetControl32BitValue(slider) : -1);
    Point track = {thumb.v, 260};
    ControlPartCode track_part = TestControl(slider, track);
    click(slider, track);
    printf("slider track: part %d, value after a click %d\n", track_part, (int)GetControl32BitValue(slider));

    ControlRef upright = NULL;
    SetRect(&r, 580, 40, 610, 240);
    CreateSliderControl(win, &r, 0, 0, 10, kControlSliderPointsDownOrRight, 0, false, NULL, &upright);
    Point low = {230, 590}, middle = {140, 590}, high = {50, 590};
    printf("vertical slider at the minimum: parts %d %d %d", TestControl(upright, high), TestControl(upright, middle),
           TestControl(upright, low));
    SetControl32BitValue(upright, 10);
    printf(", at the maximum %d %d %d", TestControl(upright, high), TestControl(upright, middle), TestControl(upright, low));
    click(upright, middle);
    printf(", after a click in the middle %d\n", (int)GetControl32BitValue(upright));

    ControlRef arrows = NULL;
    SetRect(&r, 420, 40, 435, 62);
    CreateLittleArrowsControl(win, &r, 5, 0, 10, 2, &arrows);
    cc_kind("little arrows kind", arrows);
    SInt32 increment = 0;
    if (arrows) GetControlData(arrows, 0, kControlLittleArrowsIncrementValueTag, sizeof(increment), &increment, NULL);
    HIViewFeatures features = 0;
    if (arrows) HIViewGetFeatures(arrows, &features);
    Point up = {45, 427}, down = {57, 427};
    printf("little arrows parts %d %d\n", TestControl(arrows, up), TestControl(arrows, down));
    ControlPartCode part = click(arrows, up);
    printf("little arrows: increment %d, inverted %d, up part %d, value unchanged %d\n", (int)increment,
           (features & kHIViewFeatureInvertsUpDownValueMeaning) != 0, part,
           arrows && GetControl32BitValue(arrows) == 5);

    ControlRef progress = NULL;
    SetRect(&r, 200, 80, 400, 96);
    CreateProgressBarControl(win, &r, 30, 0, 100, false, &progress);
    cc_kind("progress bar kind", progress);
    Boolean indeterminate = true;
    if (progress) GetControlData(progress, 0, kControlProgressBarIndeterminateTag, sizeof(indeterminate), &indeterminate, NULL);
    printf("progress: value %d, indeterminate %d", progress ? (int)GetControl32BitValue(progress) : -1, indeterminate);
    indeterminate = true;
    if (progress) SetControlData(progress, 0, kControlProgressBarIndeterminateTag, sizeof(indeterminate), &indeterminate);
    indeterminate = false;
    if (progress) GetControlData(progress, 0, kControlProgressBarIndeterminateTag, sizeof(indeterminate), &indeterminate, NULL);
    printf(" then %d, part %d\n", indeterminate, progress ? TestControl(progress, cc_centre(progress)) : -1);
    ControlRef relevance = NULL, chasing = NULL;
    SetRect(&r, 200, 100, 300, 112);
    CreateRelevanceBarControl(win, &r, 3, 0, 10, &relevance);
    SetRect(&r, 310, 100, 326, 116);
    CreateChasingArrowsControl(win, &r, &chasing);
    cc_kind("relevance bar kind", relevance);
    cc_kind("chasing arrows kind", chasing);

    ControlButtonContentInfo none;
    memset(&none, 0, sizeof(none));
    ControlTabEntry entries[3] = {{&none, CFSTR("One"), true}, {&none, CFSTR("Two"), true}, {&none, CFSTR("Three"), true}};
    ControlRef tabs = NULL;
    SetRect(&r, 10, 180, 400, 300);
    CreateTabsControl(win, &r, kControlTabSizeLarge, kControlTabDirectionNorth, 3, entries, &tabs);
    cc_kind("tabs kind", tabs);
    values("tabs", tabs);
    Rect pane = {0, 0, 0, 0};
    if (tabs) GetTabContentRect(tabs, &pane);
    printf("content rect inside the bounds %d\n", tabs && ui_rect_inside(&pane, &r) && !EmptyRect(&pane));
    ControlTabInfoRecV1 tab_info;
    memset(&tab_info, 0, sizeof(tab_info));
    tab_info.version = kControlTabInfoVersionOne;
    if (tabs) GetControlData(tabs, 2, kControlTabInfoTag, sizeof(tab_info), &tab_info, NULL);
    ui_cfstring("tab 2 name", tab_info.name);
    if (tab_info.name) CFRelease(tab_info.name);
    Point second;
    part = cc_region_centre(tabs, 2, &second) ? click(tabs, second) : 0;
    printf("second tab clicked: part %d, value %d\n", part, tabs ? (int)GetControl32BitValue(tabs) : -1);
    if (tabs) SetTabEnabled(tabs, 3, false);
    Boolean enabled = true;
    if (tabs) GetControlData(tabs, 3, kControlTabEnabledFlagTag, sizeof(enabled), &enabled, NULL);
    Point third;
    part = cc_region_centre(tabs, 3, &third) ? TestControl(tabs, third) : -1;
    printf("third tab disabled: enabled %d, part %d\n", enabled, part);
    ControlTabInfoRecV1 bad;
    memset(&bad, 0, sizeof(bad));
    bad.version = 7;
    printf("tab info version 7 %d\n", tabs ? (int)GetControlData(tabs, 1, kControlTabInfoTag, sizeof(bad), &bad, NULL) : 0);

    ControlRef triangle = NULL, button = NULL;
    SetRect(&r, 420, 80, 520, 96);
    CreateDisclosureTriangleControl(win, &r, kControlDisclosureTrianglePointDefault, CFSTR("More"), 0, true, true, &triangle);
    cc_kind("disclosure triangle kind", triangle);
    printf("displays title %d", triangle ? HIDisclosureTriangleGetDisplaysTitle(triangle) : -1);
    Point tri;
    part = cc_region_centre(triangle, kControlTrianglePart, &tri) ? click(triangle, tri) : 0;
    SInt16 last = -1;
    if (triangle) GetControlData(triangle, 0, kControlTriangleLastValueTag, sizeof(last), &last, NULL);
    printf(", clicked: part %d, value %d, last value %d\n", part, triangle ? (int)GetControl32BitValue(triangle) : -1, last);
    SetRect(&r, 420, 110, 445, 135);
    CreateDisclosureButtonControl(win, &r, kControlDisclosureButtonClosed, true, &button);
    cc_kind("disclosure button kind", button);
    values("disclosure button", button);

    ControlRef box = NULL, inner = NULL;
    SetRect(&r, 10, 310, 200, 390);
    CreateGroupBoxControl(win, &r, CFSTR("Group"), true, &box);
    cc_kind("group box kind", box);
    SetRect(&r, 20, 340, 120, 360);
    CreateCheckBoxControl(win, &r, CFSTR("Inside"), 0, false, &inner);
    printf("embed into a group box %d\n", (int)EmbedControl(inner, box));
    Rect title = {0, 0, 0, 0};
    if (box) GetControlData(box, 0, kControlGroupBoxTitleRectTag, sizeof(title), &title, NULL);
    GetControlBounds(box, &r);
    printf("title rect inside the bounds %d\n", ui_rect_inside(&title, &r) && !EmptyRect(&title));
    ControlRef placard = NULL, header = NULL, separator = NULL, clock = NULL;
    SetRect(&r, 210, 310, 300, 330);
    CreatePlacardControl(win, &r, &placard);
    SetRect(&r, 210, 340, 400, 360);
    CreateWindowHeaderControl(win, &r, false, &header);
    SetRect(&r, 210, 370, 400, 372);
    CreateSeparatorControl(win, &r, &separator);
    SetRect(&r, 420, 310, 520, 330);
    CreateClockControl(win, &r, kControlClockTypeHourMinuteSecond, kControlClockFlagDisplayOnly, &clock);
    cc_kind("placard kind", placard);
    cc_kind("window header kind", header);
    cc_kind("separator kind", separator);
    cc_kind("clock kind", clock);
    printf("clock value %d\n", clock ? (int)GetControl32BitValue(clock) : -1);
    ControlRef round = NULL;
    SetRect(&r, 530, 310, 560, 340);
    CreateRoundButtonControl(win, &r, kControlRoundButtonNormalSize, NULL, &round);
    cc_kind("round button kind", round);

    HIViewRef segments = NULL;
    HISegmentedViewCreate(NULL, &segments);
    cc_kind("segmented view kind", segments);
    if (segments) HISegmentedViewSetSegmentCount(segments, 3);
    printf("segments %d: behaviour %d, attributes %d, value %d, enabled %d, command %d\n",
           segments ? (int)HISegmentedViewGetSegmentCount(segments) : -1,
           segments ? (int)HISegmentedViewGetSegmentBehavior(segments, 1) : -1,
           segments ? (int)HISegmentedViewGetSegmentAttributes(segments, 1) : -1,
           segments ? (int)HISegmentedViewGetSegmentValue(segments, 1) : -1,
           segments ? HISegmentedViewIsSegmentEnabled(segments, 1) : -1,
           segments ? (int)HISegmentedViewGetSegmentCommand(segments, 1) : -1);
    CFStringRef label = (CFStringRef)1;
    if (segments) HISegmentedViewCopySegmentLabel(segments, 1, &label);
    printf("no label NULL %d\n", label == NULL);
    if (segments) {
        HISegmentedViewSetSegmentBehavior(segments, 1, kHISegmentBehaviorRadio);
        HISegmentedViewSetSegmentBehavior(segments, 2, kHISegmentBehaviorRadio);
        HISegmentedViewSetSegmentLabel(segments, 2, CFSTR("Two"));
        HIViewSetValue(segments, 2);
    }
    label = NULL;
    if (segments) HISegmentedViewCopySegmentLabel(segments, 2, &label);
    ui_cfstring("segment 2 label", label);
    if (label) CFRelease(label);
    printf("view value 2: segment 1 %d, segment 2 %d\n", segments ? (int)HISegmentedViewGetSegmentValue(segments, 1) : -1,
           segments ? (int)HISegmentedViewGetSegmentValue(segments, 2) : -1);
    printf("segment index 0 %d\n", segments ? (int)HISegmentedViewSetSegmentCommand(segments, 0, 'zero') : 0);

    HIViewRef combo = NULL;
    HIRect cb = CGRectMake(0, 0, 150, 22);
    HIComboBoxCreate(&cb, CFSTR("one"), NULL, NULL, kHIComboBoxStandardAttributes, &combo);
    cc_kind("combo box kind", combo);
    CFIndex index = -1;
    if (combo) {
        HIComboBoxAppendTextItem(combo, CFSTR("a"), NULL);
        HIComboBoxAppendTextItem(combo, CFSTR("b"), &index);
        HIComboBoxInsertTextItemAtIndex(combo, 0, CFSTR("z"));
        HIComboBoxInsertTextItemAtIndex(combo, 99, CFSTR("end"));
    }
    printf("combo: visible %d, count %d, append index %d, items", combo ? HIViewIsVisible(combo) : -1,
           combo ? (int)HIComboBoxGetItemCount(combo) : -1, (int)index);
    for (CFIndex k = 0; combo && k < (CFIndex)HIComboBoxGetItemCount(combo); ++k) {
        CFStringRef item = NULL;
        char text[16] = "";
        HIComboBoxCopyTextItemAtIndex(combo, k, &item);
        if (item) {
            CFStringGetCString(item, text, sizeof(text), kCFStringEncodingUTF8);
            CFRelease(item);
        }
        printf(" %s", text);
    }
    CFStringRef out = NULL;
    printf("\ncopy out of range %d, remove 0 %d, count %d, list visible %d\n",
           combo ? (int)HIComboBoxCopyTextItemAtIndex(combo, 10, &out) : 0,
           combo ? (int)HIComboBoxRemoveItemAtIndex(combo, 0) : 0, combo ? (int)HIComboBoxGetItemCount(combo) : -1,
           combo ? HIComboBoxIsListVisible(combo) : -1);

    HIViewRef search = NULL;
    HISearchFieldCreate(NULL, kHISearchFieldAttributesCancel, NULL, CFSTR("Find"), &search);
    cc_kind("search field kind", search);
    OptionBits attributes = 0;
    if (search) HISearchFieldGetAttributes(search, &attributes);
    CFStringRef described = NULL;
    if (search) HISearchFieldCopyDescriptiveText(search, &described);
    ui_cfstring("descriptive text", described);
    if (described) CFRelease(described);
    printf("search attributes %u", (unsigned)attributes);
    MenuRef found = NULL;
    if (search) {
        HISearchFieldSetSearchMenu(search, menu);
        HISearchFieldGetSearchMenu(search, &found);
        HISearchFieldGetAttributes(search, &attributes);
    }
    printf(", with a menu %u, menu right %d\n", (unsigned)attributes, found == menu);

    HIViewRef scroll = NULL;
    printf("scroll view without scroll bars %d\n", (int)HIScrollViewCreate(0, &scroll));
    HIScrollViewCreate(kHIScrollViewOptionsVertScroll, &scroll);
    cc_kind("scroll view kind", scroll);
    printf("auto hide %d\n", scroll ? HIScrollViewGetScrollBarAutoHide(scroll) : -1);
    HIViewRef document = NULL;
    if (scroll) {
        HIViewRef content = NULL;
        HIImageViewCreate(NULL, &document);
        EventTypeSpec kinds[] = {{kEventClassScrollable, kEventScrollableGetInfo},
                                 {kEventClassScrollable, kEventScrollableScrollTo}};
        if (document) InstallEventHandler(GetControlEventTarget(document), NewEventHandlerUPP(scrollable), 2, kinds, NULL, NULL);
        HIRect frame = CGRectMake(0, 0, 116, 100);
        HIViewSetFrame(scroll, &frame);
        if (document) HIViewAddSubview(scroll, document);
        WindowRef composited = ui_window(kDocumentWindowClass, kWindowCompositingAttribute, 470, 50, 600, 300, 'C');
        HIViewFindByID(HIViewGetRoot(composited), kHIViewWindowContentID, &content);
        HIViewAddSubview(content, scroll);
        HIViewSetVisible(scroll, true);
        HIViewSetVisible(document, true);
    }
    printf("can navigate: up %d, down %d\n", scroll ? HIScrollViewCanNavigate(scroll, kHIScrollViewPageUp) : -1,
           scroll ? HIScrollViewCanNavigate(scroll, kHIScrollViewPageDown) : -1);
    if (scroll) HIScrollViewNavigate(scroll, kHIScrollViewPageDown);
    printf("page down scrolls to %d %d\n", (int)scrolled_to.x, (int)scrolled_to.y);
    cc_flush();
    DisposeWindow(win);
    return 0;
}
