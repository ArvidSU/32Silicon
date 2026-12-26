// sdk: 10.6
// CoreFoundation leftovers: CFBag and CFBinaryHeap with standard and guest callbacks, the
// CFCalendar varargs calls, CFTree children, CFStringTokenizer subtokens, CFPlugIn factories
// and instances, CFXMLNode info structures and CFXMLParser callbacks, CFMachPort callouts and
// contexts, CFRunLoopPerformBlock and headless CFUserNotifications. Expected output is the
// same program built natively for the host (arm64), except the user notification lines,
// which follow docs/bridges/cf-cg-misc.md (headless runs answer the default button).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFPlugInCOM.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show(const char *label, CFStringRef s)
{
    char text[256] = "";
    if (s) CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s %s\n", label, text);
}

static int retains, releases;
static const void *my_retain(CFAllocatorRef a, const void *v) { ++retains; return v; }
static void my_release(CFAllocatorRef a, const void *v) { ++releases; }
static Boolean my_equal(const void *x, const void *y) { return (long)x % 10 == (long)y % 10; }
static CFHashCode my_hash(const void *v) { return (CFHashCode)((long)v % 10); }

static void bag_applier(const void *v, void *context) { *(long *)context += (long)v; }

static void bags(void)
{
    CFStringRef a = CFSTR("apple"), b = CFSTR("banana");
    const void *values[] = {a, b, a};
    CFBagRef bag = CFBagCreate(NULL, values, 3, &kCFTypeBagCallBacks);
    printf("bag count %ld apple %ld banana %ld cherry %ld\n", (long)CFBagGetCount(bag), (long)CFBagGetCountOfValue(bag, a),
           (long)CFBagGetCountOfValue(bag, b), (long)CFBagGetCountOfValue(bag, CFSTR("cherry")));
    CFStringRef found = NULL;
    Boolean present = CFBagGetValueIfPresent(bag, CFSTR("banana"), (const void **)&found);
    printf("bag present %d same %d contains %d\n", present, found == b, CFBagContainsValue(bag, a));
    CFMutableBagRef copy = CFBagCreateMutableCopy(NULL, 0, bag);
    CFBagRemoveValue(copy, a);
    CFBagAddValue(copy, CFSTR("cherry"));
    printf("bag copy count %ld apple %ld\n", (long)CFBagGetCount(copy), (long)CFBagGetCountOfValue(copy, a));
    CFRelease(copy);
    CFRelease(bag);

    CFBagCallBacks cb = {0, my_retain, my_release, NULL, my_equal, my_hash};
    CFMutableBagRef raw = CFBagCreateMutable(NULL, 0, &cb);
    CFBagAddValue(raw, (const void *)13);
    CFBagAddValue(raw, (const void *)23);
    CFBagAddValue(raw, (const void *)4);
    printf("raw bag count %ld of 33 %ld value %ld\n", (long)CFBagGetCount(raw), (long)CFBagGetCountOfValue(raw, (const void *)33),
           (long)CFBagGetValue(raw, (const void *)14));
    long sum = 0;
    CFBagApplyFunction(raw, bag_applier, &sum);
    const void *all[3] = {0};
    CFBagGetValues(raw, all);
    long total = (long)all[0] + (long)all[1] + (long)all[2];
    CFBagReplaceValue(raw, (const void *)24);
    printf("raw bag sum %ld total %ld after replace %ld\n", sum, total, (long)CFBagGetValue(raw, (const void *)4));
    CFRelease(raw);
    printf("raw bag retains %d releases %d\n", retains, releases);
}

static int infos;
static const void *info_retain(const void *info) { ++infos; return info; }
static void info_release(const void *info) { --infos; }
static CFComparisonResult by_mod(const void *x, const void *y, void *context)
{
    long m = *(long *)context, a = (long)x % m, b = (long)y % m;
    return a < b ? kCFCompareLessThan : a > b ? kCFCompareGreaterThan : kCFCompareEqualTo;
}

static void heap_applier(const void *v, void *context) { *(long *)context += 1; }

