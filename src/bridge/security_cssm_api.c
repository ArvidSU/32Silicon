#include "security_cssm.h"
#include "handles.h"
#include "../log.h"

#include <ffi/ffi.h>
#include <pthread.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { MAX_API_ARGS = 12, GUEST_FUNC_NAME_ADDR = 72, MDS_COUNT = 15 };

enum { F_ATTACH = 1, F_TYPED_RESULTS = 2 };

struct api_fn {
    const char *name;
    const char *sig;
    const struct cdesc *d[MAX_API_ARGS];
    uint8_t bundle;
    uint8_t flags;
    void (*custom)(struct gcall *c, void *fn);
};

struct arg {
    char code;
    int8_t k;
    const struct cdesc *d;
    uint32_t g, g2;
    union {
        uint32_t u32;
        uint64_t u64;
        void *p;
        CSSM_DL_DB_HANDLE dldb;
    } v;
    union {
        CSSM_HANDLE handle;
        uint64_t size;
        void *p;
        CSSM_API_MEMORY_FUNCS funcs;
        MDS_FUNCS mds;
    } cell;
};

static ffi_type *dldb_elements[] = {&ffi_type_pointer, &ffi_type_pointer, NULL};
static ffi_type dldb_type = {0, 0, FFI_TYPE_STRUCT, dldb_elements};

static void *guest_opaque(uint32_t g) { return handle_is(g) ? handle_host(g) : gp(g); }

static uint32_t opaque_out(const void *p)
{
    if (!p) return 0;
    return h_in_guest(p) ? h2g(p) : handle_for_opaque(p);
}

static int parse(const char *sig, struct arg *a)
{
    int n = 0;
    while (*sig && n < MAX_API_ARGS) {
        memset(&a[n], 0, sizeof(a[n]));
        a[n].code = *sig++;
        a[n].k = -1;
        if (*sig >= '0' && *sig <= '9') a[n].k = (int8_t)(*sig++ - '0');
        ++n;
    }
    return n;
}

struct evrec {
    uint32_t fn, ctx;
    struct evrec *next;
};

static struct evrec *evrecs;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static CSSM_RETURN event_entry(const CSSM_GUID *guid, void *context, uint32 subservice, CSSM_SERVICE_TYPE type,
                               CSSM_MODULE_EVENT event)
{
    pthread_mutex_lock(&lock);
    struct evrec *r = evrecs;
    while (r && r != context) r = r->next;
    pthread_mutex_unlock(&lock);
    if (!r) return CSSMERR_CSSM_INVALID_POINTER;
    uint32_t g = guid ? sec_dup(guid, sizeof(*guid)) : 0;
    const uint32_t args[5] = {g, r->ctx, subservice, type, event};
    CSSM_RETURN result = (CSSM_RETURN)(uint32_t)cpu_call(r->fn, args, 5);
    gfree(g);
    return result;
}

static void *event_record(uint32_t fn, uint32_t ctx)
{
    pthread_mutex_lock(&lock);
    struct evrec *r = evrecs;
    while (r && (r->fn != fn || r->ctx != ctx)) r = r->next;
    if (!r && (r = calloc(1, sizeof(*r)))) {
        r->fn = fn;
        r->ctx = ctx;
        r->next = evrecs;
        evrecs = r;
    }
    pthread_mutex_unlock(&lock);
    return r;
}

struct query_oid {
    uint32_t results;
    CSSM_DATA oid;
    struct query_oid *next;
};

static struct query_oid *query_oids;

static void remember_query(uint32_t results, const CSSM_DATA *oid)
{
    if (!results || !oid || !oid->Data) return;
    struct query_oid *q = calloc(1, sizeof(*q));
    if (!q) return;
    q->results = results;
    q->oid.Length = oid->Length;
    q->oid.Data = malloc(oid->Length ? oid->Length : 1);
    memcpy(q->oid.Data, oid->Data, oid->Length);
    pthread_mutex_lock(&lock);
    q->next = query_oids;
    query_oids = q;
    pthread_mutex_unlock(&lock);
}

static const CSSM_DATA *query_oid(uint32_t results)
{
    pthread_mutex_lock(&lock);
    struct query_oid *q = query_oids;
    while (q && q->results != results) q = q->next;
    pthread_mutex_unlock(&lock);
    return q ? &q->oid : NULL;
}

static void forget_query(uint32_t results)
{
    pthread_mutex_lock(&lock);
    struct query_oid **link = &query_oids;
    while (*link && (*link)->results != results) link = &(*link)->next;
    struct query_oid *q = *link;
    if (q) *link = q->next;
    pthread_mutex_unlock(&lock);
    if (q) {
        free(q->oid.Data);
        free(q);
    }
}

static void verify_result_out(struct conv *cv, const CSSM_TP_VERIFY_CONTEXT_RESULT *h, uint32_t g)
{
    gw32(g, h->NumberOfEvidences);
    uint32_t n = h->NumberOfEvidences;
    if (!h->Evidence || !n || n > 64) {
        gw32(g + 4, 0);
        return;
    }
    uint32_t ga = conv_guest(cv, (size_t)n * d_evidence.gsize);
    uint32_t certs = 0;
    for (uint32_t k = 0; ga && k < n; ++k) {
        const CSSM_EVIDENCE *ev = &h->Evidence[k];
        uint32_t at = ga + k * d_evidence.gsize, value = 0;
        gw32(at, ev->EvidenceForm);
        switch (ev->EvidenceForm) {
        case CSSM_EVIDENCE_FORM_APPLE_HEADER: value = cssm_out_new(cv, &d_header, ev->Evidence); break;
        case CSSM_EVIDENCE_FORM_APPLE_CERTGROUP:
            if (ev->Evidence) certs = ((const CSSM_CERTGROUP *)ev->Evidence)->NumCerts;
            value = cssm_out_new(cv, &d_certgroup, ev->Evidence);
            break;
        case CSSM_EVIDENCE_FORM_APPLE_CERT_INFO: value = cssm_out_array(cv, &d_apple_evidence_info, ev->Evidence, certs); break;
        default: gw32(at + 4, opaque_out(ev->Evidence)); continue;
        }
        gw32(at + 4, value);
        conv_release_host(cv, ev->Evidence);
    }
    gw32(g + 4, ga);
    conv_release_host(cv, h->Evidence);
}

