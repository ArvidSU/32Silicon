// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static WindowRef window;
static HIViewRef content;
static const Rect box = {20, 20, 60, 220};

static void add(HIViewRef v, CGFloat y)
{
    HIRect r = {{20, y}, {200, 40}};
    HIViewAddSubview(content, v);
    HIViewSetFrame(v, &r);
    HIViewSetVisible(v, true);
}

static CGImageRef picture(int width, int height)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, 0, space, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, width, height));
    CGImageRef image = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return image;
}

static void values(void)
{
    HIViewRef v = NULL, push = NULL;
    CreateSliderControl(window, &box, 5, 0, 10, kControlSliderDoesNotPoint, 0, false, NULL, &v);
    CreatePushButtonControl(window, &box, CFSTR("Go"), &push);
    HIViewKind kind = {0, 0};
    printf("kind %d", (int)HIViewGetKind(v, &kind));
    printf(" %08x %08x\n", (unsigned)kind.signature, (unsigned)kind.kind);
    printf("range %d..%d..%d", (int)HIViewGetMinimum(v), (int)HIViewGetValue(v), (int)HIViewGetMaximum(v));
    printf(" set %d %d %d", (int)HIViewSetMinimum(v, -100000), (int)HIViewSetMaximum(v, 100000), (int)HIViewSetValue(v, 70000));
    printf(" %d..%d..%d", (int)HIViewGetMinimum(v), (int)HIViewGetValue(v), (int)HIViewGetMaximum(v));
    printf(" above %d is %d", (int)HIViewSetValue(v, 200000), (int)HIViewGetValue(v));
    printf(" below %d is %d", (int)HIViewSetValue(v, -200000), (int)HIViewGetValue(v));
    printf(" lower maximum %d is %d\n", (int)HIViewSetMaximum(v, -100001), (int)HIViewGetValue(v));
    printf("view size %d", (int)HIViewGetViewSize(v));
    printf(" set %d", (int)HIViewSetViewSize(v, 33));
    printf(" %d of a null view %d\n", (int)HIViewGetViewSize(v), (int)HIViewSetValue(NULL, 1));
    UInt32 command = 77;
    printf("command %d", (int)HIViewGetCommandID(push, &command));
    printf(" %u set %d", (unsigned)command, (int)HIViewSetCommandID(push, 'okay'));
    printf(" %d", (int)HIViewGetCommandID(push, &command));
    printf(" %08x classic %d", (unsigned)command, (int)GetControlCommandID(push, &command));
    printf(" %08x\n", (unsigned)command);
    printf("hilite %d", (int)HIViewSetHilite(push, kControlButtonPart));
    printf(" %d back %d", GetControlHilite(push), (int)HIViewSetHilite(push, 0));
    printf(" %d\n", GetControlHilite(push));
    printf("region changed %d reshape %d\n", (int)HIViewRegionChanged(push, kControlStructureMetaPart), (int)HIViewReshapeStructure(push));
    printf("scale %.1f", (double)HIGetScaleFactor());
    HISize size = {12, 34};
    HISizeConvert(&size, kHICoordSpace72DPIGlobal, NULL, kHICoordSpaceScreenPixel, NULL);
    printf(" size %.0f,%.0f\n", (double)size.width, (double)size.height);
}

