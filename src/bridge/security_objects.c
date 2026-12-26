#include "security_cssm.h"
#include "cf.h"

#include <objc/runtime.h>
#include <pthread.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void handle_result(struct gcall *c, OSStatus s, CSSM_HANDLE h, unsigned out)
{
    if (s == errSecSuccess && A(c, out)) gw32(A(c, out), cssm_handle_out(h));
    R32(c, (uint32_t)s);
}

static void dldb_result(struct gcall *c, OSStatus s, const CSSM_DL_DB_HANDLE *h, unsigned out)
{
    if (s == errSecSuccess && A(c, out)) {
        gw32(A(c, out), cssm_handle_out(h->DLHandle));
        gw32(A(c, out) + 4, cssm_handle_out(h->DBHandle));
    }
    R32(c, (uint32_t)s);
}

static uint32_t keep_struct(const void *object, const struct cdesc *d, const void *host)
{
    struct conv keep;
    conv_init(&keep, NULL, 1);
    uint32_t g = cssm_out_new(&keep, d, host);
    bundle_attach(&keep, object);
    conv_done(&keep);
    return g;
}

static uint32_t keep_array(const void *object, const struct cdesc *d, const void *host, uint32_t count)
{
    struct conv keep;
    conv_init(&keep, NULL, 1);
    uint32_t g = cssm_out_array(&keep, d, host, count);
    bundle_attach(&keep, object);
    conv_done(&keep);
    return g;
}

static void keep_into(const void *object, const struct cdesc *d, const void *host, uint32_t g)
{
    struct conv keep;
    conv_init(&keep, NULL, 1);
    cssm_out_into(&keep, d, host, g);
    bundle_attach(&keep, object);
    conv_done(&keep);
}

BRIDGE(b_SecAccessCreateFromOwnerAndACL)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    const CSSM_ACL_OWNER_PROTOTYPE *owner = cssm_in(&cv, &d_acl_owner, A(c, 0));
    const CSSM_ACL_ENTRY_INFO *acls = cssm_in_array(&cv, &d_acl_entry_info, A(c, 2), A(c, 1));
    SecAccessRef access = NULL;
    OSStatus s = SecAccessCreateFromOwnerAndACL(owner, A(c, 1), acls, A(c, 3) ? &access : NULL);
    if (s == errSecSuccess && A(c, 3)) gw32(A(c, 3), cf_give(access));
    else if (access) CFRelease(access);
    conv_done(&cv);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecAccessGetOwnerAndACL)
{
    SecAccessRef access = (SecAccessRef)CFA(c, 0);
    CSSM_ACL_OWNER_PROTOTYPE_PTR owner = NULL;
    uint32 count = 0;
    CSSM_ACL_ENTRY_INFO_PTR acls = NULL;
    OSStatus s = SecAccessGetOwnerAndACL(access, &owner, &count, &acls);
    if (s == errSecSuccess) {
        if (A(c, 1)) gw32(A(c, 1), keep_struct(access, &d_acl_owner, owner));
        if (A(c, 2)) gw32(A(c, 2), count);
        if (A(c, 3)) gw32(A(c, 3), keep_array(access, &d_acl_entry_info, acls, count));
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCertificateCreateFromData)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    SecCertificateRef cert = NULL;
    OSStatus s = SecCertificateCreateFromData(cssm_in(&cv, &d_data, A(c, 0)), A(c, 1), A(c, 2), A(c, 3) ? &cert : NULL);
    if (s == errSecSuccess && A(c, 3)) gw32(A(c, 3), cf_give(cert));
    else if (cert) CFRelease(cert);
    conv_done(&cv);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCertificateGetAlgorithmID)
{
    SecCertificateRef cert = (SecCertificateRef)CFA(c, 0);
    const CSSM_X509_ALGORITHM_IDENTIFIER *algid = NULL;
    OSStatus s = SecCertificateGetAlgorithmID(cert, &algid);
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), keep_struct(cert, &d_x509_algid, algid));
    R32(c, (uint32_t)s);
}

static void name_getter(struct gcall *c, OSStatus (*get)(SecCertificateRef, const CSSM_X509_NAME **))
{
    SecCertificateRef cert = (SecCertificateRef)CFA(c, 0);
    const CSSM_X509_NAME *name = NULL;
    OSStatus s = get(cert, &name);
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), keep_struct(cert, &d_x509_name, name));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCertificateGetIssuer) { name_getter(c, SecCertificateGetIssuer); }
BRIDGE(b_SecCertificateGetSubject) { name_getter(c, SecCertificateGetSubject); }

