#include "ae_desc.h"
#include "bridge.h"
#include "handles.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { WILD = '****', TABLE_SIZE = 128 };

struct coercion {
    uint32_t from, to, proc, refcon;
    int desc;
};

struct special {
    uint32_t key, proc;
};

struct accessor {
    uint32_t want, container, proc, refcon;
};

static struct coercion coercions[2][TABLE_SIZE];
static int ncoercions[2];
static struct special specials[2][32];
static int nspecials[2];
static struct accessor accessors[2][TABLE_SIZE];
static int naccessors[2];

static int sys(uint32_t flag) { return (uint8_t)flag != 0; }

static uint32_t gdesc(void)
{
    uint32_t d = gcalloc(1, 8);
    ae_store_null(d);
    return d;
}

static void gdesc_free(uint32_t d)
{
    ae_dispose(d);
    gfree(d);
}

static void move_desc(uint32_t to, uint32_t from)
{
    gw32(to, gr32(from));
    gw32(to + 4, gr32(from + 4));
}

static struct ae_record *item_of(uint32_t desc)
{
    struct ae_record *r = s32_ae_desc_record(desc);
    return r ? ae_copy(r) : ae_new_data(desc ? gr32(desc) : typeNull, NULL, 0);
}

static struct coercion *find_coercion(uint32_t from, uint32_t to)
{
    const uint32_t tries[4][2] = {{from, to}, {from, WILD}, {WILD, to}, {WILD, WILD}};
    for (int t = 0; t < 2; ++t)
        for (int k = 0; k < 4; ++k)
            for (int n = 0; n < ncoercions[t]; ++n)
                if (coercions[t][n].from == tries[k][0] && coercions[t][n].to == tries[k][1]) return &coercions[t][n];
    return NULL;
}

int ae_coerce_handler(const struct ae_record *from, uint32_t type, struct ae_record **out, int32_t *err)
{
    struct coercion *h = from ? find_coercion(from->type, type) : NULL;
    if (!h || (!h->desc && from->kind != AE_DATA)) return 0;
    struct coercion use = *h;
    uint32_t result = gdesc();
    int32_t status;
    if (use.desc) {
        uint32_t fd = gdesc();
        ae_store(fd, ae_copy(from));
        uint32_t args[4] = {fd, type, use.refcon, result};
        status = (int16_t)cpu_call(use.proc, args, 4);
        gdesc_free(fd);
    } else {
        uint32_t data = gmalloc(from->size ? from->size : 1);
        if (from->size) memcpy(g2h(data), from->data, from->size);
        uint32_t args[6] = {from->type, data, from->size, type, use.refcon, result};
        status = (int16_t)cpu_call(use.proc, args, 6);
        gfree(data);
    }
    *out = NULL;
    if (status == noErr) {
        struct ae_record *r = s32_ae_desc_record(result);
        if (r) {
            *out = r;
            ae_store_null(result);
        }
    }
    gdesc_free(result);
    *err = status;
    return 1;
}

BRIDGE(b_AEInstallCoercionHandler)
{
    int t = sys(A(c, 5));
    struct coercion e = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), (uint8_t)A(c, 4) != 0};
    for (int n = 0; n < ncoercions[t]; ++n) {
        if (coercions[t][n].from == e.from && coercions[t][n].to == e.to) {
            coercions[t][n] = e;
            R32(c, noErr);
            return;
        }
    }
    if (ncoercions[t] == TABLE_SIZE) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    coercions[t][ncoercions[t]++] = e;
    R32(c, noErr);
}

BRIDGE(b_AEGetCoercionHandler)
{
    int t = sys(A(c, 5));
    for (int n = 0; n < ncoercions[t]; ++n) {
        struct coercion *e = &coercions[t][n];
        if (e->from != A(c, 0) || e->to != A(c, 1)) continue;
        if (A(c, 2)) gw32(A(c, 2), e->proc);
        if (A(c, 3)) gw32(A(c, 3), e->refcon);
        if (A(c, 4)) gw8(A(c, 4), (uint8_t)e->desc);
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)errAEHandlerNotFound);
}

BRIDGE(b_AERemoveCoercionHandler)
{
    int t = sys(A(c, 3));
    for (int n = 0; n < ncoercions[t]; ++n) {
        if (coercions[t][n].from != A(c, 0) || coercions[t][n].to != A(c, 1)) continue;
        coercions[t][n] = coercions[t][--ncoercions[t]];
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)errAEHandlerNotFound);
}

static struct special *special_entry(int t, uint32_t key)
{
    for (int n = 0; n < nspecials[t]; ++n)
        if (specials[t][n].key == key) return &specials[t][n];
    return NULL;
}

static int32_t install_special(int t, uint32_t key, uint32_t proc)
{
    struct special *e = special_entry(t, key);
    if (!proc) {
        if (e) *e = specials[t][--nspecials[t]];
        return noErr;
    }
    if (e) {
        e->proc = proc;
        return noErr;
    }
    if (nspecials[t] == 32) return memFullErr;
    specials[t][nspecials[t]++] = (struct special){key, proc};
    return noErr;
}

uint32_t s32_ae_special(uint32_t key)
{
    struct special *e = special_entry(0, key);
    if (!e) e = special_entry(1, key);
    return e ? e->proc : 0;
}

BRIDGE(b_AEInstallSpecialHandler) { R32(c, (uint32_t)install_special(sys(A(c, 2)), A(c, 0), A(c, 1))); }

