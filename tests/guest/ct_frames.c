// sdk: 10.6
// CTRun and CTFrame arrays, paragraph-style settings, platform fonts, family-name comparison and the font
// request source; the CVOpenGL calls on a context.
#define GL_SILENCE_DEPRECATION
#include <ApplicationServices/ApplicationServices.h>
#include <CoreVideo/CoreVideo.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CGLContextObj make_context(CGLPixelFormatObj *out)
{
    CGLPixelFormatAttribute attrs[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj pf = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attrs, &pf, &n);
    CGLContextObj ctx = NULL;
    CGLCreateContext(pf, NULL, &ctx);
    *out = pf;
    return ctx;
}

static void video(CGLContextObj ctx, CGLPixelFormatObj pf)
{
    CVOpenGLTextureCacheRef cache = NULL;
    CVReturn r = CVOpenGLTextureCacheCreate(NULL, NULL, ctx, pf, NULL, &cache);
    printf("texture cache %d %d\n", r, cache != NULL);
    if (cache) CVOpenGLTextureCacheRelease(cache);
    CVDisplayLinkRef link = NULL;
    CVDisplayLinkCreateWithActiveCGDisplays(&link);
    printf("display link %d\n", link ? CVDisplayLinkSetCurrentCGDisplayFromOpenGLContext(link, ctx, pf) : -1);
    if (link) CVDisplayLinkRelease(link);
    CVOpenGLBufferRef buffer = NULL;
    r = CVOpenGLBufferCreate(NULL, 64, 64, NULL, &buffer);
    printf("gl buffer %d %d\n", r != 0, buffer != NULL);
    CVPixelBufferRef pixels = NULL;
    CVPixelBufferCreate(NULL, 16, 16, kCVPixelFormatType_32ARGB, NULL, &pixels);
    size_t left = 9, right = 9, top = 9, bottom = 9;
    CVPixelBufferGetExtendedPixels(pixels, &left, &right, &top, &bottom);
    printf("extended %zu %zu %zu %zu\n", left, right, top, bottom);
    CVPixelBufferRelease(pixels);
}

