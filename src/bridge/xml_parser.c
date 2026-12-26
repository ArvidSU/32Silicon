#include "bridge.h"
#include "handles.h"

#include <dlfcn.h>
#include <expat.h>
#include <stdlib.h>
#include <string.h>

enum slot {
    START_ELEMENT, END_ELEMENT, CHARACTERS, INSTRUCTION, COMMENT, START_CDATA, END_CDATA, DEFAULT, START_DOCTYPE, END_DOCTYPE, ENTITY, UNPARSED,
    NOTATION, START_SPACE, END_SPACE, STANDALONE, EXTERNAL, SKIPPED, ELEMENT, ATTRIBUTES, DECLARATION, ENCODING, SLOTS,
};

/* a guest parser is a small block whose first word is the user data, where the XML_GetUserData macro reads it */
enum { G_USER_DATA = 0, G_HOST = 4, G_PARSER_SIZE = 64, SCRATCH = 4096 };

struct parser {
    XML_Parser host;
    uint32_t guest, handlers[SLOTS];
    uint32_t external_arg, encoding_data;
    int pass_parser, fed;
    uint32_t scratch, used;
    uint32_t base, context, buffer, buffer_size;
    uint32_t malloc_fn, realloc_fn, free_fn;
};

static struct parser *parser_for(uint32_t guest) { return guest ? handle_host(gr32(guest + G_HOST)) : NULL; }
static uint32_t argument(const struct parser *p) { return p->pass_parser ? p->guest : gr32(p->guest + G_USER_DATA); }

/* the texts of one call live until it returns */
struct texts {
    struct parser *p;
    uint32_t mark, large[8], large_count;
};

static struct texts texts_begin(struct parser *p) { return (struct texts){.p = p, .mark = p->used}; }

static uint32_t room(struct texts *t, size_t size)
{
    size = (size + 7) & ~(size_t)7;
    struct parser *p = t->p;
    if (!p->scratch) p->scratch = gmalloc(SCRATCH);
    if (p->used + size <= SCRATCH) {
        uint32_t at = p->scratch + p->used;
        p->used += (uint32_t)size;
        return at;
    }
    uint32_t block = gmalloc((uint32_t)size + 8);
    gw32(block, t->large_count == 8 ? t->large[7] : 0);
    t->large[t->large_count < 8 ? t->large_count++ : 7] = block;
    return block + 8;
}

static uint32_t bytes(struct texts *t, const char *s, size_t n)
{
    uint32_t at = room(t, n + 1);
    memcpy(g2h(at), s, n);
    gw8(at + (uint32_t)n, 0);
    return at;
}
static uint32_t text(struct texts *t, const char *s) { return s ? bytes(t, s, strlen(s)) : 0; }

static void texts_end(struct texts *t)
{
    for (uint32_t k = 0; k < t->large_count; ++k)
        for (uint32_t block = t->large[k], next; block; block = next) {
            next = gr32(block);
            gfree(block);
        }
    t->p->used = t->mark;
}

static uint32_t call(struct parser *p, enum slot which, const uint32_t *args, unsigned count)
{
    return p->handlers[which] ? (uint32_t)cpu_call(p->handlers[which], args, count) : 0;
}

static void on_start_element(void *user, const char *name, const char **atts)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    uint32_t count = 0;
    while (atts[count]) ++count;
    uint32_t list = room(&t, 4 * (count + 1));
    for (uint32_t k = 0; k < count; ++k) gw32(list + 4 * k, text(&t, atts[k]));
    gw32(list + 4 * count, 0);
    const uint32_t args[] = {argument(p), text(&t, name), list};
    call(p, START_ELEMENT, args, 3);
    texts_end(&t);
}