void cssm_verify_result_out(struct conv *cv, const CSSM_TP_VERIFY_CONTEXT_RESULT *h, uint32_t g)
{
    verify_result_out(cv, h, g);
}

static int run(struct gcall *c, const struct api_fn *e, void *fn)
{
    struct arg a[MAX_API_ARGS];
    int n = parse(e->sig, a);
    unsigned w = 0;
    for (int i = 0; i < n; ++i) {
        a[i].d = e->d[i];
        a[i].g = c->args[w];
        if (a[i].code == 'q') a[i].v.u64 = AQ(c, w);
        if (a[i].code == 'q' || a[i].code == 'D') {
            a[i].g2 = c->args[w + 1];
            w += 2;
        } else ++w;
    }
    CSSM_HANDLE module = 0;
    for (int i = 0; i < n && !module; ++i)
        if (a[i].code == 'h' || a[i].code == 'D') module = cssm_handle_in(a[i].g);
    struct conv cv;
    conv_init(&cv, cssm_alloc_for(module), 0);
    ffi_type *types[MAX_API_ARGS];
    void *values[MAX_API_ARGS];
    int zero_next = 0;
    for (int i = 0; i < n; ++i) {
        struct arg *x = &a[i];
        uint32_t g = x->g;
        types[i] = &ffi_type_pointer;
        values[i] = &x->v;
        switch (x->code) {
        case 'u':
            x->v.u32 = zero_next ? 0 : g;
            zero_next = 0;
            types[i] = &ffi_type_uint32;
            break;
        case 'q': types[i] = &ffi_type_uint64; break;
        case 'z': x->v.u64 = g; types[i] = &ffi_type_uint64; break;
        case 'h': x->v.p = (void *)cssm_handle_in(g); break;
        case 'D':
            x->v.dldb.DLHandle = cssm_handle_in(g);
            x->v.dldb.DBHandle = cssm_handle_in(x->g2);
            types[i] = &dldb_type;
            break;
        case 'H':
            x->cell.handle = g ? cssm_handle_in(gr32(g)) : 0;
            x->v.p = g ? &x->cell.handle : NULL;
            break;
        case 'Z':
            x->cell.size = g ? gr32(g) : 0;
            x->v.p = g ? &x->cell.size : NULL;
            break;
        case 'p': case 's': x->v.p = gp(g); break;
        case 'v': x->v.p = guest_opaque(g); break;
        case 'V': case 'r': case 'R': case 'b': case 'B': case 'S': case 'T': case 'N':
            x->cell.p = NULL;
            x->v.p = g ? &x->cell.p : NULL;
            break;
        case 'i': case 'o': x->v.p = cssm_in(&cv, x->d, g); break;
        case 'e': x->v.p = cssm_in(&cv, &d_verify_result, g); break;
        case 'a': case 'A': x->v.p = cssm_in_array(&cv, x->d, g, x->k >= 0 ? a[x->k].g : 0); break;
        case 'U': {
            void *host = bundle_find(g, BK_RECORD);
            x->v.p = host ? host : cssm_in(&cv, &d_unique_record, g);
            break;
        }
        case 'm': x->v.p = (void *)cssm_memory_in(g, NULL); break;
        case 'M': x->v.p = g ? &x->cell.funcs : NULL; break;
        case 'F': x->v.p = g ? &x->cell.mds : NULL; break;
        case 't':
            for (uint32_t k = 0; g && i + 1 < n && k < a[i + 1].g && k < 4096; ++k) gw32(g + k * GUEST_FUNC_NAME_ADDR + 68, 0);
            x->v.p = NULL;
            zero_next = 1;
            break;
        case 'f': x->v.p = g ? (void *)event_entry : NULL; break;
        case 'x': x->v.p = i > 0 && a[i - 1].g ? event_record(a[i - 1].g, g) : gp(g); break;
        default: x->v.p = gp(g); break;
        }
    }
    ffi_cif cif;
    ffi_sarg result = CSSMERR_CSSM_INTERNAL_ERROR;
    if (ffi_prep_cif(&cif, FFI_DEFAULT_ABI, (unsigned)n, &ffi_type_sint32, types) == FFI_OK)
        ffi_call(&cif, FFI_FN(fn), &result, values);
    CSSM_RETURN rc = (CSSM_RETURN)result;
    for (int i = 0; i < n; ++i) {
        struct arg *x = &a[i];
        uint32_t g = x->g;
        if (!g) continue;
        switch (x->code) {
        case 'Z': gw32(g, x->cell.size > UINT32_MAX ? UINT32_MAX : (uint32_t)x->cell.size); break;
        case 'o': cssm_out_into(&cv, x->d, x->v.p, g); break;
        case 'e': verify_result_out(&cv, x->v.p, g); break;
        case 'A':
            for (uint32_t k = 0; x->v.p && x->k >= 0 && k < a[x->k].g; ++k)
                cssm_out_into(&cv, x->d, (uint8_t *)x->v.p + (size_t)k * x->d->hsize, g + k * x->d->gsize);
            break;
        default: break;
        }
    }
    if (rc == CSSM_OK) {
        const CSSM_DATA *typed_oid = NULL;
        for (int i = 0; i < n; ++i) {
            struct arg *x = &a[i];
            uint32_t g = x->g;
            if (!g) continue;
            switch (x->code) {
            case 'H': gw32(g, cssm_handle_out(x->cell.handle)); break;
            case 'V': gw32(g, opaque_out(x->cell.p)); break;
            case 'r':
                gw32(g, cssm_out_new(&cv, x->d, x->cell.p));
                conv_release_host(&cv, x->cell.p);
                break;
            case 'R': {
                uint32_t count = x->k >= 0 && a[x->k].g ? gr32(a[x->k].g) : 0;
                gw32(g, cssm_out_array(&cv, x->d, x->cell.p, count));
                conv_release_host(&cv, x->cell.p);
                break;
            }
            case 'b': case 'B': {
                struct conv keep;
                conv_init(&keep, NULL, 1);
                uint32_t count = x->code == 'B' && x->k >= 0 && a[x->k].g ? gr32(a[x->k].g) : 1;
                uint32_t top = x->code == 'B' ? cssm_out_array(&keep, x->d, x->cell.p, count) : cssm_out_new(&keep, x->d, x->cell.p);
                if (top) bundle_publish(&keep, top, e->bundle, x->cell.p, count);
                gw32(g, top);
                conv_done(&keep);
                break;
            }
            case 'T': case 'N': {
                if (x->code == 'T') typed_oid = x->k >= 0 ? cssm_in(&cv, &d_data, a[x->k].g) : NULL;
                else typed_oid = x->k >= 0 ? query_oid(a[x->k].g) : NULL;
                const CSSM_DATA *value = x->cell.p;
                if (!value) {
                    gw32(g, 0);
                    break;
                }
                struct conv keep;
                conv_init(&keep, NULL, 1);
                uint32_t top = conv_guest(&keep, d_data.gsize);
                cssm_typed_out(&keep, cssm_cl_value_desc(typed_oid), value, top);
                bundle_publish(&keep, top, BK_VALUE, x->cell.p, 0);
                gw32(g, top);
                conv_done(&keep);
                break;
            }
            case 'S': {
                const char *s = x->cell.p;
                gw32(g, s ? cssm_leaf_out(&cv, s, strlen(s) + 1) : 0);
                break;
            }
            case 'M': cssm_memory_out(&x->cell.funcs, g); break;
            default: break;
            }
        }
        if (e->flags & F_TYPED_RESULTS) {
            for (int i = 0; i < n; ++i)
                if (a[i].code == 'H' && a[i].g && typed_oid) remember_query(gr32(a[i].g), typed_oid);
        }
        if (e->flags & F_ATTACH)
            for (int i = 0; i < n; ++i)
                if (a[i].code == 'H') cssm_remember_module(a[i].cell.handle, a[2].v.p);
    }
    conv_done(&cv);
    R32(c, (uint32_t)rc);
    return rc;
}

