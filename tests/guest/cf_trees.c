#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern CFTypeRef CFMakeCollectable(CFTypeRef cf);

static const char *text(CFTypeRef value)
{
    static char ring[8][900];
    static int turn;
    char *out = ring[turn++ & 7];
    if (!value) return "(null)";
    CFStringRef s = CFGetTypeID(value) == CFStringGetTypeID() ? CFRetain(value) : CFCopyDescription(value);
    if (!CFStringGetCString(s, out, 900, kCFStringEncodingUTF8)) strcpy(out, "(too long)");
    CFRelease(s);
    return out;
}

static CFTreeRef leaf(int number)
{
    CFStringRef name = CFStringCreateWithFormat(NULL, NULL, CFSTR("n%d"), number);
    CFTreeContext context = {0, (void *)name, CFRetain, CFRelease, CFCopyDescription};
    CFTreeRef tree = CFTreeCreate(NULL, &context);
    CFRelease(name);
    return tree;
}

static const char *info(CFTreeRef tree)
{
    if (!tree) return "none";
    CFTreeContext context = {0, NULL, NULL, NULL, NULL};
    CFTreeGetContext(tree, &context);
    return text(context.info);
}

static void visit(const void *tree, void *count) { ++*(int *)count; printf(" %s", info((CFTreeRef)tree)); }
static CFComparisonResult backwards(const void *a, const void *b, void *context)
{
    ++*(int *)context;
    return (CFComparisonResult)-strcmp(info((CFTreeRef)a), info((CFTreeRef)b)) > 0 ? kCFCompareGreaterThan : kCFCompareLessThan;
}