static void one_text(struct parser *p, enum slot which, const char *s)
{
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, s)};
    call(p, which, args, 2);
    texts_end(&t);
}
static void two_texts(struct parser *p, enum slot which, const char *a, const char *b)
{
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, a), text(&t, b)};
    call(p, which, args, 3);
    texts_end(&t);
}
static void run_of_text(struct parser *p, enum slot which, const char *s, int n)
{
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), bytes(&t, s, (size_t)n), (uint32_t)n};
    call(p, which, args, 3);
    texts_end(&t);
}
static uint32_t no_text(struct parser *p, enum slot which)
{
    const uint32_t args[] = {argument(p)};
    return call(p, which, args, 1);
}

static void on_end_element(void *user, const char *name) { one_text(user, END_ELEMENT, name); }
static void on_characters(void *user, const char *s, int n) { run_of_text(user, CHARACTERS, s, n); }
static void on_instruction(void *user, const char *target, const char *data) { two_texts(user, INSTRUCTION, target, data); }
static void on_comment(void *user, const char *data) { one_text(user, COMMENT, data); }
static void on_start_cdata(void *user) { no_text(user, START_CDATA); }
static void on_end_cdata(void *user) { no_text(user, END_CDATA); }
static void on_default(void *user, const char *s, int n) { run_of_text(user, DEFAULT, s, n); }
static void on_end_doctype(void *user) { no_text(user, END_DOCTYPE); }
static int on_standalone(void *user) { return (int)no_text(user, STANDALONE); }
static void on_start_space(void *user, const char *prefix, const char *uri) { two_texts(user, START_SPACE, prefix, uri); }
static void on_end_space(void *user, const char *prefix) { one_text(user, END_SPACE, prefix); }

static void on_start_doctype(void *user, const char *name, const char *system, const char *public, int internal)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), text(&t, system), text(&t, public), (uint32_t)internal};
    call(p, START_DOCTYPE, args, 5);
    texts_end(&t);
}

static void on_entity(void *user, const char *name, int parameter, const char *value, int length, const char *base, const char *system, const char *public, const char *notation)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), (uint32_t)parameter, value ? bytes(&t, value, (size_t)length) : 0, (uint32_t)length,
                             text(&t, base), text(&t, system), text(&t, public), text(&t, notation)};
    call(p, ENTITY, args, 9);
    texts_end(&t);
}

static void on_unparsed(void *user, const char *name, const char *base, const char *system, const char *public, const char *notation)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), text(&t, base), text(&t, system), text(&t, public), text(&t, notation)};
    call(p, UNPARSED, args, 6);
    texts_end(&t);
}

static void on_notation(void *user, const char *name, const char *base, const char *system, const char *public)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), text(&t, base), text(&t, system), text(&t, public)};
    call(p, NOTATION, args, 5);
    texts_end(&t);
}

static void on_skipped(void *user, const char *name, int parameter)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), (uint32_t)parameter};
    call(p, SKIPPED, args, 3);
    texts_end(&t);
}

static void on_attributes(void *user, const char *element, const char *name, const char *type, const char *value, int required)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, element), text(&t, name), text(&t, type), text(&t, value), (uint32_t)required};
    call(p, ATTRIBUTES, args, 6);
    texts_end(&t);
}

static void on_declaration(void *user, const char *version, const char *encoding, int standalone)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, version), text(&t, encoding), (uint32_t)standalone};
    call(p, DECLARATION, args, 4);
    texts_end(&t);
}

static int on_external(XML_Parser user, const char *context, const char *base, const char *system, const char *public)
{
    struct parser *p = (struct parser *)user;
    struct texts t = texts_begin(p);
    const uint32_t args[] = {p->external_arg ? p->external_arg : p->guest, text(&t, context), text(&t, base), text(&t, system), text(&t, public)};
    int r = (int)call(p, EXTERNAL, args, 5);
    texts_end(&t);
    return r;
}

/* XML_Content: type 0, quant 4, name 8, numchildren 12, children 16; the whole tree is one block */
enum { G_CONTENT = 20 };

static void content_size(const XML_Content *m, size_t *nodes, size_t *names)
{
    ++*nodes;
    if (m->name) *names += strlen(m->name) + 1;
    for (unsigned k = 0; k < m->numchildren; ++k) content_size(&m->children[k], nodes, names);
}

