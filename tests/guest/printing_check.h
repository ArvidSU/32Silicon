/* Helpers shared by the printing_*.c guest tests. No API declarations: the tests get those
   from the 10.6 SDK headers. Output only ever goes to PDF files under $TMPDIR; the tests
   never choose a printer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static inline void pr_path(char *out, size_t size, const char *name)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp/";
    snprintf(out, size, "%s%s%s", tmp, tmp[strlen(tmp) - 1] == '/' ? "" : "/", name);
}

static inline CFURLRef pr_url(const char *name)
{
    char path[1024];
    pr_path(path, sizeof(path), name);
    unlink(path);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
}

static inline void pr_rect(const char *label, OSStatus s, const PMRect *r)
{
    printf("%s: %d %.0f %.0f %.0f %.0f\n", label, (int)s, r->top, r->left, r->bottom, r->right);
}

static inline void pr_cfstring(const char *label, OSStatus s, CFStringRef text)
{
    char buf[256] = "";
    if (text && CFGetTypeID(text) == CFStringGetTypeID())
        CFStringGetCString(text, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s: %d \"%s\"\n", label, (int)s, buf);
}

/* Opens a PDF written under $TMPDIR and prints its page count and media boxes; with
   probes, renders page `page` at 1 pixel per point and prints the colour at each point
   (x, y in PDF space, origin bottom left) as r g b bytes. */
static inline void pr_pdf(const char *label, const char *name, int page, const int (*probes)[2], int count)
{
    char path[1024];
    pr_path(path, sizeof(path), name);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGPDFDocumentRef doc = url && access(path, R_OK) == 0 ? CGPDFDocumentCreateWithURL(url) : NULL;
    if (url) CFRelease(url);
    if (!doc) {
        printf("%s: no PDF\n", label);
        return;
    }
    size_t pages = CGPDFDocumentGetNumberOfPages(doc);
    printf("%s: %u pages\n", label, (unsigned)pages);
    for (size_t k = 1; k <= pages; ++k) {
        CGRect box = CGPDFPageGetBoxRect(CGPDFDocumentGetPage(doc, k), kCGPDFMediaBox);
        printf("%s: page %u media box %.0f %.0f %.0f %.0f\n", label, (unsigned)k, box.origin.x, box.origin.y,
               box.size.width, box.size.height);
    }
    CGPDFPageRef p = page >= 1 && (size_t)page <= pages ? CGPDFDocumentGetPage(doc, (size_t)page) : NULL;
    if (p && count) {
        CGRect box = CGPDFPageGetBoxRect(p, kCGPDFMediaBox);
        size_t w = (size_t)box.size.width, h = (size_t)box.size.height;
        unsigned char *pixels = calloc(w * h, 4);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(pixels, w, h, 8, w * 4, space, kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if (ctx) {
            CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
            CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
            CGContextDrawPDFPage(ctx, p);
            CGContextRelease(ctx);
            for (int k = 0; k < count; ++k) {
                int x = probes[k][0], y = probes[k][1];
                const unsigned char *px = pixels + ((h - 1 - (size_t)y) * w + (size_t)x) * 4;
                printf("%s: page %d at %d,%d %s\n", label, page, x, y,
                       px[0] > 200 && px[1] < 60 && px[2] < 60   ? "red"
                       : px[0] < 60 && px[1] < 60 && px[2] > 200 ? "blue"
                       : px[0] > 200 && px[1] > 200 && px[2] > 200 ? "white"
                       : px[0] < 60 && px[1] < 60 && px[2] < 60  ? "black"
                                                                 : "other");
            }
        }
        free(pixels);
    }
    CGPDFDocumentRelease(doc);
}
