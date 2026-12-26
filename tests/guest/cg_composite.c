// sdk: 10.6
// CGContextSetCompositeOperation, the blend mode it stands for, and glyph outlines straight from a CGFont.
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

extern CGPathRef CGFontGetGlyphPath(CGFontRef, const CGAffineTransform *, int, CGGlyph);
extern void CGContextSetCompositeOperation(CGContextRef, int);
extern int CGContextGetCompositeOperation(CGContextRef);
extern int CGContextGetBlendMode(CGContextRef);

static unsigned char pixels[4 * 4 * 4];

static void show_outline(const char *name, CGPathRef path)
{
    CGRect b = path ? CGPathGetBoundingBox(path) : CGRectZero;
    printf("%s %d: %.3f %.3f %.3f %.3f\n", name, path != NULL, b.origin.x, b.origin.y, b.size.width, b.size.height);
    if (path) CGPathRelease(path);
}

int main(void)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef g = CGBitmapContextCreate(pixels, 4, 4, 8, 16, space, kCGImageAlphaPremultipliedLast);
    CGRect all = CGRectMake(0, 0, 4, 4);
    printf("starts with %d, mode %d\n", CGContextGetCompositeOperation(g), CGContextGetBlendMode(g));
    for (int op = 0; op < 28; ++op) {
        CGContextSetCompositeOperation(g, 2);
        CGContextClearRect(g, all);
        CGContextSetRGBFillColor(g, 1, 0, 0, 1);
        CGContextFillRect(g, CGRectMake(0, 0, 2, 4));
        CGContextSetCompositeOperation(g, op);
        CGContextSetRGBFillColor(g, 0, 1, 0, 1);
        CGContextFillRect(g, all);
        printf("%d: %d, mode %d: %d %d %d %d", op, CGContextGetCompositeOperation(g), CGContextGetBlendMode(g), pixels[0], pixels[1], pixels[2], pixels[3]);
        printf(" and on nothing %d %d %d %d\n", pixels[12], pixels[13], pixels[14], pixels[15]);
    }
    for (int mode = 0; mode < 28; ++mode) {
        CGContextSetBlendMode(g, (CGBlendMode)mode);
        printf("%s%d", mode ? " " : "", CGContextGetCompositeOperation(g));
    }
    printf("\n");
    CGContextRelease(g);
    CGColorSpaceRelease(space);

    CGFontRef font = CGFontCreateWithFontName(CFSTR("Helvetica"));
    CGGlyph glyph = CGFontGetGlyphWithGlyphName(font, CFSTR("H"));
    CGAffineTransform m[3] = {{1, 0, 0, 1, 0, 0}, {100, 0, 0, 100, 0, 0}, {10, 0, 0, -10, 5, 7}};
    show_outline("as designed", CGFontGetGlyphPath(font, &m[0], 0, glyph));
    show_outline("at 100", CGFontGetGlyphPath(font, &m[1], 0, glyph));
    show_outline("upside down", CGFontGetGlyphPath(font, &m[2], 0, glyph));
    CGFontRelease(font);
    return 0;
}