static void heaps(void)
{
    CFBinaryHeapRef h = CFBinaryHeapCreate(NULL, 0, &kCFStringBinaryHeapCallBacks, NULL);
    CFBinaryHeapAddValue(h, CFSTR("pear"));
    CFBinaryHeapAddValue(h, CFSTR("fig"));
    CFBinaryHeapAddValue(h, CFSTR("kiwi"));
    show("heap minimum", CFBinaryHeapGetMinimum(h));
    CFBinaryHeapRemoveMinimumValue(h);
    CFStringRef next = NULL;
    Boolean present = CFBinaryHeapGetMinimumIfPresent(h, (const void **)&next);
    printf("heap present %d contains pear %d count kiwi %ld\n", present, CFBinaryHeapContainsValue(h, CFSTR("pear")),
           (long)CFBinaryHeapGetCountOfValue(h, CFSTR("kiwi")));
    show("heap next", next);
    CFRelease(h);

    static long modulus = 7;
    CFBinaryHeapCallBacks cb = {0, NULL, NULL, NULL, by_mod};
    CFBinaryHeapCompareContext cx = {0, &modulus, info_retain, info_release, NULL};
    CFBinaryHeapRef m = CFBinaryHeapCreate(NULL, 0, &cb, &cx);
    printf("heap context retained %d\n", infos);
    long values[] = {20, 15, 9, 30};
    for (int k = 0; k < 4; ++k) CFBinaryHeapAddValue(m, (const void *)values[k]);
    printf("mod heap minimum %ld count %ld\n", (long)CFBinaryHeapGetMinimum(m), (long)CFBinaryHeapGetCount(m));
    const void *sorted[4] = {0};
    CFBinaryHeapGetValues(m, sorted);
    printf("mod heap values %ld %ld %ld %ld\n", (long)sorted[0], (long)sorted[1], (long)sorted[2], (long)sorted[3]);
    long n = 0;
    CFBinaryHeapApplyFunction(m, heap_applier, &n);
    CFBinaryHeapRef copy = CFBinaryHeapCreateCopy(NULL, 0, m);
    CFBinaryHeapRemoveMinimumValue(copy);
    printf("mod heap applied %ld copy minimum %ld contains 23 %d\n", n, (long)CFBinaryHeapGetMinimum(copy),
           CFBinaryHeapContainsValue(copy, (const void *)23));
    CFRelease(copy);
    CFRelease(m);
    printf("heap context after release %d\n", infos);
}

static void calendars(void)
{
    CFCalendarRef cal = CFCalendarCreateWithIdentifier(NULL, kCFGregorianCalendar);
    CFTimeZoneRef utc = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0);
    CFCalendarSetTimeZone(cal, utc);
    CFAbsoluteTime at = 0;
    Boolean ok = CFCalendarComposeAbsoluteTime(cal, &at, "yMdHms", 2009, 8, 28, 13, 30, 15);
    printf("compose %d %.1f\n", ok, at);
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, wd = 0;
    ok = CFCalendarDecomposeAbsoluteTime(cal, at, "yMdHmsE", &y, &mo, &d, &h, &mi, &s, &wd);
    printf("decompose %d %d-%d-%d %d:%d:%d weekday %d\n", ok, y, mo, d, h, mi, s, wd);
    CFAbsoluteTime later = at;
    ok = CFCalendarAddComponents(cal, &later, 0, "Md", 5, 10);
    CFCalendarDecomposeAbsoluteTime(cal, later, "yMd", &y, &mo, &d);
    printf("add %d %d-%d-%d\n", ok, y, mo, d);
    int months = 0, days = 0, hours = 0;
    ok = CFCalendarGetComponentDifference(cal, at, later, 0, "MdH", &months, &days, &hours);
    printf("difference %d %d months %d days %d hours\n", ok, months, days, hours);
    CFRelease(utc);
    CFRelease(cal);
}

static void tree_counter(const void *value, void *context) { *(int *)context += 1; }

static CFComparisonResult by_info(const void *x, const void *y, void *context)
{
    CFTreeContext a, b;
    CFTreeGetContext((CFTreeRef)x, &a);
    CFTreeGetContext((CFTreeRef)y, &b);
    long p = (long)a.info, q = (long)b.info;
    return p < q ? kCFCompareLessThan : p > q ? kCFCompareGreaterThan : kCFCompareEqualTo;
}

