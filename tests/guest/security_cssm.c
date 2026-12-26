// sdk: 10.6
// CSSM through the Apple CSP, X.509 CL, TP, file DL and MDS. Every value is checked against the same
// program built natively for the host. It covers the conversion patterns of the CSSM bridges: the
// application's memory functions (called back on the guest), module handles, nested structures with
// pointers, arrays with counts, OID-typed field values, linked lists, callbacks inside structures,
// verify-result evidence, and structures the guest hands back to a free call. The known answers are
// FIPS-197 (AES-128), RFC 2202 (HMAC-SHA1), RFC 6070 (PBKDF2) and FIPS 180 (SHA-1 of "abc").
// The only file written is a file DL database under $TMPDIR, which the test deletes. MDS_Install
// would write the system MDS database; it is a documented failure, and the native build
// (-DS32_NATIVE) prints its documented result without calling it.
#include <Security/Security.h>
#include <Security/cssmapple.h>
#include <Security/mds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "security_cert.h"

#ifdef S32_NATIVE
#define GUARDED(call, documented) (documented)
#else
#define GUARDED(call, documented) (call)
#endif

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int mallocs, frees, reallocs, callocs;
static void *my_malloc(CSSM_SIZE size, void *ref) { ++mallocs; return malloc(size); }
static void my_free(void *p, void *ref) { if (p) ++frees; free(p); }
static void *my_realloc(void *p, CSSM_SIZE size, void *ref) { ++reallocs; return realloc(p, size); }
static void *my_calloc(uint32 n, CSSM_SIZE size, void *ref) { ++callocs; return calloc(n, size); }
static CSSM_API_MEMORY_FUNCS funcs = {my_malloc, my_free, my_realloc, my_calloc, (void *)0x5eed};
static const CSSM_VERSION version = {2, 0};
static const CSSM_GUID caller = {0xFADE, 0, 0, {1, 2, 3, 4, 5, 6, 7, 0}};

static void hex(const char *label, const CSSM_DATA *d)
{
    printf("%s %u ", label, d ? (unsigned)d->Length : 0);
    for (CSSM_SIZE k = 0; d && d->Data && k < d->Length; ++k) printf("%02x", d->Data[k]);
    printf("\n");
}

static int events;
static CSSM_RETURN on_event(const CSSM_GUID *guid, void *ctx, uint32 sub, CSSM_SERVICE_TYPE type, CSSM_MODULE_EVENT event)
{
    if (ctx == (void *)0x77) ++events;
    return CSSM_OK;
}

static CSSM_RETURN seed_callback(CSSM_DATA_PTR out, void *ctx) { return CSSM_OK; }
static CSSM_RETURN challenge(const CSSM_LIST *c, CSSM_SAMPLEGROUP_PTR r, void *ctx, const CSSM_MEMORY_FUNCS *m) { return CSSM_OK; }

static CSSM_HANDLE attach(const CSSM_GUID *guid, CSSM_SERVICE_TYPE type)
{
    CSSM_HANDLE h = 0;
    CSSM_RETURN r = CSSM_ModuleLoad(guid, CSSM_KEY_HIERARCHY_NONE, on_event, (void *)0x77);
    if (r == CSSM_OK) r = CSSM_ModuleAttach(guid, &version, &funcs, 0, type, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h);
    printf("attach %d handle %d\n", (int)r, h != 0);
    return h;
}

static void raw_key(CSSM_KEY *key, CSSM_ALGORITHMS alg, const void *bytes, uint32 size)
{
    memset(key, 0, sizeof(*key));
    key->KeyHeader.HeaderVersion = CSSM_KEYHEADER_VERSION;
    key->KeyHeader.BlobType = CSSM_KEYBLOB_RAW;
    key->KeyHeader.Format = CSSM_KEYBLOB_RAW_FORMAT_OCTET_STRING;
    key->KeyHeader.AlgorithmId = alg;
    key->KeyHeader.KeyClass = CSSM_KEYCLASS_SESSION_KEY;
    key->KeyHeader.LogicalKeySizeInBits = size * 8;
    key->KeyHeader.KeyAttr = CSSM_KEYATTR_EXTRACTABLE;
    key->KeyHeader.KeyUsage = CSSM_KEYUSE_ANY;
    key->KeyData.Length = size;
    key->KeyData.Data = (uint8 *)bytes;
}

