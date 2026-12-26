// sdk: 10.6
#include <errno.h>
#include <expat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *text(const char *s) { return s ? s : "-"; }

static void quoted(const char *s, int n)
{
    printf("[");
    for (int k = 0; k < n; ++k) {
        if (s[k] == '\n') printf("\\n");
        else putchar(s[k]);
    }
    printf("]");
}

static void started(void *user, const char *name, const char **atts)
{
    int count = 0;
    printf("%s start %s", (char *)user, name);
    for (; atts[count]; count += 2) printf(" %s=%s", atts[count], atts[count + 1]);
    printf("\n");
}
static void ended(void *user, const char *name) { printf("%s end %s\n", (char *)user, name); }
static void characters(void *user, const char *s, int n)
{
    printf("%s text ", (char *)user);
    quoted(s, n);
    printf("\n");
}
static void instruction(void *user, const char *target, const char *data) { printf("instruction %s [%s]\n", target, data); }
static void comment(void *user, const char *data) { printf("comment [%s]\n", data); }
static void cdata_start(void *user) { printf("cdata\n"); }
static void cdata_end(void *user) { printf("cdata end\n"); }
static void other(void *user, const char *s, int n)
{
    printf("default ");
    quoted(s, n);
    printf("\n");
}
static void doctype(void *user, const char *name, const char *system, const char *public, int internal) { printf("doctype %s %s %s %d\n", name, text(system), text(public), internal); }
static void doctype_end(void *user) { printf("doctype end\n"); }
static void entity(void *user, const char *name, int parameter, const char *value, int length, const char *base, const char *system, const char *public, const char *notation)
{
    printf("entity %s %d ", name, parameter);
    if (value) quoted(value, length);
    else printf("-");
    printf(" %s %s %s %s\n", text(base), text(system), text(public), text(notation));
}
static void notation(void *user, const char *name, const char *base, const char *system, const char *public) { printf("notation %s %s %s %s\n", name, text(base), text(system), text(public)); }
static void model_show(const XML_Content *m, int depth)
{
    printf("%*s%d %d %s %d\n", depth * 2 + 2, "", m->type, m->quant, text(m->name), m->numchildren);
    for (unsigned k = 0; k < m->numchildren; ++k) model_show(&m->children[k], depth + 1);
}
static XML_Parser current;
static void element(void *user, const char *name, XML_Content *model)
{
    printf("element %s\n", name);
    model_show(model, 0);
    XML_FreeContentModel(current, model);
}
static void attributes(void *user, const char *name, const char *attribute, const char *type, const char *value, int required) { printf("attribute %s %s %s %s %d\n", name, attribute, type, text(value), required); }
static void declaration(void *user, const char *version, const char *encoding, int standalone) { printf("xml %s %s %d\n", text(version), text(encoding), standalone); }
static void space(void *user, const char *prefix, const char *uri) { printf("namespace %s %s\n", text(prefix), text(uri)); }
static void space_end(void *user, const char *prefix) { printf("namespace end %s\n", text(prefix)); }
static void skipped(void *user, const char *name, int parameter) { printf("skipped %s %d\n", name, parameter); }
static int standalone(void *user)
{
    printf("not standalone\n");
    return 1;
}
static int outside(XML_Parser parser, const char *context, const char *base, const char *system, const char *public)
{
    printf("outside %s %s %s %s\n", context ? "context" : "-", text(base), text(system), text(public));
    XML_Parser inner = XML_ExternalEntityParserCreate(parser, context, 0);
    const char *more = "<inner a='1'>from outside</inner>";
    int r = XML_Parse(inner, more, (int)strlen(more), 1);
    printf("inner %d %d same data %d\n", r, XML_GetErrorCode(inner), XML_GetUserData(inner) == XML_GetUserData(parser));
    XML_ParserFree(inner);
    return r;
}

static int convert(void *data, const char *s) { return ((unsigned char)s[0] - 0x80) * 256 + (unsigned char)s[1]; }
static void release(void *data) { printf("release %s\n", (char *)data); }
static int encoding(void *data, const char *name, XML_Encoding *info)
{
    printf("encoding %s %s\n", (char *)data, name);
    if (strcmp(name, "x-own")) return 0;
    for (int k = 0; k < 256; ++k) info->map[k] = k < 0x80 ? k : k < 0xa0 ? -2 : 0x400 + k;
    info->data = "own data";
    info->convert = convert;
    info->release = release;
    return 1;
}

