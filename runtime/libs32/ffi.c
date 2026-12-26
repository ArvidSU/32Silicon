#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct ffi_type {
    size_t size;
    unsigned short alignment, type;
    struct ffi_type **elements;
} ffi_type;

typedef struct {
    int abi;
    unsigned nargs;
    ffi_type **arg_types;
    ffi_type *rtype;
    unsigned bytes, flags;
} ffi_cif;

typedef struct {
    unsigned char code[12];
    ffi_cif *cif;
    void (*function)(ffi_cif *, void *, void **, void *);
    void *user_data;
} ffi_closure;

enum { VOID, INT, FLOAT, DOUBLE, LONGDOUBLE, UINT8, SINT8, UINT16, SINT16, UINT32, SINT32, UINT64, SINT64, STRUCT, POINTER };
enum { OK, BAD_TYPEDEF, BAD_ABI };

/* how a result comes back; ffi_calls.S has the same numbers */
enum { IN_NOTHING, IN_WORD, IN_TWO_WORDS, IN_FLOAT, IN_DOUBLE, IN_LONGDOUBLE, IN_BYTE, IN_HALF, IN_MEMORY };

#define TYPE(name, size, alignment, kind) ffi_type ffi_type_##name = {size, alignment, kind, 0}
TYPE(void, 1, 1, VOID);
TYPE(uint8, 1, 1, UINT8);
TYPE(sint8, 1, 1, SINT8);
TYPE(uint16, 2, 2, UINT16);
TYPE(sint16, 2, 2, SINT16);
TYPE(uint32, 4, 4, UINT32);
TYPE(sint32, 4, 4, SINT32);
TYPE(uint64, 8, 4, UINT64);
TYPE(sint64, 8, 4, SINT64);
TYPE(float, 4, 4, FLOAT);
TYPE(double, 8, 4, DOUBLE);
TYPE(longdouble, 16, 16, LONGDOUBLE);
TYPE(pointer, 4, 4, POINTER);

void s32_ffi_call(void (*function)(void), const void *words, unsigned size, int kind, void *result);
void s32_ffi_closure_entry(void);
void sys_icache_invalidate(void *start, size_t size);

static int lay_out(ffi_type *t)
{
    if (!t) return BAD_TYPEDEF;
    if (t->type != STRUCT || t->size || t->alignment) return OK;
    if (!t->elements) return BAD_TYPEDEF;
    size_t size = 0;
    unsigned short alignment = 0;
    for (ffi_type **e = t->elements; *e; ++e) {
        if (lay_out(*e)) return BAD_TYPEDEF;
        size = (size + (*e)->alignment - 1) & ~((size_t)(*e)->alignment - 1);
        size += (*e)->size;
        if ((*e)->alignment > alignment) alignment = (*e)->alignment;
    }
    if (!size) return BAD_TYPEDEF;
    t->size = (size + alignment - 1) & ~((size_t)alignment - 1);
    t->alignment = alignment;
    return OK;
}

static int result_kind(const ffi_type *t)
{
    const ffi_type *only = t;
    while (only->type == STRUCT && only->elements && only->elements[0] && !only->elements[1]) only = only->elements[0];
    switch (only->type) {
    case VOID: return IN_NOTHING;
    case FLOAT: return IN_FLOAT;
    case DOUBLE: return IN_DOUBLE;
    case LONGDOUBLE: return t->type == STRUCT ? IN_MEMORY : IN_LONGDOUBLE;
    case UINT64: case SINT64: return IN_TWO_WORDS;
    }
    if (t->type != STRUCT) return IN_WORD;
    switch (t->size) {
    case 1: return IN_BYTE;
    case 2: return IN_HALF;
    case 4: return IN_WORD;
    case 8: return IN_TWO_WORDS;
    default: return IN_MEMORY;
    }
}

int ffi_prep_cif(ffi_cif *cif, int abi, unsigned count, ffi_type *result, ffi_type **types)
{
    if (abi != 1) return BAD_ABI;
    cif->abi = abi;
    cif->nargs = count;
    cif->arg_types = types;
    cif->rtype = result;
    if (lay_out(result)) return BAD_TYPEDEF;
    cif->flags = (unsigned)result_kind(result);
    cif->bytes = cif->flags == IN_MEMORY ? 4 : 0;
    for (unsigned k = 0; k < count; ++k) {
        if (lay_out(types[k])) return BAD_TYPEDEF;
        cif->bytes += (types[k]->size + 3) & ~3u;
    }
    return OK;
}

static uint32_t extended(const ffi_type *t, const void *value)
{
    switch (t->type) {
    case UINT8: return *(const uint8_t *)value;
    case SINT8: return (uint32_t)*(const int8_t *)value;
    case UINT16: return *(const uint16_t *)value;
    case SINT16: return (uint32_t)*(const int16_t *)value;
    default: return *(const uint32_t *)value;
    }
}

void ffi_call(ffi_cif *cif, void (*function)(void), void *result, void **values)
{
    uint32_t words[cif->bytes / 4 + 1], *to = words;
    int kind = (int)cif->flags;
    uint32_t unwanted[kind == IN_MEMORY && !result ? cif->rtype->size / 4 + 1 : 1], word;
    if (kind == IN_MEMORY) *to++ = (uint32_t)(uintptr_t)(result ? result : unwanted);
    for (unsigned k = 0; k < cif->nargs; ++k) {
        const ffi_type *t = cif->arg_types[k];
        if (t->type != STRUCT && t->size <= 4) *to = extended(t, values[k]);
        else memcpy(to, values[k], t->size);
        to += (t->size + 3) / 4;
    }
    int small = kind == IN_WORD && cif->rtype->type != STRUCT && cif->rtype->size < 4;
    s32_ffi_call(function, words, cif->bytes, kind, small ? &word : result);
    if (small && result) *(uint32_t *)result = extended(cif->rtype, &word);
}

int ffi_prep_closure_loc(ffi_closure *closure, ffi_cif *cif, void (*function)(ffi_cif *, void *, void **, void *), void *user_data, void *code)
{
    if (cif->abi != 1) return BAD_ABI;
    const uint32_t at = (uint32_t)(uintptr_t)closure, jump = (uint32_t)(uintptr_t)s32_ffi_closure_entry - ((uint32_t)(uintptr_t)code + 10);
    closure->code[0] = 0xb8;
    memcpy(closure->code + 1, &at, 4);
    closure->code[5] = 0xe9;
    memcpy(closure->code + 6, &jump, 4);
    closure->cif = cif;
    closure->function = function;
    closure->user_data = user_data;
    sys_icache_invalidate(code, 10);
    return OK;
}

int ffi_prep_closure(ffi_closure *closure, ffi_cif *cif, void (*function)(ffi_cif *, void *, void **, void *), void *user_data)
{
    return ffi_prep_closure_loc(closure, cif, function, user_data, closure);
}

__attribute__((visibility("hidden"))) int s32_ffi_closure_run(ffi_closure *closure, uint32_t *words, void *result)
{
    ffi_cif *cif = closure->cif;
    void *values[cif->nargs + 1];
    int kind = (int)cif->flags;
    if (kind == IN_MEMORY) result = (void *)(uintptr_t)*words++;
    for (unsigned k = 0; k < cif->nargs; ++k) {
        values[k] = words;
        words += (cif->arg_types[k]->size + 3) / 4;
    }
    closure->function(cif, result, values, closure->user_data);
    if (kind == IN_WORD && cif->rtype->type != STRUCT) *(uint32_t *)result = extended(cif->rtype, result);
    return kind;
}