static void text(void)
{
    HIViewRef v = NULL, user = NULL;
    CreateStaticTextControl(window, &box, CFSTR("Hello"), NULL, &v);
    CreateUserPaneControl(window, &box, 0, &user);
    HIThemeTextInfo info;
    memset(&info, 0, sizeof(info));
    printf("text info %d", (int)HIViewGetThemeTextInfo(v, 0, 1, &info));
    printf(" version %u font %d h %d v %d trunc %d font ref %d\n", (unsigned)info.version, info.fontID, info.horizontalFlushness,
           info.verticalFlushness, info.truncationPosition, info.font != NULL);
    printf("set h %d v %d trunc %d", (int)HIViewSetTextHorizontalFlush(v, 0, kHIThemeTextHorizontalFlushCenter),
           (int)HIViewSetTextVerticalFlush(v, 0, kHIThemeTextVerticalFlushBottom), (int)HIViewSetTextTruncation(v, 0, kHIThemeTextTruncationMiddle));
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 19, NULL);
    printf(" font %d\n", (int)HIViewSetTextFont(v, 0, font));
    memset(&info, 0, sizeof(info));
    printf("text info %d", (int)HIViewGetThemeTextInfo(v, 0, 1, &info));
    printf(" version %u font %d h %d v %d trunc %d font ref %d\n", (unsigned)info.version, info.fontID, info.horizontalFlushness,
           info.verticalFlushness, info.truncationPosition, info.font != NULL);
    printf("size %.0f\n", info.font ? (double)CTFontGetSize(info.font) : 0.0);
    printf("of a pane %d version two %d\n", (int)HIViewSetTextHorizontalFlush(user, 0, 1), (int)HIViewGetThemeTextInfo(v, 0, 2, &info));
    unsigned char pixels[4 * 4 * 4];
    memset(pixels, 0xFF, sizeof(pixels));
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(pixels, 4, 4, 8, 16, space, kCGImageAlphaPremultipliedLast);
    printf("text colour %d\n", (int)HIViewSetUpTextColor(v, ctx));
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
}

static void images(void)
{
    HIViewRef v = NULL, bevel = NULL;
    CGImageRef red = picture(32, 24), got = NULL;
    ControlButtonContentInfo none;
    memset(&none, 0, sizeof(none));
    CreateBevelButtonControl(window, &box, CFSTR("B"), 0, 0, &none, 0, 0, 0, &bevel);
    HIViewContentInfo info, back;
    info.contentType = kHIViewContentCGImageRef;
    info.u.imageRef = red;
    printf("set image %d", (int)HIViewSetImageContent(bevel, 0, &info));
    memset(&back, 0, sizeof(back));
    printf(" get %d", (int)HIViewCopyImageContentWithSize(bevel, 0, sizeof(back), &back));
    printf(" type %d same %d\n", (int)back.contentType, back.u.imageRef == red);
    CFIndex before = CFGetRetainCount(red);
    HIViewRetainImageContent(&info);
    printf("retained %d", (int)(CFGetRetainCount(red) - before));
    HIViewReleaseImageContent(&info);
    printf(" released %d type %d\n", (int)(CFGetRetainCount(red) - before), (int)info.contentType);
    HIImageViewCreate(red, &v);
    add(v, 100);
    printf("image view opaque %d", (int)HIImageViewIsOpaque(v));
    printf(" fit %d", HIImageViewGetScaleToFit(v));
    printf(" set %d %d", (int)HIImageViewSetScaleToFit(v, true), HIImageViewGetScaleToFit(v));
    printf(" transform %u set %d %u", (unsigned)HIImageViewGetAutoTransform(v),
           (int)HIImageViewSetAutoTransform(v, kHIImageViewAutoTransformOnDisable), (unsigned)HIImageViewGetAutoTransform(v));
    got = HIImageViewCopyImage(v);
    printf(" same image %d\n", got == red);
}