static void content_out(uint32_t at, const XML_Content *m, uint32_t *node, uint32_t *name)
{
    uint32_t children = *node;
    gw32(at, m->type);
    gw32(at + 4, m->quant);
    gw32(at + 8, m->name ? *name : 0);
    if (m->name) {
        strcpy(g2h(*name), m->name);
        *name += (uint32_t)strlen(m->name) + 1;
    }
    gw32(at + 12, m->numchildren);
    gw32(at + 16, m->numchildren ? children : 0);
    *node += G_CONTENT * m->numchildren;
    for (uint32_t k = 0; k < m->numchildren; ++k) content_out(children + G_CONTENT * k, &m->children[k], node, name);
}

static uint32_t own_malloc(struct parser *p, uint32_t size) { return p->malloc_fn ? (uint32_t)cpu_call(p->malloc_fn, &size, 1) : gmalloc(size); }

static void on_element(void *user, const char *name, XML_Content *model)
{
    struct parser *p = user;
    size_t nodes = 0, names = 0;
    content_size(model, &nodes, &names);
    uint32_t block = own_malloc(p, (uint32_t)(nodes * G_CONTENT + names)), node = block + G_CONTENT, at = block + (uint32_t)nodes * G_CONTENT;
    if (block) content_out(block, model, &node, &at);
    XML_FreeContentModel(p->host, model);
    struct texts t = texts_begin(p);
    const uint32_t args[] = {argument(p), text(&t, name), block};
    call(p, ELEMENT, args, 3);
    texts_end(&t);
}

/* XML_Encoding: map 0, data 1024, convert 1028, release 1032 */
struct coding {
    uint32_t data, convert, release, cell;
};

static int coding_convert(void *user, const char *s)
{
    struct coding *e = user;
    memcpy(g2h(e->cell), s, 4);
    const uint32_t args[] = {e->data, e->cell};
    return (int)(uint32_t)cpu_call(e->convert, args, 2);
}

static void coding_release(void *user)
{
    struct coding *e = user;
    if (e->release) cpu_call(e->release, &e->data, 1);
    gfree(e->cell);
    free(e);
}

static int on_encoding(void *user, const char *name, XML_Encoding *info)
{
    struct parser *p = user;
    struct texts t = texts_begin(p);
    uint32_t guest = gcalloc(1, 1036);
    const uint32_t args[] = {p->encoding_data, text(&t, name), guest};
    memcpy(g2h(guest), info->map, sizeof(info->map));
    int r = (int)call(p, ENCODING, args, 3);
    texts_end(&t);
    memcpy(info->map, g2h(guest), sizeof(info->map));
    if (r) {
        struct coding *e = calloc(1, sizeof(*e));
        *e = (struct coding){gr32(guest + 1024), gr32(guest + 1028), gr32(guest + 1032), gcalloc(1, 8)};
        info->data = e;
        info->convert = e->convert ? coding_convert : NULL;
        info->release = coding_release;
    }
    gfree(guest);
    return r;
}

/* parsers */

static uint32_t parser_out(XML_Parser host, const struct parser *from)
{
    if (!host) return 0;
    struct parser *p = calloc(1, sizeof(*p));
    if (from) {
        *p = *from;
        p->scratch = p->used = p->base = p->context = p->buffer = p->buffer_size = 0;
        p->fed = 0;
        if (p->external_arg == from->guest) p->external_arg = 0;
    }
    p->host = host;
    p->guest = gcalloc(1, G_PARSER_SIZE);
    if (from) gw32(p->guest + G_USER_DATA, gr32(from->guest + G_USER_DATA));
    gw32(p->guest + G_HOST, handle_for_opaque(p));
    XML_SetUserData(host, p);
    XML_SetExternalEntityRefHandlerArg(host, p);
    /* newer versions wait for more input before they report what they already have */
    XML_Bool (*deferral)(XML_Parser, XML_Bool) = (XML_Bool (*)(XML_Parser, XML_Bool))dlsym(RTLD_DEFAULT, "XML_SetReparseDeferralEnabled");
    if (deferral) deferral(host, XML_FALSE);
    return p->guest;
}