BRIDGE(b_AEGetSpecialHandler)
{
    struct special *e = special_entry(sys(A(c, 2)), A(c, 0));
    if (e && A(c, 1)) gw32(A(c, 1), e->proc);
    R32(c, e ? noErr : (uint32_t)errAEHandlerNotFound);
}

BRIDGE(b_AERemoveSpecialHandler)
{
    int t = sys(A(c, 2));
    struct special *e = special_entry(t, A(c, 0));
    if (!e) {
        R32(c, (uint32_t)errAEHandlerNotFound);
        return;
    }
    if (e->proc == A(c, 1)) *e = specials[t][--nspecials[t]];
    R32(c, noErr);
}

BRIDGE(b_AESetObjectCallbacks)
{
    const uint32_t keys[7] = {keyAECompareProc, keyAECountProc, keyDisposeTokenProc, keyAEMarkTokenProc,
                              keyAEMarkProc, keyAEAdjustMarksProc, keyAEGetErrDescProc};
    for (int k = 0; k < 7; ++k) install_special(0, keys[k], A(c, (unsigned)k));
    R32(c, noErr);
}

BRIDGE(b_AEGetEventHandler)
{
    uint32_t proc = 0, refcon = 0;
    if (sys(A(c, 4)) || !carbon_ae_handler(A(c, 0), A(c, 1), &proc, &refcon)) {
        R32(c, (uint32_t)errAEHandlerNotFound);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), proc);
    if (A(c, 3)) gw32(A(c, 3), refcon);
    R32(c, noErr);
}

BRIDGE(b_AEManagerInfo)
{
    long value = 0;
    OSErr err = AEManagerInfo(A(c, 0), &value);
    if (!err && A(c, 1)) gw32(A(c, 1), (uint32_t)value);
    R32(c, (uint32_t)(int32_t)err);
}

static struct accessor *accessor_entry(int t, uint32_t want, uint32_t container)
{
    for (int n = 0; n < naccessors[t]; ++n)
        if (accessors[t][n].want == want && accessors[t][n].container == container) return &accessors[t][n];
    return NULL;
}

static const struct accessor *find_accessor(uint32_t want, uint32_t container)
{
    const uint32_t tries[4][2] = {{want, container}, {want, WILD}, {WILD, container}, {WILD, WILD}};
    for (int t = 0; t < 2; ++t)
        for (int k = 0; k < 4; ++k) {
            struct accessor *e = accessor_entry(t, tries[k][0], tries[k][1]);
            if (e) return e;
        }
    return NULL;
}

BRIDGE(b_AEInstallObjectAccessor)
{
    int t = sys(A(c, 4));
    struct accessor *e = accessor_entry(t, A(c, 0), A(c, 1));
    if (!e) {
        if (naccessors[t] == TABLE_SIZE) {
            R32(c, (uint32_t)memFullErr);
            return;
        }
        e = &accessors[t][naccessors[t]++];
    }
    *e = (struct accessor){A(c, 0), A(c, 1), A(c, 2), A(c, 3)};
    R32(c, noErr);
}

BRIDGE(b_AEGetObjectAccessor)
{
    struct accessor *e = accessor_entry(sys(A(c, 4)), A(c, 0), A(c, 1));
    if (!e) {
        R32(c, (uint32_t)errAEAccessorNotFound);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), e->proc);
    if (A(c, 3)) gw32(A(c, 3), e->refcon);
    R32(c, noErr);
}

BRIDGE(b_AERemoveObjectAccessor)
{
    int t = sys(A(c, 3));
    struct accessor *e = accessor_entry(t, A(c, 0), A(c, 1));
    if (!e) {
        R32(c, (uint32_t)errAEAccessorNotFound);
        return;
    }
    *e = accessors[t][--naccessors[t]];
    R32(c, noErr);
}

static int32_t call_accessor(uint32_t want, uint32_t container, uint32_t cclass, uint32_t form, uint32_t seld,
                             uint32_t value)
{
    const struct accessor *a = find_accessor(want, container ? gr32(container) : typeNull);
    if (!a) return errAEAccessorNotFound;
    uint32_t args[7] = {want, container, cclass, form, seld, value, a->refcon};
    return (int16_t)cpu_call(a->proc, args, 7);
}

BRIDGE(b_AECallObjectAccessor)
{
    R32(c, (uint32_t)call_accessor(A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5)));
}

static int32_t dispose_token(uint32_t token)
{
    if (gr32(token) == typeNull && !gr32(token + 4)) return noErr;
    uint32_t proc = s32_ae_special(keyDisposeTokenProc);
    if (!proc) {
        ae_dispose(token);
        return noErr;
    }
    uint32_t args[1] = {token};
    return (int16_t)cpu_call(proc, args, 1);
}

BRIDGE(b_AEDisposeToken) { R32(c, A(c, 0) ? (uint32_t)dispose_token(A(c, 0)) : (uint32_t)paramErr); }

struct resolution {
    int16_t flags;
    uint32_t examined, examined_class;
};

enum { OWN_COPY, OWN_TOKEN, OWN_BORROWED };

static int key_code(const struct ae_record *r, uint32_t key, uint32_t type, uint32_t *out)
{
    const struct ae_record *v = ae_key(r, key);
    struct ae_record *c = NULL;
    if (!v || ae_coerce(v, type, &c) || !c || c->kind != AE_DATA || c->size < 4) {
        ae_free_value(c);
        return 0;
    }
    memcpy(out, c->data, 4);
    ae_free_value(c);
    return 1;
}