static void whole(XML_Parser p, const char *s, const char *what)
{
    int r = XML_Parse(p, s, (int)strlen(s), 1);
    int code = XML_GetErrorCode(p);
    printf("%s %d error %d %s at %d:%d byte %d of %d\n", what, r, code, text(XML_ErrorString(code)), (int)XML_GetCurrentLineNumber(p), (int)XML_GetCurrentColumnNumber(p), (int)XML_GetCurrentByteIndex(p),
           XML_GetCurrentByteCount(p));
}

static void self_started(void *user, const char *name, const char **atts)
{
    XML_Parser p = user;
    int size = 0, offset = 0;
    const char *input = XML_GetInputContext(p, &offset, &size);
    printf("own %s line %d specified %d id %d context %d %.6s", name, (int)XML_GetCurrentLineNumber(p), XML_GetSpecifiedAttributeCount(p), XML_GetIdAttributeIndex(p), input != 0, input ? input + offset : "");
    printf(" data %s\n", (char *)XML_GetUserData(p));
    XML_DefaultCurrent(p);
}

static int stops;
static void stopping(void *user, const char *name)
{
    XML_ParsingStatus status;
    printf("stop at %s\n", name);
    int r = XML_StopParser(current, stops++ == 0);
    XML_GetParsingStatus(current, &status);
    printf("  %d status %d %d\n", r, status.parsing, status.finalBuffer);
}

static int allocated, freed;
static void *own_malloc(size_t n) { ++allocated; return malloc(n); }
static void *own_realloc(void *p, size_t n) { return realloc(p, n); }
static void own_free(void *p) { freed += p != 0; free(p); }

static const char document[] = "<?xml version='1.0' encoding='utf-8' standalone='no'?>\n<!DOCTYPE doc SYSTEM 'doc.dtd' [\n<!ELEMENT doc (head?, (item | note)*, tail+)>\n<!ELEMENT item (#PCDATA | b)*>\n<!ELEMENT note EMPTY>\n<!ELEMENT any ANY>\n"
    "<!ATTLIST item kind (one|two) 'one' id ID #REQUIRED note CDATA #IMPLIED>\n<!ENTITY inside 'some <b>bold</b> text'>\n<!ENTITY away PUBLIC 'public' 'system.xml'>\n<!NOTATION gif PUBLIC 'viewer'>\n"
    "<!ENTITY picture SYSTEM 'a.gif' NDATA gif>\n<!ENTITY % part 'x'>\n]>\n<doc>\n<!-- a comment --><?target some data?>\n<item id='x1'>caf\xc3\xa9 &lt; &inside; &#8364;</item>\n<![CDATA[raw <stuff>]]>&away;\n<tail/></doc>\n";