static CSSM_RETURN free_bundle(uint32_t g, int kind, CSSM_RETURN (*call)(void *host, void *data), void *data)
{
    struct bundle *b = bundle_take(g, kind);
    if (!b) return CSSM_OK;
    CSSM_RETURN rc = call(bundle_host(b), data);
    bundle_destroy(b);
    return rc;
}

struct free_call {
    void *fn;
    CSSM_HANDLE handle;
    CSSM_DL_DB_HANDLE dldb;
    uint32_t count;
    const CSSM_DATA *oid;
};

static CSSM_RETURN call_free_context(void *host, void *data)
{
    return ((CSSM_RETURN(*)(CSSM_CONTEXT_PTR))((struct free_call *)data)->fn)(host);
}

static void c_FreeContext(struct gcall *c, void *fn)
{
    struct free_call f = {fn, 0, {0, 0}, 0, NULL};
    if (!A(c, 0)) {
        R32(c, (uint32_t)((CSSM_RETURN(*)(CSSM_CONTEXT_PTR))fn)(NULL));
        return;
    }
    struct bundle *b = bundle_take(A(c, 0), BK_CONTEXT);
    if (!b) {
        R32(c, (uint32_t)CSSMERR_CSSM_INVALID_POINTER);
        return;
    }
    CSSM_RETURN rc = call_free_context(bundle_host(b), &f);
    bundle_destroy(b);
    R32(c, (uint32_t)rc);
}

static void c_GetContextAttribute(struct gcall *c, void *fn)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    uint32_t g = A(c, 0);
    CSSM_CONTEXT *host = bundle_find(g, BK_CONTEXT);
    if (!host) host = cssm_in(&cv, &d_context, g);
    CSSM_CONTEXT_ATTRIBUTE_PTR attr = NULL;
    CSSM_RETURN rc = ((CSSM_RETURN(*)(const CSSM_CONTEXT *, uint32, CSSM_CONTEXT_ATTRIBUTE_PTR *))fn)(host, A(c, 1),
                                                                                                     A(c, 2) ? &attr : NULL);
    if (rc == CSSM_OK && A(c, 2)) {
        uint32_t out = 0;
        if (attr && host && host->ContextAttributes && attr >= host->ContextAttributes &&
            attr < host->ContextAttributes + host->NumberOfAttributes) {
            uint32_t array = gr32(g + d_context.f[3].goff);
            if (array) out = array + (uint32_t)(attr - host->ContextAttributes) * d_context_attribute.gsize;
        }
        gw32(A(c, 2), out);
    }
    conv_done(&cv);
    R32(c, (uint32_t)rc);
}

static CSSM_RETURN call_free_fields(void *host, void *data)
{
    struct free_call *f = data;
    CSSM_FIELD_PTR fields = host;
    return ((CSSM_RETURN(*)(CSSM_CL_HANDLE, uint32, CSSM_FIELD_PTR *))f->fn)(f->handle, f->count, &fields);
}

static void c_FreeFields(struct gcall *c, void *fn)
{
    uint32_t array = A(c, 2) ? gr32(A(c, 2)) : 0;
    struct free_call f = {fn, cssm_handle_in(A(c, 0)), {0, 0}, A(c, 1), NULL};
    CSSM_RETURN rc = free_bundle(array, BK_FIELDS, call_free_fields, &f);
    if (rc == CSSM_OK && A(c, 2)) gw32(A(c, 2), 0);
    R32(c, (uint32_t)rc);
}

static CSSM_RETURN call_free_value(void *host, void *data)
{
    struct free_call *f = data;
    return ((CSSM_RETURN(*)(CSSM_CL_HANDLE, const CSSM_OID *, CSSM_DATA_PTR))f->fn)(f->handle, f->oid, host);
}

static void c_FreeFieldValue(struct gcall *c, void *fn)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    struct free_call f = {fn, cssm_handle_in(A(c, 0)), {0, 0}, 0, cssm_in(&cv, &d_data, A(c, 1))};
    CSSM_RETURN rc = free_bundle(A(c, 2), BK_VALUE, call_free_value, &f);
    conv_done(&cv);
    R32(c, (uint32_t)rc);
}

static CSSM_RETURN call_free_names(void *host, void *data)
{
    struct free_call *f = data;
    return ((CSSM_RETURN(*)(CSSM_DL_HANDLE, CSSM_NAME_LIST_PTR))f->fn)(f->handle, host);
}

