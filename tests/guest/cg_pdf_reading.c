// sdk: 10.6
// A PDF made in memory: its pages, boxes, dictionaries, arrays, strings and streams, and the scanner that runs over a page.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char file[8192];
static int offsets[20], used;
static void object(int number, const char *body)
{
    offsets[number] = used;
    used += sprintf(file + used, "%d 0 obj\n%s\nendobj\n", number, body);
}
static void rect(const char *label, CGRect r) { printf(" %s %.0f %.0f %.0f %.0f", label, r.origin.x, r.origin.y, r.size.width, r.size.height); }
static int types;
static void visit(const char *key, CGPDFObjectRef o, void *info)
{
    ++*(int *)info;
    types += CGPDFObjectGetType(o) * key[0];
}

static void on_text(CGPDFScannerRef s, void *info)
{
    CGPDFStringRef text = NULL;
    bool ok = CGPDFScannerPopString(s, &text);
    printf(" Tj %d %.*s", ok, ok ? (int)CGPDFStringGetLength(text) : 0, ok ? (const char *)CGPDFStringGetBytePtr(text) : "");
    ++*(int *)info;
}
static void on_font(CGPDFScannerRef s, void *info)
{
    const char *name = NULL;
    CGPDFReal size = 0;
    CGPDFInteger wrong = -1;
    printf(" Tf integer %d", CGPDFScannerPopInteger(s, &wrong));
    bool a = CGPDFScannerPopNumber(s, &size), b = CGPDFScannerPopName(s, &name);
    printf(" %d %.1f %d %s", a, size, b, name ? name : "-");
    CGPDFContentStreamRef stream = CGPDFScannerGetContentStream(s);
    printf(" resource %d missing %d", CGPDFContentStreamGetResource(stream, "Font", "F1") != NULL, CGPDFContentStreamGetResource(stream, "Font", "F2") != NULL);
}
static void on_array(CGPDFScannerRef s, void *info)
{
    CGPDFArrayRef array = NULL;
    bool ok = CGPDFScannerPopArray(s, &array);
    printf(" TJ %d of %d", ok, ok ? (int)CGPDFArrayGetCount(array) : -1);
}
static void on_mark(CGPDFScannerRef s, void *info)
{
    CGPDFDictionaryRef d = NULL;
    const char *name = NULL;
    bool a = CGPDFScannerPopDictionary(s, &d), b = CGPDFScannerPopName(s, &name);
    printf(" BDC %d of %d %d %s", a, d ? (int)CGPDFDictionaryGetCount(d) : -1, b, name ? name : "-");
}
static void on_move(CGPDFScannerRef s, void *info)
{
    CGPDFObjectRef o = NULL;
    CGPDFInteger y = -1;
    CGPDFBoolean flag = 9;
    CGPDFStreamRef stream = NULL;
    bool a = CGPDFScannerPopInteger(s, &y), b = CGPDFScannerPopObject(s, &o);
    printf(" Td %d %d %d type %d empty %d %d %d", a, (int)y, b, o ? CGPDFObjectGetType(o) : -1, CGPDFScannerPopObject(s, &o), CGPDFScannerPopBoolean(s, &flag), CGPDFScannerPopStream(s, &stream));
}

