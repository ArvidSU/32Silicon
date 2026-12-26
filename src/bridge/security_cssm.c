#include "security_cssm.h"
#include "cf.h"
#include "handles.h"
#include "../log.h"

#include <malloc/malloc.h>
#include <pthread.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { MAX_COUNT = 1 << 16, MAX_LIST = 4096, MAX_DEPTH = 16, GUEST_ELEMENT = 24 };

#define FLD(k, T, m, r, s) {k, r, 0, 0, offsetof(T, m), s, NULL, 0}
#define U8(T, m) FLD(CK_U8, T, m, 0, NULL)
#define U16(T, m) FLD(CK_U16, T, m, 0, NULL)
#define U32(T, m) FLD(CK_U32, T, m, 0, NULL)
#define SIZE(T, m) FLD(CK_SIZE, T, m, 0, NULL)
#define HND(T, m) FLD(CK_HANDLE, T, m, 0, NULL)
#define FIX(T, m, n, a) {CK_FIXED, 0, n, a, offsetof(T, m), NULL, NULL, 0}
#define BYTES(T, m, r) FLD(CK_BYTES, T, m, r, NULL)
#define STR(T, m) FLD(CK_STR, T, m, 0, NULL)
#define PTR(T, m, s) FLD(CK_PTR, T, m, 0, &s)
#define ARR(T, m, r, s) FLD(CK_ARRAY, T, m, r, &s)
#define U32S(T, m, r) FLD(CK_U32S, T, m, r, NULL)
#define STRS(T, m, r) FLD(CK_STRS, T, m, r, NULL)
#define INL(T, m, s) FLD(CK_INLINE, T, m, 0, &s)
#define UNI(T, m, r, s) FLD(CK_UNION, T, m, r, &s)
#define FUNC(T, m, r, cb) {CK_FUNC, r, cb, 0, offsetof(T, m), NULL, NULL, 0}
#define PAIRED(T, m) FLD(CK_PAIRED, T, m, 0, NULL)
#define CTX(T, m) FLD(CK_CTX, T, m, 0, NULL)
#define TYPED(T, m, r, fn) {CK_TYPED, r, 0, 0, offsetof(T, m), NULL, fn, 0}
#define LST(T, m) FLD(CK_LIST, T, m, 0, &d_list)
#define V(k, r, s) {k, r, 0, 0, 0, s, NULL, 0}
#define VFIX(n, a) {CK_FIXED, 0, n, a, 0, NULL, NULL, 0}
#define COUNT(a) (uint8_t)(sizeof(a) / sizeof((a)[0]))
#define DESC(name, T, fields) struct cdesc name = {#T, fields, COUNT(fields), 0, sizeof(T), NULL, 0, 0, 0}
#define UDESC(name, size, fields, pick) struct cdesc name = {#name, fields, COUNT(fields), 1, size, pick, 0, 0, 0}

extern struct cdesc d_subservice_uid, d_sample, d_encoded_cert, d_parsed_cert, d_cert_pair, d_base_certs,
    d_authgroup, d_validity, d_acl_prototype, d_date, d_range, d_parsed_crl, d_crl_pair, d_evidence,
    d_db_attr_data, d_db_record_attr_info, d_db_parsing_module, d_db_index_info, d_db_record_index_info,
    d_selection_predicate, d_x509_tvp, d_x509_rdn, d_x509_spki, d_x509_time, d_x509_extension, d_x509_extensions,
    d_x509_tagvalue, d_x509_ext_pair, d_x509_tbs, d_x509_signature, d_x509_signed, d_x509_revoked_entry,
    d_x509_revoked_list, d_ce_general_name, d_ce_general_names, d_ce_akid, d_ce_eku, d_ce_policy_qualifier,
    d_ce_policy_info, d_ce_policies, d_ce_dp_name, d_ce_dist_point, d_ce_dist_points, d_ce_access_desc, d_ce_aia,
    d_u16, d_u32, d_fixed12, d_ssl_options, d_smime_options, d_crl_options, d_header;

static struct cfield f_data[] = {SIZE(CSSM_DATA, Length), BYTES(CSSM_DATA, Data, 0)};
DESC(d_data, CSSM_DATA, f_data);
static struct cfield f_u16[] = {VFIX(2, 2)};
struct cdesc d_u16 = {"uint16", f_u16, 1, 0, 2, NULL, 0, 0, 0};
static struct cfield f_u32[] = {VFIX(4, 4)};
struct cdesc d_u32 = {"uint32", f_u32, 1, 0, 4, NULL, 0, 0, 0};
struct cdesc d_header = {"CSSM_TP_APPLE_EVIDENCE_HEADER", f_u32, 1, 0, 4, NULL, 0, 0, 0};
static struct cfield f_fixed12[] = {VFIX(12, 4)};
struct cdesc d_fixed12 = {"CE_BasicConstraints", f_fixed12, 1, 0, 12, NULL, 0, 0, 0};
static struct cfield f_key[] = {FIX(CSSM_KEY, KeyHeader, sizeof(CSSM_KEYHEADER), 4), INL(CSSM_KEY, KeyData, d_data)};
DESC(d_key, CSSM_KEY, f_key);
struct cdesc d_wrap_key = {"CSSM_WRAP_KEY", f_key, COUNT(f_key), 0, sizeof(CSSM_WRAP_KEY), NULL, 0, 0, 0};
static struct cfield f_date[] = {FIX(CSSM_DATE, Year, sizeof(CSSM_DATE), 1)};
DESC(d_date, CSSM_DATE, f_date);
static struct cfield f_range[] = {U32(CSSM_RANGE, Min), U32(CSSM_RANGE, Max)};
DESC(d_range, CSSM_RANGE, f_range);
static struct cfield f_version[] = {U32(CSSM_VERSION, Major), U32(CSSM_VERSION, Minor)};
DESC(d_version_ptr, CSSM_VERSION, f_version);
static struct cfield f_key_size[] = {U32(CSSM_KEY_SIZE, LogicalKeySizeInBits), U32(CSSM_KEY_SIZE, EffectiveKeySizeInBits)};
DESC(d_key_size, CSSM_KEY_SIZE, f_key_size);
static struct cfield f_dldb[] = {HND(CSSM_DL_DB_HANDLE, DLHandle), HND(CSSM_DL_DB_HANDLE, DBHandle)};
DESC(d_dldb, CSSM_DL_DB_HANDLE, f_dldb);
static struct cfield f_subservice_uid[] = {FIX(CSSM_SUBSERVICE_UID, Guid, sizeof(CSSM_SUBSERVICE_UID), 4)};
DESC(d_subservice_uid, CSSM_SUBSERVICE_UID, f_subservice_uid);
static struct cfield f_net_address[] = {U32(CSSM_NET_ADDRESS, AddressType), INL(CSSM_NET_ADDRESS, Address, d_data)};
DESC(d_net_address, CSSM_NET_ADDRESS, f_net_address);
static struct cfield f_crypto[] = {INL(CSSM_CRYPTO_DATA, Param, d_data), FUNC(CSSM_CRYPTO_DATA, Callback, 2, CB_CRYPTO),
                                   PAIRED(CSSM_CRYPTO_DATA, CallerCtx)};
DESC(d_crypto, CSSM_CRYPTO_DATA, f_crypto);
static struct cfield f_list[] = {U32(CSSM_LIST, ListType), CTX(CSSM_LIST, Head), CTX(CSSM_LIST, Tail)};
DESC(d_list, CSSM_LIST, f_list);
static struct cfield f_tuple[] = {LST(CSSM_TUPLE, Issuer), LST(CSSM_TUPLE, Subject), U32(CSSM_TUPLE, Delegate),
                                  LST(CSSM_TUPLE, AuthorizationTag), LST(CSSM_TUPLE, ValidityPeriod)};
DESC(d_tuple, CSSM_TUPLE, f_tuple);
static struct cfield f_tuplegroup[] = {U32(CSSM_TUPLEGROUP, NumberOfTuples), ARR(CSSM_TUPLEGROUP, Tuples, 0, d_tuple)};
DESC(d_tuplegroup, CSSM_TUPLEGROUP, f_tuplegroup);
static struct cfield f_sample[] = {LST(CSSM_SAMPLE, TypedSample), PTR(CSSM_SAMPLE, Verifier, d_subservice_uid)};
DESC(d_sample, CSSM_SAMPLE, f_sample);
static struct cfield f_samplegroup[] = {U32(CSSM_SAMPLEGROUP, NumberOfSamples), ARR(CSSM_SAMPLEGROUP, Samples, 0, d_sample)};
DESC(d_samplegroup, CSSM_SAMPLEGROUP, f_samplegroup);
static struct cfield f_encoded_cert[] = {U32(CSSM_ENCODED_CERT, CertType), U32(CSSM_ENCODED_CERT, CertEncoding),
                                         INL(CSSM_ENCODED_CERT, CertBlob, d_data)};
DESC(d_encoded_cert, CSSM_ENCODED_CERT, f_encoded_cert);
static struct cfield f_parsed_cert[] = {U32(CSSM_PARSED_CERT, CertType), U32(CSSM_PARSED_CERT, ParsedCertFormat),
                                        CTX(CSSM_PARSED_CERT, ParsedCert)};
DESC(d_parsed_cert, CSSM_PARSED_CERT, f_parsed_cert);
static struct cfield f_cert_pair[] = {INL(CSSM_CERT_PAIR, EncodedCert, d_encoded_cert),
                                      INL(CSSM_CERT_PAIR, ParsedCert, d_parsed_cert)};
DESC(d_cert_pair, CSSM_CERT_PAIR, f_cert_pair);

static int pick_group(uint32_t type) { return type <= 3 ? (int)type : -1; }

static struct cfield f_certgroup_list[] = {V(CK_ARRAY, 2, &d_data), V(CK_ARRAY, 2, &d_encoded_cert),
                                           V(CK_ARRAY, 2, &d_parsed_cert), V(CK_ARRAY, 2, &d_cert_pair)};
UDESC(u_certgroup, sizeof(void *), f_certgroup_list, pick_group);
static struct cfield f_certgroup[] = {U32(CSSM_CERTGROUP, CertType), U32(CSSM_CERTGROUP, CertEncoding),
                                      U32(CSSM_CERTGROUP, NumCerts), UNI(CSSM_CERTGROUP, GroupList, 4, u_certgroup),
                                      U32(CSSM_CERTGROUP, CertGroupType), CTX(CSSM_CERTGROUP, Reserved)};
DESC(d_certgroup, CSSM_CERTGROUP, f_certgroup);
static struct cfield f_base_certs[] = {HND(CSSM_BASE_CERTS, TPHandle), HND(CSSM_BASE_CERTS, CLHandle),
                                       INL(CSSM_BASE_CERTS, Certs, d_certgroup)};