static int32_t resolve_object(const struct resolution *x, const struct ae_record *spec, uint32_t token, uint32_t *cls);

static int32_t resolve_container(const struct resolution *x, const struct ae_record *from, uint32_t token, uint32_t *cls,
                                 int *own)
{
    *own = OWN_BORROWED;
    *cls = typeNull;
    if (!from || from->type == typeNull) {
        ae_store_null(token);
        return noErr;
    }
    if (from->type == typeObjectSpecifier && from->kind == AE_RECORD) {
        *own = OWN_TOKEN;
        return resolve_object(x, from, token, cls);
    }
    if (from->type == typeObjectBeingExamined && x->examined) {
        move_desc(token, x->examined);
        *cls = x->examined_class;
        return noErr;
    }
    if (from->type == typeToken && from->kind == AE_DATA && from->size >= 12) {
        uint32_t words[3];
        memcpy(words, from->data, 12);
        gw32(token, words[0]);
        gw32(token + 4, words[1]);
        *cls = words[2];
        return noErr;
    }
    return errAENotAnObjSpec;
}

static struct ae_record *boundary(const struct ae_record *spec, uint32_t container, uint32_t cclass)
{
    struct ae_record *copy = ae_copy(spec);
    const struct ae_record *from = ae_key(copy, keyAEContainer);
    if (copy->kind == AE_RECORD && from && from->type == typeCurrentContainer) {
        uint32_t words[3] = {gr32(container), gr32(container + 4), cclass};
        ae_put_key(copy, keyAEContainer, ae_new_data(typeToken, words, 12));
    }
    return copy;
}

static struct ae_record *range_with_tokens(const struct ae_record *range, uint32_t container, uint32_t cclass)
{
    if (!range) return NULL;
    struct ae_record *copy = ae_copy(range);
    if (copy->kind != AE_RECORD) return copy;
    const uint32_t keys[2] = {keyAERangeStart, keyAERangeStop};
    for (int k = 0; k < 2; ++k) {
        const struct ae_record *end = ae_key(copy, keys[k]);
        if (end) ae_put_key(copy, keys[k], boundary(end, container, cclass));
    }
    return copy;
}

static int32_t operand(const struct resolution *x, const struct ae_record *o, uint32_t d, int *own)
{
    uint32_t cls;
    *own = OWN_COPY;
    if (o && o->type == typeObjectSpecifier && o->kind == AE_RECORD) {
        *own = OWN_TOKEN;
        return resolve_object(x, o, d, &cls);
    }
    if (o && o->type == typeObjectBeingExamined && x->examined) {
        *own = OWN_BORROWED;
        move_desc(d, x->examined);
        return noErr;
    }
    ae_store(d, o ? ae_copy(o) : NULL);
    return noErr;
}

static void release(uint32_t d, int own)
{
    if (own == OWN_TOKEN) dispose_token(d);
    else if (own == OWN_COPY) ae_dispose(d);
    gfree(d);
}

static int32_t evaluate(const struct resolution *x, const struct ae_record *test, int *match)
{
    uint32_t op = 0;
    *match = 0;
    if (!test || test->kind != AE_RECORD) return errAEBadTestKey;
    if (test->type == typeCompDescriptor) {
        uint32_t compare = s32_ae_special(keyAECompareProc);
        if (!key_code(test, keyAECompOperator, typeEnumerated, &op)) return errAEBadTestKey;
        if (!compare) return errAEEventNotHandled;
        uint32_t d1 = gdesc(), d2 = gdesc();
        int own1 = OWN_COPY, own2 = OWN_COPY;
        int32_t err = operand(x, ae_key(test, keyAEObject1), d1, &own1);
        if (!err) err = operand(x, ae_key(test, keyAEObject2), d2, &own2);
        if (!err) {
            uint32_t result = gcalloc(1, 2);
            uint32_t args[4] = {op, d1, d2, result};
            err = (int16_t)cpu_call(compare, args, 4);
            *match = gr8(result) != 0;
            gfree(result);
        }
        release(d1, own1);
        release(d2, own2);
        return err;
    }
    if (test->type != typeLogicalDescriptor) return errAEBadTestKey;
    if (!key_code(test, keyAELogicalOperator, typeEnumerated, &op)) return errAEBadTestKey;
    const struct ae_record *terms = ae_key(test, keyAELogicalTerms);
    int single = !terms || terms->kind != AE_LIST;
    uint32_t count = single ? (terms ? 1 : 0) : terms->count;
    if (op == kAENOT) {
        if (count != 1) return errAEWrongNumberArgs;
        int32_t err = evaluate(x, single ? terms : terms->items[0].value, match);
        *match = !*match;
        return err;
    }
    if (op != kAEAND && op != kAEOR) return errAENoSuchLogical;
    *match = op == kAEAND;
    for (uint32_t k = 0; k < count; ++k) {
        int m = 0;
        int32_t err = evaluate(x, single ? terms : terms->items[k].value, &m);
        if (err) return err;
        if (op == kAEAND && !m) {
            *match = 0;
            break;
        }
        if (op == kAEOR && m) {
            *match = 1;
            break;
        }
    }
    return noErr;
}