static void trees(void)
{
    CFTreeContext cx = {0, (void *)0, NULL, NULL, NULL};
    CFTreeRef root = CFTreeCreate(NULL, &cx);
    long order[] = {3, 1, 2};
    for (int k = 0; k < 3; ++k) {
        cx.info = (void *)order[k];
        CFTreeRef child = CFTreeCreate(NULL, &cx);
        CFTreeAppendChild(root, child);
        CFRelease(child);
    }
    int count = 0;
    CFTreeApplyFunctionToChildren(root, tree_counter, &count);
    CFTreeSortChildren(root, by_info, NULL);
    CFTreeRef kids[3] = {0};
    CFTreeGetChildren(root, kids);
    printf("tree applied %d sorted", count);
    for (int k = 0; k < 3; ++k) {
        CFTreeGetContext(kids[k], &cx);
        printf(" %ld", (long)cx.info);
    }
    printf(" first %d\n", kids[0] == CFTreeGetFirstChild(root));
    CFRelease(root);
}

static void tokens(void)
{
    CFStringRef text = CFSTR("New York-based companies");
    CFStringTokenizerRef t = CFStringTokenizerCreate(NULL, text, CFRangeMake(0, CFStringGetLength(text)),
                                                     kCFStringTokenizerUnitWord, NULL);

    while (CFStringTokenizerAdvanceToNextToken(t) != kCFStringTokenizerTokenNone) {
        CFRange ranges[4];
        memset(ranges, 0xff, sizeof(ranges));
        CFIndex n = CFStringTokenizerGetCurrentSubTokens(t, ranges, 4, NULL);
        CFRange r = CFStringTokenizerGetCurrentTokenRange(t);
        printf("token %ld+%ld subtokens %ld", (long)r.location, (long)r.length, (long)n);
        for (CFIndex k = 0; k < n && k < 4; ++k) printf(" %ld+%ld", (long)ranges[k].location, (long)ranges[k].length);
        printf("\n");

    }
    CFRelease(t);
}

static void *factory_seen;
static void *my_factory(CFAllocatorRef allocator, CFUUIDRef type)
{
    factory_seen = (void *)type;
    static int unknown = 42;
    return &unknown;
}

static int deallocated;
static void dealloc_data(void *data) { deallocated = *(int *)data; }
static Boolean get_interface(CFPlugInInstanceRef instance, CFStringRef name, void **ftbl)
{
    static int table = 7;
    if (CFStringCompare(name, CFSTR("table"), 0) != kCFCompareEqualTo) return false;
    *ftbl = &table;
    return true;
}

static void plugins(void)
{
    CFUUIDRef factory = CFUUIDCreateWithBytes(NULL, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16);
    CFUUIDRef type = CFUUIDCreateWithBytes(NULL, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1);
    Boolean ok = CFPlugInRegisterFactoryFunction(factory, my_factory);
    Boolean typed = CFPlugInRegisterPlugInType(factory, type);
    int *instance = CFPlugInInstanceCreate(NULL, factory, type);
    printf("plugin registered %d typed %d instance %d type %d\n", ok, typed, instance ? *instance : -1, factory_seen == type);
    CFPlugInUnregisterFactory(factory);
    CFRelease(type);
    CFRelease(factory);

    CFPlugInInstanceRef inst = CFPlugInInstanceCreateWithInstanceDataSize(NULL, 16, dealloc_data, CFSTR("name"), get_interface);
    int *data = CFPlugInInstanceGetInstanceData(inst);
    data[0] = 99;
    void *table = NULL;
    Boolean found = CFPlugInInstanceGetInterfaceFunctionTable(inst, CFSTR("table"), &table);
    int value = found && table ? *(int *)table : -1;
    void *other = NULL;
    Boolean missing = CFPlugInInstanceGetInterfaceFunctionTable(inst, CFSTR("other"), &other);
    printf("instance found %d table %d missing %d\n", found, value, missing);
    CFRelease(inst);
    printf("instance deallocated %d\n", deallocated);
}