static void csp_tests(CSSM_CSP_HANDLE csp)
{
    CSSM_GUID guid;
    printf("guid %d same %d\n", (int)CSSM_GetModuleGUIDFromHandle(csp, &guid), !memcmp(&guid, &gGuidAppleCSP, sizeof(guid)));
    CSSM_SUBSERVICE_UID uid;
    printf("uid %d same %d type %u\n", (int)CSSM_GetSubserviceUIDFromHandle(csp, &uid),
           !memcmp(&uid.Guid, &gGuidAppleCSP, sizeof(guid)), (unsigned)uid.SubserviceType);
    CSSM_API_MEMORY_FUNCS got;
    memset(&got, 0, sizeof(got));
    printf("memory functions %d same %d ref %p\n", (int)CSSM_GetAPIMemoryFunctions(csp, &got),
           got.malloc_func == my_malloc && got.free_func == my_free, got.AllocRef);

    CSSM_CC_HANDLE cc = 0;
    printf("digest context %d\n", (int)CSSM_CSP_CreateDigestContext(csp, CSSM_ALGID_SHA1, &cc));
    CSSM_DATA abc = {3, (uint8 *)"abc"}, digest = {0, NULL};
    int before = mallocs;
    printf("digest %d allocated %d\n", (int)CSSM_DigestData(cc, &abc, 1, &digest), mallocs > before);
    hex("sha1", &digest);
    free(digest.Data);
    CSSM_DATA parts[2] = {{1, (uint8 *)"a"}, {2, (uint8 *)"bc"}};
    uint8 buffer[20];
    CSSM_DATA into = {sizeof(buffer), buffer};
    printf("update %d %d final %d same buffer %d\n", (int)CSSM_DigestDataInit(cc), (int)CSSM_DigestDataUpdate(cc, parts, 2),
           (int)CSSM_DigestDataFinal(cc, &into), into.Data == buffer);
    hex("sha1 parts", &into);
    CSSM_DeleteContext(cc);

    CSSM_KEY hmac_key;
    static const uint8 key20[20] = {0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
                                    0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b};
    raw_key(&hmac_key, CSSM_ALGID_SHA1HMAC, key20, 20);
    printf("mac context %d\n", (int)CSSM_CSP_CreateMacContext(csp, CSSM_ALGID_SHA1HMAC, &hmac_key, &cc));
    CSSM_DATA hi = {8, (uint8 *)"Hi There"}, mac = {0, NULL};
    printf("mac %d\n", (int)CSSM_GenerateMac(cc, &hi, 1, &mac));
    hex("hmac", &mac);
    printf("verify mac %d\n", (int)CSSM_VerifyMac(cc, &hi, 1, &mac));
    mac.Data[0] ^= 1;
    printf("verify bad mac %d\n", CSSM_VerifyMac(cc, &hi, 1, &mac) != CSSM_OK);
    free(mac.Data);
    CSSM_CONTEXT_PTR context = NULL;
    printf("get context %d", (int)CSSM_GetContext(cc, &context));
    if (context) {
        CSSM_CONTEXT_ATTRIBUTE_PTR attr = NULL;
        printf(" type %u alg %u attributes %u", (unsigned)context->ContextType, (unsigned)context->AlgorithmType,
               (unsigned)context->NumberOfAttributes);
        CSSM_RETURN r = CSSM_GetContextAttribute(context, CSSM_ATTRIBUTE_KEY, &attr);
        printf(" key attribute %d in array %d", (int)r,
               attr >= context->ContextAttributes && attr < context->ContextAttributes + context->NumberOfAttributes);
        if (attr) printf(" key alg %u bits %u data %u", (unsigned)attr->Attribute.Key->KeyHeader.AlgorithmId,
                         (unsigned)attr->Attribute.Key->KeyHeader.LogicalKeySizeInBits, (unsigned)attr->Attribute.Key->KeyData.Length);
        printf(" free %d", (int)CSSM_FreeContext(context));
    }
    printf("\n");
    CSSM_DeleteContext(cc);

    static const uint8 aes_key[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    static const uint8 plain[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    CSSM_KEY aes;
    raw_key(&aes, CSSM_ALGID_AES, aes_key, 16);
    CSSM_KEY_SIZE size = {0, 0};
    printf("key size %d %u %u\n", (int)CSSM_QueryKeySizeInBits(csp, 0, &aes, &size), (unsigned)size.LogicalKeySizeInBits,
           (unsigned)size.EffectiveKeySizeInBits);
    printf("ecb context %d\n",
           (int)CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_AES, CSSM_ALGMODE_ECB, NULL, &aes, NULL, CSSM_PADDING_NONE, NULL, &cc));
    CSSM_DATA clear = {16, (uint8 *)plain}, cipher = {0, NULL}, rem = {0, NULL};
    CSSM_SIZE done = 0;
    printf("encrypt %d done %u rem %u\n", (int)CSSM_EncryptData(cc, &clear, 1, &cipher, 1, &done, &rem), (unsigned)done,
           (unsigned)rem.Length);
    cipher.Length = done;
    hex("aes", &cipher);
    CSSM_DATA back = {0, NULL};
    rem.Length = 0;
    rem.Data = NULL;
    printf("decrypt %d done %u\n", (int)CSSM_DecryptData(cc, &cipher, 1, &back, 1, &done, &rem), (unsigned)done);
    back.Length = done;
    hex("plain", &back);
    free(cipher.Data);
    free(back.Data);
    CSSM_DeleteContext(cc);

    static const uint8 iv_bytes[16] = {9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};
    CSSM_DATA iv = {16, (uint8 *)iv_bytes};
    printf("cbc context %d\n", (int)CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_AES, CSSM_ALGMODE_CBCPadIV8, NULL, &aes,
                                                                     &iv, CSSM_PADDING_PKCS7, NULL, &cc));
    CSSM_DATA msg = {5, (uint8 *)"hello"};
    cipher.Length = 0;
    cipher.Data = NULL;
    rem.Length = 0;
    rem.Data = NULL;
    CSSM_RETURN r = CSSM_EncryptData(cc, &msg, 1, &cipher, 1, &done, &rem);
    printf("cbc encrypt %d done %u rem %u\n", (int)r, (unsigned)done, (unsigned)rem.Length);
    cipher.Length = done;
    hex("cbc", &cipher);
    free(cipher.Data);
    free(rem.Data);
    CSSM_DeleteContext(cc);

    CSSM_PKCS5_PBKDF2_PARAMS params = {{24, (uint8 *)"passwordPASSWORDpassword"}, CSSM_PKCS5_PBKDF2_PRF_HMAC_SHA1};
    CSSM_DATA param = {sizeof(params), (uint8 *)&params};
    CSSM_DATA salt = {36, (uint8 *)"saltSALTsaltSALTsaltSALTsaltSALTsalt"};
    printf("derive context %d\n", (int)CSSM_CSP_CreateDeriveKeyContext(csp, CSSM_ALGID_PKCS5_PBKDF2, CSSM_ALGID_SHA1HMAC, 160,
                                                                        NULL, NULL, 4096, &salt, NULL, &cc));
    CSSM_KEY derived;
    memset(&derived, 0, sizeof(derived));
    CSSM_DATA label = {5, (uint8 *)"label"};
    r = CSSM_DeriveKey(cc, &param, CSSM_KEYUSE_ANY, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, NULL, &derived);
    printf("derive %d alg %u bits %u\n", (int)r, (unsigned)derived.KeyHeader.AlgorithmId,
           (unsigned)derived.KeyHeader.LogicalKeySizeInBits);
    hex("pbkdf2", &derived.KeyData);
    printf("free derived %d data %d\n", (int)CSSM_FreeKey(csp, NULL, &derived, CSSM_FALSE), derived.KeyData.Data == NULL);
    CSSM_DeleteContext(cc);

    CSSM_CRYPTO_DATA seed = {{4, (uint8 *)"seed"}, seed_callback, (void *)0x1234};
    printf("keygen context %d\n", (int)CSSM_CSP_CreateKeyGenContext(csp, CSSM_ALGID_RSA, 1024, &seed, NULL, NULL, NULL, NULL, &cc));
    context = NULL;
    if (CSSM_GetContext(cc, &context) == CSSM_OK && context) {
        CSSM_CONTEXT_ATTRIBUTE_PTR attr = NULL;
        if (CSSM_GetContextAttribute(context, CSSM_ATTRIBUTE_SEED, &attr) == CSSM_OK && attr && attr->Attribute.CryptoData)
            printf("seed callback %d context %d param %u\n", attr->Attribute.CryptoData->Callback == seed_callback,
                   attr->Attribute.CryptoData->CallerCtx == (void *)0x1234, (unsigned)attr->Attribute.CryptoData->Param.Length);
        else printf("seed attribute missing\n");
        CSSM_FreeContext(context);
    }
    CSSM_DeleteContext(cc);
    printf("keygen context %d\n", (int)CSSM_CSP_CreateKeyGenContext(csp, CSSM_ALGID_RSA, 1024, NULL, NULL, NULL, NULL, NULL, &cc));
    CSSM_KEY pub, priv;
    memset(&pub, 0, sizeof(pub));
    memset(&priv, 0, sizeof(priv));
    r = CSSM_GenerateKeyPair(cc, CSSM_KEYUSE_VERIFY, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, &pub,
                             CSSM_KEYUSE_SIGN, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, NULL, &priv);
    printf("key pair %d pub class %u bits %u data %d priv class %u data %d\n", (int)r, (unsigned)pub.KeyHeader.KeyClass,
           (unsigned)pub.KeyHeader.LogicalKeySizeInBits, pub.KeyData.Length > 100, (unsigned)priv.KeyHeader.KeyClass,
           priv.KeyData.Length > 100);
    CSSM_DeleteContext(cc);
    CSSM_ACCESS_CREDENTIALS creds;
    memset(&creds, 0, sizeof(creds));
    strcpy(creds.EntryTag, "s32-tag");
    creds.Callback = challenge;
    creds.CallerCtx = (void *)0x99;
    printf("sign context %d\n", (int)CSSM_CSP_CreateSignatureContext(csp, CSSM_ALGID_SHA1WithRSA, &creds, &priv, &cc));
    context = NULL;
    if (CSSM_GetContext(cc, &context) == CSSM_OK && context) {
        CSSM_CONTEXT_ATTRIBUTE_PTR attr = NULL;
        if (CSSM_GetContextAttribute(context, CSSM_ATTRIBUTE_ACCESS_CREDENTIALS, &attr) == CSSM_OK && attr &&
            attr->Attribute.AccessCredentials)
            printf("credentials tag %s callback %d context %d\n", attr->Attribute.AccessCredentials->EntryTag,
                   attr->Attribute.AccessCredentials->Callback == challenge, attr->Attribute.AccessCredentials->CallerCtx == (void *)0x99);
        else printf("credentials attribute missing\n");
        CSSM_FreeContext(context);
    }
    CSSM_DATA signature = {0, NULL};
    printf("sign %d length %u\n", (int)CSSM_SignData(cc, &abc, 1, CSSM_ALGID_NONE, &signature), (unsigned)signature.Length);
    CSSM_DeleteContext(cc);
    CSSM_CSP_CreateSignatureContext(csp, CSSM_ALGID_SHA1WithRSA, NULL, &pub, &cc);
    printf("verify %d\n", (int)CSSM_VerifyData(cc, &abc, 1, CSSM_ALGID_NONE, &signature));
    printf("verify other %d\n", CSSM_VerifyData(cc, &hi, 1, CSSM_ALGID_NONE, &signature) != CSSM_OK);
    CSSM_DeleteContext(cc);
    free(signature.Data);
    printf("free keys %d %d\n", (int)CSSM_FreeKey(csp, NULL, &pub, CSSM_FALSE), (int)CSSM_FreeKey(csp, NULL, &priv, CSSM_FALSE));

    CSSM_CSP_CreateRandomGenContext(csp, CSSM_ALGID_APPLE_YARROW, NULL, 24, &cc);
    CSSM_DATA random = {0, NULL};
    printf("random %d length %u\n", (int)CSSM_GenerateRandom(cc, &random), (unsigned)random.Length);
    free(random.Data);
    CSSM_DeleteContext(cc);
    CSSM_CSP_OPERATIONAL_STATISTICS stats;
    printf("statistics %d\n", CSSM_CSP_GetOperationalStatistics(csp, &stats) == CSSM_OK);
}