static void segments(void)
{
    HIViewRef v = NULL;
    HIRect r = {{20, 150}, {300, 25}};
    HISegmentedViewCreate(&r, &v);
    add(v, 150);
    printf("segments %u set %d", (unsigned)HISegmentedViewGetSegmentCount(v), (int)HISegmentedViewSetSegmentCount(v, 3));
    printf(" %u\n", (unsigned)HISegmentedViewGetSegmentCount(v));
    Boolean automatic = 9;
    CGFloat width = HISegmentedViewGetSegmentContentWidth(v, 1, &automatic);
    printf("width automatic %d set %d", automatic, (int)HISegmentedViewSetSegmentContentWidth(v, 1, false, 55));
    width = HISegmentedViewGetSegmentContentWidth(v, 1, &automatic);
    printf(" %.0f %d bad segment %d\n", (double)width, automatic, (int)HISegmentedViewSetSegmentContentWidth(v, 9, false, 55));
    printf("enabled %d set %d", HISegmentedViewIsSegmentEnabled(v, 2), (int)HISegmentedViewSetSegmentEnabled(v, 2, false));
    printf(" %d of none %d\n", HISegmentedViewIsSegmentEnabled(v, 2), (int)HISegmentedViewSetSegmentEnabled(v, 0, false));
    HISegmentedViewSetSegmentBehavior(v, 1, kHISegmentBehaviorToggles);
    HISegmentedViewSetSegmentBehavior(v, 2, kHISegmentBehaviorRadio);
    HISegmentedViewSetSegmentBehavior(v, 3, kHISegmentBehaviorRadio);
    printf("value %d", (int)HISegmentedViewSetSegmentValue(v, 1, 1));
    printf(" %d radio %d", (int)HISegmentedViewGetSegmentValue(v, 1), (int)HISegmentedViewSetSegmentValue(v, 2, 1));
    printf(" %d other %d", (int)HISegmentedViewGetSegmentValue(v, 2), (int)HISegmentedViewSetSegmentValue(v, 3, 1));
    printf(" %d,%d\n", (int)HISegmentedViewGetSegmentValue(v, 2), (int)HISegmentedViewGetSegmentValue(v, 3));
    printf("attributes %x", (unsigned)HISegmentedViewGetSegmentAttributes(v, 1));
    printf(" change %d", (int)HISegmentedViewChangeSegmentAttributes(v, 1, kHISegmentSendCmdToUserFocus, 0));
    printf(" %x\n", (unsigned)HISegmentedViewGetSegmentAttributes(v, 1));
    CGImageRef red = picture(16, 16);
    HIViewImageContentInfo info, back;
    info.contentType = kControlContentCGImageRef;
    info.u.imageRef = red;
    printf("image type %d set %d", HISegmentedViewGetSegmentImageContentType(v, 3), (int)HISegmentedViewSetSegmentImage(v, 3, &info));
    memset(&back, 0, sizeof(back));
    back.contentType = kControlContentCGImageRef;
    printf(" %d copy %d", HISegmentedViewGetSegmentImageContentType(v, 3), (int)HISegmentedViewCopySegmentImage(v, 3, &back));
    printf(" same %d", back.u.imageRef == red);
    back.contentType = kControlContentIconRef;
    printf(" other type %d\n", (int)HISegmentedViewCopySegmentImage(v, 3, &back));
}

