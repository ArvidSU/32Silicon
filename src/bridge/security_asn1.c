#include "security.h"

#include <Security/SecAsn1Types.h>
#include <Security/SecBase.h>
#include <stdlib.h>
#include <string.h>

/* The coder works on the program's own structures: templates hold 32-bit addresses and offsets. */

enum {
    CODER = 0x61736e31,
    DEEPEST = 64,
    CHOOSES = SEC_ASN1_INLINE | SEC_ASN1_POINTER | SEC_ASN1_DYNAMIC,
    STREAMED = 0x40000,
    SHORTEST_ITEM = 16,
};

struct template {
    uint32_t kind, offset, sub, size;
};

struct element {
    uint32_t start, contents, length, end;
    uint32_t number;
    uint8_t class;
    int constructed;
};

struct output {
    uint8_t *bytes;
    size_t length, room;
};

static struct template template_at(uint32_t address)
{
    return (struct template){gr32(address), gr32(address + 4), gr32(address + 8), gr32(address + 12)};
}

static int is_coder(uint32_t coder) { return coder && gr32(coder) == CODER; }

static uint32_t coder_alloc(uint32_t coder, size_t size)
{
    uint32_t block = size < UINT32_MAX - 16 ? gcalloc(1, size + 16) : 0;
    if (!block) return 0;
    gw32(block, gr32(coder + 4));
    gw32(coder + 4, block);
    return block + 16;
}

static int store(uint32_t coder, uint32_t item, const void *bytes, uint32_t size, uint32_t length)
{
    uint32_t copy = size ? coder_alloc(coder, size) : 0;
    if (size && !copy) return 0;
    if (size) memcpy(g2h(copy), bytes, size);
    gw32(item, length);
    gw32(item + 4, copy);
    return 1;
}

static uint32_t sub_template(const struct template *t, uint32_t base, int encoding, uint32_t source)
{
    if (!t->sub || !(t->kind & SEC_ASN1_DYNAMIC)) return t->sub;
    const uint32_t args[] = {base, (uint32_t)encoding, source, base + t->offset};
    return (uint32_t)cpu_call(gr32(t->sub), args, 4);
}

static int read_element(uint32_t at, uint32_t end, struct element *e, int depth)
{
    if (at >= end || depth > DEEPEST) return 0;
    uint8_t tag = gr8(at);
    *e = (struct element){.start = at, .class = tag & SEC_ASN1_CLASS_MASK, .number = tag & SEC_ASN1_TAGNUM_MASK,
                          .constructed = (tag & SEC_ASN1_CONSTRUCTED) != 0};
    ++at;
    if (e->number == SEC_ASN1_HIGH_TAG_NUMBER) {
        uint8_t byte;
        e->number = 0;
        do {
            if (at >= end || e->number >> 25) return 0;
            byte = gr8(at++);
            e->number = e->number << 7 | (byte & 0x7f);
        } while (byte & 0x80);
    }
    if (at >= end) return 0;
    uint32_t length = gr8(at++);
    if (length == 0x80) {
        if (!e->constructed) return 0;
        e->contents = at;
        for (;;) {
            struct element inner;
            if (end - at >= 2 && !gr8(at) && !gr8(at + 1)) break;
            if (!read_element(at, end, &inner, depth + 1)) return 0;
            at = inner.end;
        }
        e->length = at - e->contents;
        e->end = at + 2;
        return 1;
    }
    if (length > 0x80) {
        uint32_t count = length & 0x7f;
        if (count > 4 || count > end - at) return 0;
        for (length = 0; count; --count) length = length << 8 | gr8(at++);
    }
    if (length > end - at) return 0;
    e->contents = at;
    e->length = length;
    e->end = at + length;
    return 1;
}

static int is_text(uint32_t number)
{
    return number == SEC_ASN1_BIT_STRING || number == SEC_ASN1_OCTET_STRING || number == SEC_ASN1_UTF8_STRING ||
           number >= SEC_ASN1_NUMERIC_STRING;
}

static int has_tag(uint32_t kind, const struct element *e)
{
    uint32_t number = kind & SEC_ASN1_TAGNUM_MASK;
    if ((kind & SEC_ASN1_CLASS_MASK) != e->class || number != e->number) return 0;
    if (e->class != SEC_ASN1_UNIVERSAL || is_text(number)) return 1;
    return e->constructed == (number == SEC_ASN1_SEQUENCE || number == SEC_ASN1_SET);
}