DESC(d_base_certs, CSSM_BASE_CERTS, f_base_certs);
static struct cfield f_access_credentials[] = {
    FIX(CSSM_ACCESS_CREDENTIALS, EntryTag, sizeof(CSSM_STRING), 1), INL(CSSM_ACCESS_CREDENTIALS, BaseCerts, d_base_certs),
    INL(CSSM_ACCESS_CREDENTIALS, Samples, d_samplegroup), FUNC(CSSM_ACCESS_CREDENTIALS, Callback, 4, CB_CHALLENGE),
    PAIRED(CSSM_ACCESS_CREDENTIALS, CallerCtx)};
DESC(d_access_credentials, CSSM_ACCESS_CREDENTIALS, f_access_credentials);
static struct cfield f_authgroup[] = {U32(CSSM_AUTHORIZATIONGROUP, NumberOfAuthTags),
                                      U32S(CSSM_AUTHORIZATIONGROUP, AuthTags, 0)};
DESC(d_authgroup, CSSM_AUTHORIZATIONGROUP, f_authgroup);
static struct cfield f_validity[] = {INL(CSSM_ACL_VALIDITY_PERIOD, StartDate, d_data),
                                     INL(CSSM_ACL_VALIDITY_PERIOD, EndDate, d_data)};
DESC(d_validity, CSSM_ACL_VALIDITY_PERIOD, f_validity);
static struct cfield f_acl_prototype[] = {
    LST(CSSM_ACL_ENTRY_PROTOTYPE, TypedSubject), U32(CSSM_ACL_ENTRY_PROTOTYPE, Delegate),
    INL(CSSM_ACL_ENTRY_PROTOTYPE, Authorization, d_authgroup), INL(CSSM_ACL_ENTRY_PROTOTYPE, TimeRange, d_validity),
    FIX(CSSM_ACL_ENTRY_PROTOTYPE, EntryTag, sizeof(CSSM_STRING), 1)};
DESC(d_acl_prototype, CSSM_ACL_ENTRY_PROTOTYPE, f_acl_prototype);
static struct cfield f_acl_owner[] = {LST(CSSM_ACL_OWNER_PROTOTYPE, TypedSubject), U32(CSSM_ACL_OWNER_PROTOTYPE, Delegate)};
DESC(d_acl_owner, CSSM_ACL_OWNER_PROTOTYPE, f_acl_owner);
static struct cfield f_acl_entry_input[] = {INL(CSSM_ACL_ENTRY_INPUT, Prototype, d_acl_prototype),
                                            FUNC(CSSM_ACL_ENTRY_INPUT, Callback, 2, CB_SUBJECT),
                                            PAIRED(CSSM_ACL_ENTRY_INPUT, CallerContext)};
DESC(d_acl_entry_input, CSSM_ACL_ENTRY_INPUT, f_acl_entry_input);
static struct cfield f_rcc[] = {PTR(CSSM_RESOURCE_CONTROL_CONTEXT, AccessCred, d_access_credentials),
                                INL(CSSM_RESOURCE_CONTROL_CONTEXT, InitialAclEntry, d_acl_entry_input)};
DESC(d_rcc, CSSM_RESOURCE_CONTROL_CONTEXT, f_rcc);
static struct cfield f_acl_entry_info[] = {INL(CSSM_ACL_ENTRY_INFO, EntryPublicInfo, d_acl_prototype),
                                           HND(CSSM_ACL_ENTRY_INFO, EntryHandle)};
DESC(d_acl_entry_info, CSSM_ACL_ENTRY_INFO, f_acl_entry_info);
static struct cfield f_acl_edit[] = {U32(CSSM_ACL_EDIT, EditMode), HND(CSSM_ACL_EDIT, OldEntryHandle),
                                     PTR(CSSM_ACL_EDIT, NewEntry, d_acl_entry_input)};
DESC(d_acl_edit, CSSM_ACL_EDIT, f_acl_edit);

static int pick_attribute(uint32_t type)
{
    switch (type & CSSM_ATTRIBUTE_TYPE_MASK) {
    case CSSM_ATTRIBUTE_DATA_STRING: return 0;
    case CSSM_ATTRIBUTE_DATA_UINT32: return 1;
    case CSSM_ATTRIBUTE_DATA_ACCESS_CREDENTIALS: return 2;
    case CSSM_ATTRIBUTE_DATA_KEY: return 3;
    case CSSM_ATTRIBUTE_DATA_CSSM_DATA: return 4;
    case CSSM_ATTRIBUTE_DATA_DATE: return 5;
    case CSSM_ATTRIBUTE_DATA_RANGE: return 6;
    case CSSM_ATTRIBUTE_DATA_CRYPTO_DATA: return 7;
    case CSSM_ATTRIBUTE_DATA_VERSION: return 8;
    case CSSM_ATTRIBUTE_DATA_DL_DB_HANDLE: return 9;
    case CSSM_ATTRIBUTE_DATA_KR_PROFILE: return 10;
    default: return 1;
    }
}

static struct cfield f_attribute_value[] = {V(CK_STR, 0, NULL),
                                            V(CK_U32, 0, NULL),
                                            V(CK_PTR, 0, &d_access_credentials),
                                            V(CK_PTR, 0, &d_key),
                                            V(CK_PTR, 0, &d_data),
                                            V(CK_PTR, 0, &d_date),
                                            V(CK_PTR, 0, &d_range),
                                            V(CK_PTR, 0, &d_crypto),
                                            V(CK_PTR, 0, &d_version_ptr),
                                            V(CK_PTR, 0, &d_dldb),
                                            V(CK_CTX, 0, NULL)};
UDESC(u_attribute, sizeof(union cssm_context_attribute_value), f_attribute_value, pick_attribute);
static struct cfield f_context_attribute[] = {U32(CSSM_CONTEXT_ATTRIBUTE, AttributeType),
                                              U32(CSSM_CONTEXT_ATTRIBUTE, AttributeLength),
                                              UNI(CSSM_CONTEXT_ATTRIBUTE, Attribute, 0, u_attribute)};
DESC(d_context_attribute, CSSM_CONTEXT_ATTRIBUTE, f_context_attribute);
static struct cfield f_context[] = {U32(CSSM_CONTEXT, ContextType),       U32(CSSM_CONTEXT, AlgorithmType),
                                    U32(CSSM_CONTEXT, NumberOfAttributes), ARR(CSSM_CONTEXT, ContextAttributes, 2, d_context_attribute),
                                    HND(CSSM_CONTEXT, CSPHandle),          U32(CSSM_CONTEXT, Privileged),
                                    U32(CSSM_CONTEXT, EncryptionProhibited), U32(CSSM_CONTEXT, WorkFactor),
                                    U32(CSSM_CONTEXT, Reserved)};
DESC(d_context, CSSM_CONTEXT, f_context);

static struct cfield f_tp_authority_id[] = {PTR(CSSM_TP_AUTHORITY_ID, AuthorityCert, d_data),
                                            PTR(CSSM_TP_AUTHORITY_ID, AuthorityLocation, d_net_address)};
DESC(d_tp_authority_id, CSSM_TP_AUTHORITY_ID, f_tp_authority_id);
static struct cfield f_cl_field[] = {INL(CSSM_FIELD, FieldOid, d_data), TYPED(CSSM_FIELD, FieldValue, 0, cssm_cl_value_desc)};
DESC(d_cl_field, CSSM_FIELD, f_cl_field);
static struct cfield f_policy_field[] = {INL(CSSM_FIELD, FieldOid, d_data),
                                         TYPED(CSSM_FIELD, FieldValue, 0, cssm_policy_value_desc)};
DESC(d_policy_field, CSSM_FIELD, f_policy_field);
static struct cfield f_policyinfo[] = {U32(CSSM_TP_POLICYINFO, NumberOfPolicyIds),
                                       ARR(CSSM_TP_POLICYINFO, PolicyIds, 0, d_policy_field),
                                       CTX(CSSM_TP_POLICYINFO, PolicyControl)};
DESC(d_policyinfo, CSSM_TP_POLICYINFO, f_policyinfo);
static struct cfield f_dl_db_list[] = {U32(CSSM_DL_DB_LIST, NumHandles), ARR(CSSM_DL_DB_LIST, DLDBHandle, 0, d_dldb)};
DESC(d_dl_db_list, CSSM_DL_DB_LIST, f_dl_db_list);
static struct cfield f_callerauth[] = {
    INL(CSSM_TP_CALLERAUTH_CONTEXT, Policy, d_policyinfo), STR(CSSM_TP_CALLERAUTH_CONTEXT, VerifyTime),
    U32(CSSM_TP_CALLERAUTH_CONTEXT, VerificationAbortOn), FUNC(CSSM_TP_CALLERAUTH_CONTEXT, CallbackWithVerifiedCert, -1, CB_NONE),
    U32(CSSM_TP_CALLERAUTH_CONTEXT, NumberOfAnchorCerts), ARR(CSSM_TP_CALLERAUTH_CONTEXT, AnchorCerts, 4, d_data),
    PTR(CSSM_TP_CALLERAUTH_CONTEXT, DBList, d_dl_db_list), PTR(CSSM_TP_CALLERAUTH_CONTEXT, CallerCredentials, d_access_credentials)};
DESC(d_callerauth, CSSM_TP_CALLERAUTH_CONTEXT, f_callerauth);
static struct cfield f_encoded_crl[] = {U32(CSSM_ENCODED_CRL, CrlType), U32(CSSM_ENCODED_CRL, CrlEncoding),
                                        INL(CSSM_ENCODED_CRL, CrlBlob, d_data)};
DESC(d_encoded_crl, CSSM_ENCODED_CRL, f_encoded_crl);
static struct cfield f_parsed_crl[] = {U32(CSSM_PARSED_CRL, CrlType), U32(CSSM_PARSED_CRL, ParsedCrlFormat),
                                       CTX(CSSM_PARSED_CRL, ParsedCrl)};
DESC(d_parsed_crl, CSSM_PARSED_CRL, f_parsed_crl);
static struct cfield f_crl_pair[] = {INL(CSSM_CRL_PAIR, EncodedCrl, d_encoded_crl), INL(CSSM_CRL_PAIR, ParsedCrl, d_parsed_crl)};
DESC(d_crl_pair, CSSM_CRL_PAIR, f_crl_pair);
static struct cfield f_crlgroup_list[] = {V(CK_ARRAY, 2, &d_data), V(CK_ARRAY, 2, &d_encoded_crl),
                                          V(CK_ARRAY, 2, &d_parsed_crl), V(CK_ARRAY, 2, &d_crl_pair)};
UDESC(u_crlgroup, sizeof(void *), f_crlgroup_list, pick_group);
static struct cfield f_crlgroup[] = {U32(CSSM_CRLGROUP, CrlType), U32(CSSM_CRLGROUP, CrlEncoding),
                                     U32(CSSM_CRLGROUP, NumberOfCrls), UNI(CSSM_CRLGROUP, GroupCrlList, 4, u_crlgroup),
                                     U32(CSSM_CRLGROUP, CrlGroupType)};