static void fields(void)
{
    HIViewRef search = NULL, combo = NULL, scroll = NULL, hitext = NULL;
    HIRect r = {{20, 200}, {200, 25}};
    HISearchFieldCreate(&r, kHISearchFieldAttributesSearchIcon, NULL, CFSTR("Find"), &search);
    add(search, 200);
    OptionBits bits = 77;
    CFStringRef s = NULL;
    printf("search %d", (int)HISearchFieldGetAttributes(search, &bits));
    printf(" %x change %d", (unsigned)bits, (int)HISearchFieldChangeAttributes(search, kHISearchFieldAttributesCancel, kHISearchFieldAttributesSearchIcon));
    printf(" %d", (int)HISearchFieldGetAttributes(search, &bits));
    printf(" %x describe %d", (unsigned)bits, (int)HISearchFieldSetDescriptiveText(search, CFSTR("Look")));
    printf(" %d", (int)HISearchFieldCopyDescriptiveText(search, &s));
    printf(" %d clear %d", s && CFEqual(s, CFSTR("Look")), (int)HISearchFieldSetDescriptiveText(search, NULL));
    s = (CFStringRef)1;
    printf(" %d", (int)HISearchFieldCopyDescriptiveText(search, &s));
    printf(" null %d\n", s == NULL);
    CFStringRef items[] = {CFSTR("pear"), CFSTR("apple")};
    CFArrayRef list = CFArrayCreate(NULL, (const void **)items, 2, &kCFTypeArrayCallBacks);
    HIComboBoxCreate(&r, CFSTR("x"), NULL, list, kHIComboBoxStandardAttributes, &combo);
    add(combo, 230);
    printf("combo %d", (int)HIComboBoxGetAttributes(combo, &bits));
    printf(" %x change %d", (unsigned)bits, (int)HIComboBoxChangeAttributes(combo, kHIComboBoxAutoSortAttribute, kHIComboBoxAutoSizeListAttribute));
    printf(" %d", (int)HIComboBoxGetAttributes(combo, &bits));
    printf(" %x visible %d hide %d\n", (unsigned)bits, HIComboBoxIsListVisible(combo), (int)HIComboBoxSetListVisible(combo, false));
    HIScrollViewCreate(kHIScrollViewOptionsVertScroll, &scroll);
    add(scroll, 260);
    printf("auto hide %d", HIScrollViewGetScrollBarAutoHide(scroll));
    printf(" set %d %d\n", (int)HIScrollViewSetScrollBarAutoHide(scroll, true), HIScrollViewGetScrollBarAutoHide(scroll));
    HITextViewCreate(NULL, 0, 0, &hitext);
    CGColorRef colour = (CGColorRef)1, blue = CGColorCreateGenericRGB(0, 0, 1, 1);
    printf("text background %d", (int)HITextViewCopyBackgroundColor(hitext, &colour));
    printf(" null %d set %d", colour == NULL, (int)HITextViewSetBackgroundColor(hitext, blue));
    printf(" %d", (int)HITextViewCopyBackgroundColor(hitext, &colour));
    printf(" equal %d clear %d", colour && CGColorEqualToColor(colour, blue), (int)HITextViewSetBackgroundColor(hitext, NULL));
    printf(" %d", (int)HITextViewCopyBackgroundColor(hitext, &colour));
    printf(" null %d\n", colour == NULL);
}

static void geometry(void)
{
    HIViewRef pane = NULL, child = NULL;
    Rect inner = {30, 40, 50, 90};
    CreateUserPaneControl(window, &box, kControlSupportsEmbedding, &pane);
    CreatePushButtonControl(window, &inner, CFSTR("In"), &child);
    HIViewAddSubview(pane, child);
    HIRect r = {{7, 9}, {50, 20}};
    HIViewSetFrame(child, &r);
    RgnHandle rgn = NewRgn();
    Rect b;
    SetRectRgn(rgn, 1, 2, 11, 12);
    printf("convert region %d", (int)HIViewConvertRegion(rgn, child, pane));
    GetRegionBounds(rgn, &b);
    printf(" %d,%d %dx%d", b.left, b.top, b.right - b.left, b.bottom - b.top);
    printf(" to the window %d", (int)HIViewConvertRegion(rgn, pane, NULL));
    GetRegionBounds(rgn, &b);
    printf(" %d,%d\n", b.left, b.top);
    CGRect half = CGRectMake(0, 0, 10, 10);
    HIShapeRef shape = HIShapeCreateWithRect(&half), old = NULL;
    HIViewTrackingAreaRef area = NULL;
    printf("tracking %d", (int)HIViewNewTrackingArea(child, NULL, 42, &area));
    printf(" change %d", (int)HIViewChangeTrackingArea(area, shape));
    HIViewTrackingAreaID identifier = 0;
    printf(" %d", (int)HIViewGetTrackingAreaID(area, &identifier));
    printf(" id %d dispose %d\n", (int)identifier, (int)HIViewDisposeTrackingArea(area));
    printf("dirty %d first focus %d null %d of a stranger %d\n", (int)HIViewSetNeedsDisplayInShape(child, shape, true),
           (int)HIViewSetFirstSubViewFocus(pane, child), (int)HIViewSetFirstSubViewFocus(pane, NULL), (int)HIViewSetFirstSubViewFocus(child, pane));
    (void)old;
}

int main(void)
{
    Rect r = {100, 100, 500, 500};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes | kWindowCompositingAttribute, &r, &window);
    HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &content);
    ShowWindow(window);
    values();
    text();
    images();
    segments();
    fields();
    geometry();
    return 0;
}