BRIDGE(b_SecCertificateGetCLHandle)
{
    CSSM_CL_HANDLE h = 0;
    handle_result(c, SecCertificateGetCLHandle((SecCertificateRef)CFA(c, 0), &h), h, 1);
}

BRIDGE(b_SecCertificateGetData)
{
    SecCertificateRef cert = (SecCertificateRef)CFA(c, 0);
    CSSM_DATA data = {0, NULL};
    OSStatus s = SecCertificateGetData(cert, &data);
    if (s == errSecSuccess && A(c, 1)) keep_into(cert, &d_data, &data, A(c, 1));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecKeyGetCSPHandle)
{
    CSSM_CSP_HANDLE h = 0;
    handle_result(c, SecKeyGetCSPHandle((SecKeyRef)CFA(c, 0), &h), h, 1);
}

BRIDGE(b_SecKeyGetCSSMKey)
{
    SecKeyRef key = (SecKeyRef)CFA(c, 0);
    const CSSM_KEY *k = NULL;
    OSStatus s = SecKeyGetCSSMKey(key, &k);
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), keep_struct(key, &d_key, k));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecKeyGetCredentials)
{
    SecKeyRef key = (SecKeyRef)CFA(c, 0);
    const CSSM_ACCESS_CREDENTIALS *creds = NULL;
    OSStatus s = SecKeyGetCredentials(key, A(c, 1), A(c, 2), &creds);
    if (s == errSecSuccess && A(c, 3)) gw32(A(c, 3), keep_struct(key, &d_access_credentials, creds));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecKeychainGetCSPHandle)
{
    CSSM_CSP_HANDLE h = 0;
    handle_result(c, SecKeychainGetCSPHandle((SecKeychainRef)CFA(c, 0), &h), h, 1);
}

BRIDGE(b_SecKeychainGetDLDBHandle)
{
    CSSM_DL_DB_HANDLE h = {0, 0};
    dldb_result(c, SecKeychainGetDLDBHandle((SecKeychainRef)CFA(c, 0), &h), &h, 1);
}

BRIDGE(b_SecKeychainItemGetDLDBHandle)
{
    CSSM_DL_DB_HANDLE h = {0, 0};
    dldb_result(c, SecKeychainItemGetDLDBHandle((SecKeychainItemRef)CFA(c, 0), &h), &h, 1);
}

BRIDGE(b_SecKeychainItemGetUniqueRecordID)
{
    SecKeychainItemRef item = (SecKeychainItemRef)CFA(c, 0);
    const CSSM_DB_UNIQUE_RECORD *record = NULL;
    OSStatus s = SecKeychainItemGetUniqueRecordID(item, &record);
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), keep_struct(item, &d_unique_record, record));
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecPolicyGetOID)
{
    SecPolicyRef policy = (SecPolicyRef)CFA(c, 0);
    CSSM_OID oid = {0, NULL};
    OSStatus s = SecPolicyGetOID(policy, &oid);
    if (s == errSecSuccess && A(c, 1)) keep_into(policy, &d_data, &oid, A(c, 1));
    R32(c, (uint32_t)s);
}

BRIDGE(b_no_trust_settings) { R32(c, (uint32_t)errSecNoTrustSettings); }

BRIDGE(b_SecPolicyGetTPHandle)
{
    CSSM_TP_HANDLE h = 0;
    handle_result(c, SecPolicyGetTPHandle((SecPolicyRef)CFA(c, 0), &h), h, 1);
}

static const struct cdesc *policy_desc(SecPolicyRef policy)
{
    CSSM_OID oid = {0, NULL};
    return policy && SecPolicyGetOID(policy, &oid) == errSecSuccess ? cssm_policy_value_desc(&oid) : NULL;
}