DESC(d_crlgroup, CSSM_CRLGROUP, f_crlgroup);
static struct cfield f_evidence[] = {U32(CSSM_EVIDENCE, EvidenceForm), CTX(CSSM_EVIDENCE, Evidence)};
DESC(d_evidence, CSSM_EVIDENCE, f_evidence);
static struct cfield f_verify_result[] = {U32(CSSM_TP_VERIFY_CONTEXT_RESULT, NumberOfEvidences),
                                          ARR(CSSM_TP_VERIFY_CONTEXT_RESULT, Evidence, 0, d_evidence)};
DESC(d_verify_result, CSSM_TP_VERIFY_CONTEXT_RESULT, f_verify_result);
static struct cfield f_db_attr_label[] = {V(CK_STR, 0, NULL), V(CK_INLINE, 0, &d_data), V(CK_U32, 0, NULL)};
static int pick_label(uint32_t format) { return format <= 2 ? (int)format : -1; }
UDESC(u_db_label, sizeof(union cssm_db_attribute_label), f_db_attr_label, pick_label);
static struct cfield f_db_attr_info[] = {U32(CSSM_DB_ATTRIBUTE_INFO, AttributeNameFormat),
                                         UNI(CSSM_DB_ATTRIBUTE_INFO, Label, 0, u_db_label),
                                         U32(CSSM_DB_ATTRIBUTE_INFO, AttributeFormat)};
DESC(d_db_attr_info, CSSM_DB_ATTRIBUTE_INFO, f_db_attr_info);
static struct cfield f_apple_evidence_info[] = {
    U32(CSSM_TP_APPLE_EVIDENCE_INFO, StatusBits), U32(CSSM_TP_APPLE_EVIDENCE_INFO, NumStatusCodes),
    U32S(CSSM_TP_APPLE_EVIDENCE_INFO, StatusCodes, 1), U32(CSSM_TP_APPLE_EVIDENCE_INFO, Index),
    INL(CSSM_TP_APPLE_EVIDENCE_INFO, DlDbHandle, d_dldb), PTR(CSSM_TP_APPLE_EVIDENCE_INFO, UniqueRecord, d_unique_record)};
DESC(d_apple_evidence_info, CSSM_TP_APPLE_EVIDENCE_INFO, f_apple_evidence_info);
static struct cfield f_verify_context[] = {U32(CSSM_TP_VERIFY_CONTEXT, Action), INL(CSSM_TP_VERIFY_CONTEXT, ActionData, d_data),
                                           INL(CSSM_TP_VERIFY_CONTEXT, Crls, d_crlgroup),
                                           PTR(CSSM_TP_VERIFY_CONTEXT, Cred, d_callerauth)};
DESC(d_verify_context, CSSM_TP_VERIFY_CONTEXT, f_verify_context);
static struct cfield f_tp_request_set[] = {U32(CSSM_TP_REQUEST_SET, NumberOfRequests), CTX(CSSM_TP_REQUEST_SET, Requests)};
DESC(d_tp_request_set, CSSM_TP_REQUEST_SET, f_tp_request_set);
static struct cfield f_tp_result_set[] = {U32(CSSM_TP_RESULT_SET, NumberOfResults), CTX(CSSM_TP_RESULT_SET, Results)};
DESC(d_tp_result_set, CSSM_TP_RESULT_SET, f_tp_result_set);
static struct cfield f_tp_confirm_response[] = {U32(CSSM_TP_CONFIRM_RESPONSE, NumberOfResponses),
                                                U32S(CSSM_TP_CONFIRM_RESPONSE, Responses, 0)};
DESC(d_tp_confirm_response, CSSM_TP_CONFIRM_RESPONSE, f_tp_confirm_response);
static struct cfield f_cert_bundle[] = {FIX(CSSM_CERT_BUNDLE, BundleHeader, sizeof(CSSM_CERT_BUNDLE_HEADER), 4),
                                        INL(CSSM_CERT_BUNDLE, Bundle, d_data)};
DESC(d_cert_bundle, CSSM_CERT_BUNDLE, f_cert_bundle);
static struct cfield f_db_attr_data[] = {INL(CSSM_DB_ATTRIBUTE_DATA, Info, d_db_attr_info),
                                         U32(CSSM_DB_ATTRIBUTE_DATA, NumberOfValues),
                                         ARR(CSSM_DB_ATTRIBUTE_DATA, Value, 1, d_data)};
DESC(d_db_attr_data, CSSM_DB_ATTRIBUTE_DATA, f_db_attr_data);
static struct cfield f_db_record_attr_info[] = {U32(CSSM_DB_RECORD_ATTRIBUTE_INFO, DataRecordType),
                                                U32(CSSM_DB_RECORD_ATTRIBUTE_INFO, NumberOfAttributes),
                                                ARR(CSSM_DB_RECORD_ATTRIBUTE_INFO, AttributeInfo, 1, d_db_attr_info)};
DESC(d_db_record_attr_info, CSSM_DB_RECORD_ATTRIBUTE_INFO, f_db_record_attr_info);
static struct cfield f_db_record_attr_data[] = {
    U32(CSSM_DB_RECORD_ATTRIBUTE_DATA, DataRecordType), U32(CSSM_DB_RECORD_ATTRIBUTE_DATA, SemanticInformation),
    U32(CSSM_DB_RECORD_ATTRIBUTE_DATA, NumberOfAttributes),
    ARR(CSSM_DB_RECORD_ATTRIBUTE_DATA, AttributeData, 2, d_db_attr_data)};
DESC(d_db_record_attr_data, CSSM_DB_RECORD_ATTRIBUTE_DATA, f_db_record_attr_data);
static struct cfield f_db_parsing_module[] = {
    U32(CSSM_DB_PARSING_MODULE_INFO, RecordType),
    FIX(CSSM_DB_PARSING_MODULE_INFO, ModuleSubserviceUid, sizeof(CSSM_SUBSERVICE_UID), 4)};
DESC(d_db_parsing_module, CSSM_DB_PARSING_MODULE_INFO, f_db_parsing_module);
static struct cfield f_db_index_info[] = {U32(CSSM_DB_INDEX_INFO, IndexType), U32(CSSM_DB_INDEX_INFO, IndexedDataLocation),
                                          INL(CSSM_DB_INDEX_INFO, Info, d_db_attr_info)};
DESC(d_db_index_info, CSSM_DB_INDEX_INFO, f_db_index_info);
static struct cfield f_unique_record[] = {INL(CSSM_DB_UNIQUE_RECORD, RecordLocator, d_db_index_info),
                                          INL(CSSM_DB_UNIQUE_RECORD, RecordIdentifier, d_data)};
DESC(d_unique_record, CSSM_DB_UNIQUE_RECORD, f_unique_record);
static struct cfield f_db_record_index_info[] = {U32(CSSM_DB_RECORD_INDEX_INFO, DataRecordType),
                                                 U32(CSSM_DB_RECORD_INDEX_INFO, NumberOfIndexes),
                                                 ARR(CSSM_DB_RECORD_INDEX_INFO, IndexInfo, 1, d_db_index_info)};
DESC(d_db_record_index_info, CSSM_DB_RECORD_INDEX_INFO, f_db_record_index_info);
static struct cfield f_dbinfo[] = {U32(CSSM_DBINFO, NumberOfRecordTypes),
                                   ARR(CSSM_DBINFO, DefaultParsingModules, 0, d_db_parsing_module),
                                   ARR(CSSM_DBINFO, RecordAttributeNames, 0, d_db_record_attr_info),
                                   ARR(CSSM_DBINFO, RecordIndexes, 0, d_db_record_index_info),
                                   U32(CSSM_DBINFO, IsLocal),
                                   STR(CSSM_DBINFO, AccessPath),
                                   CTX(CSSM_DBINFO, Reserved)};
DESC(d_dbinfo, CSSM_DBINFO, f_dbinfo);
static struct cfield f_selection_predicate[] = {U32(CSSM_SELECTION_PREDICATE, DbOperator),
                                                INL(CSSM_SELECTION_PREDICATE, Attribute, d_db_attr_data)};
DESC(d_selection_predicate, CSSM_SELECTION_PREDICATE, f_selection_predicate);
static struct cfield f_query[] = {U32(CSSM_QUERY, RecordType), U32(CSSM_QUERY, Conjunctive),
                                  U32(CSSM_QUERY, NumSelectionPredicates),
                                  ARR(CSSM_QUERY, SelectionPredicate, 2, d_selection_predicate),
                                  FIX(CSSM_QUERY, QueryLimits, sizeof(CSSM_QUERY_LIMITS), 4), U32(CSSM_QUERY, QueryFlags)};
DESC(d_query, CSSM_QUERY, f_query);
static struct cfield f_name_list[] = {U32(CSSM_NAME_LIST, NumStrings), STRS(CSSM_NAME_LIST, String, 0)};
DESC(d_name_list, CSSM_NAME_LIST, f_name_list);
static struct cfield f_schema_attr_info[] = {U32(CSSM_DB_SCHEMA_ATTRIBUTE_INFO, AttributeId),
                                             STR(CSSM_DB_SCHEMA_ATTRIBUTE_INFO, AttributeName),
                                             INL(CSSM_DB_SCHEMA_ATTRIBUTE_INFO, AttributeNameID, d_data),
                                             U32(CSSM_DB_SCHEMA_ATTRIBUTE_INFO, DataType)};
DESC(d_schema_attr_info, CSSM_DB_SCHEMA_ATTRIBUTE_INFO, f_schema_attr_info);

static struct cfield f_x509_algid[] = {INL(CSSM_X509_ALGORITHM_IDENTIFIER, algorithm, d_data),
                                       INL(CSSM_X509_ALGORITHM_IDENTIFIER, parameters, d_data)};
DESC(d_x509_algid, CSSM_X509_ALGORITHM_IDENTIFIER, f_x509_algid);
static struct cfield f_x509_tvp[] = {INL(CSSM_X509_TYPE_VALUE_PAIR, type, d_data), U8(CSSM_X509_TYPE_VALUE_PAIR, valueType),
                                     INL(CSSM_X509_TYPE_VALUE_PAIR, value, d_data)};
DESC(d_x509_tvp, CSSM_X509_TYPE_VALUE_PAIR, f_x509_tvp);
static struct cfield f_x509_rdn[] = {U32(CSSM_X509_RDN, numberOfPairs), ARR(CSSM_X509_RDN, AttributeTypeAndValue, 0, d_x509_tvp)};
DESC(d_x509_rdn, CSSM_X509_RDN, f_x509_rdn);
static struct cfield f_x509_name[] = {U32(CSSM_X509_NAME, numberOfRDNs),
                                      ARR(CSSM_X509_NAME, RelativeDistinguishedName, 0, d_x509_rdn)};
DESC(d_x509_name, CSSM_X509_NAME, f_x509_name);
static struct cfield f_x509_spki[] = {INL(CSSM_X509_SUBJECT_PUBLIC_KEY_INFO, algorithm, d_x509_algid),
                                      INL(CSSM_X509_SUBJECT_PUBLIC_KEY_INFO, subjectPublicKey, d_data)};