static int tagged(uint32_t kind) { return (kind & SEC_ASN1_CLASS_MASK) || (kind & SEC_ASN1_EXPLICIT); }

static int begins(uint32_t address, uint32_t base, uint32_t at, uint32_t end, int depth)
{
    struct element e;
    if (depth > DEEPEST || !read_element(at, end, &e, 0)) return 0;
    struct template t = template_at(address);
    if (t.kind & (SEC_ASN1_ANY | SEC_ASN1_SKIP | SEC_ASN1_SKIP_REST | SEC_ASN1_SAVE)) return 1;
    if (tagged(t.kind)) return has_tag(t.kind, &e);
    if (t.kind & SEC_ASN1_CHOICE) {
        for (uint32_t k = address + 16; gr32(k); k += 16)
            if (begins(k, base, at, end, depth + 1)) return 1;
        return 0;
    }
    if ((t.kind & CHOOSES) && t.sub) {
        uint32_t sub = sub_template(&t, base, 0, at);
        return sub && begins(sub, base + t.offset, at, end, depth + 1);
    }
    return has_tag(t.kind, &e);
}

static uint32_t item_size(uint32_t sub)
{
    uint32_t size = gr32(sub + 12);
    return size < SHORTEST_ITEM ? SHORTEST_ITEM : size;
}

static int decode(uint32_t coder, uint32_t address, uint32_t base, uint32_t *at, uint32_t end, int depth);

static uint32_t sub_base(uint32_t coder, const struct template *t, uint32_t sub, uint32_t dest)
{
    if (!(t->kind & SEC_ASN1_POINTER)) return dest;
    uint32_t item = coder_alloc(coder, item_size(sub));
    if (item) gw32(dest, item);
    return item;
}

static int join(const struct element *e, int bits, uint8_t *to, uint32_t *length, int depth)
{
    if (depth > DEEPEST) return 0;
    if (!e->constructed) {
        uint32_t unused = 0, from = e->contents, size = e->length;
        if (bits && size) {
            unused = gr8(from++);
            if (unused > 7 || (--size == 0 && unused) || *length % 8) return 0;
        }
        memcpy(to + (bits ? *length / 8 : *length), g2h(from), size);
        *length += bits ? size * 8 - unused : size;
        return 1;
    }
    struct element piece;
    for (uint32_t at = e->contents, end = at + e->length; at < end; at = piece.end)
        if (!read_element(at, end, &piece, 0) || !join(&piece, bits, to, length, depth + 1)) return 0;
    return 1;
}

static int decode_group(uint32_t coder, const struct template *t, uint32_t base, const struct element *e, int depth)
{
    struct element inner;
    uint32_t count = 0, end = e->contents + e->length, at;
    for (at = e->contents; at < end; at = inner.end, ++count)
        if (!read_element(at, end, &inner, 0)) return 0;
    uint32_t list = coder_alloc(coder, ((size_t)count + 1) * 4);
    if (!list) return 0;
    gw32(base + t->offset, list);
    at = e->contents;
    for (uint32_t k = 0; k < count; ++k) {
        uint32_t sub = sub_template(t, base, 0, at);
        uint32_t item = sub ? coder_alloc(coder, item_size(sub)) : 0, before = at;
        if (!item || !decode(coder, sub, item, &at, end, depth + 1) || at == before) return 0;
        gw32(list + 4 * k, item);
    }
    return 1;
}

