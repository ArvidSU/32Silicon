// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <CoreServices/CoreServices.h>
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOKitLib.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int upp_calls;

static void debug_component(SInt32 selector, UInt32 command, Boolean *setting)
{
    ++upp_calls;
    printf("upp callback %d %u %d\n", (int)selector, (unsigned)command, setting ? *setting : -1);
    if (setting) *setting = 7;
}

static void *thread_entry(void *parameter)
{
    printf("thread entry got %s\n", (const char *)parameter);
    return (char *)parameter + 1;
}

static char keys[16][32];
static int key_count;

static void pdf_key(const char *key, CGPDFObjectRef value, void *info)
{
    if (key_count < 16) snprintf(keys[key_count++], sizeof(keys[0]), "%s:%d", key, (int)CGPDFObjectGetType(value));
    ++*(int *)info;
}

static int compare_keys(const void *a, const void *b) { return strcmp(a, b); }

static int retains, releases;
static const void *context_retain(const void *info)
{
    ++retains;
    return info;
}
static void context_release(const void *info) { ++releases; }
static CFStringRef context_describe(const void *info) { return CFStringCreateWithCString(NULL, "s32 context", kCFStringEncodingUTF8); }

static void store_changed(SCDynamicStoreRef store, CFArrayRef keys, void *info) {}

static int fd_calls;
static void fd_ready(CFFileDescriptorRef f, CFOptionFlags flags, void *info)
{
    char byte = 0;
    ssize_t n = read(CFFileDescriptorGetNativeDescriptor(f), &byte, 1);
    printf("fd callback flags %lu read %ld '%c' info %s\n", (unsigned long)flags, (long)n, byte, (const char *)info);
    ++fd_calls;
}

static int disks_seen;
static void disk_appeared(DADiskRef disk, void *context)
{
    if (disk && !strcmp(DADiskGetBSDName(disk) ? DADiskGetBSDName(disk) : "", "disk0")) ++disks_seen;
    ++*(int *)context;
}

static void service_matched(void *refcon, io_iterator_t iterator) { ++*(int *)refcon; }

static int sort_calls;
static CFComparisonResult by_name(CTFontDescriptorRef a, CTFontDescriptorRef b, void *context)
{
    ++sort_calls;
    CFStringRef x = CTFontDescriptorCopyAttribute(a, kCTFontNameAttribute);
    CFStringRef y = CTFontDescriptorCopyAttribute(b, kCTFontNameAttribute);
    CFComparisonResult order = CFStringCompare(x, y, 0);
    CFRelease(x);
    CFRelease(y);
    return *(int *)context ? -order : order;
}

static CFDataRef port_message(CFMessagePortRef port, SInt32 message, CFDataRef data, void *info) { return NULL; }

static int invalidations;
static void port_invalidated(CFMessagePortRef port, void *info) { ++invalidations; }