static void node(CFXMLTreeRef tree, int depth)
{
    CFXMLNodeRef n = CFXMLTreeGetNode(tree);
    int type = (int)CFXMLNodeGetTypeCode(n);
    printf("%*stype %d string '%s' version %ld", depth * 2, "", type, text(CFXMLNodeGetString(n)), CFXMLNodeGetVersion(n));
    if (type == kCFXMLNodeTypeElement) {
        const CFXMLElementInfo *e = CFXMLNodeGetInfoPtr(n);
        printf(" attributes %ld empty %d", e->attributeOrder ? CFArrayGetCount(e->attributeOrder) : -1L, e->isEmpty);
        for (CFIndex k = 0; e->attributeOrder && k < CFArrayGetCount(e->attributeOrder); ++k) {
            const void *key = CFArrayGetValueAtIndex(e->attributeOrder, k);
            printf(" %s='%s'", text(key), text(CFDictionaryGetValue(e->attributes, key)));
        }
    } else if (type == kCFXMLNodeTypeProcessingInstruction) {
        const CFXMLProcessingInstructionInfo *p = CFXMLNodeGetInfoPtr(n);
        printf(" data '%s'", text(p->dataString));
    } else if (type == kCFXMLNodeTypeDocument) {
        const CFXMLDocumentInfo *d = CFXMLNodeGetInfoPtr(n);
        printf(" encoding %x", (unsigned)d->encoding);
    } else if (type == kCFXMLNodeTypeEntityReference) {
        const CFXMLEntityReferenceInfo *r = CFXMLNodeGetInfoPtr(n);
        printf(" entity %d", (int)r->entityType);
    }
    printf("\n");
    for (CFTreeRef c = CFTreeGetFirstChild(tree); c; c = CFTreeGetNextSibling(c)) node(c, depth + 1);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    CFTreeRef root = leaf(0), kids[6];
    for (int k = 1; k < 6; ++k) kids[k] = leaf(k);
    CFTreeAppendChild(root, kids[2]);
    CFTreePrependChild(root, kids[1]);
    CFTreeAppendChild(root, kids[4]);
    CFTreeInsertSibling(kids[2], kids[3]);
    CFTreeAppendChild(kids[3], kids[5]);
    printf("count %ld first %s second %s", CFTreeGetChildCount(root), info(CFTreeGetFirstChild(root)), info(CFTreeGetChildAtIndex(root, 1)));
    printf(" next %s none %s", info(CFTreeGetNextSibling(kids[2])), info(CFTreeGetNextSibling(kids[4])));
    printf(" parent %s root %s of root %s\n", info(CFTreeGetParent(kids[5])), info(CFTreeFindRoot(kids[5])), info(CFTreeGetParent(root)));
    CFTreeRef all[4] = {NULL};
    CFTreeGetChildren(root, all);
    printf("children %s %s %s %s\n", info(all[0]), info(all[1]), info(all[2]), info(all[3]));
    int visits = 0;
    printf("apply:");
    CFTreeApplyFunctionToChildren(root, visit, &visits);
    printf(" visits %d\n", visits);
    visits = 0;
    CFTreeSortChildren(root, backwards, &visits);
    printf("sorted, compared %d:", visits > 2);
    CFTreeApplyFunctionToChildren(root, visit, &visits);
    CFTreeRemove(kids[3]);
    printf("\nremoved: count %ld parent %s its child %s retain %ld\n", CFTreeGetChildCount(root), info(CFTreeGetParent(kids[3])),
           info(CFTreeGetFirstChild(kids[3])), CFGetRetainCount(kids[3]));
    CFTreeRemoveAllChildren(root);
    printf("empty: count %ld parent %s\n", CFTreeGetChildCount(root), info(CFTreeGetParent(kids[1])));
    CFTreeContext other = {0, (void *)CFSTR("changed"), CFRetain, CFRelease, NULL};
    CFTreeSetContext(root, &other);
    printf("context %s type %s\n", info(root), text(CFCopyTypeIDDescription(CFTreeGetTypeID())));

    const char *xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- note -->\n<?go fast now?>\n<list kind=\"a&amp;b\" n='2'>\n  <item>one &lt; two</item>\n"
                      "  <item/>\n  <![CDATA[raw <x> &]]>\n  tail&#65;\n</list>\n";
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)xml, (CFIndex)strlen(xml));
    CFXMLTreeRef tree = CFXMLTreeCreateFromData(NULL, data, NULL, kCFXMLParserSkipWhitespace, kCFXMLNodeCurrentVersion);
    printf("skip whitespace:\n");
    if (tree) node(tree, 1);
    CFXMLTreeRef whole = CFXMLTreeCreateFromData(NULL, data, NULL, kCFXMLParserAllOptions, kCFXMLNodeCurrentVersion);
    printf("all options:\n");
    if (whole) node(whole, 1);
    CFXMLTreeRef plain = CFXMLTreeCreateFromData(NULL, data, NULL, kCFXMLParserNoOptions, kCFXMLNodeCurrentVersion);
    printf("no options:\n");
    if (plain) node(plain, 1);
    CFDataRef out = tree ? CFXMLTreeCreateXMLData(NULL, tree) : NULL;
    printf("written %ld:\n%.*s\n", out ? CFDataGetLength(out) : -1L, out ? (int)CFDataGetLength(out) : 0, out ? (const char *)CFDataGetBytePtr(out) : "");
    out = plain ? CFXMLTreeCreateXMLData(NULL, plain) : NULL;
    printf("written plain %ld:\n%.*s\n", out ? CFDataGetLength(out) : -1L, out ? (int)CFDataGetLength(out) : 0, out ? (const char *)CFDataGetBytePtr(out) : "");
    CFDictionaryRef errors = NULL;
    data = CFDataCreate(NULL, (const UInt8 *)"<a>\n<b></a>", 11);
    tree = CFXMLTreeCreateFromDataWithError(NULL, data, NULL, kCFXMLParserAllOptions, kCFXMLNodeCurrentVersion, &errors);
    printf("bad tree %d errors %ld", tree != NULL, errors ? CFDictionaryGetCount(errors) : -1L);
    if (errors) {
        printf(" description '%s'", text(CFDictionaryGetValue(errors, kCFXMLTreeErrorDescription)));
        printf(" line %s", text(CFNumberGetValue(CFDictionaryGetValue(errors, kCFXMLTreeErrorLineNumber), kCFNumberIntType, &visits) ? CFSTR("") : NULL));
        printf("%d", visits);
        CFNumberGetValue(CFDictionaryGetValue(errors, kCFXMLTreeErrorLocation), kCFNumberIntType, &visits);
        printf(" location %d", visits);
        CFNumberGetValue(CFDictionaryGetValue(errors, kCFXMLTreeErrorStatusCode), kCFNumberIntType, &visits);
        printf(" status %d", visits);
    }
    printf("\n");
    CFXMLParserRef parser = CFXMLParserCreate(NULL, data, NULL, kCFXMLParserAllOptions, kCFXMLNodeCurrentVersion, &(CFXMLParserCallBacks){0}, NULL);
    printf("parser without callbacks %d\n", parser != NULL);
    CFXMLElementInfo element = {CFDictionaryCreate(NULL, (const void *[]){CFSTR("k")}, (const void *[]){CFSTR("v\"&<")}, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks), CFArrayCreate(NULL, (const void *[]){CFSTR("k")}, 1, &kCFTypeArrayCallBacks), false, {0}};
    CFXMLNodeRef made = CFXMLNodeCreate(NULL, kCFXMLNodeTypeElement, CFSTR("made"), &element, kCFXMLNodeCurrentVersion);
    CFXMLTreeRef top = CFXMLTreeCreateWithNode(NULL, made);
    CFXMLNodeRef inside = CFXMLNodeCreate(NULL, kCFXMLNodeTypeText, CFSTR("a < b"), NULL, kCFXMLNodeCurrentVersion);
    CFTreeAppendChild(top, CFXMLTreeCreateWithNode(NULL, inside));
    out = CFXMLTreeCreateXMLData(NULL, top);
    printf("made: %.*s copy %d\n", out ? (int)CFDataGetLength(out) : 0, out ? (const char *)CFDataGetBytePtr(out) : "",
           CFXMLNodeGetTypeCode(CFXMLNodeCreateCopy(NULL, made)) == kCFXMLNodeTypeElement);
    CFDictionaryRef entities = CFDictionaryCreate(NULL, (const void *[]){CFSTR("me")}, (const void *[]){CFSTR("myself")}, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    printf("unescape %s", text(CFXMLCreateStringByUnescapingEntities(NULL, CFSTR("&lt;a&gt; &amp;&quot;&apos; &#65;&#x42; &me; &nope;"), entities)));
    printf(" plain %s", text(CFXMLCreateStringByUnescapingEntities(NULL, CFSTR("&lt;&me;"), NULL)));
    printf(" escape %s\n", text(CFXMLCreateStringByEscapingEntities(NULL, CFSTR("<a b=\"c\" d='e'> &"), NULL)));
    CFTypeRef same = CFMakeCollectable(root);
    printf("collectable %d %d\n", same == root, CFMakeCollectable(NULL) == NULL);
    return 0;
}