static const char *oid_name(const CSSM_OID *oid)
{
    static const struct {
        const CSSM_OID *oid;
        const char *name;
    } names[] = {{&CSSMOID_CommonName, "CN"}, {&CSSMOID_OrganizationName, "O"}};
    for (unsigned k = 0; k < 2; ++k)
        if (oid->Length == names[k].oid->Length && !memcmp(oid->Data, names[k].oid->Data, oid->Length)) return names[k].name;
    return "?";
}

static void show_name(const char *label, const CSSM_X509_NAME *name)
{
    printf("%s rdns %u", label, (unsigned)name->numberOfRDNs);
    for (uint32 k = 0; k < name->numberOfRDNs; ++k)
        for (uint32 p = 0; p < name->RelativeDistinguishedName[k].numberOfPairs; ++p) {
            const CSSM_X509_TYPE_VALUE_PAIR *pair = &name->RelativeDistinguishedName[k].AttributeTypeAndValue[p];
            printf(" %s=%.*s/%u", oid_name(&pair->type), (int)pair->value.Length, pair->value.Data, (unsigned)pair->valueType);
        }
    printf("\n");
}

static CSSM_DATA *field(CSSM_CL_HANDLE cl, const CSSM_DATA *cert, const CSSM_OID *oid, uint32 *count, CSSM_HANDLE *results)
{
    CSSM_DATA *value = NULL;
    CSSM_HANDLE ignored = 0;
    *count = 0;
    CSSM_RETURN r = CSSM_CL_CertGetFirstFieldValue(cl, cert, oid, results ? results : &ignored, count, &value);
    if (r != CSSM_OK) printf("field error %d\n", (int)r);
    if (!results && ignored) CSSM_CL_CertAbortQuery(cl, ignored);
    return value;
}

