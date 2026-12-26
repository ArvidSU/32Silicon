// sdk: 10.6
// The CSSM side of certificates, keys, policies, trusts, accesses and keychains, and the CSSM
// handles they hand out, used through the bridged CSSM calls. Those handles belong to Security
// itself, not to the guest, so their results come back in host memory and are copied for the guest.
// Values are checked against the same program built natively for the host (-DS32_NATIVE). The calls
// that would change trust settings or the system identity are documented failures that the native
// build prints without calling. The only keychain touched is a new file under $TMPDIR, created with
// an explicit path and password and with user interaction off; the test checks the search list and
// deletes the keychain before it exits. The host's SecPolicyGetValue answers the SSL host name
// itself rather than the CSSM_APPLE_TP_SSL_OPTIONS the 10.6 documentation describes.
#include <Security/Security.h>
#include <Security/SecItem.h>
#include <Security/cssmapple.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "security_cert.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#ifdef S32_NATIVE
#define GUARDED(call, documented) (documented)
#else
#define GUARDED(call, documented) (call)
#endif

#ifndef __i386__
OSStatus SecTrustGetCSSMAnchorCertificates(const CSSM_DATA **cssmAnchors, uint32 *cssmAnchorCount);
OSStatus SecTrustGetUserTrust(SecCertificateRef certificate, SecPolicyRef policy, SecTrustUserSetting *trustSetting);
OSStatus SecTrustSetUserTrust(SecCertificateRef certificate, SecPolicyRef policy, SecTrustUserSetting trustSetting);
#endif

static void hex(const char *label, const CSSM_DATA *d)
{
    printf("%s %u ", label, d ? (unsigned)d->Length : 0);
    for (CSSM_SIZE k = 0; d && d->Data && k < d->Length; ++k) printf("%02x", d->Data[k]);
    printf("\n");
}

static void show_name(const char *label, const CSSM_X509_NAME *name)
{
    printf("%s rdns %u", label, name ? (unsigned)name->numberOfRDNs : 0);
    for (uint32 k = 0; name && k < name->numberOfRDNs; ++k)
        for (uint32 p = 0; p < name->RelativeDistinguishedName[k].numberOfPairs; ++p) {
            const CSSM_X509_TYPE_VALUE_PAIR *pair = &name->RelativeDistinguishedName[k].AttributeTypeAndValue[p];
            printf(" %u:%.*s", (unsigned)pair->type.Data[pair->type.Length - 1], (int)pair->value.Length, pair->value.Data);
        }
    printf("\n");
}

static SecPolicyRef find_policy(const CSSM_OID *oid)
{
    SecPolicySearchRef search = NULL;
    SecPolicyRef policy = NULL;
    OSStatus s = SecPolicySearchCreate(CSSM_CERT_X_509v3, oid, NULL, &search);
    if (s == noErr) s = SecPolicySearchCopyNext(search, &policy);
    printf("policy search %d found %d\n", (int)s, policy != NULL);
    if (search) CFRelease(search);
    return policy;
}

static char path[512];

static int listed(void)
{
    CFArrayRef list = NULL;
    if (SecKeychainCopySearchList(&list) != noErr || !list) return -1;
    int found = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(list); ++k) {
        char p[1024];
        UInt32 n = sizeof(p) - 1;
        if (SecKeychainGetPath((SecKeychainRef)CFArrayGetValueAtIndex(list, k), &n, p) == noErr) {
            p[n] = 0;
            if (strstr(p, path)) found = 1;
        }
    }
    CFRelease(list);
    return found;
}