int main(void)
{
    static const char content[] = "BT /F1 12 Tf 72 720 Td (Hello) Tj [(A) 120 (B)] TJ ET /Span <</MCID 0 /X 1>> BDC EMC 0 0 1 rg 10 20 30 40 re f";
    char body[600];
    used = sprintf(file, "%%PDF-1.4\n");
    object(1, "<</Type /Catalog /Pages 2 0 R /Test 7 0 R /Text (caf\\351) /Date (D:20100203040506Z)>>");
    object(2, "<</Type /Pages /Kids [3 0 R 8 0 R] /Count 2 /MediaBox [0 0 200 300]>>");
    object(3, "<</Type /Page /Parent 2 0 R /Contents 4 0 R /Rotate 90 /CropBox [10 20 110 220] /Resources <</Font <</F1 5 0 R>>>>>>");
    sprintf(body, "<</Length %d>>\nstream\n%s\nendstream", (int)strlen(content), content);
    object(4, body);
    object(5, "<</Type /Font /Subtype /Type1 /BaseFont /Helvetica>>");
    object(6, "<</Title (A title) /Creator (test)>>");
    object(7, "<</Integer 42 /Real 2.5 /True true /False false /Name /Something /String <414243> /Array [1 2.5 true null /N (s) [7 8] <</K 1>> 4 0 R 99] /Null null /Dict <</A 1 /B 2>> /Stream 4 0 R>>");
    object(8, "<</Type /Page /Parent 2 0 R /TrimBox [1 2 3 4] /ArtBox [5 5 50 50] /BleedBox [6 6 60 60]>>");
    int xref = used;
    used += sprintf(file + used, "xref\n0 9\n0000000000 65535 f \n");
    for (int k = 1; k < 9; ++k) used += sprintf(file + used, "%010d 00000 n \n", offsets[k]);
    used += sprintf(file + used, "trailer\n<</Size 9 /Root 1 0 R /Info 6 0 R /ID [<01020304> <05060708>]>>\nstartxref\n%d\n%%%%EOF\n", xref);

    CFDataRef data = CFDataCreate(NULL, (UInt8 *)file, used);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    CGDataProviderRelease(provider);
    int major = -1, minor = -1;
    CGPDFDocumentGetVersion(doc, &major, &minor);
    printf("document type %d retained %d pages %d version %d.%d encrypted %d unlocked %d prints %d copies %d", CFGetTypeID(doc) == CGPDFDocumentGetTypeID(), CGPDFDocumentRetain(doc) == doc, (int)CGPDFDocumentGetNumberOfPages(doc), major, minor,
           CGPDFDocumentIsEncrypted(doc), CGPDFDocumentIsUnlocked(doc), CGPDFDocumentAllowsPrinting(doc), CGPDFDocumentAllowsCopying(doc));
    CGPDFDocumentRelease(doc);
    printf(" unlock %d\n", CGPDFDocumentUnlockWithPassword(doc, "x"));
    CGPDFDictionaryRef info = CGPDFDocumentGetInfo(doc), catalog = CGPDFDocumentGetCatalog(doc), test = NULL, d = NULL;
    CGPDFArrayRef id = CGPDFDocumentGetID(doc), array = NULL, inner = NULL;
    CGPDFStringRef s = NULL;
    printf("info %d", (int)CGPDFDictionaryGetCount(info));
    int visited = 0;
    CGPDFDictionaryApplyFunction(info, visit, &visited);
    printf(" visited %d types %d", visited, types);
    if (CGPDFDictionaryGetString(info, "Title", &s)) {
        CFStringRef text = CGPDFStringCopyTextString(s);
        printf(" title %d", CFStringCompare(text, CFSTR("A title"), 0) == 0);
        CFRelease(text);
    }
    printf(" id %d", id ? (int)CGPDFArrayGetCount(id) : -1);
    if (id && CGPDFArrayGetString(id, 1, &s)) printf(" %d bytes %02x", (int)CGPDFStringGetLength(s), CGPDFStringGetBytePtr(s)[0]);
    printf("\n");
    if (CGPDFDictionaryGetString(catalog, "Text", &s)) {
        CFStringRef text = CGPDFStringCopyTextString(s);
        printf("text length %d last %x", (int)CFStringGetLength(text), CFStringGetCharacterAtIndex(text, 3));
        CFRelease(text);
        printf(" as a date %d", CGPDFStringCopyDate(s) != NULL);
    }
    if (CGPDFDictionaryGetString(catalog, "Date", &s)) {
        CFDateRef date = CGPDFStringCopyDate(s);
        printf(" date %.0f\n", date ? CFDateGetAbsoluteTime(date) : -1);
        if (date) CFRelease(date);
    }

    CGPDFInteger i = -1;
    CGPDFReal r = -1;
    CGPDFBoolean b = 9;
    const char *name = NULL;
    CGPDFStreamRef stream = NULL;
    CGPDFObjectRef o = NULL;
    printf("test %d", CGPDFDictionaryGetDictionary(catalog, "Test", &test));
    visited = types = 0;
    CGPDFDictionaryApplyFunction(test, visit, &visited);
    printf(" visited %d types %d", visited, types);
    printf("\ninteger %d %d", CGPDFDictionaryGetInteger(test, "Integer", &i), (int)i);
    printf(" as number %d %.1f", CGPDFDictionaryGetNumber(test, "Integer", &r), r);
    printf(" real %d %.1f", CGPDFDictionaryGetNumber(test, "Real", &r), r);
    printf(" as integer %d %d", CGPDFDictionaryGetInteger(test, "Real", &i), (int)i);
    printf(" true %d %d", CGPDFDictionaryGetBoolean(test, "True", &b), b);
    printf(" false %d %d", CGPDFDictionaryGetBoolean(test, "False", &b), b);
    printf(" name %d %s", CGPDFDictionaryGetName(test, "Name", &name), name);
    printf(" null %d", CGPDFDictionaryGetObject(test, "Null", &o));
    printf(" missing %d %d", CGPDFDictionaryGetObject(test, "None", &o), CGPDFDictionaryGetInteger(test, "None", &i));
    printf(" stream %d", CGPDFDictionaryGetStream(test, "Stream", &stream));
    CGPDFDataFormat format = 9;
    CFDataRef bytes = CGPDFStreamCopyData(stream, &format);
    printf(" %d bytes same %d format %d length", (int)CFDataGetLength(bytes), CFDataGetLength(bytes) == (CFIndex)strlen(content) && !memcmp(CFDataGetBytePtr(bytes), content, strlen(content)), format);
    printf(" %d %d\n", CGPDFDictionaryGetInteger(CGPDFStreamGetDictionary(stream), "Length", &i), (int)i == (int)strlen(content));
    CFRelease(bytes);
    CGPDFDictionaryGetArray(test, "Array", &array);
    printf("array of %d:", (int)CGPDFArrayGetCount(array));
    for (size_t k = 0; k < 11; ++k) {
        o = NULL, i = -1, r = -1, b = 9;
        printf(" %d", CGPDFArrayGetObject(array, k, &o) ? (int)CGPDFObjectGetType(o) : -1);
        printf("%d%d%d%d%d%d%d%d%d", CGPDFArrayGetNull(array, k), CGPDFArrayGetBoolean(array, k, &b), CGPDFArrayGetInteger(array, k, &i), CGPDFArrayGetNumber(array, k, &r), CGPDFArrayGetName(array, k, &name), CGPDFArrayGetString(array, k, &s),
               CGPDFArrayGetArray(array, k, &inner), CGPDFArrayGetDictionary(array, k, &d), CGPDFArrayGetStream(array, k, &stream));
        printf("(%d %.1f %d)", (int)i, r, b);
    }
    printf("\n");
    CGPDFArrayGetObject(array, 0, &o);
    printf("value of a number %d %.1f as a name %d\n", CGPDFObjectGetValue(o, kCGPDFObjectTypeReal, &r), r, CGPDFObjectGetValue(o, kCGPDFObjectTypeName, &name));

    for (int k = 0; k < 4; ++k) {
        CGPDFPageRef page = CGPDFDocumentGetPage(doc, (size_t)k);
        printf("page %d: %d", k, page != NULL);
        if (page) {
            printf(" type %d number %d rotated %d of %d retained %d entries %d", CFGetTypeID(page) == CGPDFPageGetTypeID(), (int)CGPDFPageGetPageNumber(page), CGPDFPageGetRotationAngle(page), CGPDFPageGetDocument(page) == doc, CGPDFPageRetain(page) == page,
                   (int)CGPDFDictionaryGetCount(CGPDFPageGetDictionary(page)));
            CGPDFPageRelease(page);
            rect("media", CGPDFPageGetBoxRect(page, kCGPDFMediaBox));
            rect("crop", CGPDFPageGetBoxRect(page, kCGPDFCropBox));
            rect("bleed", CGPDFPageGetBoxRect(page, kCGPDFBleedBox));
            rect("trim", CGPDFPageGetBoxRect(page, kCGPDFTrimBox));
            rect("art", CGPDFPageGetBoxRect(page, kCGPDFArtBox));
            for (int turn = 0; turn < 2; ++turn) {
                CGAffineTransform m = CGPDFPageGetDrawingTransform(page, kCGPDFCropBox, CGRectMake(0, 0, 50, 50), 90 * turn, turn);
                printf(" [%.2f %.2f %.2f %.2f %.1f %.1f]", m.a + 0.0, m.b + 0.0, m.c + 0.0, m.d + 0.0, m.tx, m.ty);
            }
        }
        rect("; media", CGPDFDocumentGetMediaBox(doc, k));
        rect("crop", CGPDFDocumentGetCropBox(doc, k));
        rect("bleed", CGPDFDocumentGetBleedBox(doc, k));
        rect("trim", CGPDFDocumentGetTrimBox(doc, k));
        rect("art", CGPDFDocumentGetArtBox(doc, k));
        printf(" angle %d\n", CGPDFDocumentGetRotationAngle(doc, k));
    }

    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
    CGPDFOperatorTableSetCallback(table, "Tj", on_text);
    CGPDFOperatorTableSetCallback(table, "TJ", on_array);
    CGPDFOperatorTableSetCallback(table, "Tf", on_font);
    CGPDFOperatorTableSetCallback(table, "BDC", on_mark);
    CGPDFOperatorTableSetCallback(table, "Td", on_move);
    CGPDFContentStreamRef contents = CGPDFContentStreamCreateWithPage(page);
    CFArrayRef streams = CGPDFContentStreamGetStreams(contents);
    int texts = 0;
    CGPDFScannerRef scanner = CGPDFScannerCreate(contents, table, &texts);
    printf("streams %d retained %d %d %d scan:", streams ? (int)CFArrayGetCount(streams) : -1, CGPDFOperatorTableRetain(table) == table, CGPDFContentStreamRetain(contents) == contents, CGPDFScannerRetain(scanner) == scanner);
    CGPDFScannerRelease(scanner);
    CGPDFContentStreamRelease(contents);
    CGPDFOperatorTableRelease(table);
    printf(" done %d texts %d\n", CGPDFScannerScan(scanner), texts);
    CGPDFScannerRelease(scanner);
    CGPDFContentStreamRelease(contents);
    CGPDFOperatorTableRelease(table);

    unsigned char pixels[50 * 50 * 4] = {0};
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(pixels, 50, 50, 8, 200, rgb, kCGImageAlphaPremultipliedLast);
    CGContextDrawPDFDocument(c, CGRectMake(0, 0, 50, 50), doc, 1);
    int drawn = 0;
    for (int k = 0; k < 2500; ++k) drawn += pixels[4 * k + 2] > 100;
    printf("DrawPDFDocument about %d", (drawn + 5) / 10);
    memset(pixels, 0, sizeof(pixels));
    CGContextDrawPDFPage(c, page);
    for (int k = drawn = 0; k < 2500; ++k) drawn += pixels[4 * k + 2] > 100;
    printf(" DrawPDFPage about %d\n", (drawn + 5) / 10);

    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(out);
    CGRect media = {{0, 0}, {100, 80}};
    CGContextRef pdf = CGPDFContextCreate(consumer, &media, NULL);
    CGPDFContextBeginPage(pdf, NULL);
    CGPDFContextAddDestinationAtPoint(pdf, CFSTR("here"), CGPointMake(5, 5));
    CGPDFContextSetDestinationForRect(pdf, CFSTR("here"), CGRectMake(1, 1, 10, 10));
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://example.com/"), NULL);
    CGPDFContextSetURLForRect(pdf, url, CGRectMake(20, 20, 10, 10));
    CGContextFillRect(pdf, CGRectMake(1, 1, 5, 5));
    CGPDFContextEndPage(pdf);
    CGPDFContextClose(pdf);
    CGContextRelease(pdf);
    provider = CGDataProviderCreateWithCFData(out);
    CGPDFDocumentRef made = CGPDFDocumentCreateWithProvider(provider);
    page = CGPDFDocumentGetPage(made, 1);
    printf("made %d pages", (int)CGPDFDocumentGetNumberOfPages(made));
    rect("media", CGPDFPageGetBoxRect(page, kCGPDFMediaBox));
    printf(" links %d\n", CGPDFDictionaryGetArray(CGPDFPageGetDictionary(page), "Annots", &array) ? (int)CGPDFArrayGetCount(array) : -1);
    provider = CGDataProviderCreateWithCFData(CFDataCreate(NULL, (UInt8 *)"not a pdf", 9));
    printf("not a pdf %d\n", CGPDFDocumentCreateWithProvider(provider) != NULL);
    return 0;
}