BRIDGE(b_SecPolicyGetValue)
{
    SecPolicyRef policy = (SecPolicyRef)CFA(c, 0);
    CSSM_DATA value = {0, NULL};
    OSStatus s = SecPolicyGetValue(policy, &value);
    CSSM_OID oid = {0, NULL};
    CSSM_APPLE_TP_SSL_OPTIONS options = {CSSM_APPLE_TP_SSL_OPTS_VERSION, (uint32)value.Length, (const char *)value.Data, 0};
    if (s == errSecSuccess && value.Length && value.Length != sizeof(options) && SecPolicyGetOID(policy, &oid) == errSecSuccess &&
        oid.Length == CSSMOID_APPLE_TP_SSL.Length && !memcmp(oid.Data, CSSMOID_APPLE_TP_SSL.Data, oid.Length))
        value = (CSSM_DATA){sizeof(options), (uint8 *)&options};
    if (s == errSecSuccess && A(c, 1)) {
        struct conv keep;
        conv_init(&keep, NULL, 1);
        cssm_typed_out(&keep, policy_desc(policy), &value, A(c, 1));
        bundle_attach(&keep, policy);
        conv_done(&keep);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecPolicySetValue)
{
    SecPolicyRef policy = (SecPolicyRef)CFA(c, 0);
    struct conv cv;
    conv_init(&cv, NULL, 0);
    CSSM_DATA value = {0, NULL};
    if (A(c, 1)) cssm_typed_in(&cv, policy_desc(policy), A(c, 1), &value);
    OSStatus s = SecPolicySetValue(policy, A(c, 1) ? &value : NULL);
    conv_done(&cv);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecPolicySearchCreate)
{
    struct conv cv;
    conv_init(&cv, NULL, 0);
    const CSSM_OID *oid = cssm_in(&cv, &d_data, A(c, 1));
    CSSM_DATA value = {0, NULL};
    if (A(c, 2)) cssm_typed_in(&cv, cssm_policy_value_desc(oid), A(c, 2), &value);
    SecPolicySearchRef search = NULL;
    OSStatus s = SecPolicySearchCreate(A(c, 0), oid, A(c, 2) ? &value : NULL, A(c, 3) ? &search : NULL);
    if (s == errSecSuccess && A(c, 3)) gw32(A(c, 3), cf_give(search));
    else if (search) CFRelease(search);
    conv_done(&cv);
    R32(c, (uint32_t)s);
}

static OSStatus anchor_certificates(const CSSM_DATA **anchors, uint32 *count)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static CSSM_DATA *made;
    static uint32 made_count;
    OSStatus s = errSecSuccess;
    pthread_mutex_lock(&lock);
    if (!made) {
        CFArrayRef list = NULL;
        s = SecTrustCopyAnchorCertificates(&list);
        CFIndex n = s == errSecSuccess && list ? CFArrayGetCount(list) : 0;
        CSSM_DATA *all = n ? calloc((size_t)n, sizeof(*all)) : NULL;
        for (CFIndex k = 0; all && k < n; ++k) {
            CFDataRef data = SecCertificateCopyData((SecCertificateRef)CFArrayGetValueAtIndex(list, k));
            if (!data) continue;
            all[made_count++] = (CSSM_DATA){(CSSM_SIZE)CFDataGetLength(data), (uint8 *)CFDataGetBytePtr(data)};
        }
        if (list) CFRelease(list);
        made = all;
    }
    *anchors = made;
    *count = made_count;
    pthread_mutex_unlock(&lock);
    return s;
}

BRIDGE(b_SecTrustGetCSSMAnchorCertificates)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static const CSSM_DATA *cached_host;
    static uint32_t cached_guest, cached_count;
    OSStatus (*get)(const CSSM_DATA **, uint32 *) = sec_symbol("SecTrustGetCSSMAnchorCertificates");
    const CSSM_DATA *anchors = NULL;
    uint32 count = 0;
    OSStatus s = get ? get(&anchors, &count) : errSecUnimplemented;
    if (s != errSecSuccess) s = anchor_certificates(&anchors, &count);
    if (s == errSecSuccess) {
        pthread_mutex_lock(&lock);
        if (anchors != cached_host || count != cached_count) {
            struct conv keep;
            conv_init(&keep, NULL, 1);
            cached_guest = cssm_out_array(&keep, &d_data, anchors, count);
            cached_host = anchors;
            cached_count = count;
            bundle_publish(&keep, cached_guest, BK_OBJECT, (void *)anchors, count);
            conv_done(&keep);
        }
        uint32_t g = cached_guest;
        pthread_mutex_unlock(&lock);
        if (A(c, 0)) gw32(A(c, 0), g);
        if (A(c, 1)) gw32(A(c, 1), count);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecTrustGetCssmResult)
{
    SecTrustRef trust = (SecTrustRef)CFA(c, 0);
    CSSM_TP_VERIFY_CONTEXT_RESULT_PTR result = NULL;
    OSStatus s = SecTrustGetCssmResult(trust, &result);
    if (s == errSecSuccess && A(c, 1)) {
        uint32_t g = 0;
        if (result) {
            struct conv keep;
            conv_init(&keep, NULL, 1);
            g = conv_guest(&keep, d_verify_result.gsize);
            if (g) cssm_verify_result_out(&keep, result, g);
            bundle_attach(&keep, trust);
            conv_done(&keep);
        }
        gw32(A(c, 1), g);
    }
    R32(c, (uint32_t)s);
}

