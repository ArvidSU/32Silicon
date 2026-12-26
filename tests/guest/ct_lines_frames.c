// sdk: 10.6
// Lines, runs, paragraphs and frames set in a font whose every number is known.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "small_font.h"

enum { SIDE = 100 };
static unsigned char pixels[SIDE * SIDE];
static CGContextRef c;
static CTFontRef font;

static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }
static void whole(const char *label, CGRect r)
{
    if (CGRectIsEmpty(r)) printf(" %s empty", label);
    else printf(" %s %s", label, r.size.height < 6.9 || r.size.height > 11 ? "wrong" : "right");
}
static void ink(const char *label)
{
    int left = SIDE, right = -1, top = -1, bottom = SIDE, n = 0;
    for (int y = 0; y < SIDE; ++y)
        for (int x = 0; x < SIDE; ++x) {
            if (pixels[(SIDE - 1 - y) * SIDE + x] < 100) continue;
            ++n;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < bottom) bottom = y;
            if (y > top) top = y;
        }
    printf(" %s %d from %d,%d to %d,%d", label, n, left, bottom, right, top);
    memset(pixels, 0, sizeof(pixels));
}

static CFMutableAttributedStringRef set(CFStringRef s, int alignment, double indent, int breaking, double spacing)
{
    CFMutableAttributedStringRef a = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(a, CFRangeMake(0, 0), s);
    CFRange all = CFRangeMake(0, CFStringGetLength(s));
    CFAttributedStringSetAttribute(a, all, kCTFontAttributeName, font);
    CTTextAlignment way = (CTTextAlignment)alignment;
    CGFloat first = (CGFloat)indent, between = (CGFloat)spacing;
    CTLineBreakMode mode = (CTLineBreakMode)breaking;
    CTParagraphStyleSetting settings[] = {{kCTParagraphStyleSpecifierAlignment, sizeof(way), &way}, {kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(first), &first}, {kCTParagraphStyleSpecifierLineBreakMode, sizeof(mode), &mode}, {kCTParagraphStyleSpecifierLineSpacing, sizeof(between), &between}};
    CTParagraphStyleRef style = CTParagraphStyleCreate(settings, 4);
    CFAttributedStringSetAttribute(a, all, kCTParagraphStyleAttributeName, style);
    CFRelease(style);
    return a;
}

static void line(const char *label, CTLineRef l)
{
    CGFloat ascent = -1, descent = -1, leading = -1;
    if (!l) {
        printf("%s: NULL\n", label);
        return;
    }
    double width = CTLineGetTypographicBounds(l, &ascent, &descent, &leading);
    CFRange r = CTLineGetStringRange(l);
    printf("%s: type %d width %.2f ascent %.2f descent %.2f leading %.2f trailing %.2f glyphs %d range %d %d", label, CFGetTypeID(l) == CTLineGetTypeID(), width, ascent, descent, leading, CTLineGetTrailingWhitespaceWidth(l), (int)CTLineGetGlyphCount(l), (int)r.location, (int)r.length);
    CGContextSetTextPosition(c, 0, 0);
    whole("image", CTLineGetImageBounds(l, c));
    printf("\n");
}