static int32_t resolve_test(const struct resolution *x, uint32_t want, uint32_t container, uint32_t cclass,
                            uint32_t seld, uint32_t token)
{
    struct ae_record *test = s32_ae_desc_record(seld);
    int32_t err;
    if (x->flags & kAEIDoWhose) {
        struct ae_record *whose = ae_new_list(1);
        whose->type = typeWhoseDescriptor;
        uint32_t all = kAEAll;
        ae_put_key(whose, keyAEIndex, ae_new_data(typeAbsoluteOrdinal, &all, 4));
        ae_put_key(whose, keyAETest, test ? ae_copy(test) : ae_new_data(typeNull, NULL, 0));
        uint32_t wd = gdesc();
        ae_store(wd, whose);
        err = call_accessor(want, container, cclass, formWhose, wd, token);
        gdesc_free(wd);
        if (err != errAEEventNotHandled) return err;
        ae_store_null(token);
    }
    uint32_t count_proc = s32_ae_special(keyAECountProc);
    if (!count_proc) return errAEEventNotHandled;
    uint32_t cell = gcalloc(1, 4);
    uint32_t cargs[4] = {want, cclass, container, cell};
    err = (int16_t)cpu_call(count_proc, cargs, 4);
    int32_t n = (int32_t)gr32(cell);
    gfree(cell);
    if (err) return err;
    if (n < 0) return errAENegativeCount;
    uint32_t mark_token = s32_ae_special(keyAEMarkTokenProc), mark = s32_ae_special(keyAEMarkProc);
    int marking = (x->flags & kAEIDoMarking) && mark_token && mark;
    uint32_t result = gdesc();
    if (marking) {
        uint32_t margs[3] = {container, cclass, result};
        err = (int16_t)cpu_call(mark_token, margs, 3);
        if (err) {
            gdesc_free(result);
            return err;
        }
    } else {
        ae_store(result, ae_new_list(0));
    }
    int32_t marks = 0;
    for (int32_t i = 1; i <= n && !err; ++i) {
        uint32_t index = gdesc(), element = gdesc();
        ae_store(index, ae_new_data(typeSInt32, &i, 4));
        err = call_accessor(want, container, cclass, formAbsolutePosition, index, element);
        gdesc_free(index);
        if (err) {
            gfree(element);
            break;
        }
        struct resolution inner = {x->flags, element, want};
        int match = 0;
        err = evaluate(&inner, test, &match);
        if (!err && match && marking) {
            uint32_t args[3] = {element, result, (uint32_t)++marks};
            err = (int16_t)cpu_call(mark, args, 3);
            gfree(element);
        } else if (!err && match) {
            ae_put_nth(s32_ae_desc_record(result), 0, item_of(element));
            gdesc_free(element);
        } else {
            dispose_token(element);
            gfree(element);
        }
    }
    uint32_t adjust = s32_ae_special(keyAEAdjustMarksProc);
    if (!err && marking && adjust) {
        uint32_t args[3] = {1, (uint32_t)marks, result};
        err = (int16_t)cpu_call(adjust, args, 3);
    }
    if (err) {
        if (marking) dispose_token(result);
        gdesc_free(result);
        return err;
    }
    move_desc(token, result);
    gfree(result);
    return noErr;
}

static int32_t resolve_object(const struct resolution *x, const struct ae_record *spec, uint32_t token, uint32_t *cls)
{
    uint32_t want = 0, form = 0, cclass = typeNull;
    if (!key_code(spec, keyAEDesiredClass, typeType, &want) || !key_code(spec, keyAEKeyForm, typeEnumerated, &form))
        return errAENotAnObjSpec;
    const struct ae_record *seld = ae_key(spec, keyAEKeyData);
    uint32_t container = gdesc();
    int own;
    int32_t err = resolve_container(x, ae_key(spec, keyAEContainer), container, &cclass, &own);
    if (err) {
        gfree(container);
        return err;
    }
    uint32_t sd = gdesc();
    ae_store(sd, form == formRange ? range_with_tokens(seld, container, cclass) : seld ? ae_copy(seld) : NULL);
    ae_store_null(token);
    if (form == formTest) err = resolve_test(x, want, container, cclass, sd, token);
    else err = call_accessor(want, container, cclass, form, sd, token);
    gdesc_free(sd);
    release(container, own == OWN_TOKEN ? OWN_TOKEN : OWN_BORROWED);
    if (!err) *cls = want;
    return err;
}

BRIDGE(b_AEResolve)
{
    uint32_t spec = A(c, 0), token = A(c, 2);
    if (!spec || !token) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = s32_ae_desc_record(spec);
    ae_store_null(token);
    if (!r || gr32(spec) != typeObjectSpecifier || r->kind != AE_RECORD) {
        R32(c, (uint32_t)errAENotAnObjSpec);
        return;
    }
    struct resolution x = {(int16_t)A(c, 1), 0, 0};
    uint32_t t = gdesc(), cls = 0;
    int32_t err = resolve_object(&x, r, t, &cls);
    if (!err) move_desc(token, t);
    gfree(t);
    R32(c, (uint32_t)err);
}

static struct ae_record *keyed(uint32_t type)
{
    struct ae_record *r = ae_new_list(1);
    r->type = type;
    return r;
}

