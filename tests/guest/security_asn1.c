// sdk: 10.6
// framework: Security
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#include <Security/Security.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    CSSM_DATA a, b, c;
    void *p;
    int which;
} fields;

typedef struct {
    CSSM_DATA type, version, value;
} attribute;

#define FIELD(kind, name, ...) {kind, offsetof(fields, name), __VA_ARGS__}
#define STRUCTURE(...) (const SecAsn1Template[]) {{SEC_ASN1_SEQUENCE, 0, NULL, sizeof(fields)}, __VA_ARGS__, {0}}
#define TAG(n) (SEC_ASN1_CONTEXT_SPECIFIC | (n))
#define EXPLICIT(n) (SEC_ASN1_EXPLICIT | SEC_ASN1_CONSTRUCTED | TAG(n))
#define TRY(name, templates, bytes) try(name, templates, bytes, sizeof(bytes) - 1, 1)
#define READ(name, templates, bytes) try(name, templates, bytes, sizeof(bytes) - 1, 0)

static SecAsn1CoderRef coder;
static int bits_each = 1;

static void show(const CSSM_DATA *d)
{
    printf(" %d:", (int)d->Length);
    int size = ((int)d->Length + bits_each - 1) / bits_each;
    for (int k = 0; d->Data && k < size && k < 40; ++k) printf("%02x", d->Data[k]);
}

static void encode(const char *name, const void *from, const SecAsn1Template *t)
{
    CSSM_DATA out = {0, NULL};
    OSStatus e = SecAsn1EncodeItem(coder, from, t, &out);
    printf("%s %d", name, (int)e);
    if (!e) show(&out);
    printf("\n");
}

static void try(const char *name, const SecAsn1Template *t, const char *bytes, size_t size, int again)
{
    fields f;
    memset(&f, 0, sizeof(f));
    OSStatus e = SecAsn1Decode(coder, bytes, size, t, &f);
    printf("%s: %d", name, (int)e);
    if (!e) {
        show(&f.a);
        show(&f.b);
        show(&f.c);
        printf(" %d %d", f.p != NULL, f.which);
    }
    if (e || !again) printf("\n");
    else encode(" encoded", &f, t);
}

static void one(const char *name, const SecAsn1Template *t, const char *bytes, size_t size)
{
    CSSM_DATA d = {0, NULL}, source = {size, (uint8 *)bytes};
    OSStatus e = SecAsn1DecodeData(coder, &source, t, &d);
    printf("%s %d", name, (int)e);
    bits_each = t == kSecAsn1BitStringTemplate ? 8 : 1;
    if (!e) show(&d);
    bits_each = 1;
    printf("\n");
}

static const SecAsn1Template *choose(void *base, Boolean encoding, const char *bytes, void *dest)
{
    if (!encoding) printf("{%d %02x}", (int)((char *)dest - (char *)base), (unsigned char)bytes[0]);
    return encoding || bytes[0] == SEC_ASN1_INTEGER ? kSecAsn1IntegerTemplate : kSecAsn1OctetStringTemplate;
}