static void cl_tests(CSSM_CL_HANDLE cl, CSSM_TP_HANDLE tp, CSSM_CSP_HANDLE csp)
{
    CSSM_DATA cert = {sizeof(test_cert), (uint8 *)test_cert};
    uint32 count = 0;
    CSSM_OID_PTR oids = NULL;
    printf("describe %d many %d\n", (int)CSSM_CL_CertDescribeFormat(cl, &count, &oids), count > 20);
    for (uint32 k = 0; k < count; ++k) free(oids[k].Data);
    free(oids);
    CSSM_FIELD_PTR fields = NULL;
    printf("all fields %d count %u", (int)CSSM_CL_CertGetAllFields(cl, &cert, &count, &fields), (unsigned)count);
    int names = 0;
    for (uint32 k = 0; k < count; ++k)
        if (fields[k].FieldOid.Length == CSSMOID_X509V1SubjectNameCStruct.Length &&
            !memcmp(fields[k].FieldOid.Data, CSSMOID_X509V1SubjectNameCStruct.Data, fields[k].FieldOid.Length))
            names = ((CSSM_X509_NAME *)fields[k].FieldValue.Data)->numberOfRDNs;
    printf(" subject rdns %d free %d\n", names, (int)CSSM_CL_FreeFields(cl, count, &fields));

    CSSM_DATA *value = field(cl, &cert, &CSSMOID_X509V1SubjectNameCStruct, &count, NULL);
    if (value) show_name("subject", (const CSSM_X509_NAME *)value->Data);
    printf("free subject %d\n", (int)CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1SubjectNameCStruct, value));
    value = field(cl, &cert, &CSSMOID_X509V1SerialNumber, &count, NULL);
    hex("serial", value);
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1SerialNumber, value);
    value = field(cl, &cert, &CSSMOID_X509V1ValidityNotAfter, &count, NULL);
    if (value) {
        CSSM_X509_TIME *t = (CSSM_X509_TIME *)value->Data;
        printf("not after tag %u %.*s\n", (unsigned)t->timeType, (int)t->time.Length, t->time.Data);
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1ValidityNotAfter, value);
    value = field(cl, &cert, &CSSMOID_X509V1SignatureAlgorithm, &count, NULL);
    if (value) hex("signature alg", &((CSSM_X509_ALGORITHM_IDENTIFIER *)value->Data)->algorithm);
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1SignatureAlgorithm, value);
    value = field(cl, &cert, &CSSMOID_CSSMKeyStruct, &count, NULL);
    if (value) {
        CSSM_KEY *k = (CSSM_KEY *)value->Data;
        printf("key struct alg %u bits %u data %u\n", (unsigned)k->KeyHeader.AlgorithmId,
               (unsigned)k->KeyHeader.LogicalKeySizeInBits, (unsigned)k->KeyData.Length);
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_CSSMKeyStruct, value);
    value = field(cl, &cert, &CSSMOID_BasicConstraints, &count, NULL);
    if (value) {
        CSSM_X509_EXTENSION *e = (CSSM_X509_EXTENSION *)value->Data;
        CE_BasicConstraints *bc = e->value.parsedValue;
        printf("basic constraints critical %u format %u ca %u ber %u\n", (unsigned)e->critical, (unsigned)e->format,
               bc ? (unsigned)bc->cA : 9, (unsigned)e->BERvalue.Length);
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_BasicConstraints, value);
    value = field(cl, &cert, &CSSMOID_KeyUsage, &count, NULL);
    if (value) printf("key usage %04x\n", (unsigned)*(CE_KeyUsage *)((CSSM_X509_EXTENSION *)value->Data)->value.parsedValue);
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_KeyUsage, value);
    value = field(cl, &cert, &CSSMOID_ExtendedKeyUsage, &count, NULL);
    if (value) {
        CE_ExtendedKeyUsage *eku = ((CSSM_X509_EXTENSION *)value->Data)->value.parsedValue;
        printf("eku %u", (unsigned)eku->numPurposes);
        for (uint32 k = 0; k < eku->numPurposes; ++k) printf(" last %02x", eku->purposes[k].Data[eku->purposes[k].Length - 1]);
        printf("\n");
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_ExtendedKeyUsage, value);
    value = field(cl, &cert, &CSSMOID_SubjectAltName, &count, NULL);
    if (value) {
        CE_GeneralNames *gn = ((CSSM_X509_EXTENSION *)value->Data)->value.parsedValue;
        printf("alt names %u", (unsigned)gn->numNames);
        for (uint32 k = 0; k < gn->numNames; ++k)
            printf(" %u:%.*s", (unsigned)gn->generalName[k].nameType, (int)gn->generalName[k].name.Length, gn->generalName[k].name.Data);
        printf("\n");
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_SubjectAltName, value);

    CSSM_HANDLE results = 0;
    value = field(cl, &cert, &CSSMOID_SubjectKeyIdentifier, &count, &results);
    if (value) {
        CSSM_X509_EXTENSION *e = (CSSM_X509_EXTENSION *)value->Data;
        printf("subject key id count %u handle %d format %u", (unsigned)count, results != 0, (unsigned)e->format);
        hex("", (CSSM_DATA *)e->value.parsedValue);
    }
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_SubjectKeyIdentifier, value);
    value = NULL;
    CSSM_RETURN next = CSSM_CL_CertGetNextFieldValue(cl, results, &value);
    printf("next %d value %d abort %d\n", (int)next, value != NULL, results ? (int)CSSM_CL_CertAbortQuery(cl, results) : -1);

    CSSM_KEY_PTR key = NULL;
    printf("key info %d", (int)CSSM_CL_CertGetKeyInfo(cl, &cert, &key));
    if (key) {
        printf(" alg %u bits %u", (unsigned)key->KeyHeader.AlgorithmId, (unsigned)key->KeyHeader.LogicalKeySizeInBits);
        free(key->KeyData.Data);
        free(key);
    }
    printf("\n");
    CSSM_HANDLE cached = 0;
    printf("cache %d\n", (int)CSSM_CL_CertCache(cl, &cert, &cached));
    value = NULL;
    results = 0;
    CSSM_RETURN r = CSSM_CL_CertGetFirstCachedFieldValue(cl, cached, &CSSMOID_X509V1IssuerNameCStruct, &results, &count, &value);
    printf("cached issuer %d count %u\n", (int)r, (unsigned)count);
    if (value) show_name("issuer", (const CSSM_X509_NAME *)value->Data);
    CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1IssuerNameCStruct, value);
    if (results) CSSM_CL_CertAbortQuery(cl, results);
    printf("abort cache %d\n", (int)CSSM_CL_CertAbortCache(cl, cached));

    CSSM_CERTGROUP group;
    memset(&group, 0, sizeof(group));
    group.CertType = CSSM_CERT_X_509v3;
    group.CertEncoding = CSSM_CERT_ENCODING_DER;
    group.NumCerts = 1;
    group.GroupList.CertList = &cert;
    group.CertGroupType = CSSM_CERTGROUP_DATA;
    CSSM_FIELD policy = {CSSMOID_APPLE_X509_BASIC, {0, NULL}};
    CSSM_TP_CALLERAUTH_CONTEXT auth;
    memset(&auth, 0, sizeof(auth));
    auth.Policy.NumberOfPolicyIds = 1;
    auth.Policy.PolicyIds = &policy;
    auth.VerifyTime = "20300101000000";
    auth.VerificationAbortOn = CSSM_TP_STOP_ON_POLICY;
    auth.NumberOfAnchorCerts = 1;
    auth.AnchorCerts = &cert;
    CSSM_APPLE_TP_ACTION_DATA action = {CSSM_APPLE_TP_ACTION_VERSION, 0};
    CSSM_TP_VERIFY_CONTEXT vc;
    memset(&vc, 0, sizeof(vc));
    vc.Action = CSSM_TP_ACTION_DEFAULT;
    vc.ActionData.Data = (uint8 *)&action;
    vc.ActionData.Length = sizeof(action);
    vc.Cred = &auth;
    CSSM_TP_VERIFY_CONTEXT_RESULT result;
    memset(&result, 0, sizeof(result));
    r = CSSM_TP_CertGroupVerify(tp, cl, csp, &group, &vc, &result);
    printf("verify %d evidences %u", (int)r, (unsigned)result.NumberOfEvidences);
    CSSM_CERTGROUP *chain = NULL;
    for (uint32 k = 0; k < result.NumberOfEvidences; ++k) {
        CSSM_EVIDENCE *ev = &result.Evidence[k];
        printf(" form %x", (unsigned)(ev->EvidenceForm - CSSM_EVIDENCE_FORM_APPLE_CUSTOM));
        if (ev->EvidenceForm == CSSM_EVIDENCE_FORM_APPLE_HEADER) printf(" version %u", (unsigned)((CSSM_TP_APPLE_EVIDENCE_HEADER *)ev->Evidence)->Version);
        if (ev->EvidenceForm == CSSM_EVIDENCE_FORM_APPLE_CERTGROUP) {
            chain = ev->Evidence;
            printf(" certs %u", (unsigned)chain->NumCerts);
        }
        if (ev->EvidenceForm == CSSM_EVIDENCE_FORM_APPLE_CERT_INFO && chain) {
            CSSM_TP_APPLE_EVIDENCE_INFO *info = ev->Evidence;
            printf(" status %x codes %u", (unsigned)info[0].StatusBits, (unsigned)info[0].NumStatusCodes);
        }
    }
    printf("\n");
    auth.VerifyTime = "20500101000000";
    memset(&result, 0, sizeof(result));
    r = CSSM_TP_CertGroupVerify(tp, cl, csp, &group, &vc, &result);
    printf("verify expired %d evidences %u\n", r != CSSM_OK, (unsigned)result.NumberOfEvidences);
    CSSM_CERTGROUP_PTR built = NULL;
    r = CSSM_TP_CertGroupConstruct(tp, cl, csp, NULL, NULL, &group, &built);
    printf("construct %d certs %u\n", (int)r, built ? (unsigned)built->NumCerts : 0);
}

