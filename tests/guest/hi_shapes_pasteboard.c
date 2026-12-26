// sdk: 10.6
// HIShape set operations, enumeration and paths, and the Pasteboard Manager on a pasteboard
// of its own (kPasteboardUniqueName, so nothing reaches the clipboard): items, flavors,
// flags, data, promises and the paste location. Expected output is the host running the
// same program natively (clang -arch arm64). See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static void bounds(const char *label, HIShapeRef s)
{
    HIRect r;
    HIShapeGetBounds(s, &r);
    printf("%s %g %g %g %g\n", label, (double)r.origin.x, (double)r.origin.y, (double)r.size.width,
           (double)r.size.height);
}

static int rects;

static OSStatus each(int message, HIShapeRef shape, const CGRect *rect, void *refcon)
{
    if (message == kHIShapeEnumerateRect) {
        ++rects;
        printf(" rect %g %g %g %g", (double)rect->origin.x, (double)rect->origin.y, (double)rect->size.width,
               (double)rect->size.height);
    } else {
        printf(" message %d", message);
    }
    return noErr;
}

static int kept;

static OSStatus keeper(PasteboardRef pb, PasteboardItemID item, CFStringRef flavor, void *context)
{
    ++kept;
    CFDataRef d = CFDataCreate(NULL, (const UInt8 *)"late", 4);
    OSStatus err = PasteboardPutItemFlavor(pb, item, flavor, d, 0);
    CFRelease(d);
    printf("keeper item %d context %d put %d\n", (int)(intptr_t)item, (int)(intptr_t)context, (int)err);
    return noErr;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    HIRect r1 = CGRectMake(0, 0, 10, 10), r2 = CGRectMake(5, 5, 10, 10);
    HIShapeRef a = HIShapeCreateWithRect(&r1), b = HIShapeCreateWithRect(&r2);
    HIShapeRef u = HIShapeCreateUnion(a, b), i = HIShapeCreateIntersection(a, b);
    HIShapeRef d = HIShapeCreateDifference(a, b), x = HIShapeCreateXor(a, b);
    bounds("union", u);
    bounds("intersection", i);
    bounds("difference", d);
    bounds("xor", x);
    printf("rectangular %d %d %d\n", HIShapeIsRectangular(a), HIShapeIsRectangular(u), HIShapeIsRectangular(i));
    HIShapeRef empty = HIShapeCreateEmpty();
    printf("empty %d\n", HIShapeIsEmpty(empty));
    HIMutableShapeRef m = HIShapeCreateMutableWithRect(&r1);
    printf("inset %d", (int)HIShapeInset(m, 2, 3));
    bounds("", m);
    printf("union into %d", (int)HIShapeUnion(a, b, m));
    bounds("", m);
    printf("intersect into %d", (int)HIShapeIntersect(a, b, m));
    bounds("", m);
    printf("difference into %d", (int)HIShapeDifference(a, b, m));
    bounds("", m);
    printf("xor into %d", (int)HIShapeXor(a, b, m));
    bounds("", m);
    printf("set %d", (int)HIShapeSetWithShape(m, i));
    bounds("", m);
    printf("enumerate");
    OSStatus err = HIShapeEnumerate(d, kHIShapeParseFromTopLeft, each, NULL);
    printf(" -> %d rects %d\n", (int)err, rects);

    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, 20, 20, 8, 80, space, kCGImageAlphaPremultipliedLast);
    printf("path %d", (int)HIShapeReplacePathInCGContext(u, ctx));
    CGRect pb_box = CGContextGetPathBoundingBox(ctx);
    printf(" box %g %g %g %g\n", (double)pb_box.origin.x, (double)pb_box.origin.y, (double)pb_box.size.width,
           (double)pb_box.size.height);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);

    PasteboardRef pb = NULL;
    printf("create %d", (int)PasteboardCreate(kPasteboardUniqueName, &pb));
    CFStringRef name = NULL;
    printf(" name %d %d\n", (int)PasteboardCopyName(pb, &name), name != NULL);
    printf("sync %u clear %d", (unsigned)PasteboardSynchronize(pb), (int)PasteboardClear(pb));
    printf(" sync after clear %u\n", (unsigned)PasteboardSynchronize(pb));
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"hello", 5);
    printf("put %d", (int)PasteboardPutItemFlavor(pb, (PasteboardItemID)1, CFSTR("public.utf8-plain-text"), data, 0));
    printf(" again %d", (int)PasteboardPutItemFlavor(pb, (PasteboardItemID)1, CFSTR("public.utf8-plain-text"), data, 0));
    printf(" item 2 %d", (int)PasteboardPutItemFlavor(pb, (PasteboardItemID)2, CFSTR("com.example.x"), data,
                                                       kPasteboardFlavorSenderOnly));
    printf(" promise no keeper %d\n",
           (int)PasteboardPutItemFlavor(pb, (PasteboardItemID)2, CFSTR("com.example.early"), NULL, 0));
    printf("keeper %d", (int)PasteboardSetPromiseKeeper(pb, keeper, (void *)77));
    printf(" promise %d\n", (int)PasteboardPutItemFlavor(pb, (PasteboardItemID)2, CFSTR("com.example.promised"), NULL, 0));
    ItemCount n = 0;
    printf("count %d %d", (int)PasteboardGetItemCount(pb, &n), (int)n);
    PasteboardItemID id = 0;
    printf(" id %d %d", (int)PasteboardGetItemIdentifier(pb, 1, &id), (int)(intptr_t)id);
    printf(" bad %d zero %d\n", (int)PasteboardGetItemIdentifier(pb, 5, &id), (int)PasteboardGetItemIdentifier(pb, 0, &id));
    CFArrayRef flavors = NULL;
    printf("flavors %d %d", (int)PasteboardCopyItemFlavors(pb, (PasteboardItemID)2, &flavors),
           flavors ? (int)CFArrayGetCount(flavors) : -1);
    PasteboardFlavorFlags flags = 0;
    printf(" flags %d %u", (int)PasteboardGetItemFlavorFlags(pb, (PasteboardItemID)2, CFSTR("com.example.x"), &flags),
           (unsigned)flags);
    printf(" missing %d\n", (int)PasteboardGetItemFlavorFlags(pb, (PasteboardItemID)2, CFSTR("com.example.none"), &flags));
    CFDataRef out = NULL;
    printf("data %d %d", (int)PasteboardCopyItemFlavorData(pb, (PasteboardItemID)1, CFSTR("public.utf8-plain-text"), &out),
           out ? (int)CFDataGetLength(out) : -1);
    printf(" bad item %d\n", (int)PasteboardCopyItemFlavorData(pb, (PasteboardItemID)9, CFSTR("public.utf8-plain-text"), &out));
    out = NULL;
    err = PasteboardCopyItemFlavorData(pb, (PasteboardItemID)2, CFSTR("com.example.promised"), &out);
    printf("promised data %d %d kept %d\n", (int)err, out ? (int)CFDataGetLength(out) : -1, kept);
    printf("resolve %d kept %d\n", (int)PasteboardResolvePromises(pb), kept);
    CFURLRef location = NULL;
    printf("location %d %d", (int)PasteboardCopyPasteLocation(pb, &location), location != NULL);
    CFURLRef tmp = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp"), kCFURLPOSIXPathStyle, true);
    printf(" set %d", (int)PasteboardSetPasteLocation(pb, tmp));
    location = NULL;
    printf(" now %d %d\n", (int)PasteboardCopyPasteLocation(pb, &location), location != NULL);
    PasteboardRef other = NULL;
    PasteboardCreate(name, &other);
    ItemCount n2 = 0;
    printf("other sync %u", (unsigned)PasteboardSynchronize(other));
    PasteboardGetItemCount(other, &n2);
    printf(" count %d", (int)n2);
    printf(" clear %d\n", (int)PasteboardClear(other));
    return 0;
}