DESC(d_x509_spki, CSSM_X509_SUBJECT_PUBLIC_KEY_INFO, f_x509_spki);
static struct cfield f_x509_time[] = {U8(CSSM_X509_TIME, timeType), INL(CSSM_X509_TIME, time, d_data)};
DESC(d_x509_time, CSSM_X509_TIME, f_x509_time);
static struct cfield f_x509_validity[] = {INL(CSSM_X509_VALIDITY, notBefore, d_x509_time),
                                          INL(CSSM_X509_VALIDITY, notAfter, d_x509_time)};
DESC(d_x509_validity, CSSM_X509_VALIDITY, f_x509_validity);
static struct cfield f_x509_tagvalue[] = {U8(CSSM_X509EXT_TAGandVALUE, type), INL(CSSM_X509EXT_TAGandVALUE, value, d_data)};
DESC(d_x509_tagvalue, CSSM_X509EXT_TAGandVALUE, f_x509_tagvalue);

static const struct cdesc *ce_desc(const CSSM_DATA *oid);

static struct cfield f_x509_ext_pair[] = {INL(CSSM_X509EXT_PAIR, tagAndValue, d_x509_tagvalue),
                                          CTX(CSSM_X509EXT_PAIR, parsedValue)};
DESC(d_x509_ext_pair, CSSM_X509EXT_PAIR, f_x509_ext_pair);
static int pick_extension(uint32_t format) { return format <= 2 ? (int)format : -1; }
static struct cfield f_x509_ext_value[] = {V(CK_PTR, 0, &d_x509_tagvalue), {CK_TPTR, 0, 0, 0, 0, NULL, ce_desc, 0},
                                           V(CK_PTR, 0, &d_x509_ext_pair)};
UDESC(u_x509_ext_value, sizeof(union cssm_x509ext_value), f_x509_ext_value, pick_extension);
static struct cfield f_x509_extension[] = {INL(CSSM_X509_EXTENSION, extnId, d_data), U32(CSSM_X509_EXTENSION, critical),
                                           U32(CSSM_X509_EXTENSION, format), UNI(CSSM_X509_EXTENSION, value, 2, u_x509_ext_value),
                                           INL(CSSM_X509_EXTENSION, BERvalue, d_data)};
DESC(d_x509_extension, CSSM_X509_EXTENSION, f_x509_extension);
static struct cfield f_x509_extensions[] = {U32(CSSM_X509_EXTENSIONS, numberOfExtensions),
                                            ARR(CSSM_X509_EXTENSIONS, extensions, 0, d_x509_extension)};
DESC(d_x509_extensions, CSSM_X509_EXTENSIONS, f_x509_extensions);
static struct cfield f_x509_tbs[] = {INL(CSSM_X509_TBS_CERTIFICATE, version, d_data),
                                     INL(CSSM_X509_TBS_CERTIFICATE, serialNumber, d_data),
                                     INL(CSSM_X509_TBS_CERTIFICATE, signature, d_x509_algid),
                                     INL(CSSM_X509_TBS_CERTIFICATE, issuer, d_x509_name),
                                     INL(CSSM_X509_TBS_CERTIFICATE, validity, d_x509_validity),
                                     INL(CSSM_X509_TBS_CERTIFICATE, subject, d_x509_name),
                                     INL(CSSM_X509_TBS_CERTIFICATE, subjectPublicKeyInfo, d_x509_spki),
                                     INL(CSSM_X509_TBS_CERTIFICATE, issuerUniqueIdentifier, d_data),
                                     INL(CSSM_X509_TBS_CERTIFICATE, subjectUniqueIdentifier, d_data),
                                     INL(CSSM_X509_TBS_CERTIFICATE, extensions, d_x509_extensions)};
DESC(d_x509_tbs, CSSM_X509_TBS_CERTIFICATE, f_x509_tbs);
static struct cfield f_x509_signature[] = {INL(CSSM_X509_SIGNATURE, algorithmIdentifier, d_x509_algid),
                                           INL(CSSM_X509_SIGNATURE, encrypted, d_data)};
DESC(d_x509_signature, CSSM_X509_SIGNATURE, f_x509_signature);
static struct cfield f_x509_signed[] = {INL(CSSM_X509_SIGNED_CERTIFICATE, certificate, d_x509_tbs),
                                        INL(CSSM_X509_SIGNED_CERTIFICATE, signature, d_x509_signature)};
DESC(d_x509_signed, CSSM_X509_SIGNED_CERTIFICATE, f_x509_signed);
static struct cfield f_x509_revoked_entry[] = {INL(CSSM_X509_REVOKED_CERT_ENTRY, certificateSerialNumber, d_data),
                                               INL(CSSM_X509_REVOKED_CERT_ENTRY, revocationDate, d_x509_time),
                                               INL(CSSM_X509_REVOKED_CERT_ENTRY, extensions, d_x509_extensions)};
DESC(d_x509_revoked_entry, CSSM_X509_REVOKED_CERT_ENTRY, f_x509_revoked_entry);

static struct cfield f_ce_general_name[] = {U32(CE_GeneralName, nameType), U32(CE_GeneralName, berEncoded),
                                            INL(CE_GeneralName, name, d_data)};
DESC(d_ce_general_name, CE_GeneralName, f_ce_general_name);
static struct cfield f_ce_general_names[] = {U32(CE_GeneralNames, numNames), ARR(CE_GeneralNames, generalName, 0, d_ce_general_name)};
DESC(d_ce_general_names, CE_GeneralNames, f_ce_general_names);
static struct cfield f_ce_akid[] = {U32(CE_AuthorityKeyID, keyIdentifierPresent), INL(CE_AuthorityKeyID, keyIdentifier, d_data),
                                    U32(CE_AuthorityKeyID, generalNamesPresent), PTR(CE_AuthorityKeyID, generalNames, d_ce_general_names),
                                    U32(CE_AuthorityKeyID, serialNumberPresent), INL(CE_AuthorityKeyID, serialNumber, d_data)};
DESC(d_ce_akid, CE_AuthorityKeyID, f_ce_akid);
static struct cfield f_ce_eku[] = {U32(CE_ExtendedKeyUsage, numPurposes), ARR(CE_ExtendedKeyUsage, purposes, 0, d_data)};
DESC(d_ce_eku, CE_ExtendedKeyUsage, f_ce_eku);
static struct cfield f_ce_policy_qualifier[] = {INL(CE_PolicyQualifierInfo, policyQualifierId, d_data),
                                                INL(CE_PolicyQualifierInfo, qualifier, d_data)};
DESC(d_ce_policy_qualifier, CE_PolicyQualifierInfo, f_ce_policy_qualifier);
static struct cfield f_ce_policy_info[] = {INL(CE_PolicyInformation, certPolicyId, d_data),
                                           U32(CE_PolicyInformation, numPolicyQualifiers),
                                           ARR(CE_PolicyInformation, policyQualifiers, 1, d_ce_policy_qualifier)};
DESC(d_ce_policy_info, CE_PolicyInformation, f_ce_policy_info);
static struct cfield f_ce_policies[] = {U32(CE_CertPolicies, numPolicies), ARR(CE_CertPolicies, policies, 0, d_ce_policy_info)};
DESC(d_ce_policies, CE_CertPolicies, f_ce_policies);
static int pick_dp_name(uint32_t type) { return type <= 1 ? (int)type : -1; }
static struct cfield f_ce_dpn[] = {V(CK_PTR, 0, &d_ce_general_names), V(CK_PTR, 0, &d_x509_rdn)};
UDESC(u_ce_dpn, sizeof(void *), f_ce_dpn, pick_dp_name);
static struct cfield f_ce_dp_name[] = {U32(CE_DistributionPointName, nameType), UNI(CE_DistributionPointName, dpn, 0, u_ce_dpn)};
DESC(d_ce_dp_name, CE_DistributionPointName, f_ce_dp_name);
static struct cfield f_ce_dist_point[] = {PTR(CE_CRLDistributionPoint, distPointName, d_ce_dp_name),
                                          U32(CE_CRLDistributionPoint, reasonsPresent), U8(CE_CRLDistributionPoint, reasons),
                                          PTR(CE_CRLDistributionPoint, crlIssuer, d_ce_general_names)};
DESC(d_ce_dist_point, CE_CRLDistributionPoint, f_ce_dist_point);
static struct cfield f_ce_dist_points[] = {U32(CE_CRLDistPointsSyntax, numDistPoints),
                                           ARR(CE_CRLDistPointsSyntax, distPoints, 0, d_ce_dist_point)};
DESC(d_ce_dist_points, CE_CRLDistPointsSyntax, f_ce_dist_points);
static struct cfield f_ce_access_desc[] = {INL(CE_AccessDescription, accessMethod, d_data),
                                           INL(CE_AccessDescription, accessLocation, d_ce_general_name)};
DESC(d_ce_access_desc, CE_AccessDescription, f_ce_access_desc);
static struct cfield f_ce_aia[] = {U32(CE_AuthorityInfoAccess, numAccessDescriptions),
                                   ARR(CE_AuthorityInfoAccess, accessDescriptions, 0, d_ce_access_desc)};
DESC(d_ce_aia, CE_AuthorityInfoAccess, f_ce_aia);

static struct cfield f_ssl_options[] = {U32(CSSM_APPLE_TP_SSL_OPTIONS, Version), U32(CSSM_APPLE_TP_SSL_OPTIONS, ServerNameLen),
                                        BYTES(CSSM_APPLE_TP_SSL_OPTIONS, ServerName, 1), U32(CSSM_APPLE_TP_SSL_OPTIONS, Flags)};
DESC(d_ssl_options, CSSM_APPLE_TP_SSL_OPTIONS, f_ssl_options);
static struct cfield f_smime_options[] = {U32(CSSM_APPLE_TP_SMIME_OPTIONS, Version), U16(CSSM_APPLE_TP_SMIME_OPTIONS, IntendedUsage),
                                          U32(CSSM_APPLE_TP_SMIME_OPTIONS, SenderEmailLen),
                                          BYTES(CSSM_APPLE_TP_SMIME_OPTIONS, SenderEmail, 2)};
DESC(d_smime_options, CSSM_APPLE_TP_SMIME_OPTIONS, f_smime_options);
static struct cfield f_crl_options[] = {U32(CSSM_APPLE_TP_CRL_OPTIONS, Version), U32(CSSM_APPLE_TP_CRL_OPTIONS, CrlFlags),
                                        PTR(CSSM_APPLE_TP_CRL_OPTIONS, crlStore, d_dldb)};
DESC(d_crl_options, CSSM_APPLE_TP_CRL_OPTIONS, f_crl_options);

static struct cfield f_pbkdf2[] = {INL(CSSM_PKCS5_PBKDF2_PARAMS, Passphrase, d_data),
                                   U32(CSSM_PKCS5_PBKDF2_PARAMS, PseudoRandomFunction)};