static void dl_tests(CSSM_DL_HANDLE dl)
{
    char path[512];
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s%ss32-test-%d.db", tmp && *tmp ? tmp : "/tmp",
             tmp && *tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/", (int)getpid());
    CSSM_DB_ATTRIBUTE_INFO attrs[2];
    memset(attrs, 0, sizeof(attrs));
    attrs[0].AttributeNameFormat = CSSM_DB_ATTRIBUTE_NAME_AS_STRING;
    attrs[0].Label.AttributeName = "Name";
    attrs[0].AttributeFormat = CSSM_DB_ATTRIBUTE_FORMAT_STRING;
    attrs[1].AttributeNameFormat = CSSM_DB_ATTRIBUTE_NAME_AS_INTEGER;
    attrs[1].Label.AttributeID = 'size';
    attrs[1].AttributeFormat = CSSM_DB_ATTRIBUTE_FORMAT_UINT32;
    CSSM_DB_RECORD_ATTRIBUTE_INFO record_info = {CSSM_DL_DB_RECORD_GENERIC, 2, attrs};
    CSSM_DB_RECORD_INDEX_INFO index_info = {CSSM_DL_DB_RECORD_GENERIC, 0, NULL};
    CSSM_DB_PARSING_MODULE_INFO parsing;
    memset(&parsing, 0, sizeof(parsing));
    parsing.RecordType = CSSM_DL_DB_RECORD_GENERIC;
    CSSM_DBINFO info;
    memset(&info, 0, sizeof(info));
    info.NumberOfRecordTypes = 1;
    info.DefaultParsingModules = &parsing;
    info.RecordAttributeNames = &record_info;
    info.RecordIndexes = &index_info;
    info.IsLocal = CSSM_TRUE;
    CSSM_DL_DB_HANDLE db = {dl, 0};
    CSSM_RETURN r = CSSM_DL_DbCreate(dl, path, NULL, &info, CSSM_DB_ACCESS_READ | CSSM_DB_ACCESS_WRITE, NULL, NULL, &db.DBHandle);
    printf("db create %d handle %d\n", (int)r, db.DBHandle != 0);
    if (r != CSSM_OK) return;
    char *name = NULL;
    r = CSSM_DL_GetDbNameFromHandle(db, &name);
    printf("db name %d match %d\n", (int)r, name && strstr(name, "s32-test-") != NULL);
    free(name);

    CSSM_DATA values[2] = {{5, (uint8 *)"alpha"}, {4, (uint8 *)"\x07\x00\x00\x00"}};
    CSSM_DB_ATTRIBUTE_DATA data[2] = {{attrs[0], 1, &values[0]}, {attrs[1], 1, &values[1]}};
    CSSM_DB_RECORD_ATTRIBUTE_DATA record = {CSSM_DL_DB_RECORD_GENERIC, 0, 2, data};
    CSSM_DATA blob = {6, (uint8 *)"blob-1"};
    CSSM_DB_UNIQUE_RECORD_PTR id = NULL;
    printf("insert %d id %d\n", (int)CSSM_DL_DataInsert(db, CSSM_DL_DB_RECORD_GENERIC, &record, &blob, &id), id != NULL);
    values[0].Data = (uint8 *)"beta!";
    blob.Data = (uint8 *)"blob-2";
    CSSM_DB_UNIQUE_RECORD_PTR id2 = NULL;
    printf("insert %d\n", (int)CSSM_DL_DataInsert(db, CSSM_DL_DB_RECORD_GENERIC, &record, &blob, &id2));

    CSSM_SELECTION_PREDICATE predicate;
    memset(&predicate, 0, sizeof(predicate));
    predicate.DbOperator = CSSM_DB_EQUAL;
    predicate.Attribute.Info = attrs[0];
    predicate.Attribute.NumberOfValues = 1;
    CSSM_DATA wanted = {5, (uint8 *)"alpha"};
    predicate.Attribute.Value = &wanted;
    CSSM_QUERY query;
    memset(&query, 0, sizeof(query));
    query.RecordType = CSSM_DL_DB_RECORD_GENERIC;
    query.Conjunctive = CSSM_DB_NONE;
    query.NumSelectionPredicates = 1;
    query.SelectionPredicate = &predicate;
    CSSM_DB_ATTRIBUTE_DATA out_attrs[2];
    memset(out_attrs, 0, sizeof(out_attrs));
    out_attrs[0].Info = attrs[0];
    out_attrs[1].Info = attrs[1];
    CSSM_DB_RECORD_ATTRIBUTE_DATA out = {0, 0, 2, out_attrs};
    CSSM_DATA got = {0, NULL};
    CSSM_HANDLE results = 0;
    CSSM_DB_UNIQUE_RECORD_PTR found = NULL;
    r = CSSM_DL_DataGetFirst(db, &query, &results, &out, &got, &found);
    printf("get first %d type %x name %.*s size %u blob %.*s\n", (int)r, (unsigned)out.DataRecordType,
           out_attrs[0].NumberOfValues ? (int)out_attrs[0].Value[0].Length : 0,
           out_attrs[0].NumberOfValues ? (char *)out_attrs[0].Value[0].Data : "",
           out_attrs[1].NumberOfValues ? (unsigned)*(uint32 *)out_attrs[1].Value[0].Data : 0, (int)got.Length, got.Data);
    CSSM_DB_UNIQUE_RECORD_PTR next = NULL;
    printf("get next %d\n", (int)CSSM_DL_DataGetNext(db, results, NULL, NULL, &next));
    if (results) CSSM_DL_DataAbortQuery(db, results);
    CSSM_DATA again = {0, NULL};
    printf("by id %d blob %.*s\n", (int)CSSM_DL_DataGetFromUniqueRecordId(db, id2, NULL, &again), (int)again.Length, again.Data);
    CSSM_DATA changed = {7, (uint8 *)"blob-2b"};
    printf("modify %d\n", (int)CSSM_DL_DataModify(db, CSSM_DL_DB_RECORD_GENERIC, id2, NULL, &changed, CSSM_DB_MODIFY_ATTRIBUTE_NONE));
    again.Length = 0;
    again.Data = NULL;
    CSSM_DL_DataGetFromUniqueRecordId(db, id2, NULL, &again);
    printf("after modify %.*s\n", (int)again.Length, again.Data);
    printf("delete %d\n", (int)CSSM_DL_DataDelete(db, id));
    printf("free records %d %d %d\n", (int)CSSM_DL_FreeUniqueRecord(db, id), (int)CSSM_DL_FreeUniqueRecord(db, id2),
           (int)CSSM_DL_FreeUniqueRecord(db, found));
    printf("close %d delete db %d gone %d\n", (int)CSSM_DL_DbClose(db), (int)CSSM_DL_DbDelete(dl, path, NULL, NULL),
           access(path, F_OK) != 0);
}

