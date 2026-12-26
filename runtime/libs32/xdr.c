#include <arpa/inet.h>
#include <limits.h>
#include <rpc/rpc.h>
#include <rpc/pmap_prot.h>
#include <rpc/pmap_rmt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* words */

#define GET(x, l) ((x)->x_ops->x_getlong((x), (l)))
#define PUT(x, l) ((x)->x_ops->x_putlong((x), (l)))

bool_t xdr_long(XDR *x, long *v)
{
    if (x->x_op == XDR_ENCODE) return PUT(x, v);
    return x->x_op == XDR_DECODE ? GET(x, v) : x->x_op == XDR_FREE;
}

/* every smaller number travels as a word of its own */
#define NARROW(name, type) \
    bool_t name(XDR *x, type *v) \
    { \
        long l = x->x_op == XDR_ENCODE ? (long)*v : 0; \
        if (!xdr_long(x, &l)) return FALSE; \
        if (x->x_op == XDR_DECODE) *v = (type)l; \
        return TRUE; \
    }
NARROW(xdr_int, int)
NARROW(xdr_u_int, unsigned)
NARROW(xdr_u_long, unsigned long)
NARROW(xdr_short, short)
NARROW(xdr_u_short, unsigned short)
NARROW(xdr_int16_t, int16_t)
NARROW(xdr_u_int16_t, u_int16_t)
NARROW(xdr_int32_t, int32_t)
NARROW(xdr_u_int32_t, u_int32_t)
NARROW(xdr_char, char)
NARROW(xdr_u_char, unsigned char)
NARROW(xdr_enum, enum_t)

bool_t xdr_bool(XDR *x, bool_t *v)
{
    long l = x->x_op == XDR_ENCODE && *v;
    if (!xdr_long(x, &l)) return FALSE;
    if (x->x_op == XDR_DECODE) *v = l != 0;
    return TRUE;
}

bool_t xdr_void(void) { return TRUE; }