BRIDGE(b_XML_ParserCreate) { R32(c, parser_out(XML_ParserCreate(AP(c, 0)), NULL)); }
BRIDGE(b_XML_ParserCreateNS) { R32(c, parser_out(XML_ParserCreateNS(AP(c, 0), (char)A(c, 1)), NULL)); }
BRIDGE(b_XML_ParserCreate_MM)
{
    uint32_t suite = A(c, 1), guest = parser_out(XML_ParserCreate_MM(AP(c, 0), NULL, AP(c, 2)), NULL);
    struct parser *p = parser_for(guest);
    if (p && suite) {
        p->malloc_fn = gr32(suite);
        p->realloc_fn = gr32(suite + 4);
        p->free_fn = gr32(suite + 8);
    }
    R32(c, guest);
}
BRIDGE(b_XML_ExternalEntityParserCreate)
{
    struct parser *p = parser_for(A(c, 0));
    R32(c, p ? parser_out(XML_ExternalEntityParserCreate(p->host, AP(c, 1), AP(c, 2)), p) : 0);
}

static void forget(uint32_t *block)
{
    if (*block) gfree(*block);
    *block = 0;
}

BRIDGE(b_XML_ParserFree)
{
    struct parser *p = parser_for(A(c, 0));
    if (!p) return;
    XML_ParserFree(p->host);
    handle_drop(gr32(p->guest + G_HOST));
    forget(&p->scratch);
    forget(&p->base);
    forget(&p->context);
    forget(&p->buffer);
    gfree(p->guest);
    free(p);
}

BRIDGE(b_XML_ParserReset)
{
    struct parser *p = parser_for(A(c, 0));
    int r = p && XML_ParserReset(p->host, AP(c, 1));
    if (r) {
        memset(p->handlers, 0, sizeof(p->handlers));
        p->external_arg = p->encoding_data = 0;
        p->pass_parser = p->fed = 0;
        gw32(p->guest + G_USER_DATA, 0);
        XML_SetUserData(p->host, p);
        XML_SetExternalEntityRefHandlerArg(p->host, p);
    }
    R32(c, (uint32_t)r);
}

BRIDGE(b_XML_SetUserData) { gw32(A(c, 0) + G_USER_DATA, A(c, 1)); }
BRIDGE(b_XML_UseParserAsHandlerArg) { struct parser *p = parser_for(A(c, 0)); if (p) p->pass_parser = 1; }
BRIDGE(b_XML_SetExternalEntityRefHandlerArg) { struct parser *p = parser_for(A(c, 0)); if (p) p->external_arg = A(c, 1); }