int main(void)
{
    CSSM_PVC_MODE pvc = CSSM_PVC_NONE;
    printf("init %d\n", (int)CSSM_Init(&version, CSSM_PRIVILEGE_SCOPE_NONE, &caller, CSSM_KEY_HIERARCHY_NONE, &pvc, NULL));
    CSSM_CSP_HANDLE csp = attach(&gGuidAppleCSP, CSSM_SERVICE_CSP);
    CSSM_CL_HANDLE cl = attach(&gGuidAppleX509CL, CSSM_SERVICE_CL);
    CSSM_TP_HANDLE tp = attach(&gGuidAppleX509TP, CSSM_SERVICE_TP);
    CSSM_DL_HANDLE dl = attach(&gGuidAppleFileDL, CSSM_SERVICE_DL);
    printf("events %d\n", events > 0);
    csp_tests(csp);
    cl_tests(cl, tp, csp);
    dl_tests(dl);

    MDS_FUNCS mds;
    MDS_HANDLE mh = 0;
    CSSM_MEMORY_FUNCS mf = {my_malloc, my_free, my_realloc, my_calloc, NULL};
    CSSM_RETURN r = MDS_Initialize(&caller, &mf, &mds, &mh);
    printf("mds %d handle %d funcs %d\n", (int)r, mh != 0, mds.DbOpen != NULL && mds.DataGetFirst != NULL);
    if (r == CSSM_OK) {
        CSSM_NAME_LIST_PTR list = NULL;
        r = mds.GetDbNames(mh, &list);
        printf("mds names %d count %d\n", (int)r, list && list->NumStrings > 0);
        if (list) mds.FreeNameList(mh, list);
        printf("mds install %d\n", (int)GUARDED(MDS_Install(mh), CSSMERR_DL_OS_ACCESS_DENIED));
        printf("mds terminate %d\n", (int)MDS_Terminate(mh));
    }

    const CSSM_OID *oid = cssmAlgToOid(CSSM_ALGID_SHA1);
    hex("sha1 oid", oid);
    CSSM_ALGORITHMS alg = 0;
    printf("oid to alg %d %u\n", oid && cssmOidToAlg(oid, &alg), (unsigned)alg);
    printf("unload %d\n", (int)CSSM_ModuleUnload(&gGuidAppleCSP, on_event, (void *)0x77));
    printf("detach %d %d %d %d\n", (int)CSSM_ModuleDetach(csp), (int)CSSM_ModuleDetach(cl), (int)CSSM_ModuleDetach(tp),
           (int)CSSM_ModuleDetach(dl));
    printf("detach again %d\n", CSSM_ModuleDetach(csp) != CSSM_OK);
    printf("allocations %d %d\n", mallocs > 0, frees > 0);
    return 0;
}