BRIDGE(b_CreateObjSpecifier)
{
    uint32_t want = A(c, 0), container = A(c, 1), form = A(c, 2), data = A(c, 3), out = A(c, 5);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = keyed(typeObjectSpecifier);
    ae_put_key(r, keyAEDesiredClass, ae_new_data(typeType, &want, 4));
    if (container) ae_put_key(r, keyAEContainer, item_of(container));
    ae_put_key(r, keyAEKeyForm, ae_new_data(typeEnumerated, &form, 4));
    ae_put_key(r, keyAEKeyData, item_of(data));
    if ((uint8_t)A(c, 4) && data) ae_dispose(data);
    ae_store(out, r);
    R32(c, noErr);
}

BRIDGE(b_CreateRangeDescriptor)
{
    uint32_t out = A(c, 3);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = keyed(typeRangeDescriptor);
    ae_put_key(r, keyAERangeStart, item_of(A(c, 0)));
    ae_put_key(r, keyAERangeStop, item_of(A(c, 1)));
    if ((uint8_t)A(c, 2)) {
        if (A(c, 0)) ae_dispose(A(c, 0));
        if (A(c, 1)) ae_dispose(A(c, 1));
    }
    ae_store(out, r);
    R32(c, noErr);
}

BRIDGE(b_CreateCompDescriptor)
{
    uint32_t op = A(c, 0), out = A(c, 4);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = keyed(typeCompDescriptor);
    ae_put_key(r, keyAECompOperator, ae_new_data(typeEnumerated, &op, 4));
    ae_put_key(r, keyAEObject1, item_of(A(c, 1)));
    ae_put_key(r, keyAEObject2, item_of(A(c, 2)));
    if ((uint8_t)A(c, 3)) {
        if (A(c, 1)) ae_dispose(A(c, 1));
        if (A(c, 2)) ae_dispose(A(c, 2));
    }
    ae_store(out, r);
    R32(c, noErr);
}

BRIDGE(b_CreateLogicalDescriptor)
{
    uint32_t op = A(c, 1), out = A(c, 3);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct ae_record *r = keyed(typeLogicalDescriptor);
    ae_put_key(r, keyAELogicalTerms, item_of(A(c, 0)));
    ae_put_key(r, keyAELogicalOperator, ae_new_data(typeEnumerated, &op, 4));
    if ((uint8_t)A(c, 2) && A(c, 0)) ae_dispose(A(c, 0));
    ae_store(out, r);
    R32(c, noErr);
}

BRIDGE(b_CreateOffsetDescriptor)
{
    int32_t offset = (int32_t)A(c, 0);
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    ae_store(A(c, 1), ae_new_data(typeSInt32, &offset, 4));
    R32(c, noErr);
}

BRIDGE(b_AEPutArray)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    uint32_t type = A(c, 1), p = A(c, 2), item_type = A(c, 3), item_size = A(c, 4);
    int32_t count = (int32_t)A(c, 5);
    if (!list || list->kind == AE_DATA) {
        R32(c, (uint32_t)errAEWrongDataType);
        return;
    }
    if (type == kAEKeyDescArray && list->kind == AE_LIST) {
        R32(c, (uint32_t)errAENotAEDesc);
        return;
    }
    if (count > 0 && !p) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err = noErr;
    for (int32_t k = 0; k < count && !err; ++k) {
        struct ae_record *v = NULL;
        uint32_t key = 0;
        switch (type) {
        case kAEDataArray:
        case kAEPackedArray:
            v = ae_new_data(item_type, g2h(p + (uint32_t)k * item_size), item_size);
            break;
        case kAEHandleArray: {
            uint32_t h = gr32(p + 4u * (uint32_t)k), master = h ? gr32(h) : 0;
            uint32_t size = h ? s32_handle_size(h) : 0;
            v = ae_new_data(item_type, master ? g2h(master) : NULL, master ? size : 0);
            break;
        }
        case kAEDescArray:
            v = item_of(p + 8u * (uint32_t)k);
            break;
        case kAEKeyDescArray:
            key = gr32(p + 12u * (uint32_t)k);
            v = item_of(p + 12u * (uint32_t)k + 4);
            break;
        default:
            R32(c, noErr);
            return;
        }
        if (list->kind == AE_LIST) {
            err = ae_put_nth(list, 0, v);
        } else if (type == kAEKeyDescArray) {
            err = ae_put_key(list, key, v);
        } else {
            ae_free_value(v);
            err = errAEWrongDataType;
        }
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_AEGetArray)
{
    struct ae_record *list = s32_ae_desc_record(A(c, 0));
    uint32_t type = A(c, 1), p = A(c, 2), max = (int32_t)A(c, 3) > 0 ? A(c, 3) : 0;
    if (!list || list->kind == AE_DATA || (type == kAEKeyDescArray && list->kind == AE_LIST)) {
        R32(c, (uint32_t)errAEWrongDataType);
        return;
    }
    uint32_t n = 0, item_type = 0, item_size = 0;
    int32_t err = noErr;
    if (type == kAEDataArray || type == kAEPackedArray || type == kAEHandleArray) {
        const struct ae_record *first = list->count ? list->items[0].value : NULL;
        item_type = first ? first->type : 0;
        item_size = first && first->kind == AE_DATA ? first->size : 0;
    }
    for (uint32_t k = 0; k < list->count && !err; ++k) {
        const struct ae_record *v = list->items[k].value;
        if (type == kAEDataArray || type == kAEPackedArray) {
            if (v->kind != AE_DATA || v->type != item_type || v->size != item_size) {
                err = errAEWrongDataType;
                break;
            }
            if ((k + 1) * item_size > max) break;
            if (item_size) memcpy(g2h(p + k * item_size), v->data, item_size);
        } else if (type == kAEHandleArray) {
            if (v->kind != AE_DATA || v->type != item_type) {
                err = errAEWrongDataType;
                break;
            }
            if ((k + 1) * 4 > max) break;
            uint32_t h = s32_handle_new(v->size, 0);
            if (v->size) memcpy(g2h(gr32(h)), v->data, v->size);
            gw32(p + 4 * k, h);
        } else if (type == kAEDescArray || type == kAEKeyDescArray) {
            uint32_t width = type == kAEDescArray ? 8 : 12;
            if ((k + 1) * width > max) break;
            uint32_t at = p + k * width;
            if (type == kAEKeyDescArray) {
                gw32(at, list->items[k].key);
                at += 4;
            }
            ae_store(at, ae_copy(v));
        } else {
            err = paramErr;
            break;
        }
        ++n;
    }
    if (type == kAEDataArray || type == kAEPackedArray || type == kAEHandleArray) {
        if (A(c, 4)) gw32(A(c, 4), item_type);
        if (A(c, 5) && type != kAEHandleArray) gw32(A(c, 5), item_size);
    }
    if (A(c, 6)) gw32(A(c, 6), n);
    R32(c, (uint32_t)err);
}