static void show_rect(const char *label, CGRect r)
{
    printf("%s %.1f %.1f %.1f %.1f\n", label, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

int main(void)
{
    DebugComponentCallbackUPP upp = NewDebugComponentCallbackUPP(debug_component);
    Boolean setting = 1;
    InvokeDebugComponentCallbackUPP(3, 4, &setting, upp);
    printf("upp new returns the routine %d, setting now %d\n", upp == debug_component, setting);
    DisposeDebugComponentCallbackUPP(upp);
    ThreadEntryUPP entry = NewThreadEntryUPP(thread_entry);
    char *back = InvokeThreadEntryUPP("xyz", entry);
    printf("thread entry returned %s\n", back);
    DisposeThreadEntryUPP(entry);

    CFMutableDataRef pdf = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(pdf);
    CGRect media = CGRectMake(0, 0, 200, 100);
    CGContextRef context = CGPDFContextCreate(consumer, &media, NULL);
    CGContextBeginPage(context, &media);
    CGPoint points[3] = {{10, 10}, {50, 90}, {90, 10}};
    CGContextAddLines(context, points, 3);
    CGRect rects[2] = {{{100, 10}, {20, 20}}, {{130, 40}, {30, 50}}};
    CGContextAddRects(context, rects, 2);
    show_rect("context path", CGContextGetPathBoundingBox(context));
    CGContextFillPath(context);
    CGContextEndPage(context);
    CGPDFContextClose(context);
    CGContextRelease(context);
    CGDataConsumerRelease(consumer);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(pdf);
    CGPDFDocumentRef document = CGPDFDocumentCreateWithProvider(provider);
    CGPDFPageRef page = CGPDFDocumentGetPage(document, 1);
    show_rect("page box", CGPDFPageGetBoxRect(page, kCGPDFMediaBox));
    CGPDFDictionaryRef dictionary = CGPDFPageGetDictionary(page);
    int visits = 0;
    CGPDFDictionaryApplyFunction(dictionary, pdf_key, &visits);
    qsort(keys, key_count, sizeof(keys[0]), compare_keys);
    printf("page dictionary %d entries:", visits);
    for (int k = 0; k < key_count; ++k) printf(" %s", keys[k]);
    printf("\n");
    CGPDFArrayRef box = NULL;
    CGPDFReal width = 0;
    if (CGPDFDictionaryGetArray(dictionary, "MediaBox", &box) && CGPDFArrayGetNumber(box, 2, &width))
        printf("media box width %.1f count %lu\n", width, (unsigned long)CGPDFArrayGetCount(box));
    CGPDFDocumentRelease(document);
    CGDataProviderRelease(provider);
    CFRelease(pdf);

    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddLines(path, NULL, points, 3);
    show_rect("path lines", CGPathGetBoundingBox(path));
    CGRect rect = CGRectNull;
    printf("path is rect %d\n", CGPathIsRect(path, &rect));
    CGPathRelease(path);
    path = CGPathCreateMutable();
    CGPathAddRects(path, NULL, rects, 1);
    printf("path is rect %d", CGPathIsRect(path, &rect));
    show_rect("", rect);
    CGPathRelease(path);
    CGRect slice, remainder;
    CGRectDivide(CGRectMake(0, 0, 100, 40), &slice, &remainder, 30, CGRectMinXEdge);
    show_rect("slice", slice);
    show_rect("remainder", remainder);
    CFDictionaryRef saved = CGRectCreateDictionaryRepresentation(CGRectMake(1.5, 2.5, 3.5, 4.5));
    CGRect loaded = CGRectZero;
    printf("rect from dictionary %d", CGRectMakeWithDictionaryRepresentation(saved, &loaded));
    show_rect("", loaded);
    CFRelease(saved);

    CFMutableAttributedStringRef text = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(text, CFRangeMake(0, 0), CFSTR("hello world"));
    CFAttributedStringSetAttribute(text, CFRangeMake(6, 5), CFSTR("s32.mark"), kCFBooleanTrue);
    CFRange effective = CFRangeMake(-1, -1);
    CFTypeRef mark = CFAttributedStringGetAttribute(text, 7, CFSTR("s32.mark"), &effective);
    printf("attribute %d range %ld %ld\n", mark == kCFBooleanTrue, (long)effective.location, (long)effective.length);
    mark = CFAttributedStringGetAttribute(text, 2, CFSTR("s32.mark"), &effective);
    printf("attribute %d range %ld %ld\n", mark != NULL, (long)effective.location, (long)effective.length);
    CFRelease(text);

    SCDynamicStoreContext store_context = {0, "store info", context_retain, context_release, context_describe};
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("s32 generated test"), store_changed, &store_context);
    printf("store %d retained %d\n", store != NULL, retains > 0);
    if (store) CFRelease(store);
    printf("released %d\n", releases > 0);

    int fds[2];
    if (pipe(fds)) return 1;
    CFFileDescriptorContext fd_context = {0, "pipe info", NULL, NULL, NULL};
    CFFileDescriptorRef descriptor = CFFileDescriptorCreate(NULL, fds[0], true, fd_ready, &fd_context);
    CFFileDescriptorContext got = {9, NULL, NULL, NULL, NULL};
    CFFileDescriptorGetContext(descriptor, &got);
    printf("fd context version %ld info %s\n", (long)got.version, got.info ? (const char *)got.info : "(null)");
    CFFileDescriptorEnableCallBacks(descriptor, kCFFileDescriptorReadCallBack);
    CFRunLoopSourceRef source = CFFileDescriptorCreateRunLoopSource(NULL, descriptor, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    if (write(fds[1], "!", 1) != 1) return 1;
    for (int k = 0; k < 20 && !fd_calls; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, true);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    CFFileDescriptorInvalidate(descriptor);
    CFRelease(descriptor);
    close(fds[1]);

    DASessionRef session = DASessionCreate(NULL);
    int appeared = 0;
    DARegisterDiskAppearedCallback(session, NULL, disk_appeared, &appeared);
    DASessionScheduleWithRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    for (int k = 0; k < 30 && !disks_seen; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, true);
    DAUnregisterCallback(session, disk_appeared, &appeared);
    DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("disk appeared callbacks %d, disk0 %d\n", appeared > 0, disks_seen);
    CFRelease(session);

    IONotificationPortRef port = IONotificationPortCreate(MACH_PORT_NULL);
    io_iterator_t matches = 0;
    int matched = 0;
    kern_return_t r = IOServiceAddMatchingNotification(port, kIOFirstMatchNotification,
                                                       IOServiceMatching("IOPlatformExpertDevice"), service_matched,
                                                       &matched, &matches);
    io_object_t first = IOIteratorNext(matches);
    io_name_t name = "";
    IOObjectGetClass(first, name);
    printf("matching notification %d first %s later callbacks %d\n", (int)r, name, matched);
    IOObjectRelease(first);
    IOObjectRelease(matches);
    IONotificationPortDestroy(port);

    CFMessagePortContext port_context = {0, "port info", context_retain, context_release, NULL};
    Boolean free_info = 1;
    retains = releases = 0;
    CFMessagePortRef message_port = CFMessagePortCreateLocal(NULL, NULL, port_message, &port_context, &free_info);
    CFMessagePortSetInvalidationCallBack(message_port, port_invalidated);
    printf("invalidation callback round trip %d\n",
           CFMessagePortGetInvalidationCallBack(message_port) == port_invalidated);
    CFMessagePortContext port_got = {5, NULL, NULL, NULL, NULL};
    CFMessagePortGetContext(message_port, &port_got);
    printf("port context %ld %s retain %d release %d free %d\n", (long)port_got.version, (const char *)port_got.info,
           port_got.retain == context_retain, port_got.release == context_release, free_info);
    CFMessagePortInvalidate(message_port);
    printf("invalidated %d\n", invalidations);
    CFRelease(message_port);
    printf("port retains %d releases %d\n", retains > 0, releases > 0);

    CFTreeContext tree_context = {0, "root", context_retain, context_release, context_describe};
    CFTreeRef tree = CFTreeCreate(NULL, &tree_context);
    CFTreeContext child_context = {0, "child", NULL, NULL, NULL};
    CFTreeRef child = CFTreeCreate(NULL, &child_context);
    CFTreeAppendChild(tree, child);
    CFTreeContext tree_got = {3, NULL, NULL, NULL, NULL};
    CFTreeGetContext(CFTreeGetFirstChild(tree), &tree_got);
    printf("tree child %s count %ld", (const char *)tree_got.info, (long)CFTreeGetChildCount(tree));
    CFTreeGetContext(tree, &tree_got);
    printf(" root %s describe %d\n", (const char *)tree_got.info, tree_got.copyDescription == context_describe);
    CFRelease(child);
    CFRelease(tree);

    CTFontDescriptorRef descriptors[3] = {CTFontDescriptorCreateWithNameAndSize(CFSTR("Times-Roman"), 12),
                                          CTFontDescriptorCreateWithNameAndSize(CFSTR("Courier"), 12),
                                          CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica"), 12)};
    CFArrayRef list = CFArrayCreate(NULL, (const void **)descriptors, 3, &kCFTypeArrayCallBacks);
    CTFontCollectionRef collection = CTFontCollectionCreateWithFontDescriptors(list, NULL);
    int reverse = 1;
    CFArrayRef sorted = CTFontCollectionCreateMatchingFontDescriptorsSortedWithCallback(collection, by_name, &reverse);
    printf("sorted fonts (callback used %d):", sort_calls > 0);
    for (CFIndex k = 0; sorted && k < CFArrayGetCount(sorted); ++k) {
        CFStringRef font = CTFontDescriptorCopyAttribute(CFArrayGetValueAtIndex(sorted, k), kCTFontNameAttribute);
        char buffer[64] = "";
        CFStringGetCString(font, buffer, sizeof(buffer), kCFStringEncodingUTF8);
        printf(" %s", buffer);
        CFRelease(font);
    }
    printf("\n");
    if (sorted) CFRelease(sorted);
    CGFloat ascent = 0, descent = 0, leading = -1;
    CFAttributedStringRef line_text = CFAttributedStringCreate(NULL, CFSTR("Hamburgefonts"), NULL);
    CTLineRef line = CTLineCreateWithAttributedString(line_text);
    double line_width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    printf("line bounds positive %d %d %d %d\n", line_width > 0, ascent > 0, descent > 0, leading >= 0);
    CFRelease(line);
    CFRelease(line_text);
    CFRelease(collection);
    CFRelease(list);
    for (int k = 0; k < 3; ++k) CFRelease(descriptors[k]);
    return 0;
}