DESC(d_pbkdf2_params, CSSM_PKCS5_PBKDF2_PARAMS, f_pbkdf2);
static struct cfield f_pbkdf1[] = {INL(CSSM_PKCS5_PBKDF1_PARAMS, Passphrase, d_data),
                                   INL(CSSM_PKCS5_PBKDF1_PARAMS, InitVector, d_data)};
DESC(d_pbkdf1_params, CSSM_PKCS5_PBKDF1_PARAMS, f_pbkdf1);

static struct cdesc *all[] = {
    &d_pbkdf2_params, &d_pbkdf1_params,
    &d_data, &d_u16, &d_u32, &d_header, &d_fixed12, &d_key, &d_wrap_key, &d_date, &d_range, &d_version_ptr, &d_key_size,
    &d_dldb, &d_subservice_uid, &d_net_address, &d_crypto, &d_list, &d_tuple, &d_tuplegroup, &d_sample, &d_samplegroup,
    &d_encoded_cert, &d_parsed_cert, &d_cert_pair, &u_certgroup, &d_certgroup, &d_base_certs, &d_access_credentials,
    &d_authgroup, &d_validity, &d_acl_prototype, &d_acl_owner, &d_acl_entry_input, &d_rcc, &d_acl_entry_info,
    &d_acl_edit, &u_attribute, &d_context_attribute, &d_context, &d_tp_authority_id, &d_cl_field, &d_policy_field,
    &d_policyinfo, &d_dl_db_list, &d_callerauth, &d_encoded_crl, &d_parsed_crl, &d_crl_pair, &u_crlgroup, &d_crlgroup,
    &d_evidence, &d_verify_result, &u_db_label, &d_db_attr_info, &d_apple_evidence_info, &d_verify_context,
    &d_tp_request_set, &d_tp_result_set, &d_tp_confirm_response, &d_cert_bundle, &d_db_attr_data, &d_db_record_attr_info,
    &d_db_record_attr_data, &d_db_parsing_module, &d_db_index_info, &d_unique_record, &d_db_record_index_info, &d_dbinfo,
    &d_selection_predicate, &d_query, &d_name_list, &d_schema_attr_info, &d_x509_algid, &d_x509_tvp, &d_x509_rdn,
    &d_x509_name, &d_x509_spki, &d_x509_time, &d_x509_validity, &d_x509_tagvalue, &d_x509_ext_pair, &u_x509_ext_value,
    &d_x509_extension, &d_x509_extensions, &d_x509_tbs, &d_x509_signature, &d_x509_signed, &d_x509_revoked_entry,
    &d_ce_general_name, &d_ce_general_names, &d_ce_akid, &d_ce_eku, &d_ce_policy_qualifier, &d_ce_policy_info,
    &d_ce_policies, &u_ce_dpn, &d_ce_dp_name, &d_ce_dist_point, &d_ce_dist_points, &d_ce_access_desc, &d_ce_aia,
    &d_ssl_options, &d_smime_options, &d_crl_options,
};

static unsigned align_up(unsigned v, unsigned a) { return (v + a - 1) / a * a; }

static void sizes(const struct cfield *f, unsigned *gs, unsigned *ga, unsigned *hs, unsigned *ha);

static void layout(struct cdesc *d)
{
    if (d->gsize) return;
    unsigned goff = 0, gmax = 1, hoff = 0, hmax = 1, gsize = 0, hsize = 0;
    for (unsigned k = 0; k < d->n; ++k) {
        struct cfield *f = &d->f[k];
        unsigned gs, ga, hs, ha;
        sizes(f, &gs, &ga, &hs, &ha);
        if (ga > gmax) gmax = ga;
        if (ha > hmax) hmax = ha;
        if (d->is_union) {
            f->goff = 0;
            if (gs > gsize) gsize = gs;
            if (hs > hsize) hsize = hs;
            continue;
        }
        goff = align_up(goff, ga);
        hoff = align_up(hoff, ha);
        f->goff = (uint16_t)goff;
        if (hoff != f->hoff) s32_error("security: %s field %u host offset %u, expected %u", d->name, k, f->hoff, hoff);
        goff += gs;
        hoff += hs;
    }
    if (!d->is_union) {
        gsize = goff;
        hsize = hoff;
    }
    d->gsize = (uint16_t)align_up(gsize, gmax);
    d->galign = (uint16_t)gmax;
    d->halign = (uint16_t)hmax;
    if (align_up(hsize, hmax) != d->hsize)
        s32_error("security: %s host size %u, expected %u", d->name, d->hsize, align_up(hsize, hmax));
}

static void sizes(const struct cfield *f, unsigned *gs, unsigned *ga, unsigned *hs, unsigned *ha)
{
    switch (f->kind) {
    case CK_U8: *gs = *ga = *hs = *ha = 1; return;
    case CK_U16: *gs = *ga = *hs = *ha = 2; return;
    case CK_U32: *gs = *ga = *hs = *ha = 4; return;
    case CK_U64: *gs = *hs = *ha = 8; *ga = 4; return;
    case CK_FIXED: *gs = *hs = f->size; *ga = *ha = f->align; return;
    case CK_INLINE: case CK_UNION: case CK_LIST: {
        struct cdesc *s = (struct cdesc *)f->sub;
        layout(s);
        *gs = s->gsize;
        *ga = s->galign;
        *hs = align_up(s->hsize, s->halign);
        *ha = s->halign;
        return;
    }
    case CK_TYPED: *gs = 8; *ga = 4; *hs = 16; *ha = 8; return;
    default: *gs = *ga = 4; *hs = *ha = 8; return;
    }
}

void cssm_layouts_init(void)
{
    for (size_t k = 0; k < sizeof(all) / sizeof(all[0]); ++k) layout(all[k]);
}

static int oid_is(const CSSM_DATA *oid, const CSSM_OID *want)
{
    return oid && oid->Data && want && oid->Length == want->Length && !memcmp(oid->Data, want->Data, want->Length);
}

const struct cdesc *cssm_cl_value_desc(const CSSM_DATA *oid)
{
    static const struct {
        const CSSM_OID *oid;
        const struct cdesc *d;
    } table[] = {
        {&CSSMOID_X509V1IssuerNameCStruct, &d_x509_name},
        {&CSSMOID_X509V1SubjectNameCStruct, &d_x509_name},
        {&CSSMOID_X509V1ValidityNotBefore, &d_x509_time},
        {&CSSMOID_X509V1ValidityNotAfter, &d_x509_time},
        {&CSSMOID_X509V1SignatureAlgorithm, &d_x509_algid},
        {&CSSMOID_X509V1SignatureAlgorithmTBS, &d_x509_algid},
        {&CSSMOID_X509V1SubjectPublicKeyAlgorithm, &d_x509_algid},
        {&CSSMOID_X509V1SubjectPublicKeyCStruct, &d_x509_spki},
        {&CSSMOID_CSSMKeyStruct, &d_key},
        {&CSSMOID_X509V3SignedCertificateCStruct, &d_x509_signed},
        {&CSSMOID_X509V3CertificateCStruct, &d_x509_tbs},
        {&CSSMOID_X509V1SignatureCStruct, &d_x509_signature},
        {&CSSMOID_X509V3CertificateExtensionCStruct, &d_x509_extension},
        {&CSSMOID_X509V3CertificateExtensionsCStruct, &d_x509_extensions},
        {&CSSMOID_X509V1CRLIssuerNameCStruct, &d_x509_name},
        {&CSSMOID_X509V1CRLThisUpdate, &d_x509_time},
        {&CSSMOID_X509V1CRLNextUpdate, &d_x509_time},
        {&CSSMOID_X509V1CRLRevokedEntryCStruct, &d_x509_revoked_entry},
        {&CSSMOID_X509V2CRLSingleExtensionCStruct, &d_x509_extension},
        {&CSSMOID_X509V2CRLAllExtensionsCStruct, &d_x509_extensions},
    };
    for (size_t k = 0; k < sizeof(table) / sizeof(table[0]); ++k)
        if (oid_is(oid, table[k].oid)) return table[k].d;
    return ce_desc(oid) ? &d_x509_extension : NULL;
}

static const struct cdesc *ce_desc(const CSSM_DATA *oid)
{
    static const struct {
        const CSSM_OID *oid;
        const struct cdesc *d;
    } table[] = {
        {&CSSMOID_SubjectKeyIdentifier, &d_data},     {&CSSMOID_KeyUsage, &d_u16},
        {&CSSMOID_SubjectAltName, &d_ce_general_names}, {&CSSMOID_IssuerAltName, &d_ce_general_names},
        {&CSSMOID_BasicConstraints, &d_fixed12},      {&CSSMOID_CrlNumber, &d_u32},
        {&CSSMOID_CrlReason, &d_u32},                 {&CSSMOID_DeltaCrlIndicator, &d_u32},
        {&CSSMOID_CrlDistributionPoints, &d_ce_dist_points}, {&CSSMOID_CertificatePolicies, &d_ce_policies},
        {&CSSMOID_AuthorityKeyIdentifier, &d_ce_akid}, {&CSSMOID_ExtendedKeyUsage, &d_ce_eku},
        {&CSSMOID_AuthorityInfoAccess, &d_ce_aia},    {&CSSMOID_SubjectInfoAccess, &d_ce_aia},
        {&CSSMOID_NetscapeCertType, &d_u16},
    };
    for (size_t k = 0; k < sizeof(table) / sizeof(table[0]); ++k)
        if (oid_is(oid, table[k].oid)) return table[k].d;
    return NULL;
}

const struct cdesc *cssm_policy_value_desc(const CSSM_DATA *oid)
{
    if (oid_is(oid, &CSSMOID_APPLE_TP_SSL) || oid_is(oid, &CSSMOID_APPLE_TP_EAP) || oid_is(oid, &CSSMOID_APPLE_TP_IP_SEC))
        return &d_ssl_options;
    if (oid_is(oid, &CSSMOID_APPLE_TP_SMIME) || oid_is(oid, &CSSMOID_APPLE_TP_ICHAT)) return &d_smime_options;
    if (oid_is(oid, &CSSMOID_APPLE_TP_REVOCATION_CRL)) return &d_crl_options;
    return NULL;
}

void conv_init(struct conv *cv, const struct cssm_alloc *alloc, int keep)
{
    memset(cv, 0, sizeof(*cv));
    cv->alloc = alloc;
    cv->keep = keep;
}

struct bundle {
    uint32_t top;
    int kind;
    void *host;
    uint64_t extra;
    uint32_t *blocks;
    unsigned n, cap;
    struct bundle *next;
};

static struct bundle *bundles;
static pthread_mutex_t bundle_lock = PTHREAD_MUTEX_INITIALIZER;