static void c_FreeNameList(struct gcall *c, void *fn)
{
    struct free_call f = {fn, cssm_handle_in(A(c, 0)), {0, 0}, 0, NULL};
    R32(c, (uint32_t)free_bundle(A(c, 1), BK_NAMES, call_free_names, &f));
}

static CSSM_RETURN call_free_record(void *host, void *data)
{
    struct free_call *f = data;
    return ((CSSM_RETURN(*)(CSSM_DL_DB_HANDLE, CSSM_DB_UNIQUE_RECORD_PTR))f->fn)(f->dldb, host);
}

static void c_FreeUniqueRecord(struct gcall *c, void *fn)
{
    struct free_call f = {fn, 0, {cssm_handle_in(A(c, 0)), cssm_handle_in(A(c, 1))}, 0, NULL};
    R32(c, (uint32_t)free_bundle(A(c, 2), BK_RECORD, call_free_record, &f));
}

static void c_FreeKey(struct gcall *c, void *fn)
{
    CSSM_HANDLE csp = cssm_handle_in(A(c, 0));
    struct conv cv;
    conv_init(&cv, cssm_alloc_for(csp), 0);
    const CSSM_ACCESS_CREDENTIALS *cred = cssm_in(&cv, &d_access_credentials, A(c, 1));
    CSSM_KEY *key = cssm_in(&cv, &d_key, A(c, 2));
    uint32_t guest_data = A(c, 2) ? gr32(A(c, 2) + d_key.f[1].goff + 4) : 0;
    void *substitute = NULL;
    if (key && key->KeyData.Data && !cssm_alloc_for(csp)) {
        substitute = malloc(key->KeyData.Length ? key->KeyData.Length : 1);
        memcpy(substitute, key->KeyData.Data, key->KeyData.Length);
        key->KeyData.Data = substitute;
    }
    CSSM_RETURN rc = ((CSSM_RETURN(*)(CSSM_CSP_HANDLE, const CSSM_ACCESS_CREDENTIALS *, CSSM_KEY_PTR, CSSM_BOOL))fn)(
        csp, cred, key, A(c, 3));
    if (rc == CSSM_OK && key) {
        if (substitute && key->KeyData.Data == NULL) gfree(guest_data);
        else if (substitute && key->KeyData.Data == substitute) key->KeyData.Data = gp(guest_data);
        cssm_out_into(&cv, &d_key, key, A(c, 2));
    } else if (substitute && key && key->KeyData.Data == substitute) free(substitute);
    conv_done(&cv);
    R32(c, (uint32_t)rc);
}

static const struct cdesc *derive_param_desc(CSSM_CC_HANDLE cc)
{
    CSSM_CONTEXT_PTR context = NULL;
    if (CSSM_GetContext(cc, &context) != CSSM_OK || !context) return NULL;
    CSSM_ALGORITHMS alg = context->AlgorithmType;
    CSSM_FreeContext(context);
    if (alg == CSSM_ALGID_PKCS5_PBKDF2) return &d_pbkdf2_params;
    if (alg == CSSM_ALGID_PKCS5_PBKDF1_MD5 || alg == CSSM_ALGID_PKCS5_PBKDF1_MD2 || alg == CSSM_ALGID_PKCS5_PBKDF1_SHA1)
        return &d_pbkdf1_params;
    return NULL;
}

static void c_DeriveKey(struct gcall *c, void *fn)
{
    CSSM_CC_HANDLE cc = AQ(c, 0);
    struct conv cv;
    conv_init(&cv, NULL, 0);
    const struct cdesc *pd = derive_param_desc(cc);
    CSSM_DATA param = {0, NULL};
    if (A(c, 2)) cssm_typed_in(&cv, pd, A(c, 2), &param);
    const CSSM_DATA *label = cssm_in(&cv, &d_data, A(c, 5));
    const CSSM_RESOURCE_CONTROL_CONTEXT *rcc = cssm_in(&cv, &d_rcc, A(c, 6));
    CSSM_KEY *key = cssm_in(&cv, &d_key, A(c, 7));
    CSSM_RETURN rc = ((CSSM_RETURN(*)(CSSM_CC_HANDLE, CSSM_DATA_PTR, uint32, uint32, const CSSM_DATA *,
                                      const CSSM_RESOURCE_CONTROL_CONTEXT *, CSSM_KEY_PTR))fn)(
        cc, A(c, 2) ? &param : NULL, A(c, 3), A(c, 4), label, rcc, key);
    if (rc == CSSM_OK) {
        if (key) cssm_out_into(&cv, &d_key, key, A(c, 7));
        if (A(c, 2) && !pd) cssm_out_into(&cv, &d_data, &param, A(c, 2));
    }
    conv_done(&cv);
    R32(c, (uint32_t)rc);
}

static void c_AbortQuery(struct gcall *c, void *fn)
{
    CSSM_RETURN rc = ((CSSM_RETURN(*)(CSSM_HANDLE, CSSM_HANDLE))fn)(cssm_handle_in(A(c, 0)), cssm_handle_in(A(c, 1)));
    if (rc == CSSM_OK) forget_query(A(c, 1));
    R32(c, (uint32_t)rc);
}

static void c_Denied(struct gcall *c, void *fn) { R32(c, (uint32_t)CSSMERR_DL_OS_ACCESS_DENIED); }

#define AC(...) {__VA_ARGS__}
#define API(n, s, ...) {"_" #n, s, AC(__VA_ARGS__), 0, 0, NULL}
#define APIB(n, s, b, ...) {"_" #n, s, AC(__VA_ARGS__), b, 0, NULL}
#define APIF(n, s, f, ...) {"_" #n, s, AC(__VA_ARGS__), 0, f, NULL}
#define CUSTOM(n, fn) {"_" #n, "", {0}, 0, 0, fn}

#define DATA &d_data
#define KEY &d_key
#define CRED &d_access_credentials
#define RCC &d_rcc
#define CRYPTO &d_crypto
#define FIELD &d_cl_field
#define CGROUP &d_certgroup
#define VCTX &d_verify_context
#define OWNER &d_acl_owner
#define EDIT &d_acl_edit
#define AINFO &d_acl_entry_info