#define ONE(name, slot, function)                                 \
    BRIDGE(b_XML_Set##name)                                       \
    {                                                             \
        struct parser *p = parser_for(A(c, 0));                   \
        if (!p) return;                                           \
        p->handlers[slot] = A(c, 1);                              \
        XML_Set##name(p->host, A(c, 1) ? function : NULL);        \
    }
#define TWO(name, slot, first, second)                                              \
    BRIDGE(b_XML_Set##name)                                                         \
    {                                                                               \
        struct parser *p = parser_for(A(c, 0));                                     \
        if (!p) return;                                                             \
        p->handlers[slot] = A(c, 1);                                                \
        p->handlers[slot + 1] = A(c, 2);                                            \
        XML_Set##name(p->host, A(c, 1) ? first : NULL, A(c, 2) ? second : NULL);    \
    }
TWO(ElementHandler, START_ELEMENT, on_start_element, on_end_element)
ONE(StartElementHandler, START_ELEMENT, on_start_element)
ONE(EndElementHandler, END_ELEMENT, on_end_element)
ONE(CharacterDataHandler, CHARACTERS, on_characters)
ONE(ProcessingInstructionHandler, INSTRUCTION, on_instruction)
ONE(CommentHandler, COMMENT, on_comment)
TWO(CdataSectionHandler, START_CDATA, on_start_cdata, on_end_cdata)
ONE(StartCdataSectionHandler, START_CDATA, on_start_cdata)
ONE(EndCdataSectionHandler, END_CDATA, on_end_cdata)
ONE(DefaultHandler, DEFAULT, on_default)
ONE(DefaultHandlerExpand, DEFAULT, on_default)
TWO(DoctypeDeclHandler, START_DOCTYPE, on_start_doctype, on_end_doctype)
ONE(StartDoctypeDeclHandler, START_DOCTYPE, on_start_doctype)
ONE(EndDoctypeDeclHandler, END_DOCTYPE, on_end_doctype)
ONE(EntityDeclHandler, ENTITY, on_entity)
ONE(UnparsedEntityDeclHandler, UNPARSED, on_unparsed)
ONE(NotationDeclHandler, NOTATION, on_notation)
TWO(NamespaceDeclHandler, START_SPACE, on_start_space, on_end_space)
ONE(StartNamespaceDeclHandler, START_SPACE, on_start_space)
ONE(EndNamespaceDeclHandler, END_SPACE, on_end_space)
ONE(NotStandaloneHandler, STANDALONE, on_standalone)
ONE(ExternalEntityRefHandler, EXTERNAL, on_external)
ONE(SkippedEntityHandler, SKIPPED, on_skipped)
ONE(ElementDeclHandler, ELEMENT, on_element)
ONE(AttlistDeclHandler, ATTRIBUTES, on_attributes)
ONE(XmlDeclHandler, DECLARATION, on_declaration)

BRIDGE(b_XML_SetUnknownEncodingHandler)
{
    struct parser *p = parser_for(A(c, 0));
    if (!p) return;
    p->handlers[ENCODING] = A(c, 1);
    p->encoding_data = A(c, 2);
    XML_SetUnknownEncodingHandler(p->host, A(c, 1) ? on_encoding : NULL, p);
}

#define WITH(name, type, call)                                            \
    BRIDGE(b_XML_##name)                                                  \
    {                                                                     \
        struct parser *p = parser_for(A(c, 0));                           \
        R32(c, p ? (uint32_t)(call) : 0);                                 \
    }
WITH(DefaultCurrent, void, (XML_DefaultCurrent(p->host), 0))
WITH(SetReturnNSTriplet, void, (XML_SetReturnNSTriplet(p->host, (int)A(c, 1)), 0))
WITH(SetEncoding, int, XML_SetEncoding(p->host, AP(c, 1)))
WITH(SetParamEntityParsing, int, XML_SetParamEntityParsing(p->host, (enum XML_ParamEntityParsing)A(c, 1)))
WITH(UseForeignDTD, int, XML_UseForeignDTD(p->host, (XML_Bool)A(c, 1)))
WITH(SetBase, int, XML_SetBase(p->host, AP(c, 1)))
WITH(GetSpecifiedAttributeCount, int, XML_GetSpecifiedAttributeCount(p->host))
WITH(GetIdAttributeIndex, int, XML_GetIdAttributeIndex(p->host))
WITH(Parse, int, (p->fed |= A(c, 2) != 0, XML_Parse(p->host, AP(c, 1), (int)A(c, 2), (int)A(c, 3))))
WITH(StopParser, int, XML_StopParser(p->host, (XML_Bool)A(c, 1)))
WITH(ResumeParser, int, XML_ResumeParser(p->host))
WITH(GetErrorCode, int, XML_GetErrorCode(p->host))
WITH(GetCurrentLineNumber, long, XML_GetCurrentLineNumber(p->host))
WITH(GetCurrentColumnNumber, long, XML_GetCurrentColumnNumber(p->host))
WITH(GetCurrentByteIndex, long, p->fed ? XML_GetCurrentByteIndex(p->host) : -1)
WITH(GetCurrentByteCount, int, XML_GetCurrentByteCount(p->host))

BRIDGE(b_XML_GetBase)
{
    struct parser *p = parser_for(A(c, 0));
    const char *base = p ? XML_GetBase(p->host) : NULL;
    if (p) forget(&p->base);
    if (base) p->base = gstrdup(base);
    R32(c, base ? p->base : 0);
}

BRIDGE(b_XML_GetBuffer)
{
    struct parser *p = parser_for(A(c, 0));
    int size = (int)A(c, 1);
    if (!p || !XML_GetBuffer(p->host, size)) {
        R32(c, 0);
        return;
    }
    if (!p->buffer || (uint32_t)size > p->buffer_size) {
        forget(&p->buffer);
        p->buffer_size = size < 1024 ? 1024 : (uint32_t)size;
        p->buffer = gmalloc(p->buffer_size);
    }
    R32(c, p->buffer);
}

BRIDGE(b_XML_ParseBuffer)
{
    struct parser *p = parser_for(A(c, 0));
    int size = (int)A(c, 1);
    void *buffer = p && p->buffer && size > 0 ? XML_GetBuffer(p->host, size) : NULL;
    if (buffer) memcpy(buffer, g2h(p->buffer), (size_t)size);
    if (p) p->fed |= size != 0;
    R32(c, p ? (uint32_t)XML_ParseBuffer(p->host, size, (int)A(c, 2)) : 0);
}

BRIDGE(b_XML_GetInputContext)
{
    struct parser *p = parser_for(A(c, 0));
    int offset = 0, size = 0;
    const char *input = p ? XML_GetInputContext(p->host, &offset, &size) : NULL;
    if (!input) {
        R32(c, 0);
        return;
    }
    forget(&p->context);
    p->context = gmalloc((uint32_t)size + 1);
    memcpy(g2h(p->context), input, (size_t)size);
    gw8(p->context + (uint32_t)size, 0);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)offset);
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)size);
    R32(c, p->context);
}