int main(void)
{
    XML_Expat_Version version = XML_ExpatVersionInfo();
    printf("version %s %d.%d.%d\n", XML_ExpatVersion(), version.major, version.minor, version.micro);
    for (const XML_Feature *f = XML_GetFeatureList(); f->feature != XML_FEATURE_END; ++f) printf(" feature %d %s %ld\n", f->feature, f->name, f->value);
    for (int k = 0; k < 42; ++k) printf("%s%s", k ? ", " : "", text(XML_ErrorString(k)));
    printf("\n");

    XML_Parser p = current = XML_ParserCreate(0);
    XML_SetUserData(p, "user");
    XML_SetElementHandler(p, started, ended);
    XML_SetCharacterDataHandler(p, characters);
    XML_SetProcessingInstructionHandler(p, instruction);
    XML_SetCommentHandler(p, comment);
    XML_SetCdataSectionHandler(p, cdata_start, cdata_end);
    XML_SetDoctypeDeclHandler(p, doctype, doctype_end);
    XML_SetEntityDeclHandler(p, entity);
    XML_SetNotationDeclHandler(p, notation);
    XML_SetElementDeclHandler(p, element);
    XML_SetAttlistDeclHandler(p, attributes);
    XML_SetXmlDeclHandler(p, declaration);
    XML_SetNotStandaloneHandler(p, standalone);
    XML_SetExternalEntityRefHandler(p, outside);
    XML_SetDefaultHandlerExpand(p, other);
    printf("base %d", XML_SetBase(p, "http://example.com/"));
    printf(" %s\n", XML_GetBase(p));
    whole(p, document, "document");
    XML_ParserFree(p);

    p = current = XML_ParserCreateNS("UTF-8", '|');
    XML_SetUserData(p, "ns");
    XML_SetElementHandler(p, started, ended);
    XML_SetNamespaceDeclHandler(p, space, space_end);
    whole(p, "<a xmlns='urn:one' xmlns:t='urn:two'><t:b t:c='1' d='2'/></a>", "spaces");
    int r = XML_ParserReset(p, 0);
    printf("reset %d data %d\n", r, XML_GetUserData(p) != 0);
    XML_SetUserData(p, "triplet");
    XML_SetReturnNSTriplet(p, 1);
    XML_SetStartElementHandler(p, started);
    whole(p, "<t:a xmlns:t='urn:two' t:c='1'/>", "triplet");
    XML_ParserReset(p, 0);
    whole(p, "<t:a/>", "unbound");
    XML_ParserFree(p);

    static const char *const wrong[] = {"", "<a>", "<a></b>", "<a b='1' b='2'/>", "<a>&nothing;</a>", "<a/><b/>", "text", "<a>\xff</a>", "<a b=1/>", "<?xml version='9'?><a/>", "<a>&#0;</a>", "<a><![CDATA[x</a>"};
    for (int k = 0; k < 12; ++k) {
        p = XML_ParserCreate(0);
        whole(p, wrong[k], "wrong");
        XML_ParserFree(p);
    }

    p = current = XML_ParserCreate(0);
    XML_SetUserData(p, "parts");
    XML_SetElementHandler(p, started, ended);
    XML_SetCharacterDataHandler(p, characters);
    const char *parts[] = {"<a>on", "e</", "a", ">"};
    for (int k = 0; k < 4; ++k) {
        size_t n = strlen(parts[k]);
        char *buffer = XML_GetBuffer(p, 100);
        memcpy(buffer, parts[k], n);
        r = XML_ParseBuffer(p, (int)n, k == 3);
        printf("part %d %d\n", k, r);
    }
    r = XML_Parse(p, "<b/>", 4, 1);
    printf("after the end %d %d\n", r, XML_GetErrorCode(p));
    XML_ParserFree(p);

    p = current = XML_ParserCreate(0);
    XML_SetUserData(p, "given data");
    XML_UseParserAsHandlerArg(p);
    XML_SetStartElementHandler(p, self_started);
    XML_SetDefaultHandler(p, (XML_DefaultHandler)other);
    whole(p, "<!DOCTYPE a [<!ATTLIST a id ID #IMPLIED z CDATA 'd'>]>\n<a q='5' id='7'/>", "own");
    XML_ParserFree(p);

    p = current = XML_ParserCreate(0);
    XML_SetUserData(p, "stop");
    XML_SetElementHandler(p, 0, stopping);
    r = XML_Parse(p, "<a><b/><c/><d/></a>", 19, 1);
    printf("suspended %d %d\n", r, XML_GetErrorCode(p));
    r = XML_ResumeParser(p);
    printf("resumed %d %s\n", r, XML_ErrorString(XML_GetErrorCode(p)));
    r = XML_ResumeParser(p);
    printf("again %d %s\n", r, XML_ErrorString(XML_GetErrorCode(p)));
    XML_ParserFree(p);

    p = XML_ParserCreate(0);
    XML_SetUserData(p, "coded");
    XML_SetElementHandler(p, started, ended);
    XML_SetCharacterDataHandler(p, characters);
    XML_SetUnknownEncodingHandler(p, encoding, "for me");
    whole(p, "<?xml version='1.0' encoding='x-own'?><a>x\x83\x61\xc1</a>", "encoding");
    XML_ParserFree(p);
    p = XML_ParserCreate("x-strange");
    whole(p, "<a/>", "strange");
    r = XML_SetEncoding(p, "UTF-8");
    printf("too late %d\n", r);
    XML_ParserFree(p);

    p = current = XML_ParserCreate(0);
    XML_SetSkippedEntityHandler(p, skipped);
    XML_SetUserData(p, "dtd");
    r = XML_SetParamEntityParsing(p, XML_PARAM_ENTITY_PARSING_NEVER);
    printf("parameters %d", r);
    r = XML_UseForeignDTD(p, 1);
    printf(" foreign %d\n", r);
    whole(p, "<!DOCTYPE a SYSTEM 'x' [ %more; ]><a>&gone;</a>", "skipped");
    XML_ParserFree(p);

    XML_Memory_Handling_Suite suite = {own_malloc, own_realloc, own_free};
    p = XML_ParserCreate_MM(0, &suite, "+");
    XML_SetUserData(p, "memory");
    XML_SetStartElementHandler(p, started);
    whole(p, "<x:a xmlns:x='u'/>", "memory");
    void *block = XML_MemMalloc(p, 100);
    block = XML_MemRealloc(p, block, 200);
    int before = freed;
    XML_MemFree(p, block);
    printf("allocated %d freed %d\n", allocated > 0, freed - before);
    XML_ParserFree(p);
    return 0;
}
