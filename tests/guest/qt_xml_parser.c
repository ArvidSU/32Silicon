// sdk: 10.6
// The XML parsing component: documents turned into a tree with known names as numbers, parsed attribute values, events, errors.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static ComponentInstance ci;

static Handle memory(const char *text)
{
    Handle bytes = NULL, ref = NULL;
    PtrToHand(text, &bytes, strlen(text));
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static const char *shown(const char *s)
{
    static char text[4][200];
    static int n;
    char *out = text[n++ & 3], *p = out;
    if (!s) return "(null)";
    for (; *s && p < out + 190; ++s) {
        if (*s == '\n') *p++ = '\\', *p++ = 'n';
        else *p++ = *s;
    }
    *p = 0;
    return out;
}

static void tree(const XMLElement *e, int depth)
{
    printf("%*selement %ld %s", 2 * depth, "", (long)e->identifier, e->identifier == xmlIdentifierUnrecognized ? shown(e->name) : "-");
    for (const XMLAttribute *a = e->attributes; a && a->identifier != xmlIdentifierInvalid; ++a) {
        printf(" [%ld %s kind %ld '%s'", (long)a->identifier, a->identifier == xmlIdentifierUnrecognized ? shown(a->name) : "-", a->valueKind, shown(a->valueStr));
        if (a->valueKind == attributeValueKindInteger || a->valueKind == attributeValueKindPercent) printf(" %ld", a->value.number);
        if (a->valueKind == attributeValueKindBoolean || a->valueKind == attributeValueKindOnOff) printf(" %d", a->value.boolean);
        if (a->valueKind == attributeValueKindColor) printf(" %04x %04x %04x", a->value.color.red, a->value.color.green, a->value.color.blue);
        if (a->valueKind == attributeValueKindEnum || a->valueKind == attributeValueKindCaseSensEnum) printf(" %ld", (long)a->value.enumType);
        printf("]");
    }
    printf("\n");
    for (const XMLContent *c = e->contents; c && c->kind != xmlContentTypeInvalid; ++c) {
        if (c->kind == xmlContentTypeElement) tree(&c->actualContent.element, depth + 1);
        else printf("%*stext '%s'\n", 2 * depth + 2, "", shown(c->actualContent.charData));
    }
}

static void parse(const char *what, const char *text, long flags)
{
    XMLDoc doc = NULL;
    Handle ref = memory(text);
    long err = XMLParseDataRef(ci, ref, HandleDataHandlerSubType, flags, &doc);
    printf("%s: %ld doc %d\n", what, err, doc != NULL);
    if (err) {
        long line = -1;
        Str255 why = {0};
        printf("  detailed %ld", (long)XMLParseGetDetailedParseError(ci, &line, why));
        printf(" line %ld told %d\n", line, why[0] > 0);
        fprintf(stderr, "%s: %.*s\n", what, why[0], why + 1);
    }
    if (doc) {
        tree(&doc->rootElement, 1);
        printf("  dispose %ld\n", (long)XMLParseDisposeXMLDoc(ci, doc));
    }
}

static int same(long refcon) { return refcon == 77; }

static pascal ComponentResult start_document(long refcon) { return printf("  start document %d\n", same(refcon)), noErr; }
static pascal ComponentResult end_document(long refcon) { return printf("  end document %d\n", same(refcon)), noErr; }
static pascal ComponentResult start_element(const char *name, const char **atts, long refcon)
{
    printf("  start %s", name);
    for (; atts && *atts; atts += 2) printf(" %s=%s", atts[0], atts[1]);
    printf("\n");
    return noErr;
}
static pascal ComponentResult end_element(const char *name, long refcon) { return printf("  end %s\n", name), noErr; }
static pascal ComponentResult characters(const char *text, long refcon) { return printf("  text '%s'\n", shown(text)), noErr; }
static pascal ComponentResult instruction(const char *name, const char *const atts[], long refcon) { return printf("  instruction %s\n", shown(name)), noErr; }
static pascal ComponentResult comment(const char *text, long refcon) { return printf("  comment '%s'\n", shown(text)), noErr; }
static pascal ComponentResult cdata(const char *text, long refcon) { return printf("  cdata '%s'\n", shown(text)), noErr; }

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    printf("sizes %lu %lu %lu value at %lu\n", sizeof(XMLAttribute), sizeof(XMLElement), sizeof(XMLContent), offsetof(XMLAttribute, value));
    ci = OpenDefaultComponent(xmlParseComponentType, xmlParseComponentSubType);
    printf("open %d\n", ci != NULL);
    if (!ci) return 0;
    parse("nothing known", "<level name=\"one\">\n  <item kind=\"a &amp; b\"/>\n  some  text\n</level>\n", 0);
    UInt32 level = 0, item = 500, picture = 501, ids[8] = {0};
    printf("add level %ld", (long)XMLParseAddElement(ci, "level", nameSpaceIDNone, &level, 0));
    printf(" item %ld", (long)XMLParseAddElement(ci, "item", nameSpaceIDNone, &item, elementFlagPreserveWhiteSpace));
    printf(" picture %ld", (long)XMLParseAddElement(ci, "picture", nameSpaceIDNone, &picture, elementFlagAlwaysSelfContained));
    printf(" given %d %ld %ld\n", level != 0, (long)item, (long)picture);
    static const struct {
        char *name;
        UInt32 id, kind;
    } known[] = {{"count", 1, attributeValueKindInteger}, {"part", 2, attributeValueKindPercent}, {"open", 3, attributeValueKindBoolean},
                 {"light", 4, attributeValueKindOnOff}, {"tint", 5, attributeValueKindColor}, {"name", 6, attributeValueKindCharString},
                 {"size", 7, attributeValueKindInteger | attributeValueKindPercent}};
    for (int k = 0; k < 7; ++k) {
        ids[k] = known[k].id;
        printf("add %s %ld", known[k].name, (long)XMLParseAddAttributeAndValue(ci, item, nameSpaceIDNone, known[k].name, &ids[k], known[k].kind, NULL));
        printf(" %ld\n", (long)ids[k]);
    }
    UInt32 choice = 8, plain = 9;
    printf("add choice %ld\n", (long)XMLParseAddAttributeAndValue(ci, item, nameSpaceIDNone, "choice", &choice, attributeValueKindEnum, "red\0green\0blue\0"));
    printf("add plain %ld", (long)XMLParseAddAttribute(ci, level, nameSpaceIDNone, "title", &plain));
    printf(" kind too %ld\n", (long)XMLParseAddAttributeValueKind(ci, level, plain, attributeValueKindInteger, NULL));
    parse("known", "<level title=\"12\"><item count=\"42\" part=\"50%\" open=\"true\" light=\"on\" tint=\"#ff8000\" name=\"x\"> a  b </item>\n<picture/><other/></level>", 0);
    parse("odd values", "<level title=\"no\"><item count=\"-7\" part=\"150\" open=\"FALSE\" light=\"off\" tint=\"red\" size=\"30%\"/><item size=\"30\" count=\"x\"/></level>", 0);
    parse("choices", "<level><item choice=\"green\"/><item choice=\"Blue\"/><item choice=\"none\"/></level>", 0);
    parse("two in a row", "<level>one<item/>two &lt;three&gt; &#65;<item></item></level>", 0);
    parse("white space kept", "<level>  <item/>  </level>", xmlParseFlagPreserveWhiteSpace);
    parse("upper case refused", "<LEVEL/>", 0);
    parse("upper case allowed", "<LEVEL TITLE=\"3\"/>", xmlParseFlagAllowUppercase);
    parse("no quotes refused", "<level title=3/>", 0);
    parse("no quotes allowed", "<level title=3></level>", xmlParseFlagAllowUnquotedAttributeValues);
    parse("cdata", "<level><![CDATA[a < b]]></level>", 0);
    parse("with a header", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE level>\n<level title=\"1\">text</level>\n", 0);
    parse("entities", "<level title=\"&quot;&apos;&#x42;&nbsp;\">&unknown; \xc3\xa9 &#233; a & b</level>\n", 0);
    parse("comments inside", "<level> a <!-- x --> b <?go now?> c \n d</level >\n", 0);
    parse("white space", "<level> <picture/>  \n<picture/>a\nb<picture/>\n a <picture/> b\n <picture/>\tc\t </level>", 0);
    parse("other root", "<other/>", 0);
    parse("upper case inside", "<level><ITEM Count=\"1\"/></level>", 0);
    parse("after the root", "<level/><level title=\"2\"/>", 0);
    parse("not closed", "<level>\n<item>\n</level>", 0);
    parse("no end", "<level>\n<item/>\n", 0);
    parse("no end two", "<level>\n\n<item/>\n<item>a\n", 0);
    parse("bad attribute", "<level>\n\n\n<item count></item></level>", 0);
    parse("bad quote", "<level>\n\n\n<item count=\"1></item></level>", 0);
    parse("open comment", "<level>\n<!-- a </level>", 0);
    parse("not xml", "hello", 0);
    UInt32 space = 0, other = 7, thing = 600, size = 5, outside = 601;
    printf("name space %ld", (long)XMLParseAddNameSpace(ci, "http://example.com/a", &space));
    printf(" given %d", space != 0);
    printf(" own %ld", (long)XMLParseAddNameSpace(ci, "http://example.com/b", &other));
    printf(" %ld", (long)other);
    printf(" element %ld", (long)XMLParseAddElement(ci, "thing", other, &thing, 0));
    printf(" none %ld", (long)XMLParseAddElement(ci, "thing", nameSpaceIDNone, &outside, 0));
    printf(" attribute %ld\n", (long)XMLParseAddAttribute(ci, thing, other, "size", &size));
    parse("name spaces", "<level xmlns:z=\"http://example.com/b\"><z:thing z:size=\"1\" size=\"2\"/><thing/><y:thing/></level>", 0);
    parse("default name space", "<level><thing xmlns=\"http://example.com/b\"/></level>", 0);
    CloseComponent(ci);
    ci = OpenDefaultComponent(xmlParseComponentType, xmlParseComponentSubType);
    printf("handlers %ld", (long)XMLParseSetStartDocumentHandler(ci, NewStartDocumentHandlerUPP(start_document)));
    printf(" %ld", (long)XMLParseSetEndDocumentHandler(ci, NewEndDocumentHandlerUPP(end_document)));
    printf(" %ld", (long)XMLParseSetStartElementHandler(ci, NewStartElementHandlerUPP(start_element)));
    printf(" %ld", (long)XMLParseSetEndElementHandler(ci, NewEndElementHandlerUPP(end_element)));
    printf(" %ld", (long)XMLParseSetCharDataHandler(ci, NewCharDataHandlerUPP(characters)));
    printf(" %ld", (long)XMLParseSetPreprocessInstructionHandler(ci, NewPreprocessInstructionHandlerUPP(instruction)));
    printf(" %ld", (long)XMLParseSetCommentHandler(ci, NewCommentHandlerUPP(comment)));
    printf(" %ld", (long)XMLParseSetCDataHandler(ci, NewCDataHandlerUPP(cdata)));
    printf(" refcon %ld\n", (long)XMLParseSetEventParseRefCon(ci, 77));
    parse("events", "<?xml version=\"1.0\"?><level title=\"3\"><!-- note --><item count=\"1\">in</item> <unknown a=\"b\"/></level>", xmlParseFlagEventParseOnly);
    parse("events for white space", "<level>\n <a/>  x\n  y <a/> \n</level>", xmlParseFlagEventParseOnly);
    parse("events and a tree", "<level><!-- one --><item>two</item></level>", 0);
    parse("cdata event", "<level><![CDATA[raw]]></level>", xmlParseFlagEventParseOnly);
    printf("limit %ld\n", (long)XMLParseSetOffsetAndLimit(ci, 4, 20));
    parse("part", "junk<level>b</level>  junk", 0);
    CloseComponent(ci);
    return 0;
}