static int decode_value(uint32_t coder, uint32_t address, uint32_t base, const struct element *e, int depth)
{
    struct template t = template_at(address);
    uint32_t dest = base + t.offset, number = t.kind & SEC_ASN1_TAGNUM_MASK;
    if (depth > DEEPEST) return 0;
    if (tagged(t.kind) || ((t.kind & CHOOSES) && t.sub && !(t.kind & SEC_ASN1_GROUP))) {
        uint32_t sub = sub_template(&t, base, 0, e->start);
        if (!sub) return !(t.kind & CHOOSES) && store(coder, dest, g2h(e->contents), e->length, e->length);
        uint32_t to = sub_base(coder, &t, sub, dest);
        return to && decode_value(coder, sub, to, e, depth + 1);
    }
    if (t.kind & SEC_ASN1_GROUP) return decode_group(coder, &t, base, e, depth);
    if (t.kind & (SEC_ASN1_CHOICE | SEC_ASN1_SKIP)) return 0;
    if (t.kind & SEC_ASN1_ANY) return store(coder, dest, g2h(e->contents), e->length, e->length);
    if (number == SEC_ASN1_SEQUENCE || number == SEC_ASN1_SET) {
        uint32_t at = e->contents, end = at + e->length;
        for (uint32_t k = address + 16; gr32(k); k += 16)
            if (!decode(coder, k, base, &at, end, depth + 1)) return 0;
        return at == end;
    }
    if (number == SEC_ASN1_NULL) return !e->length && store(coder, dest, NULL, 0, 0);
    if (is_text(number)) {
        int bits = number == SEC_ASN1_BIT_STRING;
        uint8_t *text = malloc(e->length + 1);
        uint32_t length = 0;
        int fine = text && join(e, bits, text, &length, 0) && store(coder, dest, text, bits ? (length + 7) / 8 : length, length);
        free(text);
        return fine;
    }
    uint32_t from = e->contents, size = e->length;
    if (number == SEC_ASN1_INTEGER) {
        if (!size) return 0;
        if (!(t.kind & SEC_ASN1_SIGNED_INT))
            for (; size > 1 && !gr8(from); --size) ++from;
    }
    return store(coder, dest, g2h(from), size, size);
}

static int decode(uint32_t coder, uint32_t address, uint32_t base, uint32_t *at, uint32_t end, int depth)
{
    struct template t = template_at(address);
    uint32_t dest = base + t.offset;
    struct element e;
    if (depth > DEEPEST) return 0;
    if ((t.kind & SEC_ASN1_OPTIONAL) && !begins(address, base, *at, end, 0)) return 1;
    if (t.kind & SEC_ASN1_CHOICE) {
        for (uint32_t k = address + 16; gr32(k); k += 16) {
            if (!begins(k, base, *at, end, 0)) continue;
            gw32(dest, gr32(k + 12));
            return decode(coder, k, base, at, end, depth + 1);
        }
        return 0;
    }
    if (!read_element(*at, end, &e, 0)) return 0;
    if (t.kind & SEC_ASN1_SKIP_REST) {
        *at = end;
        return 1;
    }
    if (t.kind & SEC_ASN1_SAVE) return store(coder, dest, g2h(e.start), e.end - e.start, e.end - e.start);
    if (t.kind & (SEC_ASN1_SKIP | SEC_ASN1_ANY)) {
        *at = e.end;
        if (t.kind & SEC_ASN1_SKIP) return 1;
        if (t.kind & SEC_ASN1_INNER) return store(coder, dest, g2h(e.contents), e.length, e.length);
        return store(coder, dest, g2h(e.start), e.end - e.start, e.end - e.start);
    }
    if (!tagged(t.kind) && (t.kind & CHOOSES) && t.sub && !(t.kind & SEC_ASN1_GROUP)) {
        uint32_t sub = sub_template(&t, base, 0, e.start);
        uint32_t to = sub ? sub_base(coder, &t, sub, dest) : 0;
        return to && decode(coder, sub, to, at, end, depth + 1);
    }
    if (!has_tag(t.kind, &e)) return 0;
    *at = e.end;
    if (!(t.kind & SEC_ASN1_EXPLICIT)) return decode_value(coder, address, base, &e, depth);
    uint32_t inner = e.contents, inner_end = inner + e.length;
    uint32_t sub = sub_template(&t, base, 0, inner);
    uint32_t to = sub ? sub_base(coder, &t, sub, dest) : 0;
    return to && decode(coder, sub, to, &inner, inner_end, depth + 1) && inner == inner_end;
}

static int put(struct output *o, const void *bytes, size_t size)
{
    if (o->length + size > o->room) {
        size_t room = (o->length + size) * 2 + 64;
        uint8_t *more = realloc(o->bytes, room);
        if (!more) return 0;
        o->bytes = more;
        o->room = room;
    }
    if (size) memcpy(o->bytes + o->length, bytes, size);
    o->length += size;
    return 1;
}