BRIDGE(b_AEGetDescDataRange)
{
    struct ae_record *r = s32_ae_desc_record(A(c, 0));
    int32_t offset = (int32_t)A(c, 2), length = (int32_t)A(c, 3);
    uint32_t size = r && r->kind == AE_DATA ? r->size : 0;
    if (!A(c, 0) || (length > 0 && !A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (offset < 0 || length < 0 || (uint64_t)offset + (uint64_t)length > size) {
        R32(c, (uint32_t)errAEBufferTooSmall);
        return;
    }
    if (length) memcpy(AP(c, 1), r->data + offset, (size_t)length);
    R32(c, noErr);
}

BRIDGE(b_AECreateDescFromExternalPtr)
{
    uint32_t type = A(c, 0), data = A(c, 1), proc = A(c, 3), refcon = A(c, 4), out = A(c, 5);
    int32_t size = (int32_t)A(c, 2);
    if (!out || (size > 0 && !data) || size < 0) {
        if (out) ae_store_null(out);
        R32(c, (uint32_t)paramErr);
        return;
    }
    ae_store(out, ae_new_data(type, AP(c, 1), (uint32_t)size));
    if (proc) {
        uint32_t args[3] = {data, (uint32_t)size, refcon};
        cpu_call(proc, args, 3);
    }
    R32(c, noErr);
}

struct frame {
    struct ae_record *container;
    uint32_t key;
    int keyed;
};

struct stream {
    uint32_t magic;
    struct ae_record *root;
    int event;
    struct frame stack[64];
    int depth;
    struct ae_record *open;
    uint32_t open_key;
    int open_keyed;
    uint32_t key;
    int keyed;
};

enum { STREAM_MAGIC = 0x41457374 };

static struct stream *stream_of(uint32_t ref)
{
    struct stream *s = ref && handle_is(ref) ? handle_host(ref) : NULL;
    return s && s->magic == STREAM_MAGIC ? s : NULL;
}

static int32_t stream_add(struct stream *s, struct ae_record *v, uint32_t key, int has_key)
{
    if (s->depth) {
        struct ae_record *top = s->stack[s->depth - 1].container;
        if (top->kind == AE_LIST) return ae_put_nth(top, 0, v);
        if (!has_key) {
            ae_free_value(v);
            return errAEStreamBadNesting;
        }
        return ae_put_key(top, key, v);
    }
    if (s->event) {
        if (!has_key) {
            ae_free_value(v);
            return errAEStreamBadNesting;
        }
        return ae_put_key(s->root, key, v);
    }
    if (!s->root) s->root = v;
    else ae_free_value(v);
    return noErr;
}

static int32_t stream_add_pending(struct stream *s, struct ae_record *v)
{
    int32_t err = stream_add(s, v, s->key, s->keyed);
    s->keyed = 0;
    return err;
}

static uint32_t stream_new(struct ae_record *root, int event)
{
    struct stream *s = calloc(1, sizeof(*s));
    s->magic = STREAM_MAGIC;
    s->root = root;
    s->event = event;
    return handle_for_opaque(s);
}

BRIDGE(b_AEStreamOpen) { R32(c, stream_new(NULL, 0)); }

BRIDGE(b_AEStreamCreateEvent)
{
    struct ae_record *e = ae_new_list(1);
    e->kind = AE_EVENT;
    e->type = typeAppleEvent;
    e->cls = A(c, 0);
    e->id = A(c, 1);
    int16_t return_id = (int16_t)A(c, 5);
    e->return_id = return_id == kAutoGenerateReturnID ? ae_next_return_id() : return_id;
    e->transaction = (int32_t)A(c, 6);
    int32_t size = (int32_t)A(c, 4);
    if (A(c, 2) != typeNull || size > 0) ae_set_attribute(e, keyAddressAttr, ae_new_data(A(c, 2), AP(c, 3), size > 0 ? (uint32_t)size : 0));
    R32(c, stream_new(e, 1));
}

BRIDGE(b_AEStreamOpenEvent)
{
    uint32_t desc = A(c, 0);
    struct ae_record *e = s32_ae_desc_record(desc);
    if (!e || e->kind != AE_EVENT) {
        R32(c, 0);
        return;
    }
    carbon_ae_forget(e->handle);
    gw32(desc, typeNull);
    gw32(desc + 4, 0);
    R32(c, stream_new(e, 1));
}

static void stream_free(struct stream *s, uint32_t ref)
{
    for (int k = 0; k < s->depth; ++k) ae_free_value(s->stack[k].container);
    ae_free_value(s->open);
    ae_free_value(s->root);
    s->magic = 0;
    handle_drop(ref);
    free(s);
}

BRIDGE(b_AEStreamClose)
{
    struct stream *s = stream_of(A(c, 0));
    uint32_t out = A(c, 1);
    if (!s) {
        if (out) ae_store_null(out);
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (s->open) {
        struct ae_record *v = s->open;
        s->open = NULL;
        stream_add(s, v, s->open_key, s->open_keyed);
    }
    while (s->depth) {
        struct frame f = s->stack[--s->depth];
        stream_add(s, f.container, f.key, f.keyed);
    }
    struct ae_record *root = s->root;
    s->root = NULL;
    stream_free(s, A(c, 0));
    if (!root) {
        if (out) ae_store_null(out);
        R32(c, (uint32_t)errAEStreamBadNesting);
        return;
    }
    if (out) ae_store(out, root);
    else ae_free_value(root);
    R32(c, noErr);
}

static int32_t open_desc(struct stream *s, uint32_t type, uint32_t key, int keyed)
{
    if (s->open) return errAEStreamBadNesting;
    s->open = ae_new_data(type, NULL, 0);
    s->open_key = key;
    s->open_keyed = keyed;
    s->keyed = 0;
    return noErr;
}

BRIDGE(b_AEStreamOpenDesc)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)open_desc(s, A(c, 1), s->key, s->keyed) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamOpenKeyDesc)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)open_desc(s, A(c, 2), A(c, 1), 1) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamWriteData)
{
    struct stream *s = stream_of(A(c, 0));
    int32_t n = (int32_t)A(c, 2);
    if (!s || (n > 0 && !A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!s->open) {
        R32(c, (uint32_t)errAEStreamBadNesting);
        return;
    }
    if (n > 0) {
        s->open->data = realloc(s->open->data, s->open->size + (uint32_t)n);
        memcpy(s->open->data + s->open->size, AP(c, 1), (size_t)n);
        s->open->size += (uint32_t)n;
    }
    R32(c, noErr);
}

BRIDGE(b_AEStreamCloseDesc)
{
    struct stream *s = stream_of(A(c, 0));
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!s->open) {
        R32(c, (uint32_t)errAEStreamBadNesting);
        return;
    }
    struct ae_record *v = s->open;
    s->open = NULL;
    R32(c, (uint32_t)stream_add(s, v, s->open_key, s->open_keyed));
}