static int depth;
static void *create_structure(CFXMLParserRef parser, CFXMLNodeRef node, void *info)
{
    ++*(int *)info;
    CFXMLNodeTypeCode code = CFXMLNodeGetTypeCode(node);
    if (code == kCFXMLNodeTypeElement) {
        const CFXMLElementInfo *e = CFXMLNodeGetInfoPtr(node);
        char tag[64] = "";
        CFStringGetCString(CFXMLNodeGetString(node), tag, sizeof(tag), kCFStringEncodingUTF8);
        printf("xml element %s attributes %ld empty %d\n", tag, e->attributes ? (long)CFDictionaryGetCount(e->attributes) : -1L,
               e->isEmpty);
        if (e->attributes) show("xml attribute id", CFDictionaryGetValue(e->attributes, CFSTR("id")));
    } else if (code == kCFXMLNodeTypeText) {
        show("xml text", CFXMLNodeGetString(node));
    }
    return (void *)(long)(100 + *(int *)info);
}

static void add_child(CFXMLParserRef parser, void *parent, void *child, void *info)
{
    printf("xml add %ld to %ld\n", (long)child, (long)parent);
}

static void end_structure(CFXMLParserRef parser, void *structure, void *info) { ++depth; }

static void xml(void)
{
    const char *doc = "<a id=\"one\"><b x=\"1\" y=\"2\"/>hi</a>";
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)doc, (CFIndex)strlen(doc));
    int count = 0;
    CFXMLParserCallBacks cb = {0, create_structure, add_child, end_structure, NULL, NULL};
    CFXMLParserContext cx = {0, &count, NULL, NULL, NULL};
    CFXMLParserRef p = CFXMLParserCreate(NULL, data, NULL, kCFXMLParserNoOptions, kCFXMLNodeCurrentVersion, &cb, &cx);
    Boolean ok = CFXMLParserParse(p);
    CFXMLParserCallBacks back;
    CFXMLParserGetCallBacks(p, &back);
    CFXMLParserContext got;
    CFXMLParserGetContext(p, &got);
    printf("xml parsed %d nodes %d ended %d document %ld callbacks %d context %d\n", ok, count, depth,
           (long)CFXMLParserGetDocument(p), back.createXMLStructure == create_structure && back.addChild == add_child,
           got.info == &count);
    CFRelease(p);
    CFRelease(data);

    CFXMLProcessingInstructionInfo pi = {CFSTR("version=\"1.0\"")};
    CFXMLNodeRef n = CFXMLNodeCreate(NULL, kCFXMLNodeTypeProcessingInstruction, CFSTR("xml"), &pi, kCFXMLNodeCurrentVersion);
    const CFXMLProcessingInstructionInfo *back_pi = CFXMLNodeGetInfoPtr(n);
    show("xml instruction", back_pi->dataString);
    CFRelease(n);
    CFXMLDocumentInfo di = {NULL, kCFStringEncodingUTF8};
    n = CFXMLNodeCreate(NULL, kCFXMLNodeTypeDocument, NULL, &di, kCFXMLNodeCurrentVersion);
    const CFXMLDocumentInfo *back_di = CFXMLNodeGetInfoPtr(n);
    printf("xml document encoding 0x%x\n", (unsigned)back_di->encoding);
    CFRelease(n);
    CFXMLEntityInfo ei = {kCFXMLEntityTypeParsedInternal, CFSTR("replacement"), {NULL, NULL}, NULL};
    n = CFXMLNodeCreate(NULL, kCFXMLNodeTypeEntity, CFSTR("ent"), &ei, kCFXMLNodeCurrentVersion);
    const CFXMLEntityInfo *back_ei = CFXMLNodeGetInfoPtr(n);
    printf("xml entity type %ld\n", (long)back_ei->entityType);
    show("xml entity text", back_ei->replacementText);
    CFRelease(n);
    CFXMLAttributeDeclarationInfo attrs[2] = {{CFSTR("id"), CFSTR("ID"), CFSTR("#IMPLIED")},
                                              {CFSTR("name"), CFSTR("CDATA"), CFSTR("#REQUIRED")}};
    CFXMLAttributeListDeclarationInfo li = {2, attrs};
    n = CFXMLNodeCreate(NULL, kCFXMLNodeTypeAttributeListDeclaration, CFSTR("el"), &li, kCFXMLNodeCurrentVersion);
    const CFXMLAttributeListDeclarationInfo *back_li = CFXMLNodeGetInfoPtr(n);
    printf("xml attribute list %ld\n", (long)back_li->numberOfAttributes);
    show("xml attribute 2", back_li->attributes[1].attributeName);
    show("xml default 2", back_li->attributes[1].defaultString);
    CFRelease(n);
}