int main(void)
{
    font = CTFontCreateWithGraphicsFont(CGFontCreateWithDataProvider(CGDataProviderCreateWithCFData(small_font("Small Boxes"))), 10, NULL, NULL);
    c = CGBitmapContextCreate(pixels, SIDE, SIDE, 8, SIDE, NULL, kCGImageAlphaOnly);
    CFAttributedStringRef text = set(CFSTR("ABC abc  "), 0, 0, 0, 0);
    CTLineRef l = CTLineCreateWithAttributedString(text);
    line("line", l);
    printf("offsets");
    for (int k = -1; k < 11; ++k) {
        CGFloat second = -1;
        CGFloat at = CTLineGetOffsetForStringIndex(l, k, &second);
        printf(" %.2f/%.2f", at, second);
    }
    printf("\nindexes");
    for (int k = -5; k < 50; k += 3) printf(" %d", (int)CTLineGetStringIndexForPosition(l, CGPointMake(k, 0)));
    printf("\nflush %.2f %.2f %.2f %.2f\n", CTLineGetPenOffsetForFlush(l, 0, 60), CTLineGetPenOffsetForFlush(l, 0.5, 60), CTLineGetPenOffsetForFlush(l, 1, 60), CTLineGetPenOffsetForFlush(l, 1, 10));
    CGContextSetTextPosition(c, 5, 10);
    CTLineDraw(l, c);
    CGPoint pen = CGContextGetTextPosition(c);
    ink("drawn");
    printf(" pen %.2f %.2f\n", pen.x, pen.y);
    CFArrayRef runs = CTLineGetGlyphRuns(l);
    for (CFIndex k = 0; k < CFArrayGetCount(runs); ++k) {
        CTRunRef r = CFArrayGetValueAtIndex(runs, k);
        CGFloat a, d, g;
        double width = CTRunGetTypographicBounds(r, CFRangeMake(0, 0), &a, &d, &g);
        CGAffineTransform m = CTRunGetTextMatrix(r);
        CFRange range = CTRunGetStringRange(r);
        printf("run %d type %d glyphs %d status %d range %d %d width %.2f %.2f %.2f %.2f matrix %.1f %.1f %.1f %.1f", (int)k, CFGetTypeID(r) == CTRunGetTypeID(), (int)CTRunGetGlyphCount(r), (int)CTRunGetStatus(r), (int)range.location, (int)range.length, width, a, d, g, m.a, m.b, m.c, m.d);
        CGContextSetTextPosition(c, 0, 0);
        whole("image", CTRunGetImageBounds(r, c, CFRangeMake(0, 0)));
        whole("of two", CTRunGetImageBounds(r, c, CFRangeMake(1, 2)));
        printf(" two wide %.2f", CTRunGetTypographicBounds(r, CFRangeMake(1, 2), NULL, NULL, NULL));
        CGContextSetTextPosition(c, 20, 30);
        CTRunDraw(r, c, CFRangeMake(1, 2));
        ink("drawn");
        CGPoint where[9];
        CGSize wide[9];
        CFIndex index[9];
        CTRunGetPositions(r, CFRangeMake(0, 9), where);
        CTRunGetAdvances(r, CFRangeMake(0, 9), wide);
        CTRunGetStringIndices(r, CFRangeMake(0, 9), index);
        printf("\n");
        for (int j = 0; j < 9; ++j) printf(" %.2f+%.2f@%d", where[j].x, wide[j].width, (int)index[j]);
        printf("\n");
    }
    line("kerned", CTLineCreateWithAttributedString(set(CFSTR("AVAV"), 0, 0, 0, 0)));
    line("empty", CTLineCreateWithAttributedString(set(CFSTR(""), 0, 0, 0, 0)));
    line("spaces", CTLineCreateWithAttributedString(set(CFSTR("   "), 0, 0, 0, 0)));

    CTLineRef longer = CTLineCreateWithAttributedString(set(CFSTR("ABCDEFGHIJKLMNOP"), 0, 0, 0, 0)), token = CTLineCreateWithAttributedString(set(CFSTR("."), 0, 0, 0, 0));
    line("long", longer);
    line("cut at the end", CTLineCreateTruncatedLine(longer, 40, kCTLineTruncationEnd, token));
    line("cut at the start", CTLineCreateTruncatedLine(longer, 40, kCTLineTruncationStart, token));
    line("cut in the middle", CTLineCreateTruncatedLine(longer, 40, kCTLineTruncationMiddle, token));
    line("cut without a token", CTLineCreateTruncatedLine(longer, 40, kCTLineTruncationEnd, NULL));
    line("wide enough", CTLineCreateTruncatedLine(longer, 400, kCTLineTruncationEnd, token));
    line("too narrow for the token", CTLineCreateTruncatedLine(longer, 1, kCTLineTruncationEnd, token));
    CTLineRef words = CTLineCreateWithAttributedString(set(CFSTR("AB CD EF"), 0, 0, 0, 0));
    line("words", words);
    line("justified", CTLineCreateJustifiedLine(words, 1, 60));
    line("justified to less", CTLineCreateJustifiedLine(words, 1, 10));

    static const char *const ways[] = {"left", "right", "center", "justified", "natural"};
    CFStringRef paragraph = CFSTR("The boxes are set in lines.\nA second paragraph of words");
    for (int way = 0; way < 5; ++way) {
        CTFramesetterRef setter = CTFramesetterCreateWithAttributedString(set(paragraph, way, 0, 0, 0));
        CGMutablePathRef path = CGPathCreateMutable();
        CGPathAddRect(path, NULL, CGRectMake(5, 5, 90, 80));
        CTFrameRef frame = CTFramesetterCreateFrame(setter, CFRangeMake(0, 0), path, NULL);
        CFArrayRef lines = CTFrameGetLines(frame);
        CGPoint origins[10];
        CFIndex n = CFArrayGetCount(lines);
        CTFrameGetLineOrigins(frame, CFRangeMake(0, 0), origins);
        printf("%s: %d lines", ways[way], (int)n);
        for (CFIndex k = 0; k < n; ++k) {
            CFRange r = CTLineGetStringRange(CFArrayGetValueAtIndex(lines, k));
            printf(" %d+%d at %.2f,%.2f", (int)r.location, (int)r.length, origins[k].x, origins[k].y);
        }
        CFRange r = CTFrameGetStringRange(frame), seen = CTFrameGetVisibleStringRange(frame);
        printf(" range %d %d visible %d %d", (int)r.location, (int)r.length, (int)seen.location, (int)seen.length);
        if (!way) {
            printf("\ntypes %d %d %d attributes %d path %d typesetter %d", CFGetTypeID(setter) == CTFramesetterGetTypeID(), CFGetTypeID(frame) == CTFrameGetTypeID(), CFGetTypeID(CTFramesetterGetTypesetter(setter)) == CTTypesetterGetTypeID(), CTFrameGetFrameAttributes(frame) != NULL,
                   CGPathEqualToPath(CTFrameGetPath(frame), path), CTFramesetterGetTypesetter(setter) != NULL);
            CFRange fits;
            CGSize size = CTFramesetterSuggestFrameSizeWithConstraints(setter, CFRangeMake(0, 0), NULL, CGSizeMake(90, 10000), &fits);
            printf("\nsuggested %d %d fits %d %d", size.width > 78 && size.width < 81, size.height >= 43 && size.height < 44, (int)fits.location, (int)fits.length);
            size = CTFramesetterSuggestFrameSizeWithConstraints(setter, CFRangeMake(0, 0), NULL, CGSizeMake(90, 25), &fits);
            printf(" low %d %.2f fits %d %d", size.width > 78 && size.width < 81, size.height, (int)fits.location, (int)fits.length);
            size = CTFramesetterSuggestFrameSizeWithConstraints(setter, CFRangeMake(4, 5), NULL, CGSizeMake(1000, 1000), &fits);
            printf(" part %.2f %.2f fits %d %d", size.width, size.height, (int)fits.location, (int)fits.length);
        }
        CGContextSetTextMatrix(c, CGAffineTransformIdentity);
        CTFrameDraw(frame, c);
        ink("drawn");
        printf("\n");
        CFRelease(frame);
        CFRelease(setter);
        CGPathRelease(path);
    }
    for (int k = 0; k < 9; ++k) {
        static const struct { CTParagraphStyleSpecifier which; CGFloat value; } tries[] = {{kCTParagraphStyleSpecifierFirstLineHeadIndent, 7}, {kCTParagraphStyleSpecifierHeadIndent, 7}, {kCTParagraphStyleSpecifierTailIndent, 60}, {kCTParagraphStyleSpecifierLineHeightMultiple, 1.5},
            {kCTParagraphStyleSpecifierMaximumLineHeight, 9}, {kCTParagraphStyleSpecifierMinimumLineHeight, 20}, {kCTParagraphStyleSpecifierLineSpacing, 5}, {kCTParagraphStyleSpecifierParagraphSpacing, 5}, {kCTParagraphStyleSpecifierParagraphSpacingBefore, 5}};
        CTParagraphStyleSetting s = {tries[k].which, sizeof(CGFloat), &tries[k].value};
        CTParagraphStyleRef style = CTParagraphStyleCreate(&s, 1);
        CFMutableAttributedStringRef a = set(paragraph, 0, 0, 0, 0);
        CFAttributedStringSetAttribute(a, CFRangeMake(0, CFStringGetLength(paragraph)), kCTParagraphStyleAttributeName, style);
        CGMutablePathRef path = CGPathCreateMutable();
        CGPathAddRect(path, NULL, CGRectMake(0, 0, 90, 100));
        CTFrameRef frame = CTFramesetterCreateFrame(CTFramesetterCreateWithAttributedString(a), CFRangeMake(0, 0), path, NULL);
        CGPoint origins[10];
        CFIndex n = CFArrayGetCount(CTFrameGetLines(frame));
        CTFrameGetLineOrigins(frame, CFRangeMake(0, 0), origins);
        printf("setting %d to %.1f:", (int)tries[k].which, tries[k].value);
        for (CFIndex j = 0; j < n; ++j) printf(" %.2f,%.2f", origins[j].x, origins[j].y);
        printf("\n");
    }
    CTTypesetterRef typesetter = CTTypesetterCreateWithAttributedString(set(paragraph, 0, 0, 0, 0));
    printf("breaks");
    for (int width = 10; width < 200; width += 30) printf(" %d/%d", (int)CTTypesetterSuggestLineBreak(typesetter, 0, width), (int)CTTypesetterSuggestClusterBreak(typesetter, 0, width));
    printf("\n");
    line("typeset", CTTypesetterCreateLine(typesetter, CFRangeMake(4, 9)));
    line("the rest", CTTypesetterCreateLine(typesetter, CFRangeMake(28, 0)));

    CGFloat tabs = 3;
    CTTextTabRef tab = CTTextTabCreate(kCTRightTextAlignment, 72, NULL);
    printf("tab type %d alignment %d location %.1f options %d\n", CFGetTypeID(tab) == CTTextTabGetTypeID(), CTTextTabGetAlignment(tab), CTTextTabGetLocation(tab), CTTextTabGetOptions(tab) != NULL);
    CTParagraphStyleSetting one = {kCTParagraphStyleSpecifierHeadIndent, sizeof(tabs), &tabs};
    CTParagraphStyleRef style = CTParagraphStyleCreate(&one, 1), copy = CTParagraphStyleCreateCopy(style);
    printf("paragraph type %d", CFGetTypeID(copy) == CTParagraphStyleGetTypeID());
    for (int k = 0; k < 15; ++k) {
        static const int sizes[] = {1, 4, 4, 4, 4, 4, 1, 4, 4, 4, 4, 4, 4, 1, 4};
        CGFloat v = -5;
        unsigned char b = 99;
        bool ok = CTParagraphStyleGetValueForSpecifier(copy, (CTParagraphStyleSpecifier)k, (size_t)sizes[k], sizes[k] == 1 ? (void *)&b : (void *)&v);
        if (k == 4) printf(" tabs %d", ok);
        else if (sizes[k] == 1) printf(" %d:%d,%d", k, ok, b);
        else printf(" %d:%d,%.2f", k, ok, v);
    }
    printf("\n");
    CTGlyphInfoRef info = CTGlyphInfoCreateWithGlyph(5, font, CFSTR("A"));
    CFStringRef name = CTGlyphInfoGetGlyphName(info);
    printf("glyph info %d type %d name %d identifier %d collection %d", info != NULL, CFGetTypeID(info) == CTGlyphInfoGetTypeID(), name != NULL, CTGlyphInfoGetCharacterIdentifier(info), CTGlyphInfoGetCharacterCollection(info));
    info = CTGlyphInfoCreateWithGlyphName(CFSTR("B"), font, CFSTR("A"));
    name = info ? CTGlyphInfoGetGlyphName(info) : NULL;
    printf(" by name %d %d", info != NULL, name && CFEqual(name, CFSTR("B")));
    info = CTGlyphInfoCreateWithCharacterIdentifier(1200, kCTAdobeJapan1CharacterCollection, CFSTR("A"));
    printf(" by identifier %d %d %d\n", info != NULL, info ? CTGlyphInfoGetCharacterIdentifier(info) : -1, info ? CTGlyphInfoGetCharacterCollection(info) : -1);
    return 0;
}