BRIDGE(b_XML_GetParsingStatus)
{
    struct parser *p = parser_for(A(c, 0));
    if (!p) return;
    XML_ParsingStatus status;
    XML_GetParsingStatus(p->host, &status);
    gw32(A(c, 1), status.parsing);
    gw8(A(c, 1) + 4, status.finalBuffer);
}

BRIDGE(b_XML_MemMalloc) { struct parser *p = parser_for(A(c, 0)); R32(c, p ? own_malloc(p, A(c, 1)) : 0); }
BRIDGE(b_XML_MemRealloc)
{
    struct parser *p = parser_for(A(c, 0));
    const uint32_t args[] = {A(c, 1), A(c, 2)};
    R32(c, !p ? 0 : p->realloc_fn ? (uint32_t)cpu_call(p->realloc_fn, args, 2) : grealloc(args[0], args[1]));
}
BRIDGE(b_XML_MemFree)
{
    struct parser *p = parser_for(A(c, 0));
    const uint32_t block = A(c, 1);
    if (p && p->free_fn) cpu_call(p->free_fn, &block, 1);
    else if (block) gfree(block);
}

/* what programs of the time were told */

BRIDGE(b_XML_ErrorString)
{
    static const char *const texts[] = {
        NULL, "out of memory", "syntax error", "no element found", "not well-formed (invalid token)", "unclosed token", "partial character",
        "mismatched tag", "duplicate attribute", "junk after document element", "illegal parameter entity reference", "undefined entity",
        "recursive entity reference", "asynchronous entity", "reference to invalid character number", "reference to binary entity",
        "reference to external entity in attribute", "XML or text declaration not at start of entity", "unknown encoding",
        "encoding specified in XML declaration is incorrect", "unclosed CDATA section", "error in processing external entity reference",
        "document is not standalone", "unexpected parser state - please send a bug report", "entity declared in parameter entity",
        "requested feature requires XML_DTD support in Expat", "cannot change setting once parsing has begun", "unbound prefix",
        "must not undeclare prefix", "incomplete markup in parameter entity", "XML declaration not well-formed",
        "text declaration not well-formed", "illegal character(s) in public id", "parser suspended", "parser not suspended",
        "parsing aborted", "parsing finished", "cannot suspend in external parameter entity",
        "reserved prefix (xml) must not be undeclared or bound to another namespace name",
        "reserved prefix (xmlns) must not be declared or undeclared", "prefix must not be bound to one of the reserved namespace names",
    };
    enum { COUNT = sizeof(texts) / sizeof(texts[0]) };
    static uint32_t cells[COUNT];
    uint32_t code = A(c, 0);
    if (code < COUNT && texts[code] && !cells[code]) cells[code] = gstrdup(texts[code]);
    R32(c, code < COUNT ? cells[code] : 0);
}