static int wrap(struct output *o, size_t start, uint32_t tag)
{
    uint8_t header[6] = {(uint8_t)tag};
    size_t length = o->length - start, used = 2;
    if (length < 0x80) {
        header[1] = (uint8_t)length;
    } else {
        int count = length > 0xffffff ? 4 : length > 0xffff ? 3 : length > 0xff ? 2 : 1;
        header[1] = (uint8_t)(0x80 | count);
        while (count) header[used++] = (uint8_t)(length >> 8 * --count);
    }
    if (!put(o, header, used)) return 0;
    memmove(o->bytes + start + used, o->bytes + start, length);
    memcpy(o->bytes + start, header, used);
    return 1;
}

static int put_item(struct output *o, uint32_t item, size_t size)
{
    return !size || (gr32(item + 4) && put(o, g2h(gr32(item + 4)), size));
}

static int absent(uint32_t address, uint32_t base, int depth)
{
    struct template t = template_at(address);
    uint32_t dest = base + t.offset, number = t.kind & SEC_ASN1_TAGNUM_MASK;
    if (depth > DEEPEST) return 1;
    if (t.kind & (SEC_ASN1_POINTER | SEC_ASN1_GROUP | SEC_ASN1_CHOICE)) return !gr32(dest);
    if (t.sub && (tagged(t.kind) || (t.kind & CHOOSES))) {
        uint32_t sub = sub_template(&t, base, 1, 0);
        return !sub || absent(sub, dest, depth + 1);
    }
    if (!tagged(t.kind) && (number == SEC_ASN1_SEQUENCE || number == SEC_ASN1_SET)) return 0;
    return !gr32(dest);
}

static int encode(struct output *o, uint32_t address, uint32_t base, int depth);

static int encode_value(struct output *o, uint32_t address, uint32_t base, int depth)
{
    struct template t = template_at(address);
    uint32_t dest = base + t.offset, number = t.kind & SEC_ASN1_TAGNUM_MASK;
    if (depth > DEEPEST) return 0;
    if (tagged(t.kind) || ((t.kind & CHOOSES) && t.sub && !(t.kind & SEC_ASN1_GROUP))) {
        uint32_t sub = sub_template(&t, base, 1, 0);
        if (!sub) return !(t.kind & CHOOSES) && put_item(o, dest, gr32(dest));
        uint32_t from = t.kind & SEC_ASN1_POINTER ? gr32(dest) : dest;
        return from && encode_value(o, sub, from, depth + 1);
    }
    if (t.kind & SEC_ASN1_GROUP) {
        for (uint32_t list = gr32(dest), item; list && (item = gr32(list)); list += 4) {
            uint32_t sub = sub_template(&t, base, 1, 0);
            if (!sub || !encode(o, sub, item, depth + 1)) return 0;
        }
        return 1;
    }
    if (t.kind & SEC_ASN1_CHOICE) return 0;
    if (!(t.kind & SEC_ASN1_ANY) && (number == SEC_ASN1_SEQUENCE || number == SEC_ASN1_SET)) {
        for (uint32_t k = address + 16; gr32(k); k += 16)
            if (!encode(o, k, base, depth + 1)) return 0;
        return 1;
    }
    uint32_t length = gr32(dest), bytes = gr32(dest + 4);
    if (number == SEC_ASN1_NULL || !length) return 1;
    if (!bytes) return 0;
    if (number == SEC_ASN1_BIT_STRING) {
        uint8_t unused = (uint8_t)(-length & 7);
        return put(o, &unused, 1) && put_item(o, dest, ((size_t)length + 7) / 8);
    }
    if (number == SEC_ASN1_INTEGER) {
        for (; length > 1 && !gr8(bytes); --length) {
            if ((t.kind & SEC_ASN1_SIGNED_INT) && gr8(bytes + 1) & 0x80) break;
            ++bytes;
        }
        if (!(t.kind & SEC_ASN1_SIGNED_INT) && (gr8(bytes) & 0x80) && !put(o, "", 1)) return 0;
    }
    return put(o, g2h(bytes), length);
}