static void bundle_add(struct conv *cv, uint32_t g)
{
    if (!g) return;
    if (!cv->bundle) cv->bundle = calloc(1, sizeof(*cv->bundle));
    struct bundle *b = cv->bundle;
    if (b->n == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 8;
        b->blocks = realloc(b->blocks, b->cap * sizeof(*b->blocks));
    }
    b->blocks[b->n++] = g;
}

void bundle_destroy(struct bundle *b)
{
    if (!b) return;
    for (unsigned k = 0; k < b->n; ++k) gfree(b->blocks[k]);
    free(b->blocks);
    free(b);
}

void bundle_publish(struct conv *cv, uint32_t top, int kind, void *host, uint64_t extra)
{
    struct bundle *b = cv->bundle;
    if (!b) b = calloc(1, sizeof(*b));
    cv->bundle = NULL;
    b->top = top;
    b->kind = kind;
    b->host = host;
    b->extra = extra;
    pthread_mutex_lock(&bundle_lock);
    b->next = bundles;
    bundles = b;
    pthread_mutex_unlock(&bundle_lock);
}

void *bundle_find(uint32_t top, int kind)
{
    if (!top) return NULL;
    pthread_mutex_lock(&bundle_lock);
    struct bundle *b = bundles;
    while (b && (b->top != top || b->kind != kind)) b = b->next;
    void *host = b ? b->host : NULL;
    pthread_mutex_unlock(&bundle_lock);
    return host;
}

struct bundle *bundle_take(uint32_t top, int kind)
{
    if (!top) return NULL;
    pthread_mutex_lock(&bundle_lock);
    struct bundle **link = &bundles;
    while (*link && ((*link)->top != top || (*link)->kind != kind)) link = &(*link)->next;
    struct bundle *b = *link;
    if (b) *link = b->next;
    pthread_mutex_unlock(&bundle_lock);
    return b;
}

void *bundle_host(const struct bundle *b) { return b ? b->host : NULL; }
uint64_t bundle_extra(const struct bundle *b) { return b ? b->extra : 0; }

void bundle_attach(struct conv *cv, const void *object)
{
    struct bundle *b = cv->bundle;
    cv->bundle = NULL;
    if (!b) return;
    for (unsigned k = 0; k < b->n; ++k) cf_free_with_object(object, b->blocks[k], cf_guest_allocator());
    free(b->blocks);
    free(b);
}

void conv_done(struct conv *cv)
{
    for (unsigned k = 0; k < cv->nblocks; ++k) free(cv->blocks[k]);
    free(cv->blocks);
    free(cv->pairs);
    bundle_destroy(cv->bundle);
    memset(cv, 0, sizeof(*cv));
}

void *conv_host(struct conv *cv, size_t size)
{
    if (!size) size = 1;
    if (cv->halloc) {
        void *p = cv->halloc(cv->href, size);
        if (p) memset(p, 0, size);
        return p;
    }
    void *p = calloc(1, size);
    if (!p) s32_fatal("security: out of memory converting a CSSM structure");
    if (cv->nblocks == cv->cblocks) {
        cv->cblocks = cv->cblocks ? cv->cblocks * 2 : 16;
        cv->blocks = realloc(cv->blocks, cv->cblocks * sizeof(*cv->blocks));
    }
    cv->blocks[cv->nblocks++] = p;
    return p;
}

static void pair_add(struct conv *cv, const void *host, uint32_t guest)
{
    if (cv->npairs == cv->cpairs) {
        cv->cpairs = cv->cpairs ? cv->cpairs * 2 : 16;
        cv->pairs = realloc(cv->pairs, cv->cpairs * sizeof(*cv->pairs));
    }
    cv->pairs[cv->npairs++] = (struct pair){host, guest};
}

static uint32_t pair_guest(const struct conv *cv, const void *host)
{
    for (unsigned k = 0; k < cv->npairs; ++k)
        if (cv->pairs[k].host == host) return cv->pairs[k].guest;
    return 0;
}

static uint32_t guest_call_alloc(const struct cssm_alloc *a, size_t size)
{
    if (size > UINT32_MAX) return 0;
    if (a && a->malloc_fn) {
        const uint32_t args[2] = {(uint32_t)size, a->ref};
        uint32_t g = (uint32_t)cpu_call(a->malloc_fn, args, 2);
        if (g) memset(g2h(g), 0, size);
        return g;
    }
    return gcalloc(1, size ? size : 1);
}

uint32_t conv_guest(struct conv *cv, size_t size)
{
    if (cv->keep) {
        uint32_t g = gcalloc(1, size ? size : 1);
        bundle_add(cv, g);
        return g;
    }
    return guest_call_alloc(cv->alloc, size);
}

void cssm_free_guest(const struct cssm_alloc *a, uint32_t g)
{
    if (!g) return;
    if (a && a->free_fn) {
        const uint32_t args[2] = {g, a->ref};
        cpu_call(a->free_fn, args, 2);
    } else gfree(g);
}

void conv_release_host(struct conv *cv, void *host)
{
    if (!host || cv->keep || pair_guest(cv, host)) return;
    for (unsigned k = 0; k < cv->nblocks; ++k)
        if (cv->blocks[k] == host) return;
    if (h_in_guest(host)) cssm_free_guest(cv->alloc, h2g(host));
    else if (malloc_size(host)) free(host);
}

uint32_t cssm_leaf_out(struct conv *cv, const void *p, size_t size)
{
    if (!p) return 0;
    if (h_in_guest(p)) return h2g(p);
    if (size > UINT32_MAX) return 0;
    uint32_t g = cv->keep ? gmalloc(size ? size : 1) : guest_call_alloc(cv->alloc, size);
    if (!g) return 0;
    if (size) memcpy(g2h(g), p, size);
    if (cv->keep) bundle_add(cv, g);
    else if (malloc_size(p)) free((void *)p);
    return g;
}

CSSM_HANDLE cssm_handle_in(uint32_t g)
{
    if (handle_is(g)) return (CSSM_HANDLE)(intptr_t)handle_host(g);
    return (CSSM_HANDLE)g;
}

uint32_t cssm_handle_out(CSSM_HANDLE h) { return h ? handle_for_opaque((const void *)(intptr_t)h) : 0; }

static void *ctx_in(uint32_t g) { return handle_is(g) ? handle_host(g) : gp(g); }

static uint32_t ctx_out(const void *h)
{
    if (!h) return 0;
    if (h_in_guest(h)) return h2g(h);
    return handle_for_opaque(h);
}

struct cbrec {
    uint32_t fn, ctx;
    int kind;
    struct cbrec *next;
};

static struct cbrec *cbrecs;
static pthread_mutex_t cb_lock = PTHREAD_MUTEX_INITIALIZER;

static struct cbrec *cbrec_for(uint32_t fn, uint32_t ctx, int kind)
{
    pthread_mutex_lock(&cb_lock);
    struct cbrec *r = cbrecs;
    while (r && (r->fn != fn || r->ctx != ctx || r->kind != kind)) r = r->next;
    if (!r && (r = calloc(1, sizeof(*r)))) {
        r->fn = fn;
        r->ctx = ctx;
        r->kind = kind;
        r->next = cbrecs;
        cbrecs = r;
    }
    pthread_mutex_unlock(&cb_lock);
    return r;
}

static struct cbrec *cbrec_known(const void *p, int kind)
{
    pthread_mutex_lock(&cb_lock);
    struct cbrec *r = cbrecs;
    while (r && (r != p || r->kind != kind)) r = r->next;
    pthread_mutex_unlock(&cb_lock);
    return r;
}

static void in_struct(struct conv *cv, const struct cdesc *d, uint32_t g, uint8_t *h, int depth);
static void out_struct(struct conv *cv, const struct cdesc *d, const uint8_t *h, uint32_t g, int depth);
static uint32_t default_memory_funcs(void);

static CSSM_RETURN crypto_entry(CSSM_DATA_PTR out, void *context)
{
    struct cbrec *r = cbrec_known(context, CB_CRYPTO);
    if (!r || !out) return CSSMERR_CSSM_INVALID_POINTER;
    uint32_t g = gcalloc(1, 8);
    gw32(g, out->Length > UINT32_MAX ? 0 : (uint32_t)out->Length);
    gw32(g + 4, out->Data && h_in_guest(out->Data) ? h2g(out->Data) : 0);
    const uint32_t args[2] = {g, r->ctx};
    CSSM_RETURN result = (CSSM_RETURN)(uint32_t)cpu_call(r->fn, args, 2);
    out->Length = gr32(g);
    out->Data = gp(gr32(g + 4));
    gfree(g);
    return result;
}

static void *memfuncs_alloc(void *ref, size_t size)
{
    const CSSM_MEMORY_FUNCS *m = ref;
    return m && m->malloc_func ? m->malloc_func(size, m->AllocRef) : NULL;
}

static CSSM_RETURN list_callback(struct cbrec *r, const CSSM_LIST *request, void *response, const CSSM_MEMORY_FUNCS *mf,
                                 const struct cdesc *response_desc)
{
    struct conv cv;
    conv_init(&cv, NULL, 1);
    uint32_t gl = request ? conv_guest(&cv, d_list.gsize) : 0;
    if (gl) out_struct(&cv, &d_list, (const uint8_t *)request, gl, 0);
    uint32_t gr = conv_guest(&cv, response_desc->gsize);
    const uint32_t args[4] = {gl, gr, r->ctx, default_memory_funcs()};
    CSSM_RETURN result = (CSSM_RETURN)(uint32_t)cpu_call(r->fn, args, 4);
    if (result == CSSM_OK && response) {
        struct conv back;
        conv_init(&back, NULL, 0);
        back.halloc = memfuncs_alloc;
        back.href = (void *)mf;
        in_struct(&back, response_desc, gr, response, 0);
        conv_done(&back);
    }
    conv_done(&cv);
    return result;
}

static CSSM_RETURN challenge_entry(const CSSM_LIST *challenge, CSSM_SAMPLEGROUP_PTR response, void *context,
                                   const CSSM_MEMORY_FUNCS *mf)
{
    struct cbrec *r = cbrec_known(context, CB_CHALLENGE);
    return r ? list_callback(r, challenge, response, mf, &d_samplegroup) : CSSMERR_CSSM_INVALID_POINTER;
}

static CSSM_RETURN subject_entry(const CSSM_LIST *request, CSSM_LIST_PTR response, void *context, const CSSM_MEMORY_FUNCS *mf)
{
    struct cbrec *r = cbrec_known(context, CB_SUBJECT);
    return r ? list_callback(r, request, response, mf, &d_list) : CSSMERR_CSSM_INVALID_POINTER;
}

static void *callback_entry(int kind)
{
    switch (kind) {
    case CB_CRYPTO: return (void *)crypto_entry;
    case CB_CHALLENGE: return (void *)challenge_entry;
    case CB_SUBJECT: return (void *)subject_entry;
    default: return NULL;
    }
}