static int32_t write_desc(struct stream *s, struct ae_record *v)
{
    if (s->open) {
        ae_free_value(v);
        return errAEStreamBadNesting;
    }
    return stream_add_pending(s, v);
}

BRIDGE(b_AEStreamWriteDesc)
{
    struct stream *s = stream_of(A(c, 0));
    int32_t n = (int32_t)A(c, 3);
    if (!s || (n > 0 && !A(c, 2))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)write_desc(s, ae_new_data(A(c, 1), AP(c, 2), n > 0 ? (uint32_t)n : 0)));
}

BRIDGE(b_AEStreamWriteKeyDesc)
{
    struct stream *s = stream_of(A(c, 0));
    int32_t n = (int32_t)A(c, 4);
    if (!s || (n > 0 && !A(c, 3))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    s->key = A(c, 1);
    s->keyed = 1;
    R32(c, (uint32_t)write_desc(s, ae_new_data(A(c, 2), AP(c, 3), n > 0 ? (uint32_t)n : 0)));
}

BRIDGE(b_AEStreamWriteAEDesc)
{
    struct stream *s = stream_of(A(c, 0));
    if (!s || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)write_desc(s, item_of(A(c, 1))));
}

BRIDGE(b_AEStreamWriteKey)
{
    struct stream *s = stream_of(A(c, 0));
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    s->key = A(c, 1);
    s->keyed = 1;
    R32(c, noErr);
}

static int32_t push(struct stream *s, struct ae_record *container)
{
    if (s->open || s->depth == 64) {
        ae_free_value(container);
        return errAEStreamBadNesting;
    }
    s->stack[s->depth++] = (struct frame){container, s->key, s->keyed};
    s->keyed = 0;
    return noErr;
}

static int32_t pop(struct stream *s, int kind)
{
    if (s->open || !s->depth || s->stack[s->depth - 1].container->kind != kind) return errAEStreamBadNesting;
    struct frame f = s->stack[--s->depth];
    return stream_add(s, f.container, f.key, f.keyed);
}

BRIDGE(b_AEStreamOpenList)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)push(s, ae_new_list(0)) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamCloseList)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)pop(s, AE_LIST) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamOpenRecord)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)push(s, keyed(A(c, 1))) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamSetRecordType)
{
    struct stream *s = stream_of(A(c, 0));
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!s->depth || s->stack[s->depth - 1].container->kind != AE_RECORD) {
        R32(c, (uint32_t)errAEStreamBadNesting);
        return;
    }
    s->stack[s->depth - 1].container->type = A(c, 1);
    R32(c, noErr);
}