static int encode(struct output *o, uint32_t address, uint32_t base, int depth)
{
    struct template t = template_at(address);
    uint32_t dest = base + t.offset, number = t.kind & SEC_ASN1_TAGNUM_MASK;
    size_t start = o->length;
    if (depth > DEEPEST) return 0;
    if (t.kind & (SEC_ASN1_SKIP | SEC_ASN1_SKIP_REST | SEC_ASN1_SAVE)) return 1;
    if ((t.kind & SEC_ASN1_OPTIONAL) && absent(address, base, 0)) return 1;
    if (t.kind & SEC_ASN1_CHOICE) {
        for (uint32_t k = address + 16; gr32(k); k += 16)
            if (gr32(k + 12) == gr32(dest)) return encode(o, k, base, depth + 1);
        return 0;
    }
    if (t.kind & SEC_ASN1_ANY) return put_item(o, dest, gr32(dest));
    if (!tagged(t.kind) && !((t.kind & CHOOSES) && t.sub && !(t.kind & SEC_ASN1_GROUP))) {
        int holds = number == SEC_ASN1_SEQUENCE || number == SEC_ASN1_SET;
        return encode_value(o, address, base, depth) && wrap(o, start, number | (holds ? SEC_ASN1_CONSTRUCTED : 0));
    }
    if (tagged(t.kind) && !(t.kind & SEC_ASN1_EXPLICIT))
        return encode_value(o, address, base, depth) && wrap(o, start, t.kind & SEC_ASN1_TAG_MASK);
    uint32_t sub = sub_template(&t, base, 1, 0);
    uint32_t from = t.kind & SEC_ASN1_POINTER ? gr32(dest) : dest;
    if (!sub || !from || !encode(o, sub, from, depth + 1)) return 0;
    return !tagged(t.kind) || wrap(o, start, (t.kind & SEC_ASN1_TAG_MASK) | SEC_ASN1_CONSTRUCTED);
}

BRIDGE(b_SecAsn1CoderCreate)
{
    uint32_t coder = A(c, 0) ? gcalloc(1, 16) : 0;
    if (coder) {
        gw32(coder, CODER);
        gw32(A(c, 0), coder);
    }
    R32(c, (uint32_t)(coder ? errSecSuccess : errSecParam));
}

BRIDGE(b_SecAsn1CoderRelease)
{
    uint32_t coder = A(c, 0);
    if (!is_coder(coder)) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    for (uint32_t block = gr32(coder + 4), next; block; block = next) {
        next = gr32(block);
        gfree(block);
    }
    gw32(coder, 0);
    gfree(coder);
    R32(c, errSecSuccess);
}

static void decode_all(struct gcall *c, uint32_t source, uint32_t length, uint32_t template, uint32_t dest)
{
    if (!is_coder(A(c, 0)) || !source || !template || !dest) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    uint32_t end = length > UINT32_MAX - source ? UINT32_MAX : source + length;
    R32(c, (uint32_t)(length && decode(A(c, 0), template, dest, &source, end, 0) ? errSecSuccess : errSecUnknownFormat));
}

BRIDGE(b_SecAsn1Decode) { decode_all(c, A(c, 1), A(c, 2), A(c, 3), A(c, 4)); }

BRIDGE(b_SecAsn1DecodeData)
{
    uint32_t source = A(c, 1);
    decode_all(c, source ? gr32(source + 4) : 0, source ? gr32(source) : 0, A(c, 2), A(c, 3));
}

BRIDGE(b_SecAsn1EncodeItem)
{
    struct output o = {0};
    int fine = is_coder(A(c, 0)) && A(c, 1) && A(c, 2) && A(c, 3) && encode(&o, A(c, 2), A(c, 1), 0) &&
               store(A(c, 0), A(c, 3), o.bytes, (uint32_t)o.length, (uint32_t)o.length);
    free(o.bytes);
    R32(c, (uint32_t)(fine ? errSecSuccess : errSecParam));
}

BRIDGE(b_SecAsn1Malloc) { R32(c, is_coder(A(c, 0)) ? coder_alloc(A(c, 0), A(c, 1)) : 0); }

static void copy_result(struct gcall *c, uint32_t dest, uint32_t source, uint32_t length)
{
    uint32_t copy = is_coder(A(c, 0)) && dest ? coder_alloc(A(c, 0), length) : 0;
    if (copy) {
        if (source && length) memcpy(g2h(copy), g2h(source), length);
        gw32(dest, length);
        gw32(dest + 4, copy);
    }
    R32(c, (uint32_t)(copy ? errSecSuccess : errSecParam));
}

BRIDGE(b_SecAsn1AllocItem) { copy_result(c, A(c, 1), 0, A(c, 2)); }
BRIDGE(b_SecAsn1AllocCopy) { copy_result(c, A(c, 3), A(c, 1), A(c, 2)); }