int main(void)
{
    static SecAsn1TemplateChooserPtr chooser = choose;
    static const SecAsn1Template pair[] = {{SEC_ASN1_SEQUENCE, 0, NULL, 16}, {SEC_ASN1_INTEGER, 0}, {SEC_ASN1_INTEGER, 8}, {0}};
    printf("create %d\n", (int)SecAsn1CoderCreate(&coder));

    static const struct {
        const char *name, *bytes;
        size_t size;
        const SecAsn1Template *t;
    } single[] = {
        {"integer", "\x02\x01\x05", 3, kSecAsn1IntegerTemplate},
        {"signed", "\x02\x02\x00\x80", 4, kSecAsn1IntegerTemplate},
        {"unsigned", "\x02\x02\x00\x80", 4, kSecAsn1UnsignedIntegerTemplate},
        {"zero", "\x02\x01\x00", 3, kSecAsn1IntegerTemplate},
        {"no digits", "\x02\x00", 2, kSecAsn1IntegerTemplate},
        {"more after it", "\x02\x01\x05\x06", 4, kSecAsn1IntegerTemplate},
        {"cut off", "\x02\x05\x05", 3, kSecAsn1IntegerTemplate},
        {"another type", "\x04\x01\x05", 3, kSecAsn1IntegerTemplate},
        {"constructed", "\x22\x03\x02\x01\x05", 5, kSecAsn1IntegerTemplate},
        {"nothing", "", 0, kSecAsn1IntegerTemplate},
        {"bits", "\x03\x03\x04\xab\xc0", 5, kSecAsn1BitStringTemplate},
        {"octets", "\x04\x03" "abc", 5, kSecAsn1OctetStringTemplate},
        {"no octets", "\x04\x00", 2, kSecAsn1OctetStringTemplate},
        {"long length", "\x04\x82\x00\x01" "a", 5, kSecAsn1OctetStringTemplate},
        {"in pieces", "\x24\x80\x04\x01" "a\x04\x02" "bc\x00\x00", 11, kSecAsn1OctetStringTemplate},
        {"any", "\x30\x03\x02\x01\x05", 5, kSecAsn1AnyTemplate},
        {"any open", "\x30\x80\x02\x01\x05\x00\x00", 7, kSecAsn1AnyTemplate},
        {"object", "\x06\x03\x2a\x03\x04", 5, kSecAsn1ObjectIDTemplate},
        {"null", "\x05\x00", 2, kSecAsn1NullTemplate},
        {"null with data", "\x05\x01\x00", 3, kSecAsn1NullTemplate},
        {"boolean", "\x01\x01\xff", 3, kSecAsn1BooleanTemplate},
        {"time", "\x17\x0d" "991231235959Z", 15, kSecAsn1UTCTimeTemplate},
        {"another string", "\x0c\x01" "a", 3, kSecAsn1PrintableStringTemplate},
        {"too long a length", "\x04\x85\x01\x00\x00\x00\x00", 7, kSecAsn1AnyTemplate},
    };
    for (size_t k = 0; k < sizeof(single) / sizeof(single[0]); ++k) one(single[k].name, single[k].t, single[k].bytes, single[k].size);

    const SecAsn1Template *t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_UTF8_STRING, b), FIELD(SEC_ASN1_OCTET_STRING, c));
    TRY("optional", t, "\x30\x09\x02\x01\x05\x0c\x01" "a\x04\x01" "b");
    TRY("optional left out", t, "\x30\x06\x02\x01\x05\x04\x01" "b");
    TRY("open", t, "\x30\x80\x02\x01\x05\x04\x01" "b\x00\x00");
    TRY("last one missing", t, "\x30\x06\x02\x01\x05\x0c\x01" "a");
    TRY("one too many", t, "\x30\x08\x02\x01\x05\x04\x01" "b\x05\x00");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(TAG(1), b, kSecAsn1OctetStringTemplate), FIELD(SEC_ASN1_OPTIONAL | TAG(2), c, kSecAsn1IA5StringTemplate));
    TRY("implicit", t, "\x30\x0a\x02\x01\x05\x81\x02ii\x82\x01z");
    TRY("implicit left out", t, "\x30\x07\x02\x01\x05\x81\x02ii");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_OPTIONAL | EXPLICIT(0), b, kSecAsn1IntegerTemplate), FIELD(SEC_ASN1_OCTET_STRING, c));
    TRY("explicit", t, "\x30\x0b\x02\x01\x05\xa0\x03\x02\x01\x07\x04\x01" "b");
    TRY("explicit left out", t, "\x30\x06\x02\x01\x05\x04\x01" "b");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_OPTIONAL | EXPLICIT(0), p, kSecAsn1PointerToIntegerTemplate));
    TRY("explicit pointer", t, "\x30\x08\x02\x01\x05\xa0\x03\x02\x01\x07");
    TRY("explicit pointer left out", t, "\x30\x03\x02\x01\x05");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_POINTER, p, pair));
    TRY("pointer", t, "\x30\x0b\x02\x01\x05\x30\x06\x02\x01\x01\x02\x01\x02");
    TRY("pointer left out", t, "\x30\x03\x02\x01\x05");
    t = STRUCTURE(FIELD(SEC_ASN1_INLINE, a, pair), FIELD(SEC_ASN1_INTEGER, c));
    TRY("inline", t, "\x30\x0b\x30\x06\x02\x01\x01\x02\x01\x02\x02\x01\x05");
    t = STRUCTURE(FIELD(SEC_ASN1_ANY, a), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_ANY, b));
    TRY("any two", t, "\x30\x05\x02\x01\x05\x05\x00");
    TRY("any one", t, "\x30\x03\x02\x01\x05");
    TRY("high tag", t, "\x30\x05\x9f\x81\x01\x01\x05");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_SEQUENCE_OF, p, pair));
    TRY("sequence of", t, "\x30\x0d\x02\x01\x05\x30\x08\x30\x06\x02\x01\x01\x02\x01\x02");
    TRY("sequence of none", t, "\x30\x05\x02\x01\x05\x30\x00");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_CONSTRUCTED | TAG(0), p, kSecAsn1SetOfIntegerTemplate));
    TRY("implicit set of", t, "\x30\x08\x02\x01\x05\xa0\x03\x02\x01\x07");
    TRY("implicit set of left out", t, "\x30\x03\x02\x01\x05");
    t = STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), FIELD(SEC_ASN1_DYNAMIC | SEC_ASN1_INLINE, b, &chooser));
    TRY("chosen integer", t, "\x30\x06\x02\x01\x05\x02\x01\x07");
    READ("chosen string", t, "\x30\x06\x02\x01\x05\x04\x01" "b");
    TRY("application", STRUCTURE(FIELD(SEC_ASN1_APPLICATION | 3, a, kSecAsn1IntegerTemplate)), "\x30\x03\x43\x01\x05");
    TRY("no bits, number, time", STRUCTURE(FIELD(SEC_ASN1_BIT_STRING, a), FIELD(SEC_ASN1_ENUMERATED, b), FIELD(SEC_ASN1_GENERALIZED_TIME, c)),
        "\x30\x17\x03\x01\x00\x0a\x01\x03\x18\x0f" "20201231235959Z");
    READ("contents", STRUCTURE(FIELD(SEC_ASN1_ANY | SEC_ASN1_INNER, a)), "\x30\x05\x30\x03\x02\x01\x05");
    READ("skip", STRUCTURE({SEC_ASN1_SKIP}, FIELD(SEC_ASN1_INTEGER, b)), "\x30\x05\x05\x00\x02\x01\x05");
    READ("skip the rest", STRUCTURE(FIELD(SEC_ASN1_INTEGER, a), {SEC_ASN1_SKIP_REST}), "\x30\x08\x02\x01\x05\x05\x00\x02\x01\x06");
    TRY("save", STRUCTURE(FIELD(SEC_ASN1_SAVE, b), FIELD(SEC_ASN1_INTEGER, a)), "\x30\x03\x02\x01\x05");
    const SecAsn1Template choice[] = {FIELD(SEC_ASN1_CHOICE, which, NULL, sizeof(fields)), FIELD(SEC_ASN1_INTEGER, a, NULL, 7), FIELD(SEC_ASN1_UTF8_STRING, b, NULL, 9), {0}};
    TRY("choice", choice, "\x0c\x02hi");
    TRY("no such choice", choice, "\x04\x02hi");

    static const SecAsn1Template entry[] = {{SEC_ASN1_SEQUENCE, 0, NULL, sizeof(attribute)}, {SEC_ASN1_INTEGER, offsetof(attribute, type)}, {SEC_ASN1_INTEGER, offsetof(attribute, version)}, {SEC_ASN1_OCTET_STRING, offsetof(attribute, value)}, {0}};
    static const SecAsn1Template receipt[] = {{SEC_ASN1_SET_OF, 0, entry, 4}, {0}};
    attribute **attributes = NULL;
    static const char bytes[] = "\x31\x1a\x30\x0b\x02\x01\x02\x02\x01\x01\x04\x03" "abc\x30\x0b\x02\x01\x03\x02\x01\x01\x04\x03" "def";
    printf("receipt %d", (int)SecAsn1Decode(coder, bytes, sizeof(bytes) - 1, receipt, &attributes));
    for (int k = 0; attributes && attributes[k]; ++k) {
        show(&attributes[k]->type);
        show(&attributes[k]->value);
    }
    encode("\nencoded", &attributes, receipt);

    fields f;
    memset(&f, 0, sizeof(f));
    CSSM_DATA first = {1, (uint8 *)"\x01"}, second = {2, (uint8 *)"\x80\x01"}, zeros = {3, (uint8 *)"\x00\x00\x05"}, bits = {12, (uint8 *)"\xab\xc0"}, none = {0, NULL};
    CSSM_DATA *items[] = {&second, &first, NULL}, **list = items;
    encode("set keeps its order", &list, kSecAsn1SetOfIntegerTemplate);
    list = NULL;
    encode("no list", &list, kSecAsn1SetOfIntegerTemplate);
    encode("signed", &second, kSecAsn1IntegerTemplate);
    encode("unsigned", &second, kSecAsn1UnsignedIntegerTemplate);
    encode("leading zeros", &zeros, kSecAsn1UnsignedIntegerTemplate);
    encode("leading zeros, signed", &zeros, kSecAsn1IntegerTemplate);
    encode("bits", &bits, kSecAsn1BitStringTemplate);
    encode("null", &none, kSecAsn1NullTemplate);
    encode("empty string", &none, kSecAsn1OctetStringTemplate);
    encode("empty strings inside", &f, STRUCTURE(FIELD(SEC_ASN1_UTF8_STRING, a), FIELD(SEC_ASN1_OCTET_STRING, b), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_INTEGER, c), FIELD(SEC_ASN1_OPTIONAL | SEC_ASN1_NULL, c)));
    encode("choice of none", &f, choice);
    static uint8 many[300];
    CSSM_DATA large = {300, many};
    encode("long", &large, kSecAsn1OctetStringTemplate);

    CSSM_DATA made = {0, NULL}, copy = {0, NULL};
    printf("malloc %d\n", SecAsn1Malloc(coder, 10) != NULL);
    printf("item %d", (int)SecAsn1AllocItem(coder, &made, 9));
    printf(" %d %d\n", (int)made.Length, made.Data != NULL);
    printf("copy %d", (int)SecAsn1AllocCopy(coder, "xyz", 3, &made));
    show(&made);
    printf(" item %d", (int)SecAsn1AllocCopyItem(coder, &made, &copy));
    show(&copy);
    printf(" another %d\n", copy.Data != made.Data);
    printf("nulls %d %d %d %d\n", (int)SecAsn1CoderCreate(NULL), (int)SecAsn1Decode(NULL, "", 0, pair, &f), (int)SecAsn1Decode(coder, NULL, 0, pair, &f), (int)SecAsn1EncodeItem(coder, NULL, pair, &made));
    printf("release %d %d\n", (int)SecAsn1CoderRelease(coder), (int)SecAsn1CoderRelease(NULL));
    return 0;
}