static const struct api_fn table[] = {
    API(CSSM_Init, "pupupv"),
    API(CSSM_ModuleLoad, "pufx"),
    API(CSSM_ModuleUnload, "pfx"),
    APIF(CSSM_ModuleAttach, "ppmuuuutuvH", F_ATTACH),
    API(CSSM_ModuleDetach, "h"),
    API(CSSM_GetAPIMemoryFunctions, "hM"),
    API(CSSM_GetModuleGUIDFromHandle, "hp"),
    API(CSSM_GetSubserviceUIDFromHandle, "hp"),
    API(CSSM_CSP_CreateAsymmetricContext, "huiiup", 0, 0, CRED, KEY),
    API(CSSM_CSP_CreateDeriveKeyContext, "huuuiiuiip", 0, 0, 0, 0, CRED, KEY, 0, DATA, CRYPTO),
    API(CSSM_CSP_CreateKeyGenContext, "huuiippip", 0, 0, 0, CRYPTO, DATA, 0, 0, DATA),
    API(CSSM_CSP_CreateMacContext, "huip", 0, 0, KEY),
    API(CSSM_CSP_CreatePassThroughContext, "hip", 0, KEY),
    API(CSSM_CSP_CreateRandomGenContext, "huizp", 0, 0, CRYPTO),
    API(CSSM_CSP_CreateSignatureContext, "huiip", 0, 0, CRED, KEY),
    API(CSSM_CSP_CreateSymmetricContext, "huuiiiuvp", 0, 0, 0, CRED, KEY, DATA),
    API(CSSM_CSP_CreateDigestContext, "hup"),
    API(CSSM_CSP_GetOperationalStatistics, "hp"),
    API(CSSM_CSP_Login, "hiiv", 0, CRED, DATA),
    API(CSSM_CSP_Logout, "h"),
    API(CSSM_CSP_ChangeLoginAcl, "hii", 0, CRED, EDIT),
    API(CSSM_CSP_ChangeLoginOwner, "hii", 0, CRED, OWNER),
    API(CSSM_CSP_GetLoginAcl, "hppR2", 0, 0, 0, AINFO),
    API(CSSM_CSP_GetLoginOwner, "ho", 0, OWNER),
    API(CSSM_CSP_ObtainPrivateKeyFromPublicKey, "hio", 0, KEY, KEY),
    API(CSSM_CSP_PassThrough, "quvV"),
    API(CSSM_DecryptData, "qa2uA4uZo", 0, DATA, 0, DATA, 0, 0, DATA),
    API(CSSM_DecryptDataP, "qa2uA4uZoq", 0, DATA, 0, DATA, 0, 0, DATA),
    API(CSSM_DecryptDataUpdate, "qa2uA4uZ", 0, DATA, 0, DATA),
    API(CSSM_DecryptDataFinal, "qo", 0, DATA),
    API(CSSM_EncryptData, "qa2uA4uZo", 0, DATA, 0, DATA, 0, 0, DATA),
    API(CSSM_EncryptDataP, "qa2uA4uZoq", 0, DATA, 0, DATA, 0, 0, DATA),
    API(CSSM_EncryptDataUpdate, "qa2uA4uZ", 0, DATA, 0, DATA),
    API(CSSM_EncryptDataFinal, "qo", 0, DATA),
    API(CSSM_DigestData, "qa2uo", 0, DATA, 0, DATA),
    API(CSSM_DigestDataUpdate, "qa2u", 0, DATA),
    API(CSSM_DigestDataFinal, "qo", 0, DATA),
    API(CSSM_GenerateMac, "qa2uo", 0, DATA, 0, DATA),
    API(CSSM_GenerateMacUpdate, "qa2u", 0, DATA),
    API(CSSM_GenerateMacFinal, "qo", 0, DATA),
    API(CSSM_VerifyMac, "qa2ui", 0, DATA, 0, DATA),
    API(CSSM_VerifyMacUpdate, "qa2u", 0, DATA),
    API(CSSM_VerifyMacFinal, "qi", 0, DATA),
    API(CSSM_SignData, "qa2uuo", 0, DATA, 0, 0, DATA),
    API(CSSM_SignDataUpdate, "qa2u", 0, DATA),
    API(CSSM_SignDataFinal, "qo", 0, DATA),
    API(CSSM_VerifyData, "qa2uui", 0, DATA, 0, 0, DATA),
    API(CSSM_VerifyDataUpdate, "qa2u", 0, DATA),
    API(CSSM_VerifyDataFinal, "qi", 0, DATA),
    API(CSSM_GenerateRandom, "qo", 0, DATA),
    API(CSSM_GenerateAlgorithmParams, "quo", 0, 0, DATA),
    API(CSSM_GenerateKey, "quuiio", 0, 0, 0, DATA, RCC, KEY),
    API(CSSM_GenerateKeyP, "quuiioq", 0, 0, 0, DATA, RCC, KEY),
    API(CSSM_GenerateKeyPair, "quuiouuiio", 0, 0, 0, DATA, KEY, 0, 0, DATA, RCC, KEY),
    API(CSSM_GenerateKeyPairP, "quuiouuiioq", 0, 0, 0, DATA, KEY, 0, 0, DATA, RCC, KEY),
    CUSTOM(CSSM_DeriveKey, c_DeriveKey),
    API(CSSM_WrapKey, "qiiio", 0, CRED, KEY, DATA, &d_wrap_key),
    API(CSSM_WrapKeyP, "qiiioq", 0, CRED, KEY, DATA, &d_wrap_key),
    API(CSSM_UnwrapKey, "qiiuuiioo", 0, KEY, &d_wrap_key, 0, 0, DATA, RCC, KEY, DATA),
    API(CSSM_UnwrapKeyP, "qiiuuiiooq", 0, KEY, &d_wrap_key, 0, 0, DATA, RCC, KEY, DATA),
    API(CSSM_QueryKeySizeInBits, "hqip", 0, 0, KEY),
    CUSTOM(CSSM_FreeKey, c_FreeKey),
    API(CSSM_GetKeyAcl, "hippR3", 0, KEY, 0, 0, AINFO),
    API(CSSM_GetKeyOwner, "hio", 0, KEY, OWNER),
    API(CSSM_ChangeKeyAcl, "hiii", 0, CRED, EDIT, KEY),
    API(CSSM_ChangeKeyOwner, "hiii", 0, CRED, KEY, OWNER),
    API(CSSM_GetTimeValue, "huo", 0, 0, DATA),
    API(CSSM_RetrieveCounter, "ho", 0, DATA),
    API(CSSM_RetrieveUniqueId, "ho", 0, DATA),
    API(CSSM_VerifyDevice, "hi", 0, DATA),
    APIB(CSSM_GetContext, "qb", BK_CONTEXT, 0, &d_context),
    CUSTOM(CSSM_FreeContext, c_FreeContext),
    API(CSSM_SetContext, "qi", 0, &d_context),
    CUSTOM(CSSM_GetContextAttribute, c_GetContextAttribute),
    API(CSSM_UpdateContextAttributes, "qua1", 0, 0, &d_context_attribute),
    API(CSSM_DeleteContextAttributes, "qua1", 0, 0, &d_context_attribute),

    API(CSSM_CL_CertCache, "hiH", 0, DATA),
    API(CSSM_CL_CertCreateTemplate, "hua1o", 0, 0, FIELD, DATA),
    API(CSSM_CL_CertDescribeFormat, "hpR1", 0, 0, DATA),
    APIB(CSSM_CL_CertGetAllFields, "hipB2", BK_FIELDS, 0, DATA, 0, FIELD),
    APIB(CSSM_CL_CertGetAllTemplateFields, "hipB2", BK_FIELDS, 0, DATA, 0, FIELD),
    APIF(CSSM_CL_CertGetFirstFieldValue, "hiiHpT2", F_TYPED_RESULTS, 0, DATA, DATA),
    APIF(CSSM_CL_CertGetFirstCachedFieldValue, "hhiHpT2", F_TYPED_RESULTS, 0, 0, DATA),
    API(CSSM_CL_CertGetNextFieldValue, "hhN1"),
    API(CSSM_CL_CertGetNextCachedFieldValue, "hhN1"),
    API(CSSM_CL_CertGetKeyInfo, "hir", 0, DATA, KEY),
    API(CSSM_CL_CertGroupFromVerifiedBundle, "hqiir", 0, 0, &d_cert_bundle, DATA, CGROUP),
    API(CSSM_CL_CertGroupToSignedBundle, "hqipo", 0, 0, CGROUP, 0, DATA),
    API(CSSM_CL_CertSign, "hqia4uo", 0, 0, DATA, FIELD, 0, DATA),
    API(CSSM_CL_CertVerify, "hqiia5u", 0, 0, DATA, DATA, FIELD),
    API(CSSM_CL_CertVerifyWithKey, "hqi", 0, 0, DATA),
    CUSTOM(CSSM_CL_CertAbortQuery, c_AbortQuery),
    API(CSSM_CL_CertAbortCache, "hh"),
    API(CSSM_CL_CrlAddCert, "hqiua3io", 0, 0, DATA, 0, FIELD, DATA, DATA),
    API(CSSM_CL_CrlCache, "hiH", 0, DATA),
    API(CSSM_CL_CrlCreateTemplate, "hua1o", 0, 0, FIELD, DATA),
    API(CSSM_CL_CrlDescribeFormat, "hpR1", 0, 0, DATA),
    APIB(CSSM_CL_CrlGetAllCachedRecordFields, "hhipB3", BK_FIELDS, 0, 0, DATA, 0, FIELD),
    APIB(CSSM_CL_CrlGetAllFields, "hipB2", BK_FIELDS, 0, DATA, 0, FIELD),
    APIF(CSSM_CL_CrlGetFirstFieldValue, "hiiHpT2", F_TYPED_RESULTS, 0, DATA, DATA),
    APIF(CSSM_CL_CrlGetFirstCachedFieldValue, "hhiiHpT3", F_TYPED_RESULTS, 0, 0, DATA, DATA),
    API(CSSM_CL_CrlGetNextFieldValue, "hhN1"),
    API(CSSM_CL_CrlGetNextCachedFieldValue, "hhN1"),
    API(CSSM_CL_CrlRemoveCert, "hiio", 0, DATA, DATA, DATA),
    API(CSSM_CL_CrlSetFields, "hua1io", 0, 0, FIELD, DATA, DATA),
    API(CSSM_CL_CrlSign, "hqia3uo", 0, 0, DATA, FIELD, 0, DATA),
    API(CSSM_CL_CrlVerify, "hqiia4u", 0, 0, DATA, DATA, FIELD),
    API(CSSM_CL_CrlVerifyWithKey, "hqi", 0, 0, DATA),
    CUSTOM(CSSM_CL_CrlAbortQuery, c_AbortQuery),
    API(CSSM_CL_CrlAbortCache, "hh"),
    CUSTOM(CSSM_CL_FreeFieldValue, c_FreeFieldValue),
    CUSTOM(CSSM_CL_FreeFields, c_FreeFields),
    API(CSSM_CL_IsCertInCachedCrl, "hihpo", 0, DATA, 0, 0, DATA),
    API(CSSM_CL_IsCertInCrl, "hiip", 0, DATA, DATA),
    API(CSSM_CL_PassThrough, "hquvV"),

    API(CSSM_DL_Authenticate, "Dui", 0, 0, CRED),
    API(CSSM_DL_ChangeDbAcl, "Dii", 0, CRED, EDIT),
    API(CSSM_DL_ChangeDbOwner, "Dii", 0, CRED, OWNER),
    API(CSSM_DL_CreateRelation, "Dusua3up", 0, 0, 0, 0, &d_schema_attr_info),
    API(CSSM_DL_DataAbortQuery, "Dh"),
    API(CSSM_DL_DataDelete, "DU"),
    APIB(CSSM_DL_DataGetFirst, "DiHoob", BK_RECORD, 0, &d_query, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    API(CSSM_DL_DataGetFromUniqueRecordId, "DUoo", 0, 0, &d_db_record_attr_data, DATA),
    APIB(CSSM_DL_DataGetNext, "Dhoob", BK_RECORD, 0, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    APIB(CSSM_DL_DataInsert, "Duiib", BK_RECORD, 0, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    API(CSSM_DL_DataModify, "DuUiiu", 0, 0, 0, &d_db_record_attr_data, DATA),
    API(CSSM_DL_DbClose, "D"),
    API(CSSM_DL_DbCreate, "hsiiuivH", 0, 0, &d_net_address, &d_dbinfo, 0, RCC),
    API(CSSM_DL_DbDelete, "hsii", 0, 0, &d_net_address, CRED),
    API(CSSM_DL_DbOpen, "hsiuivH", 0, 0, &d_net_address, 0, CRED),
    API(CSSM_DL_DestroyRelation, "Du"),
    CUSTOM(CSSM_DL_FreeNameList, c_FreeNameList),
    CUSTOM(CSSM_DL_FreeUniqueRecord, c_FreeUniqueRecord),
    API(CSSM_DL_GetDbAcl, "DppR2", 0, 0, 0, AINFO),
    API(CSSM_DL_GetDbNameFromHandle, "DS"),
    APIB(CSSM_DL_GetDbNames, "hb", BK_NAMES, 0, &d_name_list),
    API(CSSM_DL_GetDbOwner, "Do", 0, OWNER),
    API(CSSM_DL_PassThrough, "DuvV"),

    API(CSSM_TP_ApplyCrlToDb, "hhhiiie", 0, 0, 0, &d_encoded_crl, CGROUP, VCTX),
    API(CSSM_TP_CertCreateTemplate, "hhua2o", 0, 0, 0, FIELD, DATA),
    APIB(CSSM_TP_CertGetAllTemplateFields, "hhipB3", BK_FIELDS, 0, 0, DATA, 0, FIELD),
    API(CSSM_TP_CertGroupConstruct, "hhhivir", 0, 0, 0, &d_dl_db_list, 0, CGROUP, CGROUP),
    API(CSSM_TP_CertGroupPrune, "hhiir", 0, 0, &d_dl_db_list, CGROUP, CGROUP),
    API(CSSM_TP_CertGroupToTupleGroup, "hhir", 0, 0, CGROUP, &d_tuplegroup),
    API(CSSM_TP_CertGroupVerify, "hhhiie", 0, 0, 0, CGROUP, VCTX),
    API(CSSM_TP_CertReclaimKey, "hiuqhi", 0, CGROUP, 0, 0, 0, RCC),
    API(CSSM_TP_CertReclaimAbort, "hq"),
    API(CSSM_TP_CertRemoveFromCrlTemplate, "hhhiiiieo", 0, 0, 0, DATA, CGROUP, CGROUP, VCTX, 0, DATA),
    API(CSSM_TP_CertRevoke, "hhhiiiieuo", 0, 0, 0, DATA, CGROUP, CGROUP, VCTX, 0, 0, DATA),
    API(CSSM_TP_CertSign, "hhqiiieo", 0, 0, 0, DATA, CGROUP, VCTX, 0, DATA),
    API(CSSM_TP_ConfirmCredResult, "hiiii", 0, DATA, &d_callerauth, &d_tp_confirm_response, &d_tp_authority_id),
    API(CSSM_TP_CrlCreateTemplate, "hhua2o", 0, 0, 0, FIELD, DATA),
    API(CSSM_TP_CrlSign, "hhqiiieo", 0, 0, 0, &d_encoded_crl, CGROUP, VCTX, 0, DATA),
    API(CSSM_TP_CrlVerify, "hhhiiie", 0, 0, 0, &d_encoded_crl, CGROUP, VCTX),
    API(CSSM_TP_FormRequest, "hiuo", 0, &d_tp_authority_id, 0, DATA),
    API(CSSM_TP_FormSubmit, "huiiio", 0, 0, DATA, &d_tp_authority_id, &d_tp_authority_id, CRED),
    API(CSSM_TP_PassThrough, "hhqiuvV", 0, 0, 0, &d_dl_db_list),
    API(CSSM_TP_ReceiveConfirmation, "hirp", 0, DATA, &d_tp_confirm_response),
    API(CSSM_TP_RetrieveCredResult, "hiippr", 0, DATA, &d_callerauth, 0, 0, &d_tp_result_set),
    API(CSSM_TP_SubmitCredRequest, "hiuiipo", 0, &d_tp_authority_id, 0, &d_tp_request_set, &d_callerauth, 0, DATA),
    API(CSSM_TP_TupleGroupToCertGroup, "hhir", 0, 0, &d_tuplegroup, CGROUP),

    API(CSSM_AC_AuthCompute, "hiiua3iio", 0, &d_tuplegroup, &d_tuplegroup, 0, &d_list, &d_list, &d_list, &d_tuplegroup),
    API(CSSM_AC_PassThrough, "hhhqiuvV", 0, 0, 0, 0, &d_dl_db_list),

    API(MDS_Terminate, "h"),
    CUSTOM(MDS_Install, c_Denied),
    CUSTOM(MDS_Uninstall, c_Denied),
};

static const struct api_fn mds_table[MDS_COUNT] = {
    API(MDS.DbOpen, "hsiuivH", 0, 0, &d_net_address, 0, CRED),
    API(MDS.DbClose, "D"),
    APIB(MDS.GetDbNames, "hb", BK_NAMES, 0, &d_name_list),
    API(MDS.GetDbNameFromHandle, "DS"),
    CUSTOM(MDS.FreeNameList, c_FreeNameList),
    APIB(MDS.DataInsert, "Duiib", BK_RECORD, 0, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    API(MDS.DataDelete, "DU"),
    API(MDS.DataModify, "DuUiiu", 0, 0, 0, &d_db_record_attr_data, DATA),
    APIB(MDS.DataGetFirst, "DiHoob", BK_RECORD, 0, &d_query, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    APIB(MDS.DataGetNext, "Dhoob", BK_RECORD, 0, 0, &d_db_record_attr_data, DATA, &d_unique_record),
    API(MDS.DataAbortQuery, "Dh"),
    API(MDS.DataGetFromUniqueRecordId, "DUoo", 0, 0, &d_db_record_attr_data, DATA),
    CUSTOM(MDS.FreeUniqueRecord, c_FreeUniqueRecord),
    API(MDS.CreateRelation, "Dusua3up", 0, 0, 0, 0, &d_schema_attr_info),
    API(MDS.DestroyRelation, "Du"),
};

enum { COUNT = sizeof(table) / sizeof(table[0]) };

static void *host_fns[COUNT];
static void *mds_fns[MDS_COUNT];
static int16_t *index_by_stub;

void *cssm_fn(const char *name)
{
    void *fn = sec_symbol(name);
    if (!fn) s32_warn("security: the host has no %s", name);
    return fn;
}

static void dispatch(struct gcall *c, const struct api_fn *e, void *fn)
{
    if (!fn) {
        R32(c, (uint32_t)CSSMERR_CSSM_FUNCTION_NOT_IMPLEMENTED);
        return;
    }
    if (e->custom) e->custom(c, fn);
    else run(c, e, fn);
}

static void api_call(struct gcall *c)
{
    int index = -1;
    if (index_by_stub && c->id < STUB_CAPACITY) index = index_by_stub[c->id] - 1;
    if (index < 0) {
        const char *name = bridge_current_name(c);
        for (int k = 0; k < (int)COUNT; ++k)
            if (!strcmp(table[k].name, name)) index = k;
        if (index < 0) {
            R32(c, (uint32_t)CSSMERR_CSSM_FUNCTION_NOT_IMPLEMENTED);
            return;
        }
        pthread_mutex_lock(&lock);
        if (!index_by_stub) index_by_stub = calloc(STUB_CAPACITY, sizeof(*index_by_stub));
        if (index_by_stub && c->id < STUB_CAPACITY) index_by_stub[c->id] = (int16_t)(index + 1);
        if (!host_fns[index]) host_fns[index] = cssm_fn(table[index].name + 1);
        pthread_mutex_unlock(&lock);
    }
    dispatch(c, &table[index], host_fns[index]);
}

#define MDS_STUB(k)                                                                                                    \
    static void mds_stub_##k(struct gcall *c) { dispatch(c, &mds_table[k], mds_fns[k]); }
MDS_STUB(0) MDS_STUB(1) MDS_STUB(2) MDS_STUB(3) MDS_STUB(4) MDS_STUB(5) MDS_STUB(6) MDS_STUB(7) MDS_STUB(8) MDS_STUB(9)
MDS_STUB(10) MDS_STUB(11) MDS_STUB(12) MDS_STUB(13) MDS_STUB(14)

static const bridge_fn mds_stubs[MDS_COUNT] = {mds_stub_0, mds_stub_1, mds_stub_2,  mds_stub_3,  mds_stub_4,
                                               mds_stub_5, mds_stub_6, mds_stub_7,  mds_stub_8,  mds_stub_9,
                                               mds_stub_10, mds_stub_11, mds_stub_12, mds_stub_13, mds_stub_14};
static uint32_t mds_guest[MDS_COUNT];

BRIDGE(b_MDS_Initialize)
{
    const CSSM_API_MEMORY_FUNCS *funcs = cssm_memory_in(A(c, 1), NULL);
    MDS_FUNCS host;
    memset(&host, 0, sizeof(host));
    MDS_HANDLE handle = 0;
    CSSM_RETURN rc = MDS_Initialize(AP(c, 0), (const CSSM_MEMORY_FUNCS *)funcs, A(c, 2) ? &host : NULL,
                                    A(c, 3) ? &handle : NULL);
    if (rc == CSSM_OK) {
        void *const *slots = (void *const *)&host;
        pthread_mutex_lock(&lock);
        for (unsigned k = 0; A(c, 2) && k < MDS_COUNT; ++k) {
            if (slots[k]) mds_fns[k] = slots[k];
            if (!mds_guest[k]) mds_guest[k] = bridge_callback(mds_stubs[k], mds_table[k].name + 1);
            gw32(A(c, 2) + 4 * k, slots[k] ? mds_guest[k] : 0);
        }
        pthread_mutex_unlock(&lock);
        if (A(c, 3)) gw32(A(c, 3), cssm_handle_out(handle));
        cssm_remember_module(handle, funcs);
    }
    R32(c, (uint32_t)rc);
}

struct alg_oid {
    const CSSM_OID *host;
    uint32_t guest;
    struct alg_oid *next;
};

static struct alg_oid *alg_oids;

BRIDGE(b_cssmAlgToOid)
{
    const CSSM_OID *oid = cssmAlgToOid(A(c, 0));
    uint32_t g = 0;
    if (oid) {
        pthread_mutex_lock(&lock);
        struct alg_oid *k = alg_oids;
        while (k && k->host != oid) k = k->next;
        if (!k && (k = calloc(1, sizeof(*k)))) {
            k->host = oid;
            k->guest = gcalloc(1, 8 + oid->Length);
            gw32(k->guest, (uint32_t)oid->Length);
            gw32(k->guest + 4, k->guest + 8);
            memcpy(g2h(k->guest + 8), oid->Data, oid->Length);
            k->next = alg_oids;
            alg_oids = k;
        }
        g = k ? k->guest : 0;
        pthread_mutex_unlock(&lock);
    }
    R32(c, g);
}

BRIDGE(b_cssmOidToAlg)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    const CSSM_OID *oid = cssm_in(&cv, &d_data, A(c, 0));
    CSSM_ALGORITHMS alg = 0;
    bool found = oid && cssmOidToAlg(oid, &alg);
    if (found && A(c, 1)) gw32(A(c, 1), alg);
    conv_done(&cv);
    R32(c, found ? 1 : 0);
}

static struct bridge_def defs[COUNT + 3];

void sec_cssm_api_register(void)
{
    for (size_t k = 0; k < COUNT; ++k) defs[k] = (struct bridge_def)BFN(table[k].name, api_call);
    defs[COUNT] = (struct bridge_def)BFN("_MDS_Initialize", b_MDS_Initialize);
    defs[COUNT + 1] = (struct bridge_def)BFN("_cssmAlgToOid", b_cssmAlgToOid);
    defs[COUNT + 2] = (struct bridge_def)BFN("_cssmOidToAlg", b_cssmOidToAlg);
    bridge_register(defs, COUNT + 3);
}

void sec_cssm_register(void)
{
    cssm_layouts_init();
    sec_cssm_api_register();
}
