// sdk: 10.6
#include <errno.h>
#include <expat.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

extern const char *iconv_canonicalize(const char *);
extern iconv_t libiconv_open(const char *, const char *);
extern size_t libiconv(iconv_t, char **, size_t *, char **, size_t *);
extern int libiconv_close(iconv_t);
extern void libiconv_set_relocation_prefix(const char *, const char *);

static void hex(const unsigned char *p, size_t n) { while (n--) printf("%02x", *p++); }

struct feed { const unsigned char *p; unsigned left; };
static unsigned take(void *context, unsigned char **out) { struct feed *f = context; unsigned n = f->left; *out = (unsigned char *)f->p; f->left = 0; return n; }
static int give(void *context, unsigned char *p, unsigned n) { fwrite(p, 1, n, stdout); return 0; }

static void compression(void)
{
    static const char text[] = "repeat repeat repeat repeat repeat repeat and end";
    unsigned char packed[256], window[32768], plain[256];
    printf("bounds %lu %lu", compressBound(0), compressBound(100000));
    z_stream s;
    memset(&s, 0, sizeof(s));
    int r = deflateInit2(&s, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    printf(" raw %d bound %lu %lu", r, deflateBound(&s, 0), deflateBound(&s, 100000));
    s.next_in = (Bytef *)text, s.avail_in = sizeof(text) - 1, s.next_out = packed, s.avail_out = sizeof(packed);
    r = deflate(&s, Z_FINISH);
    unsigned length = (unsigned)s.total_out;
    printf(" %d %u end %d\n", r, length, deflateEnd(&s));
    memset(&s, 0, sizeof(s));
    r = inflateBackInit(&s, 15, window);
    struct feed f = {packed, length};
    printf("inflateBack %d ", r);
    fflush(stdout);
    r = inflateBack(&s, take, &f, give, NULL);
    printf(" %d end %d\n", r, inflateBackEnd(&s));
    memset(&s, 0, sizeof(s));
    r = deflateInit(&s, 6);
    printf("bound %lu", deflateBound(&s, 1000));
    deflateEnd(&s);
    printf(" version mismatch %d %d\n", deflateInit_(&s, 6, "0.9", sizeof(s)), inflateInit2_(&s, 15, ZLIB_VERSION, 10));
    char path[] = "/tmp/s32gzXXXXXX";
    int fd = mkstemp(path);
    gzFile g = gzdopen(dup(fd), "wb9");
    r = gzwrite(g, text, 10);
    r += gzprintf(g, "%d-%s", 42, "x");
    printf("gz %d close %d", r, gzclose(g));
    lseek(fd, 0, SEEK_SET);
    g = gzdopen(fd, "rb");
    memset(plain, 0, sizeof(plain));
    r = gzread(g, plain, sizeof(plain));
    printf(" read %d %s eof %d close %d", r, plain, gzeof(g), gzclose(g));
    printf(" no file %d\n", gzdopen(-1, "rb") == NULL);
    unlink(path);
}

static void conversion(void)
{
    static const char *names[] = {"latin1", "utf8", "UTF-8", "macintosh", "ms_kanji", "sjis", "ucs-2-internal", "us", "nothing"};
    for (int k = 0; k < 9; ++k) printf("%s=%s ", names[k], iconv_canonicalize(names[k]));
    printf("\n");
    libiconv_set_relocation_prefix("/a", "/b");
    iconv_t i = libiconv_open("UTF-16BE", "UTF-8");
    char in[] = "a\xc3\xa9\xff", out[32], *from = in, *to = out;
    size_t left = 4, room = sizeof(out);
    size_t r = libiconv(i, &from, &left, &to, &room);
    printf("libiconv %d errno %d left %d ", (int)r, errno, (int)left);
    hex((unsigned char *)out, sizeof(out) - room);
    printf(" close %d\n", libiconv_close(i));
}

static void XMLCALL opened(void *data, const XML_Char *name, const XML_Char **attributes) { printf(" <%s", name); for (; *attributes; attributes += 2) printf(" %s=%s", attributes[0], attributes[1]); }
static void XMLCALL closed(void *data, const XML_Char *name) { printf(" >%s", name); }
static void XMLCALL cdata_begins(void *data) { printf(" [cdata"); }
static void XMLCALL cdata_ends(void *data) { printf(" cdata]"); }
static void XMLCALL text(void *data, const XML_Char *s, int n) { printf(" '%.*s'", n, s); }
static void XMLCALL doctype_begins(void *data, const XML_Char *name, const XML_Char *system, const XML_Char *public, int internal) { printf(" doctype %s %s %s %d", name, system ? system : "-", public ? public : "-", internal); }
static void XMLCALL doctype_ends(void *data) { printf(" doctype ends"); }
static void XMLCALL namespace_begins(void *data, const XML_Char *prefix, const XML_Char *uri) { printf(" ns %s=%s", prefix ? prefix : "-", uri ? uri : "-"); }
static void XMLCALL namespace_ends(void *data, const XML_Char *prefix) { printf(" /ns %s", prefix ? prefix : "-"); }
static void XMLCALL unparsed(void *data, const XML_Char *name, const XML_Char *base, const XML_Char *system, const XML_Char *public, const XML_Char *notation) { printf(" unparsed %s %s %s", name, system, notation); }
static int XMLCALL external(XML_Parser p, const XML_Char *context, const XML_Char *base, const XML_Char *system, const XML_Char *public) { printf(" external arg %s %s", (const char *)p, system); return 1; }

static void markup(void)
{
    static const char document[] = "<!DOCTYPE game SYSTEM \"game.dtd\" [<!NOTATION gif SYSTEM \"viewer\"><!ENTITY pic SYSTEM \"pic.gif\" NDATA gif><!ENTITY more SYSTEM \"more.xml\">]>"
                                   "<game xmlns=\"urn:a\" xmlns:b=\"urn:b\" size='3'><b:level><![CDATA[1 < 2]]></b:level>&more;&amp;</game>";
    XML_Parser p = XML_ParserCreateNS(NULL, '|');
    XML_SetStartElementHandler(p, opened);
    XML_SetEndElementHandler(p, closed);
    XML_SetCharacterDataHandler(p, text);
    XML_SetStartCdataSectionHandler(p, cdata_begins);
    XML_SetEndCdataSectionHandler(p, cdata_ends);
    XML_SetStartDoctypeDeclHandler(p, doctype_begins);
    XML_SetEndDoctypeDeclHandler(p, doctype_ends);
    XML_SetStartNamespaceDeclHandler(p, namespace_begins);
    XML_SetEndNamespaceDeclHandler(p, namespace_ends);
    XML_SetUnparsedEntityDeclHandler(p, unparsed);
    XML_SetExternalEntityRefHandler(p, external);
    XML_SetExternalEntityRefHandlerArg(p, "mine");
    printf("expat:");
    int r = XML_Parse(p, document, sizeof(document) - 1, 1);
    printf("\nresult %d error %d\n", r, XML_GetErrorCode(p));
    XML_ParserFree(p);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    compression();
    conversion();
    markup();
    return 0;
}
