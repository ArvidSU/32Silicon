#ifndef S32_SECURITY_CSSM_H
#define S32_SECURITY_CSSM_H

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include "security.h"

#include <Security/Security.h>
#include <Security/cssmapple.h>
#include <Security/mds.h>

enum cssm_kind {
    CK_U8 = 1,
    CK_U16,
    CK_U32,
    CK_U64,
    CK_FIXED,
    CK_SIZE,
    CK_HANDLE,
    CK_BYTES,
    CK_STR,
    CK_PTR,
    CK_ARRAY,
    CK_U32S,
    CK_STRS,
    CK_INLINE,
    CK_UNION,
    CK_FUNC,
    CK_PAIRED,
    CK_CTX,
    CK_TYPED,
    CK_TPTR,
    CK_LIST,
};

enum cssm_callback {
    CB_NONE,
    CB_CRYPTO,
    CB_CHALLENGE,
    CB_SUBJECT,
};

struct cdesc;

struct cfield {
    uint8_t kind;
    int8_t ref;
    uint16_t size;
    uint16_t align;
    uint16_t hoff;
    const struct cdesc *sub;
    const struct cdesc *(*typed)(const CSSM_DATA *oid);
    uint16_t goff;
};

struct cdesc {
    const char *name;
    struct cfield *f;
    uint8_t n;
    uint8_t is_union;
    uint16_t hsize;
    int (*pick)(uint32_t discriminator);
    uint16_t gsize, galign, halign;
};

struct cssm_alloc {
    uint32_t malloc_fn, free_fn, realloc_fn, calloc_fn, ref;
};

struct bundle;

struct conv {
    const struct cssm_alloc *alloc;
    int keep;
    struct bundle *bundle;
    void **blocks;
    unsigned nblocks, cblocks;
    struct pair {
        const void *host;
        uint32_t guest;
    } *pairs;
    unsigned npairs, cpairs;
    void *(*halloc)(void *ref, size_t size);
    void *href;
};

enum bundle_kind {
    BK_FIELDS = 1,
    BK_VALUE,
    BK_RECORD,
    BK_CONTEXT,
    BK_NAMES,
    BK_OBJECT,
};

extern struct cdesc d_data, d_key, d_dldb, d_crypto, d_list, d_access_credentials, d_acl_owner, d_acl_entry_input,
    d_rcc, d_acl_entry_info, d_acl_edit, d_context_attribute, d_context, d_tp_authority_id, d_net_address, d_cl_field,
    d_policy_field, d_dl_db_list, d_callerauth, d_encoded_crl, d_certgroup, d_crlgroup, d_tuple, d_tuplegroup,
    d_samplegroup, d_verify_context, d_verify_result, d_apple_evidence_info, d_tp_request_set, d_tp_result_set,
    d_tp_confirm_response, d_cert_bundle, d_db_attr_info, d_db_record_attr_data, d_unique_record, d_dbinfo, d_query,
    d_name_list, d_schema_attr_info, d_x509_algid, d_x509_name, d_version_ptr, d_key_size, d_wrap_key, d_pbkdf2_params,
    d_pbkdf1_params, d_evidence, d_header;

void cssm_layouts_init(void);
const struct cdesc *cssm_cl_value_desc(const CSSM_DATA *oid);
const struct cdesc *cssm_policy_value_desc(const CSSM_DATA *oid);

void conv_init(struct conv *cv, const struct cssm_alloc *alloc, int keep);
void conv_done(struct conv *cv);
void *conv_host(struct conv *cv, size_t size);
uint32_t conv_guest(struct conv *cv, size_t size);
void conv_release_host(struct conv *cv, void *host);
void *cssm_in(struct conv *cv, const struct cdesc *d, uint32_t g);
void *cssm_in_array(struct conv *cv, const struct cdesc *d, uint32_t g, uint32_t count);
void cssm_out_into(struct conv *cv, const struct cdesc *d, const void *h, uint32_t g);
uint32_t cssm_out_new(struct conv *cv, const struct cdesc *d, const void *h);
uint32_t cssm_out_array(struct conv *cv, const struct cdesc *d, const void *h, uint32_t count);
void *cssm_typed_in(struct conv *cv, const struct cdesc *d, uint32_t g, CSSM_DATA *out);
uint32_t cssm_typed_out(struct conv *cv, const struct cdesc *d, const CSSM_DATA *h, uint32_t g);
uint32_t cssm_leaf_out(struct conv *cv, const void *p, size_t size);

CSSM_HANDLE cssm_handle_in(uint32_t g);
uint32_t cssm_handle_out(CSSM_HANDLE h);
const struct cssm_alloc *cssm_alloc_for(CSSM_HANDLE module);
const struct cssm_alloc *cssm_default_alloc(void);
const CSSM_API_MEMORY_FUNCS *cssm_memory_in(uint32_t g, struct cssm_alloc *record_out);
void cssm_remember_module(CSSM_HANDLE module, const CSSM_API_MEMORY_FUNCS *funcs);
void cssm_memory_out(const CSSM_API_MEMORY_FUNCS *host, uint32_t g);
void cssm_free_guest(const struct cssm_alloc *a, uint32_t g);

struct bundle *bundle_take(uint32_t top, int kind);
void *bundle_find(uint32_t top, int kind);
void bundle_publish(struct conv *cv, uint32_t top, int kind, void *host, uint64_t extra);
void *bundle_host(const struct bundle *b);
uint64_t bundle_extra(const struct bundle *b);
void bundle_destroy(struct bundle *b);
void bundle_attach(struct conv *cv, const void *object);

void *cssm_fn(const char *name);
void cssm_verify_result_out(struct conv *cv, const CSSM_TP_VERIFY_CONTEXT_RESULT *h, uint32_t g);
void sec_cssm_api_register(void);

#endif