static const char evaluated_key, parameters_key;

static int chain_ends_in_a_root(SecTrustRef trust)
{
    CFIndex count = SecTrustGetCertificateCount(trust);
    SecCertificateRef last = count > 0 ? SecTrustGetCertificateAtIndex(trust, count - 1) : NULL;
    if (!last) return 0;
    CFDataRef subject = SecCertificateCopyNormalizedSubjectContent(last, NULL), issuer = SecCertificateCopyNormalizedIssuerContent(last, NULL);
    int root = subject && issuer && CFEqual(subject, issuer);
    if (subject) CFRelease(subject);
    if (issuer) CFRelease(issuer);
    return root;
}

/* The host names one error for a root nobody trusts and for a chain without a root. */
int32_t sec_trust_code(SecTrustRef trust)
{
    OSStatus code = 0;
    SecTrustGetCssmResultCode(trust, &code);
    return code == CSSMERR_TP_NOT_TRUSTED && chain_ends_in_a_root(trust) ? CSSMERR_TP_INVALID_ANCHOR_CERT : code;
}

BRIDGE(b_SecTrustGetCssmResultCode)
{
    SecTrustRef trust = (SecTrustRef)CFA(c, 0);
    if (!trust || !A(c, 1) || !objc_getAssociatedObject((id)trust, &evaluated_key)) {
        R32(c, (uint32_t)(trust ? errSecParam : errSecInvalidItemRef));
        return;
    }
    gw32(A(c, 1), (uint32_t)sec_trust_code(trust));
    R32(c, errSecSuccess);
}

BRIDGE(b_SecTrustSetParameters)
{
    SecTrustRef trust = (SecTrustRef)CFA(c, 0);
    if (trust) objc_setAssociatedObject((id)trust, &parameters_key, (id)kCFBooleanTrue, OBJC_ASSOCIATION_ASSIGN);
    R32(c, (uint32_t)(trust ? SecTrustSetParameters(trust, A(c, 1), CFA(c, 2)) : errSecInvalidItemRef));
}

/* "Proceed" means the user chose to trust the certificate. The host also says it of any chain that is
 * good once the caller has set parameters. */
BRIDGE(b_SecTrustEvaluate)
{
    SecTrustRef trust = (SecTrustRef)CFA(c, 0);
    SecTrustResultType type = kSecTrustResultInvalid;
    if (!trust) {
        R32(c, (uint32_t)errSecInvalidItemRef);
        return;
    }
    OSStatus s = SecTrustEvaluate(trust, &type);
    if (type == kSecTrustResultProceed && objc_getAssociatedObject((id)trust, &parameters_key)) type = kSecTrustResultUnspecified;
    if (s == errSecSuccess) objc_setAssociatedObject((id)trust, &evaluated_key, (id)kCFBooleanTrue, OBJC_ASSOCIATION_ASSIGN);
    if (A(c, 1)) gw32(A(c, 1), type);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecTrustGetResult)
{
    SecTrustRef trust = (SecTrustRef)CFA(c, 0);
    SecTrustResultType type = 0;
    CFArrayRef chain = NULL;
    CSSM_TP_APPLE_EVIDENCE_INFO *status = NULL;
    OSStatus s = SecTrustGetResult(trust, &type, &chain, &status);
    if (s == errSecSuccess) {
        if (A(c, 1)) gw32(A(c, 1), type);
        uint32_t count = chain ? (uint32_t)CFArrayGetCount(chain) : 0;
        if (A(c, 3)) gw32(A(c, 3), status ? keep_array(trust, &d_apple_evidence_info, status, count) : 0);
        if (A(c, 2)) gw32(A(c, 2), chain ? cf_give(chain) : 0);
        else if (chain) CFRelease(chain);
    } else if (chain) CFRelease(chain);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecTrustGetTPHandle)
{
    CSSM_TP_HANDLE h = 0;
    handle_result(c, SecTrustGetTPHandle((SecTrustRef)CFA(c, 0), &h), h, 1);
}