static uint32_t g_count(const struct cdesc *owner, uint32_t g_owner, int idx)
{
    if (idx < 0 || idx >= owner->n) return 0;
    const struct cfield *c = &owner->f[idx];
    uint32_t at = g_owner + c->goff;
    uint32_t v = c->kind == CK_U8 ? gr8(at) : c->kind == CK_U16 ? gr16(at) : gr32(at);
    return v;
}

static uint32_t h_count(const struct cdesc *owner, const uint8_t *h_owner, int idx)
{
    if (idx < 0 || idx >= owner->n) return 0;
    const struct cfield *c = &owner->f[idx];
    const uint8_t *at = h_owner + c->hoff;
    if (c->kind == CK_U8) return *at;
    if (c->kind == CK_U16) return *(const uint16_t *)at;
    if (c->kind == CK_SIZE) return *(const uint64_t *)at > UINT32_MAX ? UINT32_MAX : (uint32_t) * (const uint64_t *)at;
    return *(const uint32_t *)at;
}

static void list_in(struct conv *cv, uint32_t g, CSSM_LIST *h, int depth)
{
    h->ListType = gr32(g);
    CSSM_LIST_ELEMENT *prev = NULL;
    uint32_t e = gr32(g + 4);
    for (unsigned n = 0; e && n < MAX_LIST && depth < MAX_DEPTH; ++n) {
        CSSM_LIST_ELEMENT *he = conv_host(cv, sizeof(*he));
        pair_add(cv, he, e);
        he->WordID = gr32(e + 4);
        he->ElementType = gr32(e + 8);
        if (he->ElementType == CSSM_LIST_ELEMENT_SUBLIST) list_in(cv, e + 12, &he->Element.Sublist, depth + 1);
        else if (he->ElementType == CSSM_LIST_ELEMENT_DATUM) in_struct(cv, &d_data, e + 12, (uint8_t *)&he->Element.Word, depth + 1);
        if (prev) prev->NextElement = he;
        else h->Head = he;
        prev = he;
        e = gr32(e);
    }
    h->Tail = prev;
}

static void list_out(struct conv *cv, const CSSM_LIST *h, uint32_t g, int depth)
{
    gw32(g, h->ListType);
    uint32_t prev = 0, head = 0;
    const CSSM_LIST_ELEMENT *he = h->Head;
    for (unsigned n = 0; he && n < MAX_LIST && depth < MAX_DEPTH; ++n) {
        const CSSM_LIST_ELEMENT *next = he->NextElement;
        uint32_t ge = pair_guest(cv, he);
        if (!ge) ge = conv_guest(cv, GUEST_ELEMENT);
        if (!ge) break;
        gw32(ge, 0);
        gw32(ge + 4, he->WordID);
        gw32(ge + 8, he->ElementType);
        if (he->ElementType == CSSM_LIST_ELEMENT_SUBLIST) list_out(cv, &he->Element.Sublist, ge + 12, depth + 1);
        else if (he->ElementType == CSSM_LIST_ELEMENT_DATUM) out_struct(cv, &d_data, (const uint8_t *)&he->Element.Word, ge + 12, depth + 1);
        if (prev) gw32(prev, ge);
        else head = ge;
        prev = ge;
        conv_release_host(cv, (void *)he);
        he = next;
    }
    gw32(g + 4, head);
    gw32(g + 8, prev);
}

void *cssm_typed_in(struct conv *cv, const struct cdesc *d, uint32_t g, CSSM_DATA *out)
{
    uint32_t length = gr32(g), data = gr32(g + 4);
    if (d && data && length >= d->gsize) {
        uint8_t *hp = conv_host(cv, d->hsize);
        in_struct(cv, d, data, hp, 1);
        pair_add(cv, hp, data);
        out->Length = d->hsize;
        out->Data = hp;
        return hp;
    }
    out->Length = length;
    out->Data = gp(data);
    return out->Data;
}

uint32_t cssm_typed_out(struct conv *cv, const struct cdesc *d, const CSSM_DATA *h, uint32_t g)
{
    if (d && h->Data && h->Length == d->hsize) {
        uint32_t gd = pair_guest(cv, h->Data);
        if (!gd) gd = conv_guest(cv, d->gsize);
        if (gd) out_struct(cv, d, h->Data, gd, 1);
        gw32(g, d->gsize);
        gw32(g + 4, gd);
        conv_release_host(cv, h->Data);
        return gd;
    }
    gw32(g, h->Length > UINT32_MAX ? UINT32_MAX : (uint32_t)h->Length);
    uint32_t gd = cssm_leaf_out(cv, h->Data, h->Length);
    gw32(g + 4, gd);
    return gd;
}

static void in_field(struct conv *cv, const struct cfield *f, uint32_t g, uint8_t *h, const struct cdesc *owner,
                     uint32_t g_owner, uint8_t *h_owner, int depth)
{
    switch (f->kind) {
    case CK_U8: case CK_U16: case CK_U32: case CK_FIXED: memcpy(h, g2h(g), f->kind == CK_FIXED ? f->size : f->kind == CK_U8 ? 1 : f->kind == CK_U16 ? 2 : 4); break;
    case CK_U64: memcpy(h, g2h(g), 8); break;
    case CK_SIZE: *(uint64_t *)h = gr32(g); break;
    case CK_HANDLE: *(CSSM_HANDLE *)h = cssm_handle_in(gr32(g)); break;
    case CK_BYTES: case CK_STR: case CK_U32S: *(void **)h = gp(gr32(g)); break;
    case CK_CTX: *(void **)h = ctx_in(gr32(g)); break;
    case CK_STRS: {
        uint32_t n = g_count(owner, g_owner, f->ref), p = gr32(g);
        if (!p || n > MAX_COUNT) break;
        char **list = conv_host(cv, (n ? n : 1) * sizeof(char *));
        for (uint32_t k = 0; k < n; ++k) list[k] = gp(gr32(p + 4 * k));
        *(char ***)h = list;
        break;
    }
    case CK_PTR: case CK_ARRAY: {
        uint32_t p = gr32(g);
        uint32_t n = f->kind == CK_PTR ? 1 : g_count(owner, g_owner, f->ref);
        if (!p || !n || n > MAX_COUNT || depth > MAX_DEPTH) break;
        const struct cdesc *s = f->sub;
        uint8_t *hp = conv_host(cv, (size_t)n * s->hsize);
        for (uint32_t k = 0; k < n; ++k) in_struct(cv, s, p + k * s->gsize, hp + (size_t)k * s->hsize, depth + 1);
        pair_add(cv, hp, p);
        *(void **)h = hp;
        break;
    }
    case CK_INLINE: in_struct(cv, f->sub, g, h, depth + 1); break;
    case CK_LIST: list_in(cv, g, (CSSM_LIST *)h, depth + 1); break;
    case CK_UNION: {
        int v = f->sub->pick ? f->sub->pick(g_count(owner, g_owner, f->ref)) : -1;
        if (v < 0) *(uint64_t *)h = gr32(g);
        else in_field(cv, &f->sub->f[v], g, h, owner, g_owner, h_owner, depth);
        break;
    }
    case CK_TYPED: {
        const struct cfield *of = &owner->f[f->ref];
        CSSM_DATA oid = {gr32(g_owner + of->goff), gp(gr32(g_owner + of->goff + 4))};
        cssm_typed_in(cv, f->typed ? f->typed(&oid) : NULL, g, (CSSM_DATA *)h);
        break;
    }
    case CK_TPTR: {
        const struct cfield *of = &owner->f[f->ref];
        CSSM_DATA oid = {gr32(g_owner + of->goff), gp(gr32(g_owner + of->goff + 4))};
        const struct cdesc *s = f->typed ? f->typed(&oid) : NULL;
        uint32_t p = gr32(g);
        if (!s || !p) {
            *(void **)h = ctx_in(p);
            break;
        }
        uint8_t *hp = conv_host(cv, s->hsize);
        in_struct(cv, s, p, hp, depth + 1);
        pair_add(cv, hp, p);
        *(void **)h = hp;
        break;
    }
    case CK_FUNC: {
        uint32_t fn = gr32(g);
        const struct cfield *cf = f->ref >= 0 ? &owner->f[f->ref] : NULL;
        uint32_t ctx = cf ? gr32(g_owner + cf->goff) : 0;
        void **hctx = cf ? (void **)(h_owner + cf->hoff) : NULL;
        void *hfn = NULL, *hc = ctx_in(ctx);
        if (fn && handle_is(fn)) hfn = handle_host(fn);
        else if (fn && f->size != CB_NONE) {
            hfn = callback_entry(f->size);
            hc = cbrec_for(fn, ctx, f->size);
        }
        *(void **)h = hfn;
        if (hctx) *hctx = hc;
        break;
    }
    default: break;
    }
}

static void in_struct(struct conv *cv, const struct cdesc *d, uint32_t g, uint8_t *h, int depth)
{
    if (d == &d_list) {
        list_in(cv, g, (CSSM_LIST *)h, depth);
        return;
    }
    for (unsigned k = 0; k < d->n; ++k) in_field(cv, &d->f[k], g + d->f[k].goff, h + d->f[k].hoff, d, g, h, depth);
}

static void unknown_parsed_value(void)
{
    static int warned;
    if (!warned) s32_warn("security: a parsed certificate extension has no guest layout; the guest sees NULL");
    warned = 1;
}