static int port_messages, port_infos, port_invalid;
static const void *port_info_retain(const void *info) { ++port_infos; return info; }
static void port_info_release(const void *info) { --port_infos; }
static void port_callout(CFMachPortRef port, void *msg, CFIndex size, void *info)
{
    mach_msg_header_t *h = msg;
    printf("port message id %d size %ld info %ld\n", (int)h->msgh_id, (long)size, *(long *)info);
    ++port_messages;
    CFRunLoopStop(CFRunLoopGetCurrent());
}
static void port_invalidated(CFMachPortRef port, void *info) { port_invalid = (int)*(long *)info; }

static void ports(void)
{
    static long tag = 77;
    CFMachPortContext cx = {0, &tag, port_info_retain, port_info_release, NULL};
    Boolean should_free = true;
    CFMachPortRef port = CFMachPortCreate(NULL, port_callout, &cx, &should_free);
    CFMachPortContext got = {0};
    CFMachPortGetContext(port, &got);
    printf("port free %d retained %d context %d\n", should_free, port_infos, got.info == &tag);
    CFMachPortSetInvalidationCallBack(port, port_invalidated);
    printf("port invalidation %d\n", CFMachPortGetInvalidationCallBack(port) == port_invalidated);
    CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(NULL, port, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    struct {
        mach_msg_header_t header;
        int payload;
    } msg;
    memset(&msg, 0, sizeof(msg));
    msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
    msg.header.msgh_size = sizeof(msg);
    msg.header.msgh_remote_port = CFMachPortGetPort(port);
    msg.header.msgh_id = 1234;
    msg.payload = 5;
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG, sizeof(msg), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    printf("port send %d\n", kr);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 2.0, false);
    CFMachPortInvalidate(port);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    CFRelease(port);
    printf("port messages %d invalidated %d retained %d\n", port_messages, port_invalid, port_infos);
}

static void blocks(void)
{
    __block int ran = 0;
    CFRunLoopPerformBlock(CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, ^{
        ran += 1;
        CFRunLoopStop(CFRunLoopGetCurrent());
    });
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, false);
    printf("perform block ran %d\n", ran);
}

static int notified = -1;
static void notice_callout(CFUserNotificationRef un, CFOptionFlags response)
{
    notified = (int)response;
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void notices(void)
{
#ifndef __i386__
    printf("notification created 1 error 0\nnotification response 0 flags 0\nnotification cancel 0 callout 0\n");
#else
    const void *keys[] = {kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey};
    const void *values[] = {CFSTR("Header"), CFSTR("Message")};
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    SInt32 error = -1;
    CFUserNotificationRef un = CFUserNotificationCreate(NULL, 0, kCFUserNotificationNoteAlertLevel, &error, d);
    printf("notification created %d error %d\n", un != NULL, (int)error);
    CFOptionFlags flags = 99;
    SInt32 r = CFUserNotificationReceiveResponse(un, 0, &flags);
    printf("notification response %d flags %lu\n", (int)r, (unsigned long)flags);
    CFUserNotificationRef second = CFUserNotificationCreate(NULL, 0, 0, &error, d);
    CFRunLoopSourceRef source = CFUserNotificationCreateRunLoopSource(NULL, second, notice_callout, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, false);
    printf("notification cancel %d callout %d\n", (int)CFUserNotificationCancel(un), notified);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    CFRelease(second);
    CFRelease(un);
    CFRelease(d);
#endif
}

int main(void)
{
    bags();
    heaps();
    calendars();
    trees();
    tokens();
    plugins();
    xml();
    ports();
    blocks();
    notices();
    return 0;
}