BRIDGE(b_AEStreamCloseRecord)
{
    struct stream *s = stream_of(A(c, 0));
    R32(c, s ? (uint32_t)pop(s, AE_RECORD) : (uint32_t)paramErr);
}

BRIDGE(b_AEStreamOptionalParam)
{
    struct stream *s = stream_of(A(c, 0));
    uint32_t key = A(c, 1);
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!s->event) {
        R32(c, (uint32_t)errAEStreamBadNesting);
        return;
    }
    struct ae_record *list = NULL;
    for (uint32_t k = 0; k < s->root->nattrs; ++k)
        if (s->root->attrs[k].key == keyOptionalKeywordAttr) list = s->root->attrs[k].value;
    if (!list || list->kind != AE_LIST) {
        list = ae_new_list(0);
        ae_set_attribute(s->root, keyOptionalKeywordAttr, list);
    }
    R32(c, (uint32_t)ae_put_nth(list, 0, ae_new_data(typeKeyword, &key, 4)));
}

static const struct bridge_def defs[] = {
    BFN("_AEInstallCoercionHandler", b_AEInstallCoercionHandler),
    BFN("_AEGetCoercionHandler", b_AEGetCoercionHandler),
    BFN("_AERemoveCoercionHandler", b_AERemoveCoercionHandler),
    BFN("_AEInstallSpecialHandler", b_AEInstallSpecialHandler),
    BFN("_AEGetSpecialHandler", b_AEGetSpecialHandler),
    BFN("_AERemoveSpecialHandler", b_AERemoveSpecialHandler),
    BFN("_AESetObjectCallbacks", b_AESetObjectCallbacks),
    BFN("_AEGetEventHandler", b_AEGetEventHandler),
    BFN("_AEManagerInfo", b_AEManagerInfo),
    BFN("_AEInstallObjectAccessor", b_AEInstallObjectAccessor),
    BFN("_AEGetObjectAccessor", b_AEGetObjectAccessor),
    BFN("_AERemoveObjectAccessor", b_AERemoveObjectAccessor),
    BFN("_AECallObjectAccessor", b_AECallObjectAccessor),
    BFN("_AEDisposeToken", b_AEDisposeToken),
    BFN("_AEResolve", b_AEResolve),
    BFN("_CreateObjSpecifier", b_CreateObjSpecifier),
    BFN("_CreateRangeDescriptor", b_CreateRangeDescriptor),
    BFN("_CreateCompDescriptor", b_CreateCompDescriptor),
    BFN("_CreateLogicalDescriptor", b_CreateLogicalDescriptor),
    BFN("_CreateOffsetDescriptor", b_CreateOffsetDescriptor),
    BFN("_AEPutArray", b_AEPutArray),
    BFN("_AEGetArray", b_AEGetArray),
    BFN("_AEGetDescDataRange", b_AEGetDescDataRange),
    BFN("_AECreateDescFromExternalPtr", b_AECreateDescFromExternalPtr),
    BFN("_AEStreamOpen", b_AEStreamOpen),
    BFN("_AEStreamCreateEvent", b_AEStreamCreateEvent),
    BFN("_AEStreamOpenEvent", b_AEStreamOpenEvent),
    BFN("_AEStreamClose", b_AEStreamClose),
    BFN("_AEStreamOpenDesc", b_AEStreamOpenDesc),
    BFN("_AEStreamOpenKeyDesc", b_AEStreamOpenKeyDesc),
    BFN("_AEStreamWriteData", b_AEStreamWriteData),
    BFN("_AEStreamCloseDesc", b_AEStreamCloseDesc),
    BFN("_AEStreamWriteDesc", b_AEStreamWriteDesc),
    BFN("_AEStreamWriteKeyDesc", b_AEStreamWriteKeyDesc),
    BFN("_AEStreamWriteAEDesc", b_AEStreamWriteAEDesc),
    BFN("_AEStreamWriteKey", b_AEStreamWriteKey),
    BFN("_AEStreamOpenList", b_AEStreamOpenList),
    BFN("_AEStreamCloseList", b_AEStreamCloseList),
    BFN("_AEStreamOpenRecord", b_AEStreamOpenRecord),
    BFN("_AEStreamSetRecordType", b_AEStreamSetRecordType),
    BFN("_AEStreamCloseRecord", b_AEStreamCloseRecord),
    BFN("_AEStreamOptionalParam", b_AEStreamOptionalParam),
    BFN("_InvokeAEEventHandlerUPP", bridge_upp_invoke3),
    BFN("_InvokeAECoerceDescUPP", bridge_upp_invoke4),
    BFN("_InvokeAECoercePtrUPP", bridge_upp_invoke6),
    BFN("_InvokeOSLAccessorUPP", bridge_upp_invoke7),
    BFN("_InvokeOSLAdjustMarksUPP", bridge_upp_invoke3),
    BFN("_InvokeOSLCompareUPP", bridge_upp_invoke4),
    BFN("_InvokeOSLCountUPP", bridge_upp_invoke4),
    BFN("_InvokeOSLDisposeTokenUPP", bridge_upp_invoke1),
    BFN("_InvokeOSLGetErrDescUPP", bridge_upp_invoke1),
    BFN("_InvokeOSLGetMarkTokenUPP", bridge_upp_invoke3),
    BFN("_InvokeOSLMarkUPP", bridge_upp_invoke3),
};

void ae_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