BRIDGE(b_XML_ExpatVersion)
{
    static uint32_t cell;
    if (!cell) cell = gstrdup("expat_2.0.1");
    R32(c, cell);
}
BRIDGE(b_XML_ExpatVersionInfo)
{
    uint32_t out = A(c, 0);
    gw32(out, 2);
    gw32(out + 4, 0);
    gw32(out + 8, 1);
    c->pop = 4;
    R32(c, out);
}

BRIDGE(b_XML_GetFeatureList)
{
    static const struct { uint32_t feature; const char *name; uint32_t value; } features[] = {
        {6, "sizeof(XML_Char)", 1}, {7, "sizeof(XML_LChar)", 1}, {3, "XML_DTD", 0}, {4, "XML_CONTEXT_BYTES", 1024}, {8, "XML_NS", 0}, {0, NULL, 0},
    };
    static uint32_t cell;
    if (!cell) {
        uint32_t list = gcalloc(6, 12);
        for (uint32_t k = 0; k < 5; ++k) {
            gw32(list + 12 * k, features[k].feature);
            gw32(list + 12 * k + 4, gstrdup(features[k].name));
            gw32(list + 12 * k + 8, features[k].value);
        }
        cell = list;
    }
    R32(c, cell);
}

static const struct bridge_def defs[] = {
#define X(name) BFN("_XML_" #name, b_XML_##name)
    X(ParserCreate), X(ParserCreateNS), X(ParserCreate_MM), X(ExternalEntityParserCreate), X(ParserFree), X(ParserReset), X(SetUserData),
    X(UseParserAsHandlerArg), X(SetExternalEntityRefHandlerArg), X(SetElementHandler), X(SetStartElementHandler), X(SetEndElementHandler),
    X(SetCharacterDataHandler), X(SetProcessingInstructionHandler), X(SetCommentHandler), X(SetCdataSectionHandler), X(SetStartCdataSectionHandler),
    X(SetEndCdataSectionHandler), X(SetDefaultHandler), X(SetDefaultHandlerExpand), X(SetDoctypeDeclHandler), X(SetStartDoctypeDeclHandler),
    X(SetEndDoctypeDeclHandler), X(SetEntityDeclHandler), X(SetUnparsedEntityDeclHandler), X(SetNotationDeclHandler), X(SetNamespaceDeclHandler),
    X(SetStartNamespaceDeclHandler), X(SetEndNamespaceDeclHandler), X(SetNotStandaloneHandler), X(SetExternalEntityRefHandler),
    X(SetSkippedEntityHandler), X(SetElementDeclHandler), X(SetAttlistDeclHandler), X(SetXmlDeclHandler), X(SetUnknownEncodingHandler),
    X(DefaultCurrent), X(SetReturnNSTriplet), X(SetEncoding), X(SetParamEntityParsing), X(UseForeignDTD), X(SetBase), X(GetBase),
    X(GetSpecifiedAttributeCount), X(GetIdAttributeIndex), X(Parse), X(GetBuffer), X(ParseBuffer), X(StopParser), X(ResumeParser),
    X(GetParsingStatus), X(GetErrorCode), X(GetCurrentLineNumber), X(GetCurrentColumnNumber), X(GetCurrentByteIndex), X(GetCurrentByteCount),
    X(GetInputContext), X(MemMalloc), X(MemRealloc), X(MemFree), BFN("_XML_FreeContentModel", b_XML_MemFree), X(ErrorString), X(ExpatVersion),
    X(ExpatVersionInfo), X(GetFeatureList),
};

void bridge_xml_parser_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