static void text(void)
{
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 24, NULL);
    CTTextAlignment align = kCTCenterTextAlignment;
    CGFloat indent = 10.5f, spacing = 4;
    CTLineBreakMode mode = kCTLineBreakByTruncatingTail;
    CFArrayRef tabs = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CTParagraphStyleSetting settings[] = {
        {kCTParagraphStyleSpecifierAlignment, sizeof(align), &align},
        {kCTParagraphStyleSpecifierHeadIndent, sizeof(indent), &indent},
        {kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(indent), &indent},
        {kCTParagraphStyleSpecifierParagraphSpacing, sizeof(spacing), &spacing},
        {kCTParagraphStyleSpecifierLineBreakMode, sizeof(mode), &mode},
        {kCTParagraphStyleSpecifierTabStops, sizeof(tabs), &tabs},
    };
    CTParagraphStyleRef style = CTParagraphStyleCreate(settings, 6);
    CTTextAlignment back = 0;
    CGFloat back_indent = 0;
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierAlignment, sizeof(back), &back);
    CTParagraphStyleGetValueForSpecifier(style, kCTParagraphStyleSpecifierHeadIndent, sizeof(back_indent), &back_indent);
    printf("paragraph %d alignment %d indent %.1f\n", style != NULL, back, back_indent);
    const void *keys[] = {kCTFontAttributeName, kCTParagraphStyleAttributeName};
    const void *values[] = {font, style};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef string = CFAttributedStringCreate(NULL, CFSTR("Hello world\nsecond line"), attributes);
    CTFramesetterRef setter = CTFramesetterCreateWithAttributedString(string);
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddRect(path, NULL, CGRectMake(0, 0, 400, 200));
    CTFrameRef frame = CTFramesetterCreateFrame(setter, CFRangeMake(0, 0), path, NULL);
    CFArrayRef lines = CTFrameGetLines(frame);
    CGPoint origins[4];
    memset(origins, 0, sizeof(origins));
    CTFrameGetLineOrigins(frame, CFRangeMake(0, 0), origins);
    printf("lines %ld origins (%.1f,%.1f) (%.1f,%.1f)\n", (long)CFArrayGetCount(lines), origins[0].x, origins[0].y, origins[1].x,
           origins[1].y);
    CGPoint one = {-1, -1};
    CTFrameGetLineOrigins(frame, CFRangeMake(1, 1), &one);
    printf("second origin (%.1f,%.1f)\n", one.x, one.y);
    CTLineRef line = CFArrayGetValueAtIndex(lines, 0);
    CTRunRef run = CFArrayGetValueAtIndex(CTLineGetGlyphRuns(line), 0);
    CFIndex glyphs = CTRunGetGlyphCount(run);
    CGSize advances[16];
    CGPoint positions[16];
    CFIndex indices[16];
    CTRunGetAdvances(run, CFRangeMake(0, 0), advances);
    CTRunGetPositions(run, CFRangeMake(0, 0), positions);
    CTRunGetStringIndices(run, CFRangeMake(0, 0), indices);
    printf("run %ld advance %.2f %.2f position %.2f %.2f index %ld %ld\n", (long)glyphs, advances[0].width, advances[1].width,
           positions[1].x, positions[2].x, (long)indices[0], (long)indices[glyphs - 1]);
    const CGSize *ap = CTRunGetAdvancesPtr(run);
    const CGPoint *pp = CTRunGetPositionsPtr(run);
    const CFIndex *ip = CTRunGetStringIndicesPtr(run);
    const CGGlyph *gp = CTRunGetGlyphsPtr(run);
    CGGlyph glyph_buffer[16];
    CTRunGetGlyphs(run, CFRangeMake(0, 0), glyph_buffer);
    printf("pointers agree %d %d %d %d\n", !ap || ap[1].width == advances[1].width, !pp || pp[2].x == positions[2].x,
           !ip || ip[glyphs - 1] == indices[glyphs - 1], !gp || gp[0] == glyph_buffer[0]);
    CTRunGetAdvances(run, CFRangeMake(2, 1), advances);
    printf("one advance %.2f\n", advances[0].width);
    CFRelease(frame);
    CGPathRelease(path);
    CFRelease(setter);
    CFRelease(string);
    CFRelease(attributes);
    CFRelease(style);
    CFRelease(tabs);

    ATSFontRef ats = CTFontGetPlatformFont(font, NULL);
    CTFontRef again = ats ? CTFontCreateWithPlatformFont(ats, 18, NULL, NULL) : NULL;
    CFStringRef name = again ? CTFontCopyPostScriptName(again) : NULL;
    char text[64] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("platform font %d %s %.0f\n", ats != 0, text, again ? CTFontGetSize(again) : 0.0);
    if (name) CFRelease(name);
    if (again) CFRelease(again);
    CFRelease(font);
    printf("compare %d %d %d\n", (int)CTFontManagerCompareFontFamilyNames(CFSTR("Arial"), CFSTR("Courier"), NULL),
           (int)CTFontManagerCompareFontFamilyNames(CFSTR("Times"), CFSTR("Geneva"), NULL),
           (int)CTFontManagerCompareFontFamilyNames(CFSTR("Monaco"), CFSTR("Monaco"), NULL));
    CFRunLoopSourceRef source = CTFontManagerCreateFontRequestRunLoopSource(0, ^CFArrayRef(CFDictionaryRef request, pid_t pid) {
        return NULL;
    });
    printf("request source %d\n", source != NULL);
    if (source) {
        CFRunLoopSourceInvalidate(source);
        CFRelease(source);
    }
}

int main(void)
{
    text();
    CGLPixelFormatObj pf = NULL;
    CGLContextObj ctx = make_context(&pf);
    CGLSetCurrentContext(ctx);
    video(ctx, pf);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    return 0;
}