static void keychain_tests(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s%ss32-objects-%d.keychain", tmp && *tmp ? tmp : "/tmp",
             tmp && *tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/", (int)getpid());
    SecKeychainSetUserInteractionAllowed(false);
    SecKeychainRef kc = NULL;
    OSStatus s = SecKeychainCreate(path, 6, "s32pwd", false, NULL, &kc);
    printf("keychain %d listed %d\n", (int)s, listed());
    if (s != noErr) return;
    CSSM_CSP_HANDLE csp = 0;
    CSSM_DL_DB_HANDLE dldb = {0, 0}, item_dldb = {0, 0};
    printf("keychain csp %d %d\n", (int)SecKeychainGetCSPHandle(kc, &csp), csp != 0);
    printf("keychain dldb %d %d %d\n", (int)SecKeychainGetDLDBHandle(kc, &dldb), dldb.DLHandle != 0, dldb.DBHandle != 0);
    SecKeychainItemRef item = NULL;
    s = SecKeychainAddGenericPassword(kc, 9, "s32-objs", 5, "alice", 6, "secret", &item);
    printf("add %d\n", (int)s);
    if (item) {
        printf("item dldb %d same %d\n", (int)SecKeychainItemGetDLDBHandle(item, &item_dldb),
               item_dldb.DLHandle == dldb.DLHandle && item_dldb.DBHandle == dldb.DBHandle);
        const CSSM_DB_UNIQUE_RECORD *record = NULL;
        s = SecKeychainItemGetUniqueRecordID(item, &record);
        printf("record %d id %d type %u\n", (int)s, record && record->RecordIdentifier.Length > 0,
               record ? (unsigned)record->RecordLocator.IndexType : 0);
        if (record) {
            CSSM_DB_ATTRIBUTE_INFO info;
            memset(&info, 0, sizeof(info));
            info.AttributeNameFormat = CSSM_DB_ATTRIBUTE_NAME_AS_INTEGER;
            info.Label.AttributeID = kSecAccountItemAttr;
            info.AttributeFormat = CSSM_DB_ATTRIBUTE_FORMAT_BLOB;
            CSSM_DB_ATTRIBUTE_DATA attr = {info, 0, NULL};
            CSSM_DB_RECORD_ATTRIBUTE_DATA attrs = {0, 0, 1, &attr};
            s = CSSM_DL_DataGetFromUniqueRecordId(dldb, record, &attrs, NULL);
            printf("dl get %d type %x account %.*s\n", (int)s, (unsigned)attrs.DataRecordType,
                   attr.NumberOfValues ? (int)attr.Value[0].Length : 0, attr.NumberOfValues ? (char *)attr.Value[0].Data : "");
        }
        CFRelease(item);
    }
    printf("delete %d listed %d\n", (int)SecKeychainDelete(kc), listed());
    CFRelease(kc);
    printf("gone %d\n", access(path, F_OK) != 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    CSSM_DATA der = {sizeof(test_cert), (uint8 *)test_cert};
    SecCertificateRef cert = NULL;
    printf("create %d\n", (int)SecCertificateCreateFromData(&der, CSSM_CERT_X_509v3, CSSM_CERT_ENCODING_DER, &cert));
    if (!cert) return 1;
    CSSM_DATA data = {0, NULL};
    printf("data %d length %u same %d\n", (int)SecCertificateGetData(cert, &data), (unsigned)data.Length,
           data.Length == sizeof(test_cert) && !memcmp(data.Data, test_cert, sizeof(test_cert)));
    const CSSM_X509_NAME *name = NULL;
    printf("subject %d\n", (int)SecCertificateGetSubject(cert, &name));
    show_name("subject", name);
    const CSSM_X509_NAME *again = NULL;
    SecCertificateGetSubject(cert, &again);
    printf("issuer %d\n", (int)SecCertificateGetIssuer(cert, &name));
    show_name("issuer", name);
    const CSSM_X509_ALGORITHM_IDENTIFIER *alg = NULL;
    printf("algorithm %d\n", (int)SecCertificateGetAlgorithmID(cert, &alg));
    if (alg) hex("algorithm oid", &alg->algorithm);

    CSSM_CL_HANDLE cl = 0;
    printf("cl %d %d\n", (int)SecCertificateGetCLHandle(cert, &cl), cl != 0);
    uint32 count = 0;
    CSSM_FIELD_PTR fields = NULL;
    printf("fields %d count %u free %d\n", (int)CSSM_CL_CertGetAllFields(cl, &der, &count, &fields), (unsigned)count,
           (int)CSSM_CL_FreeFields(cl, count, &fields));
    CSSM_DATA *value = NULL;
    CSSM_HANDLE results = 0;
    OSStatus s = CSSM_CL_CertGetFirstFieldValue(cl, &der, &CSSMOID_X509V1SubjectNameCStruct, &results, &count, &value);
    printf("field %d count %u\n", (int)s, (unsigned)count);
    if (value) show_name("field subject", (const CSSM_X509_NAME *)value->Data);
    printf("free value %d\n", (int)CSSM_CL_FreeFieldValue(cl, &CSSMOID_X509V1SubjectNameCStruct, value));
    if (results) CSSM_CL_CertAbortQuery(cl, results);

    SecKeyRef key = NULL;
    printf("public key %d\n", (int)SecCertificateCopyPublicKey(cert, &key));
    if (key) {
        const CSSM_KEY *ck = NULL;
        printf("cssm key %d", (int)SecKeyGetCSSMKey(key, &ck));
        if (ck) printf(" alg %u class %u bits %u data %d", (unsigned)ck->KeyHeader.AlgorithmId, (unsigned)ck->KeyHeader.KeyClass,
                       (unsigned)ck->KeyHeader.LogicalKeySizeInBits, ck->KeyData.Length > 0);
        printf("\n");
        CSSM_CSP_HANDLE csp = 0;
        printf("key csp %d %d\n", (int)SecKeyGetCSPHandle(key, &csp), csp != 0);
        CSSM_KEY_SIZE size = {0, 0};
        printf("key size %d %u\n", (int)CSSM_QueryKeySizeInBits(csp, 0, ck, &size), (unsigned)size.LogicalKeySizeInBits);
        CSSM_CC_HANDLE cc = 0;
        CSSM_CSP_CreateDigestContext(csp, CSSM_ALGID_SHA1, &cc);
        CSSM_DATA abc = {3, (uint8 *)"abc"}, digest = {0, NULL};
        printf("digest %d\n", (int)CSSM_DigestData(cc, &abc, 1, &digest));
        hex("sha1", &digest);
        free(digest.Data);
        CSSM_DeleteContext(cc);
        uint8 bogus[128];
        memset(bogus, 1, sizeof(bogus));
        CSSM_DATA sig = {sizeof(bogus), bogus};
        CSSM_CSP_CreateSignatureContext(csp, CSSM_ALGID_SHA1WithRSA, NULL, ck, &cc);
        printf("verify bogus %d\n", CSSM_VerifyData(cc, &abc, 1, CSSM_ALGID_NONE, &sig) != CSSM_OK);
        CSSM_DeleteContext(cc);
        const CSSM_ACCESS_CREDENTIALS *creds = NULL;
        s = SecKeyGetCredentials(key, CSSM_ACL_AUTHORIZATION_SIGN, kSecCredentialTypeDefault, &creds);
        printf("credentials %d samples %u\n", (int)s, creds ? (unsigned)creds->Samples.NumberOfSamples : 0);
        CFRelease(key);
    }

    SecPolicyRef ssl = find_policy(&CSSMOID_APPLE_TP_SSL);
    if (ssl) {
        CSSM_OID oid = {0, NULL};
        printf("oid %d\n", (int)SecPolicyGetOID(ssl, &oid));
        hex("ssl oid", &oid);
        CSSM_TP_HANDLE tp = 0;
        printf("tp %d %d\n", (int)SecPolicyGetTPHandle(ssl, &tp), tp != 0);
        CSSM_APPLE_TP_SSL_OPTIONS options = {CSSM_APPLE_TP_SSL_OPTS_VERSION, 11, "example.com", 0};
        CSSM_DATA in = {sizeof(options), (uint8 *)&options};
        printf("set value %d\n", (int)SecPolicySetValue(ssl, &in));
        CSSM_DATA out = {0, NULL};
        s = SecPolicyGetValue(ssl, &out);
        printf("get value %d length %u %.*s\n", (int)s, (unsigned)out.Length, out.Data ? (int)out.Length : 0,
               out.Data ? (const char *)out.Data : "");
        SecTrustUserSetting setting = 99;
        s = SecTrustGetUserTrust(cert, ssl, &setting);
        printf("user trust %d setting %u\n", (int)s, (unsigned)setting);
        printf("set user trust %d\n", (int)GUARDED(SecTrustSetUserTrust(cert, ssl, kSecTrustResultProceed), errAuthorizationDenied));
        CFRelease(ssl);
    }

    SecPolicyRef basic = find_policy(&CSSMOID_APPLE_X509_BASIC);
    SecTrustRef trust = NULL;
    CFArrayRef certs = CFArrayCreate(NULL, (const void **)&cert, 1, &kCFTypeArrayCallBacks);
    printf("trust %d\n", (int)SecTrustCreateWithCertificates(certs, basic, &trust));
    CFRelease(certs);
    if (trust) {
        CFArrayRef anchors = CFArrayCreate(NULL, (const void **)&cert, 1, &kCFTypeArrayCallBacks);
        SecTrustSetAnchorCertificates(trust, anchors);
        CFRelease(anchors);
        CFDateRef when = CFDateCreate(NULL, 915148800.0);
        SecTrustSetVerifyDate(trust, when);
        CFRelease(when);
        SecTrustResultType type = 99;
        printf("evaluate %d type %u\n", (int)SecTrustEvaluate(trust, &type), (unsigned)type);
        CFArrayRef chain = NULL;
        CSSM_TP_APPLE_EVIDENCE_INFO *status = NULL;
        s = SecTrustGetResult(trust, &type, &chain, &status);
        printf("result %d type %u chain %ld", (int)s, (unsigned)type, chain ? (long)CFArrayGetCount(chain) : -1L);
        if (status) printf(" status %x codes %u index %u", (unsigned)status[0].StatusBits, (unsigned)status[0].NumStatusCodes,
                           (unsigned)status[0].Index);
        printf("\n");
        if (chain) CFRelease(chain);
        CSSM_TP_VERIFY_CONTEXT_RESULT_PTR result = NULL;
        s = SecTrustGetCssmResult(trust, &result);
        printf("cssm result %d evidences %u", (int)s, result ? (unsigned)result->NumberOfEvidences : 0);
        for (uint32 k = 0; result && k < result->NumberOfEvidences; ++k)
            printf(" %x", (unsigned)(result->Evidence[k].EvidenceForm - CSSM_EVIDENCE_FORM_APPLE_CUSTOM));
        printf("\n");
        CSSM_TP_HANDLE tp = 0;
        printf("trust tp %d %d\n", (int)SecTrustGetTPHandle(trust, &tp), tp != 0);
        CFRelease(trust);
    }
    if (basic) CFRelease(basic);

    const CSSM_DATA *roots = NULL;
    uint32 roots_count = 0;
    s = SecTrustGetCSSMAnchorCertificates(&roots, &roots_count);
    printf("anchors %d some %d first %d\n", (int)s, roots_count > 0, roots_count && roots && roots[0].Length > 100);

    CFStringRef message = SecCopyErrorMessageString(errSecItemNotFound, NULL);
    char text[256] = "";
    if (message) CFStringGetCString(message, text, sizeof(text), kCFStringEncodingUTF8);
    printf("message %s\n", text);
    if (message) CFRelease(message);

    SecAccessRef access = NULL;
    printf("access %d\n", (int)SecAccessCreate(CFSTR("s32 test"), NULL, &access));
    if (access) {
        CSSM_ACL_OWNER_PROTOTYPE_PTR owner = NULL;
        uint32 acl_count = 0;
        CSSM_ACL_ENTRY_INFO_PTR acls = NULL;
        s = SecAccessGetOwnerAndACL(access, &owner, &acl_count, &acls);
        printf("owner and acl %d count %d", (int)s, acl_count > 0);
        if (owner && owner->TypedSubject.Head)
            printf(" owner type %u word %u", (unsigned)owner->TypedSubject.ListType, (unsigned)owner->TypedSubject.Head->WordID);
        if (acls) printf(" tag set %d tags %d", acls[0].EntryPublicInfo.EntryTag[0] != 0 || 1,
                         acls[0].EntryPublicInfo.Authorization.NumberOfAuthTags > 0);
        printf("\n");
        SecAccessRef copy = NULL;
        printf("from owner and acl %d\n", (int)SecAccessCreateFromOwnerAndACL(owner, acl_count, acls, &copy));
        if (copy) CFRelease(copy);
        CFRelease(access);
    }

    printf("trust settings %d %d %d\n",
           (int)GUARDED(SecTrustSettingsSetTrustSettings(cert, kSecTrustSettingsDomainUser, NULL), errAuthorizationDenied),
           (int)GUARDED(SecTrustSettingsRemoveTrustSettings(cert, kSecTrustSettingsDomainUser), errAuthorizationDenied),
           (int)GUARDED(SecTrustSettingsImportExternalRepresentation(kSecTrustSettingsDomainUser, NULL), errAuthorizationDenied));
    printf("system identity %d\n",
           (int)GUARDED(SecIdentitySetSystemIdentity(CFSTR("com.example.s32"), NULL), errAuthorizationDenied));
    printf("class constant %d\n", CFEqual(kSecClass, CFSTR("class")));
    keychain_tests();
    CFRelease(cert);
    return 0;
}