BRIDGE(b_SecTrustGetUserTrust)
{
    OSStatus (*get)(SecCertificateRef, SecPolicyRef, SecTrustUserSetting *) = sec_symbol("SecTrustGetUserTrust");
    SecTrustUserSetting setting = kSecTrustResultUnspecified;
    OSStatus s = get ? get((SecCertificateRef)CFA(c, 0), (SecPolicyRef)CFA(c, 1), &setting) : errSecServiceNotAvailable;
    if (s == errSecServiceNotAvailable) {
        setting = kSecTrustResultUnspecified;
        s = errSecSuccess;
    }
    if (s == errSecSuccess && A(c, 2)) gw32(A(c, 2), setting);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCertificateCopyPublicKey)
{
    SecKeyRef key = NULL;
    OSStatus s = SecCertificateCopyPublicKey((SecCertificateRef)CFA(c, 0), &key);
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), cf_give(key));
    else if (key) CFRelease(key);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SecCertificateCopySerialNumber)
{
    CFErrorRef error = NULL;
    CFDataRef serial = SecCertificateCopySerialNumber((SecCertificateRef)CFA(c, 0), A(c, 1) ? &error : NULL);
    if (A(c, 1) && error) gw32(A(c, 1), cf_give(error));
    RGIVE(c, serial);
}

BRIDGE(b_SecCopyErrorMessageString) { RGIVE(c, SecCopyErrorMessageString((OSStatus)A(c, 0), NULL)); }

BRIDGE(b_AuthorizationDenied) { R32(c, (uint32_t)errAuthorizationDenied); }

static const struct bridge_def defs[] = {
    BFN("_SecAccessCreateFromOwnerAndACL", b_SecAccessCreateFromOwnerAndACL),
    BFN("_SecAccessGetOwnerAndACL", b_SecAccessGetOwnerAndACL),
    BFN("_SecCertificateCreateFromData", b_SecCertificateCreateFromData),
    BFN("_SecCertificateGetAlgorithmID", b_SecCertificateGetAlgorithmID),
    BFN("_SecCertificateGetCLHandle", b_SecCertificateGetCLHandle),
    BFN("_SecCertificateGetData", b_SecCertificateGetData),
    BFN("_SecCertificateGetIssuer", b_SecCertificateGetIssuer),
    BFN("_SecCertificateGetSubject", b_SecCertificateGetSubject),
    BFN("_SecKeyGetCSPHandle", b_SecKeyGetCSPHandle),
    BFN("_SecKeyGetCSSMKey", b_SecKeyGetCSSMKey),
    BFN("_SecKeyGetCredentials", b_SecKeyGetCredentials),
    BFN("_SecKeychainGetCSPHandle", b_SecKeychainGetCSPHandle),
    BFN("_SecKeychainGetDLDBHandle", b_SecKeychainGetDLDBHandle),
    BFN("_SecKeychainItemGetDLDBHandle", b_SecKeychainItemGetDLDBHandle),
    BFN("_SecKeychainItemGetUniqueRecordID", b_SecKeychainItemGetUniqueRecordID),
    BFN("_SecPolicyGetOID", b_SecPolicyGetOID),
    BFN("_SecPolicyGetTPHandle", b_SecPolicyGetTPHandle),
    BFN("_SecPolicyGetValue", b_SecPolicyGetValue),
    BFN("_SecPolicySetValue", b_SecPolicySetValue),
    BFN("_SecPolicySearchCreate", b_SecPolicySearchCreate),
    BFN("_SecTrustGetCSSMAnchorCertificates", b_SecTrustGetCSSMAnchorCertificates),
    BFN("_SecTrustGetCssmResult", b_SecTrustGetCssmResult),
    BFN("_SecTrustGetResult", b_SecTrustGetResult),
    BFN("_SecTrustGetCssmResultCode", b_SecTrustGetCssmResultCode),
    BFN("_SecTrustSetParameters", b_SecTrustSetParameters),
    BFN("_SecTrustEvaluate", b_SecTrustEvaluate),
    BFN("_SecTrustGetTPHandle", b_SecTrustGetTPHandle),
    BFN("_SecTrustGetUserTrust", b_SecTrustGetUserTrust),
    BFN("_SecCopyErrorMessageString", b_SecCopyErrorMessageString),
    BFN("_SecCertificateCopyPublicKey", b_SecCertificateCopyPublicKey),
    BFN("_SecCertificateCopySerialNumber", b_SecCertificateCopySerialNumber),
    BFN("_SecTrustSetUserTrust", b_AuthorizationDenied),
    BFN("_SecTrustSettingsSetTrustSettings", b_AuthorizationDenied),
    BFN("_SecTrustSettingsRemoveTrustSettings", b_no_trust_settings),
    BFN("_SecTrustSettingsImportExternalRepresentation", b_AuthorizationDenied),
    BFN("_SecIdentitySetSystemIdentity", b_AuthorizationDenied),
};

void sec_objects_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