BRIDGE(b_SecAsn1AllocCopyItem)
{
    uint32_t source = A(c, 1);
    copy_result(c, source ? A(c, 2) : 0, source ? gr32(source + 4) : 0, source ? gr32(source) : 0);
}

static void write_template(uint32_t a, uint32_t kind, uint32_t sub, uint32_t size)
{
    gw32(a, kind);
    gw32(a + 8, sub);
    gw32(a + 12, size);
}

static void write_outer(uint32_t a, uint32_t outer, uint32_t kind)
{
    uint32_t sub = bridge_data_alloc(32);
    write_template(sub, kind, 0, 8);
    write_template(a, outer, sub, 0);
}

#define COMMON(X)                                                                                                      \
    X(Any, SEC_ASN1_ANY | STREAMED) X(BitString, SEC_ASN1_BIT_STRING | STREAMED)                                       \
    X(BMPString, SEC_ASN1_BMP_STRING | STREAMED) X(Boolean, SEC_ASN1_BOOLEAN) X(Enumerated, SEC_ASN1_ENUMERATED)       \
    X(GeneralizedTime, SEC_ASN1_GENERALIZED_TIME | STREAMED) X(IA5String, SEC_ASN1_IA5_STRING | STREAMED)              \
    X(Integer, SEC_ASN1_INTEGER | SEC_ASN1_SIGNED_INT) X(Null, SEC_ASN1_NULL) X(ObjectID, SEC_ASN1_OBJECT_ID)          \
    X(OctetString, SEC_ASN1_OCTET_STRING | STREAMED) X(PrintableString, SEC_ASN1_PRINTABLE_STRING | STREAMED)          \
    X(T61String, SEC_ASN1_T61_STRING | STREAMED) X(UniversalString, SEC_ASN1_UNIVERSAL_STRING | STREAMED)              \
    X(UTCTime, SEC_ASN1_UTC_TIME | STREAMED) X(UTF8String, SEC_ASN1_UTF8_STRING | STREAMED)                            \
    X(VisibleString, SEC_ASN1_VISIBLE_STRING | STREAMED) X(TeletexString, SEC_ASN1_TELETEX_STRING | STREAMED)

#define INIT(n, kind)                                                                                                  \
    static void init_##n(uint32_t a) { write_template(a, kind, 0, 8); }                                                \
    static void init_pointer_##n(uint32_t a) { write_outer(a, SEC_ASN1_POINTER, kind); }                               \
    static void init_sequence_##n(uint32_t a) { write_outer(a, SEC_ASN1_SEQUENCE_OF, kind); }                          \
    static void init_set_##n(uint32_t a) { write_outer(a, SEC_ASN1_SET_OF, kind); }
COMMON(INIT)

static void init_unsigned(uint32_t a) { write_template(a, SEC_ASN1_INTEGER, 0, 8); }
static void init_skip(uint32_t a) { write_template(a, SEC_ASN1_SKIP, 0, 0); }

#define DEFINE(n, kind)                                                                                                \
    BDATA("_kSecAsn1" #n "Template", 32, init_##n), BDATA("_kSecAsn1PointerTo" #n "Template", 32, init_pointer_##n),   \
        BDATA("_kSecAsn1SequenceOf" #n "Template", 32, init_sequence_##n),                                             \
        BDATA("_kSecAsn1SetOf" #n "Template", 32, init_set_##n),

static const struct bridge_def defs[] = {
    COMMON(DEFINE)
    BDATA("_kSecAsn1UnsignedIntegerTemplate", 32, init_unsigned),
    BDATA("_kSecAsn1SkipTemplate", 32, init_skip),
    BFN("_SecAsn1CoderCreate", b_SecAsn1CoderCreate),
    BFN("_SecAsn1CoderRelease", b_SecAsn1CoderRelease),
    BFN("_SecAsn1Decode", b_SecAsn1Decode),
    BFN("_SecAsn1DecodeData", b_SecAsn1DecodeData),
    BFN("_SecAsn1EncodeItem", b_SecAsn1EncodeItem),
    BFN("_SecAsn1Malloc", b_SecAsn1Malloc),
    BFN("_SecAsn1AllocItem", b_SecAsn1AllocItem),
    BFN("_SecAsn1AllocCopy", b_SecAsn1AllocCopy),
    BFN("_SecAsn1AllocCopyItem", b_SecAsn1AllocCopyItem),
};

void sec_asn1_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