static bool_t two_words(XDR *x, uint64_t *v)
{
    long high = (long)(*v >> 32), low = (long)*v;
    if (x->x_op == XDR_FREE) return TRUE;
    if (!xdr_long(x, &high) || !xdr_long(x, &low)) return FALSE;
    if (x->x_op == XDR_DECODE) *v = (uint64_t)(uint32_t)high << 32 | (uint32_t)low;
    return TRUE;
}
bool_t xdr_int64_t(XDR *x, int64_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_u_int64_t(XDR *x, u_int64_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_hyper(XDR *x, quad_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_u_hyper(XDR *x, u_quad_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_longlong_t(XDR *x, quad_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_u_longlong_t(XDR *x, u_quad_t *v) { return two_words(x, (uint64_t *)v); }
bool_t xdr_float(XDR *x, float *v) { return xdr_long(x, (long *)v); }
bool_t xdr_double(XDR *x, double *v) { return two_words(x, (uint64_t *)v); }

/* bytes, padded to whole words */

bool_t xdr_opaque(XDR *x, char *data, unsigned size)
{
    static const char zeros[4];
    char rest[4];
    unsigned over = -size & 3;
    if (!size || x->x_op == XDR_FREE) return TRUE;
    if (x->x_op == XDR_DECODE) return x->x_ops->x_getbytes(x, data, size) && (!over || x->x_ops->x_getbytes(x, rest, over));
    return x->x_op == XDR_ENCODE && x->x_ops->x_putbytes(x, data, size) && (!over || x->x_ops->x_putbytes(x, zeros, over));
}

bool_t xdr_bytes(XDR *x, char **data, unsigned *size, unsigned most)
{
    if (!xdr_u_int(x, size)) return FALSE;
    if (x->x_op == XDR_FREE) {
        free(*data);
        *data = 0;
        return TRUE;
    }
    if (*size > most) return FALSE;
    if (!*size) return TRUE;
    if (!*data && x->x_op == XDR_DECODE) *data = malloc(*size);
    return *data && xdr_opaque(x, *data, *size);
}

bool_t xdr_string(XDR *x, char **text, unsigned most)
{
    unsigned size = 0;
    if (x->x_op == XDR_FREE) {
        free(*text);
        *text = 0;
        return TRUE;
    }
    if (x->x_op == XDR_ENCODE) {
        if (!*text) return FALSE;
        size = (unsigned)strlen(*text);
    }
    if (!xdr_u_int(x, &size) || size > most || size == UINT_MAX) return FALSE;
    if (x->x_op == XDR_DECODE) {
        if (!*text) *text = malloc(size + 1);
        if (!*text) return FALSE;
        (*text)[size] = 0;
    }
    return xdr_opaque(x, *text, size);
}

bool_t xdr_wrapstring(XDR *x, char **text) { return xdr_string(x, text, UINT_MAX); }
bool_t xdr_netobj(XDR *x, struct netobj *o) { return xdr_bytes(x, &o->n_bytes, &o->n_len, MAX_NETOBJ_SZ); }
bool_t xdr_des_block(XDR *x, des_block *b) { return xdr_opaque(x, b->c, sizeof(*b)); }

/* things made of other things */

#define EACH(proc, x, at) (((bool_t (*)(XDR *, void *, int))(proc))((x), (at), -1))

bool_t xdr_vector(XDR *x, char *at, unsigned count, unsigned size, xdrproc_t proc)
{
    for (unsigned k = 0; k < count; ++k)
        if (!EACH(proc, x, at + k * size)) return FALSE;
    return TRUE;
}

bool_t xdr_array(XDR *x, char **data, unsigned *count, unsigned most, unsigned size, xdrproc_t proc)
{
    if (!xdr_u_int(x, count)) return FALSE;
    if (x->x_op != XDR_FREE && (*count > most || (size && *count > UINT_MAX / size))) return FALSE;
    if (!*data) {
        if (x->x_op == XDR_FREE || !*count) return TRUE;
        if (x->x_op != XDR_DECODE || !(*data = calloc(*count, size))) return FALSE;
    }
    bool_t ok = xdr_vector(x, *data, *count, size, proc);
    if (x->x_op == XDR_FREE) {
        free(*data);
        *data = 0;
    }
    return ok;
}

bool_t xdr_reference(XDR *x, char **data, unsigned size, xdrproc_t proc)
{
    if (!*data) {
        if (x->x_op == XDR_FREE) return TRUE;
        if (x->x_op != XDR_DECODE || !(*data = calloc(1, size))) return FALSE;
    }
    bool_t ok = EACH(proc, x, *data);
    if (x->x_op == XDR_FREE) {
        free(*data);
        *data = 0;
    }
    return ok;
}

bool_t xdr_pointer(XDR *x, char **data, unsigned size, xdrproc_t proc)
{
    bool_t more = *data != 0;
    if (!xdr_bool(x, &more)) return FALSE;
    if (more) return xdr_reference(x, data, size, proc);
    *data = 0;
    return TRUE;
}

bool_t xdr_union(XDR *x, enum_t *which, char *value, const struct xdr_discrim *arms, xdrproc_t other)
{
    if (!xdr_enum(x, which)) return FALSE;
    for (; arms->proc; ++arms)
        if (arms->value == *which) return EACH(arms->proc, x, value);
    return other && EACH(other, x, value);
}

void xdr_free(xdrproc_t proc, void *value)
{
    XDR x;
    memset(&x, 0, sizeof(x));
    x.x_op = XDR_FREE;
    EACH(proc, &x, value);
}

/* a block of memory */

static bool_t memory_get(XDR *x, char *to, unsigned size)
{
    if (x->x_handy < size) return FALSE;
    x->x_handy -= size;
    memcpy(to, x->x_private, size);
    x->x_private = (char *)x->x_private + size;
    return TRUE;
}
static bool_t memory_put(XDR *x, const char *from, unsigned size)
{
    if (x->x_handy < size) return FALSE;
    x->x_handy -= size;
    memcpy(x->x_private, from, size);
    x->x_private = (char *)x->x_private + size;
    return TRUE;
}
static bool_t memory_get_word(XDR *x, long *v)
{
    uint32_t word;
    if (!memory_get(x, (char *)&word, 4)) return FALSE;
    *v = (long)ntohl(word);
    return TRUE;
}
static bool_t memory_put_word(XDR *x, const long *v)
{
    const uint32_t word = htonl((uint32_t)*v);
    return memory_put(x, (const char *)&word, 4);
}
static unsigned memory_position(XDR *x) { return (unsigned)((char *)x->x_private - (char *)x->x_base); }
static bool_t memory_move(XDR *x, unsigned to)
{
    unsigned end = memory_position(x) + x->x_handy;
    if (to > end) return FALSE;
    x->x_private = (char *)x->x_base + to;
    x->x_handy = end - to;
    return TRUE;
}
static int32_t *memory_inline(XDR *x, unsigned size)
{
    int32_t *at = x->x_private;
    if (x->x_handy < size) return 0;
    x->x_handy -= size;
    x->x_private = (char *)at + size;
    return at;
}
static void nothing(XDR *x) {}
static bool_t no_control(XDR *x, int request, void *value) { return FALSE; }

static const struct xdr_ops memory_ops = {
    memory_get_word, memory_put_word, memory_get, memory_put, memory_position, memory_move, memory_inline, nothing, no_control,
};

void xdrmem_create(XDR *x, char *at, unsigned size, enum xdr_op op)
{
    x->x_op = op;
    x->x_ops = &memory_ops;
    x->x_private = x->x_base = at;
    x->x_handy = size;
}

/* a file */

static bool_t file_get(XDR *x, char *to, unsigned size) { return !size || fread(to, size, 1, (FILE *)x->x_private) == 1; }
static bool_t file_put(XDR *x, const char *from, unsigned size) { return !size || fwrite(from, size, 1, (FILE *)x->x_private) == 1; }
static bool_t file_get_word(XDR *x, long *v)
{
    uint32_t word;
    if (!file_get(x, (char *)&word, 4)) return FALSE;
    *v = (long)ntohl(word);
    return TRUE;
}
static bool_t file_put_word(XDR *x, const long *v)
{
    const uint32_t word = htonl((uint32_t)*v);
    return file_put(x, (const char *)&word, 4);
}
static unsigned file_position(XDR *x) { return (unsigned)ftell((FILE *)x->x_private); }
static bool_t file_move(XDR *x, unsigned to) { return fseek((FILE *)x->x_private, (long)to, SEEK_SET) == 0; }
static int32_t *file_inline(XDR *x, unsigned size) { return 0; }
static void file_done(XDR *x) { fflush((FILE *)x->x_private); }

static const struct xdr_ops file_ops = {
    file_get_word, file_put_word, file_get, file_put, file_position, file_move, file_inline, file_done, no_control,
};

void xdrstdio_create(XDR *x, FILE *file, enum xdr_op op)
{
    x->x_op = op;
    x->x_ops = &file_ops;
    x->x_private = file;
    x->x_base = 0;
    x->x_handy = 0;
}

/* records of fragments: each has its length in front, with the top bit on the last */

enum { LAST = (int)0x80000000 };

struct records {
    void *handle;
    int (*read)(void *, void *, int);
    int (*write)(void *, void *, int);
    char *out, *out_end, *out_at, *out_head;
    int sent_some;
    char *in, *in_end, *in_at;
    unsigned in_size, left;
    int last;
};

static bool_t flush_fragment(struct records *r, uint32_t mark)
{
    const uint32_t head = htonl(mark | (uint32_t)(r->out_at - r->out_head - 4));
    memcpy(r->out_head, &head, 4);
    int size = (int)(r->out_at - r->out);
    if (r->write(r->handle, r->out, size) != size) return FALSE;
    r->out_head = r->out;
    r->out_at = r->out + 4;
    return TRUE;
}

static bool_t record_put(XDR *x, const char *from, unsigned size)
{
    struct records *r = x->x_private;
    while (size) {
        unsigned part = (unsigned)(r->out_end - r->out_at);
        if (part > size) part = size;
        memcpy(r->out_at, from, part);
        r->out_at += part;
        from += part;
        size -= part;
        if (r->out_at < r->out_end) continue;
        r->sent_some = 1;
        if (!flush_fragment(r, 0)) return FALSE;
    }
    return TRUE;
}
static bool_t record_put_word(XDR *x, const long *v)
{
    struct records *r = x->x_private;
    const uint32_t word = htonl((uint32_t)*v);
    if (r->out_at + 4 > r->out_end) {
        r->sent_some = 1;
        if (!flush_fragment(r, 0)) return FALSE;
    }
    memcpy(r->out_at, &word, 4);
    r->out_at += 4;
    return TRUE;
}

static bool_t take(struct records *r, char *to, unsigned size)
{
    while (size) {
        unsigned part = (unsigned)(r->in_end - r->in_at);
        if (!part) {
            unsigned shift = (uintptr_t)r->in_end & 3;
            int got = r->read(r->handle, r->in + shift, (int)(r->in_size - shift));
            if (got <= 0) return FALSE;
            r->in_at = r->in + shift;
            r->in_end = r->in_at + got;
            continue;
        }
        if (part > size) part = size;
        if (to) memcpy(to, r->in_at, part), to += part;
        r->in_at += part;
        size -= part;
    }
    return TRUE;
}
static bool_t next_fragment(struct records *r)
{
    uint32_t head;
    if (!take(r, (char *)&head, 4)) return FALSE;
    head = ntohl(head);
    if (!head) return FALSE;
    r->last = (head & (uint32_t)LAST) != 0;
    r->left = head & ~(uint32_t)LAST;
    return TRUE;
}
static bool_t record_get(XDR *x, char *to, unsigned size)
{
    struct records *r = x->x_private;
    while (size) {
        if (!r->left) {
            if (r->last || !next_fragment(r)) return FALSE;
            continue;
        }
        unsigned part = r->left < size ? r->left : size;
        if (!take(r, to, part)) return FALSE;
        to += part;
        r->left -= part;
        size -= part;
    }
    return TRUE;
}
static bool_t record_get_word(XDR *x, long *v)
{
    uint32_t word;
    if (!record_get(x, (char *)&word, 4)) return FALSE;
    *v = (long)ntohl(word);
    return TRUE;
}
static unsigned record_position(XDR *x)
{
    const struct records *r = x->x_private;
    off_t at = lseek((int)(intptr_t)r->handle, 0, SEEK_CUR);
    if (at == -1) return (unsigned)-1;
    if (x->x_op == XDR_ENCODE) return (unsigned)(at + (r->out_at - r->out));
    return (unsigned)(at - (r->in_end - r->in_at));
}
static bool_t record_move(XDR *x, unsigned to)
{
    struct records *r = x->x_private;
    unsigned now = record_position(x);
    if (now == (unsigned)-1) return FALSE;
    int by = (int)(to - now);
    if (x->x_op == XDR_ENCODE) {
        if (r->out_at + by <= r->out_head || r->out_at + by >= r->out_end) return FALSE;
        r->out_at += by;
        return TRUE;
    }
    if (by >= (int)r->left || r->in_at + by > r->in_end || r->in_at + by < r->in) return FALSE;
    r->in_at += by;
    r->left -= (unsigned)by;
    return TRUE;
}
static int32_t *record_inline(XDR *x, unsigned size)
{
    struct records *r = x->x_private;
    int32_t *at = 0;
    if (x->x_op == XDR_ENCODE && size <= (unsigned)(r->out_end - r->out_at)) {
        at = (int32_t *)r->out_at;
        r->out_at += size;
    } else if (x->x_op == XDR_DECODE && size <= r->left && size <= (unsigned)(r->in_end - r->in_at)) {
        at = (int32_t *)r->in_at;
        r->in_at += size;
        r->left -= size;
    }
    return at;
}
static void record_done(XDR *x)
{
    struct records *r = x->x_private;
    free(r->out);
    free(r->in);
    free(r);
    x->x_private = 0;
}

static const struct xdr_ops record_ops = {
    record_get_word, record_put_word, record_get, record_put, record_position, record_move, record_inline, record_done, no_control,
};

static unsigned whole(unsigned size) { return ((size < 100 ? 4000 : size) + 3) & ~3u; }

void xdrrec_create(XDR *x, unsigned send, unsigned receive, void *handle, int (*read)(void *, void *, int), int (*write)(void *, void *, int))
{
    struct records *r = calloc(1, sizeof(*r));
    send = whole(send);
    r->in_size = whole(receive);
    r->handle = handle;
    r->read = read;
    r->write = write;
    r->out = r->out_head = malloc(send);
    r->out_at = r->out + 4;
    r->out_end = r->out + send;
    r->in = r->in_at = r->in_end = malloc(r->in_size);
    r->last = 1;
    x->x_ops = &record_ops;
    x->x_private = r;
}

bool_t xdrrec_endofrecord(XDR *x, int now)
{
    struct records *r = x->x_private;
    if (now || r->sent_some || r->out_at + 4 >= r->out_end) {
        r->sent_some = 0;
        return flush_fragment(r, (uint32_t)LAST);
    }
    const uint32_t head = htonl((uint32_t)LAST | (uint32_t)(r->out_at - r->out_head - 4));
    memcpy(r->out_head, &head, 4);
    r->out_head = r->out_at;
    r->out_at += 4;
    return TRUE;
}

static bool_t finish_record(struct records *r)
{
    while (r->left || !r->last) {
        if (!take(r, 0, r->left)) return FALSE;
        r->left = 0;
        if (!r->last && !next_fragment(r)) return FALSE;
    }
    return TRUE;
}

bool_t xdrrec_skiprecord(XDR *x)
{
    struct records *r = x->x_private;
    if (!finish_record(r)) return FALSE;
    r->last = 0;
    return TRUE;
}

bool_t xdrrec_eof(XDR *x)
{
    struct records *r = x->x_private;
    return !finish_record(r) || r->in_at == r->in_end;
}

/* the portmapper's structures */

bool_t xdr_pmap(XDR *x, struct pmap *p)
{
    return xdr_u_long(x, &p->pm_prog) && xdr_u_long(x, &p->pm_vers) && xdr_u_long(x, &p->pm_prot) && xdr_u_long(x, &p->pm_port);
}

bool_t xdr_pmaplist(XDR *x, struct pmaplist **list)
{
    struct pmaplist *rest;
    for (;;) {
        bool_t more = *list != 0;
        if (!xdr_bool(x, &more)) return FALSE;
        if (!more) return TRUE;
        rest = x->x_op == XDR_FREE ? (*list)->pml_next : 0;
        if (!xdr_reference(x, (char **)list, sizeof(struct pmaplist), (xdrproc_t)xdr_pmap)) return FALSE;
        list = x->x_op == XDR_FREE ? &rest : &(*list)->pml_next;
    }
}

bool_t xdr_rmtcall_args(XDR *x, struct rmtcallargs *call)
{
    if (!xdr_u_long(x, &call->prog) || !xdr_u_long(x, &call->vers) || !xdr_u_long(x, &call->proc)) return FALSE;
    unsigned head = x->x_ops->x_getpostn(x);
    if (!xdr_u_long(x, &call->arglen)) return FALSE;
    unsigned start = x->x_ops->x_getpostn(x);
    if (!EACH(call->xdr_args, x, call->args_ptr)) return FALSE;
    unsigned end = x->x_ops->x_getpostn(x);
    call->arglen = end - start;
    return x->x_ops->x_setpostn(x, head) && xdr_u_long(x, &call->arglen) && x->x_ops->x_setpostn(x, end);
}

bool_t xdr_rmtcallres(XDR *x, struct rmtcallres *answer)
{
    return xdr_reference(x, (char **)&answer->port_ptr, sizeof(long), (xdrproc_t)xdr_u_long) && xdr_u_long(x, &answer->resultslen) &&
           EACH(answer->xdr_results, x, answer->results_ptr);
}