static void out_field(struct conv *cv, const struct cfield *f, const uint8_t *h, uint32_t g, const struct cdesc *owner,
                      const uint8_t *h_owner, uint32_t g_owner, int depth)
{
    switch (f->kind) {
    case CK_U8: case CK_U16: case CK_U32: case CK_FIXED: memcpy(g2h(g), h, f->kind == CK_FIXED ? f->size : f->kind == CK_U8 ? 1 : f->kind == CK_U16 ? 2 : 4); break;
    case CK_U64: memcpy(g2h(g), h, 8); break;
    case CK_SIZE: gw32(g, *(const uint64_t *)h > UINT32_MAX ? UINT32_MAX : (uint32_t) * (const uint64_t *)h); break;
    case CK_HANDLE: gw32(g, cssm_handle_out(*(const CSSM_HANDLE *)h)); break;
    case CK_CTX: gw32(g, ctx_out(*(void *const *)h)); break;
    case CK_BYTES: gw32(g, cssm_leaf_out(cv, *(void *const *)h, h_count(owner, h_owner, f->ref))); break;
    case CK_U32S: gw32(g, cssm_leaf_out(cv, *(void *const *)h, (size_t)h_count(owner, h_owner, f->ref) * 4)); break;
    case CK_STR: {
        const char *s = *(const char *const *)h;
        gw32(g, s ? cssm_leaf_out(cv, s, strlen(s) + 1) : 0);
        break;
    }
    case CK_STRS: {
        char **list = *(char **const *)h;
        uint32_t n = h_count(owner, h_owner, f->ref);
        if (!list || n > MAX_COUNT) {
            gw32(g, 0);
            break;
        }
        uint32_t gl = pair_guest(cv, list);
        if (!gl) gl = conv_guest(cv, (n ? n : 1) * 4);
        for (uint32_t k = 0; gl && k < n; ++k) gw32(gl + 4 * k, list[k] ? cssm_leaf_out(cv, list[k], strlen(list[k]) + 1) : 0);
        gw32(g, gl);
        conv_release_host(cv, list);
        break;
    }
    case CK_PTR: case CK_ARRAY: {
        const uint8_t *p = *(const uint8_t *const *)h;
        uint32_t n = f->kind == CK_PTR ? 1 : h_count(owner, h_owner, f->ref);
        if (!p || !n || n > MAX_COUNT || depth > MAX_DEPTH) {
            gw32(g, 0);
            break;
        }
        const struct cdesc *s = f->sub;
        uint32_t gp_ = pair_guest(cv, p);
        if (!gp_) gp_ = conv_guest(cv, (size_t)n * s->gsize);
        for (uint32_t k = 0; gp_ && k < n; ++k) out_struct(cv, s, p + (size_t)k * s->hsize, gp_ + k * s->gsize, depth + 1);
        gw32(g, gp_);
        conv_release_host(cv, (void *)p);
        break;
    }
    case CK_INLINE: out_struct(cv, f->sub, h, g, depth + 1); break;
    case CK_LIST: list_out(cv, (const CSSM_LIST *)h, g, depth + 1); break;
    case CK_UNION: {
        int v = f->sub->pick ? f->sub->pick(h_count(owner, h_owner, f->ref)) : -1;
        if (v < 0) gw32(g, (uint32_t) * (const uint64_t *)h);
        else out_field(cv, &f->sub->f[v], h, g, owner, h_owner, g_owner, depth);
        break;
    }
    case CK_TYPED: {
        const struct cfield *of = &owner->f[f->ref];
        const CSSM_DATA *oid = (const CSSM_DATA *)(h_owner + of->hoff);
        cssm_typed_out(cv, f->typed ? f->typed(oid) : NULL, (const CSSM_DATA *)h, g);
        break;
    }
    case CK_TPTR: {
        const struct cfield *of = &owner->f[f->ref];
        const struct cdesc *s = f->typed ? f->typed((const CSSM_DATA *)(h_owner + of->hoff)) : NULL;
        const uint8_t *p = *(const uint8_t *const *)h;
        if (!p || !s) {
            if (p) unknown_parsed_value();
            gw32(g, 0);
            break;
        }
        uint32_t gp_ = pair_guest(cv, p);
        if (!gp_) gp_ = conv_guest(cv, s->gsize);
        if (gp_) out_struct(cv, s, p, gp_, depth + 1);
        gw32(g, gp_);
        conv_release_host(cv, (void *)p);
        break;
    }
    case CK_FUNC: {
        void *fn = *(void *const *)h;
        const struct cfield *cf = f->ref >= 0 ? &owner->f[f->ref] : NULL;
        void *ctx = cf ? *(void *const *)(h_owner + cf->hoff) : NULL;
        struct cbrec *r = fn && fn == callback_entry(f->size) ? cbrec_known(ctx, f->size) : NULL;
        gw32(g, r ? r->fn : fn ? handle_for_opaque(fn) : 0);
        if (cf) gw32(g_owner + cf->goff, r ? r->ctx : ctx_out(ctx));
        break;
    }
    default: break;
    }
}

static void out_struct(struct conv *cv, const struct cdesc *d, const uint8_t *h, uint32_t g, int depth)
{
    if (d == &d_list) {
        list_out(cv, (const CSSM_LIST *)h, g, depth);
        return;
    }
    for (unsigned k = 0; k < d->n; ++k) out_field(cv, &d->f[k], h + d->f[k].hoff, g + d->f[k].goff, d, h, g, depth);
}

void *cssm_in(struct conv *cv, const struct cdesc *d, uint32_t g)
{
    if (!g) return NULL;
    uint8_t *h = conv_host(cv, d->hsize);
    in_struct(cv, d, g, h, 0);
    pair_add(cv, h, g);
    return h;
}

void *cssm_in_array(struct conv *cv, const struct cdesc *d, uint32_t g, uint32_t count)
{
    if (!g || count > MAX_COUNT) return NULL;
    uint8_t *h = conv_host(cv, (size_t)(count ? count : 1) * d->hsize);
    for (uint32_t k = 0; k < count; ++k) in_struct(cv, d, g + k * d->gsize, h + (size_t)k * d->hsize, 0);
    pair_add(cv, h, g);
    return h;
}

void cssm_out_into(struct conv *cv, const struct cdesc *d, const void *h, uint32_t g)
{
    if (h && g) out_struct(cv, d, h, g, 0);
}

uint32_t cssm_out_new(struct conv *cv, const struct cdesc *d, const void *h)
{
    if (!h) return 0;
    uint32_t g = pair_guest(cv, h);
    if (!g) g = conv_guest(cv, d->gsize);
    if (g) out_struct(cv, d, h, g, 0);
    return g;
}

uint32_t cssm_out_array(struct conv *cv, const struct cdesc *d, const void *h, uint32_t count)
{
    if (!h || count > MAX_COUNT) return 0;
    uint32_t g = pair_guest(cv, h);
    if (!g) g = conv_guest(cv, (size_t)(count ? count : 1) * d->gsize);
    for (uint32_t k = 0; g && k < count; ++k) out_struct(cv, d, (const uint8_t *)h + (size_t)k * d->hsize, g + k * d->gsize, 0);
    return g;
}

struct memrec {
    struct cssm_alloc guest;
    CSSM_API_MEMORY_FUNCS host;
    struct memrec *next;
};

static struct memrec *memrecs;
static pthread_mutex_t mem_lock = PTHREAD_MUTEX_INITIALIZER;

static void *mem_malloc(CSSM_SIZE size, void *ref)
{
    uint32_t g = 0;
    if (size <= UINT32_MAX) {
        const struct memrec *r = ref;
        const uint32_t args[2] = {(uint32_t)size, r->guest.ref};
        g = (uint32_t)cpu_call(r->guest.malloc_fn, args, 2);
    }
    return gp(g);
}

static void mem_free(void *p, void *ref)
{
    if (!p || !h_in_guest(p)) return;
    const struct memrec *r = ref;
    const uint32_t args[2] = {h2g(p), r->guest.ref};
    cpu_call(r->guest.free_fn, args, 2);
}

static void *mem_realloc(void *p, CSSM_SIZE size, void *ref)
{
    if ((p && !h_in_guest(p)) || size > UINT32_MAX) return NULL;
    const struct memrec *r = ref;
    const uint32_t args[3] = {h2g(p), (uint32_t)size, r->guest.ref};
    return gp((uint32_t)cpu_call(r->guest.realloc_fn, args, 3));
}

static void *mem_calloc(uint32 count, CSSM_SIZE size, void *ref)
{
    if (size > UINT32_MAX) return NULL;
    const struct memrec *r = ref;
    const uint32_t args[3] = {count, (uint32_t)size, r->guest.ref};
    return gp((uint32_t)cpu_call(r->guest.calloc_fn, args, 3));
}

const CSSM_API_MEMORY_FUNCS *cssm_memory_in(uint32_t g, struct cssm_alloc *record_out)
{
    if (!g) return NULL;
    struct cssm_alloc want = {gr32(g), gr32(g + 4), gr32(g + 8), gr32(g + 12), gr32(g + 16)};
    if (record_out) *record_out = want;
    if (!want.malloc_fn || !want.free_fn || !want.realloc_fn || !want.calloc_fn) {
        static const CSSM_API_MEMORY_FUNCS none = {NULL, NULL, NULL, NULL, NULL};
        return &none;
    }
    pthread_mutex_lock(&mem_lock);
    struct memrec *r = memrecs;
    while (r && memcmp(&r->guest, &want, sizeof(want))) r = r->next;
    if (!r && (r = calloc(1, sizeof(*r)))) {
        r->guest = want;
        r->host = (CSSM_API_MEMORY_FUNCS){mem_malloc, mem_free, mem_realloc, mem_calloc, r};
        r->next = memrecs;
        memrecs = r;
    }
    pthread_mutex_unlock(&mem_lock);
    return r ? &r->host : NULL;
}

struct module {
    CSSM_HANDLE handle;
    const struct memrec *rec;
    struct module *next;
};

static struct module *modules;

void cssm_remember_module(CSSM_HANDLE handle, const CSSM_API_MEMORY_FUNCS *funcs)
{
    if (!handle || !funcs || funcs->malloc_func != mem_malloc) return;
    pthread_mutex_lock(&mem_lock);
    struct module *m = modules;
    while (m && m->handle != handle) m = m->next;
    if (!m && (m = calloc(1, sizeof(*m)))) {
        m->next = modules;
        modules = m;
    }
    if (m) {
        m->handle = handle;
        m->rec = funcs->AllocRef;
    }
    pthread_mutex_unlock(&mem_lock);
}

const struct cssm_alloc *cssm_alloc_for(CSSM_HANDLE handle)
{
    pthread_mutex_lock(&mem_lock);
    struct module *m = modules;
    while (m && m->handle != handle) m = m->next;
    const struct cssm_alloc *a = m && m->rec ? &m->rec->guest : NULL;
    pthread_mutex_unlock(&mem_lock);
    return a;
}

const struct cssm_alloc *cssm_default_alloc(void) { return NULL; }

BRIDGE(b_guest_malloc) { R32(c, gmalloc(A(c, 0) ? A(c, 0) : 1)); }
BRIDGE(b_guest_free) { gfree(A(c, 0)); }
BRIDGE(b_guest_realloc) { R32(c, grealloc(A(c, 0), A(c, 1))); }
BRIDGE(b_guest_calloc) { R32(c, gcalloc(A(c, 0), A(c, 1))); }

static uint32_t default_funcs;

static void make_default_funcs(void)
{
    uint32_t g = bridge_data_alloc(20);
    gw32(g, bridge_callback(b_guest_malloc, "CSSM malloc"));
    gw32(g + 4, bridge_callback(b_guest_free, "CSSM free"));
    gw32(g + 8, bridge_callback(b_guest_realloc, "CSSM realloc"));
    gw32(g + 12, bridge_callback(b_guest_calloc, "CSSM calloc"));
    gw32(g + 16, 0);
    default_funcs = g;
}

static uint32_t default_memory_funcs(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, make_default_funcs);
    return default_funcs;
}

void cssm_memory_out(const CSSM_API_MEMORY_FUNCS *host, uint32_t g)
{
    if (!g) return;
    if (host && host->malloc_func == mem_malloc && host->AllocRef) {
        const struct memrec *r = host->AllocRef;
        gw32(g, r->guest.malloc_fn);
        gw32(g + 4, r->guest.free_fn);
        gw32(g + 8, r->guest.realloc_fn);
        gw32(g + 12, r->guest.calloc_fn);
        gw32(g + 16, r->guest.ref);
        return;
    }
    memcpy(g2h(g), g2h(default_memory_funcs()), 20);
}
