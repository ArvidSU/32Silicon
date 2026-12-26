// sdk: 10.6
// Identities, key pairs, access lists, requirements and code objects. The only keychain touched is a
// new file under $TMPDIR with interaction off; the test deletes it before it exits.
#include <Security/CodeSigning.h>
#include <Security/Security.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "security_identity.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static SecKeychainRef kc;
static char path[512];

static void remove_keychain(void)
{
    if (kc) SecKeychainDelete(kc);
    kc = NULL;
    unlink(path);
}

static const char *text(CFStringRef s)
{
    static char buffer[512];
    if (!s) return "(null)";
    CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    return buffer;
}

static void subject(const char *label, SecCertificateRef cert)
{
    CFStringRef name = NULL;
    OSStatus s = cert ? SecCertificateCopyCommonName(cert, &name) : -1;
    printf("%s %d %s\n", label, (int)s, text(name));
    if (name) CFRelease(name);
}

static SecIdentityRef identities(void)
{
    CFDataRef data = CFDataCreate(NULL, test_identity, sizeof(test_identity));
    SecExternalFormat format = kSecFormatPKCS12;
    SecExternalItemType type = kSecItemTypeAggregate;
    SecKeyImportExportParameters params;
    memset(&params, 0, sizeof(params));
    params.version = SEC_KEY_IMPORT_EXPORT_PARAMS_VERSION;
    params.passphrase = CFSTR("s32pwd");
    CFArrayRef items = NULL;
    OSStatus s = SecKeychainItemImport(data, CFSTR(".p12"), &format, &type, 0, &params, kc, &items);
    CFRelease(data);
    printf("import %d items %d\n", (int)s, items ? (int)CFArrayGetCount(items) : -1);
    if (s != noErr || !items || !CFArrayGetCount(items)) return NULL;
    SecIdentityRef identity = (SecIdentityRef)CFRetain(CFArrayGetValueAtIndex(items, 0));
    printf("an identity %d\n", CFGetTypeID(identity) == SecIdentityGetTypeID());
    CFRelease(items);

    SecCertificateRef cert = NULL;
    SecKeyRef key = NULL;
    s = SecIdentityCopyCertificate(identity, &cert);
    printf("certificate %d type %d\n", (int)s, cert && CFGetTypeID(cert) == SecCertificateGetTypeID());
    subject("common name", cert);
    s = SecIdentityCopyPrivateKey(identity, &key);
    printf("private key %d type %d", (int)s, key && CFGetTypeID(key) == SecKeyGetTypeID());
    const CSSM_KEY *raw = NULL;
    s = SecKeyGetCSSMKey(key, &raw);
    printf(" bits %d class %d alg %d\n", raw ? (int)raw->KeyHeader.LogicalKeySizeInBits : -1, raw ? (int)raw->KeyHeader.KeyClass : -1,
           raw ? (int)raw->KeyHeader.AlgorithmId : -1);

    SecIdentityRef made = NULL;
    s = SecIdentityCreateWithCertificate(kc, cert, &made);
    printf("from the certificate %d equal %d\n", (int)s, made && CFEqual(made, identity));
    if (made) CFRelease(made);

    SecIdentitySearchRef search = NULL;
    s = SecIdentitySearchCreate(kc, 0, &search);
    printf("search %d type %d", (int)s, search && CFGetTypeID(search) == SecIdentitySearchGetTypeID());
    SecIdentityRef found = NULL;
    s = SecIdentitySearchCopyNext(search, &found);
    printf(" first %d equal %d", (int)s, found && CFEqual(found, identity));
    if (found) CFRelease(found);
    found = NULL;
    printf(" next %d none %d\n", (int)SecIdentitySearchCopyNext(search, &found), found == NULL);
    CFRelease(search);
    static const struct {
        const char *name;
        CSSM_KEYUSE use;
    } uses[] = {{"sign", CSSM_KEYUSE_SIGN}, {"encrypt", CSSM_KEYUSE_ENCRYPT}, {"decrypt", CSSM_KEYUSE_DECRYPT}, {"wrap", CSSM_KEYUSE_WRAP}};
    for (unsigned k = 0; k < 4; ++k) {
        search = NULL;
        found = NULL;
        SecIdentitySearchCreate(kc, uses[k].use, &search);
        printf("%s%s %d", k ? " " : "usable to: ", uses[k].name, (int)SecIdentitySearchCopyNext(search, &found));
        if (found) CFRelease(found);
        CFRelease(search);
    }
    printf("\n");
    if (key) CFRelease(key);
    if (cert) CFRelease(cert);
    return identity;
}

static void key_pair(void)
{
    SecKeyRef public_key = NULL, private_key = NULL;
    OSStatus s = SecKeyCreatePair(kc, CSSM_ALGID_RSA, 1024, 0, CSSM_KEYUSE_VERIFY | CSSM_KEYUSE_ENCRYPT,
                                  CSSM_KEYATTR_PERMANENT | CSSM_KEYATTR_EXTRACTABLE, CSSM_KEYUSE_SIGN | CSSM_KEYUSE_DECRYPT,
                                  CSSM_KEYATTR_PERMANENT | CSSM_KEYATTR_SENSITIVE, NULL, &public_key, &private_key);
    printf("key pair %d", (int)s);
    const CSSM_KEY *pub = NULL, *priv = NULL;
    if (public_key) SecKeyGetCSSMKey(public_key, &pub);
    if (private_key) SecKeyGetCSSMKey(private_key, &priv);
    printf(" public bits %d class %d private bits %d class %d\n", pub ? (int)pub->KeyHeader.LogicalKeySizeInBits : -1,
           pub ? (int)pub->KeyHeader.KeyClass : -1, priv ? (int)priv->KeyHeader.LogicalKeySizeInBits : -1,
           priv ? (int)priv->KeyHeader.KeyClass : -1);
    if (private_key) {
        printf("delete the private key %d", (int)SecKeychainItemDelete((SecKeychainItemRef)private_key));
        printf(" the public key %d\n", (int)SecKeychainItemDelete((SecKeychainItemRef)public_key));
        CFRelease(public_key);
        CFRelease(private_key);
    }
}

static void items(void)
{
    SecKeychainItemRef item = NULL;
    printf("add %d", (int)SecKeychainAddGenericPassword(kc, 3, "svc", 3, "acc", 2, "pw", &item));
    printf(" delete %d", (int)SecKeychainItemDelete(item));
    SecKeychainItemRef again = NULL;
    printf(" find %d", (int)SecKeychainFindGenericPassword(kc, 3, "svc", 3, "acc", NULL, NULL, &again));
    printf(" delete again %d null %d\n", (int)SecKeychainItemDelete(item), (int)SecKeychainItemDelete(NULL));
    CFRelease(item);

    SecKeychainRef second = NULL;
    OSStatus s = SecKeychainOpen(path, &second);
    char p[1024];
    UInt32 n = sizeof(p) - 1;
    OSStatus r = second ? SecKeychainGetPath(second, &n, p) : -1;
    printf("open %d type %d path %d %d same object %d\n", (int)s, second && CFGetTypeID(second) == SecKeychainGetTypeID(), (int)r,
           (int)(n >= strlen(path) && !memcmp(p + n - 12, path + strlen(path) - 12, 12)), second && CFEqual(second, kc));
    if (second) CFRelease(second);
    second = NULL;
    s = SecKeychainOpen("/no/such/s32.keychain", &second);
    SecKeychainStatus status = 0;
    printf("open a missing one %d status %d\n", (int)s, second ? (int)SecKeychainGetStatus(second, &status) : 1);
    if (second) CFRelease(second);
}

static void access_lists(void)
{
    SecTrustedApplicationRef self = NULL, other = NULL, missing = NULL;
    printf("trusted: self %d", (int)SecTrustedApplicationCreateFromPath(NULL, &self));
    printf(" an application %d", (int)SecTrustedApplicationCreateFromPath("/bin/ls", &other));
    printf(" missing %d none %d\n", (int)SecTrustedApplicationCreateFromPath("/no/such/program", &missing), missing == NULL);
    CFDataRef data = NULL;
    OSStatus s = SecTrustedApplicationCopyData(other, &data);
    printf("data %d %s\n", (int)s, data ? (const char *)CFDataGetBytePtr(data) : "-");
    if (data) CFRelease(data);

    const void *apps[] = {self, other};
    CFArrayRef list = CFArrayCreate(NULL, apps, 2, &kCFTypeArrayCallBacks);
    SecAccessRef access = NULL;
    printf("access %d", (int)SecAccessCreate(CFSTR("S32 item"), list, &access));
    CFArrayRef acls = NULL;
    s = SecAccessCopyACLList(access, &acls);
    printf(" lists %d count %d\n", (int)s, acls ? (int)CFArrayGetCount(acls) : -1);
    if (acls) CFRelease(acls);
    static const struct {
        const char *name;
        CSSM_ACL_AUTHORIZATION_TAG tag;
    } tags[] = {{"decrypt", CSSM_ACL_AUTHORIZATION_DECRYPT}, {"sign", CSSM_ACL_AUTHORIZATION_SIGN}, {"encrypt", CSSM_ACL_AUTHORIZATION_ENCRYPT},
                {"change acl", CSSM_ACL_AUTHORIZATION_CHANGE_ACL}, {"any", CSSM_ACL_AUTHORIZATION_ANY}, {"delete", CSSM_ACL_AUTHORIZATION_DELETE}};
    SecACLRef decrypt = NULL;
    for (unsigned k = 0; k < sizeof(tags) / sizeof(tags[0]); ++k) {
        acls = NULL;
        s = SecAccessCopySelectedACLList(access, tags[k].tag, &acls);
        printf("%s %d count %d\n", tags[k].name, (int)s, acls ? (int)CFArrayGetCount(acls) : -1);
        if (acls && k == 0 && CFArrayGetCount(acls)) decrypt = (SecACLRef)CFRetain(CFArrayGetValueAtIndex(acls, 0));
        if (acls) CFRelease(acls);
    }
    if (!decrypt) return;
    CFArrayRef trusted = NULL;
    CFStringRef description = NULL;
    CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR selector = {7, 7};
    s = SecACLCopySimpleContents(decrypt, &trusted, &description, &selector);
    printf("contents %d applications %d %s version %d flags %d\n", (int)s, trusted ? (int)CFArrayGetCount(trusted) : -1, text(description),
           selector.version, selector.flags);
    if (trusted) CFRelease(trusted);
    if (description) CFRelease(description);
    CFArrayRef one = CFArrayCreate(NULL, apps, 1, &kCFTypeArrayCallBacks);
    selector.flags = CSSM_ACL_KEYCHAIN_PROMPT_REQUIRE_PASSPHRASE;
    printf("set %d", (int)SecACLSetSimpleContents(decrypt, one, CFSTR("renamed"), &selector));
    trusted = NULL;
    description = NULL;
    memset(&selector, 0, sizeof(selector));
    s = SecACLCopySimpleContents(decrypt, &trusted, &description, &selector);
    printf(" contents %d applications %d %s version %d flags %d\n", (int)s, trusted ? (int)CFArrayGetCount(trusted) : -1, text(description),
           selector.version, selector.flags);
    if (trusted) CFRelease(trusted);
    printf("anybody %d", (int)SecACLSetSimpleContents(decrypt, NULL, CFSTR("open"), &selector));
    trusted = NULL;
    s = SecACLCopySimpleContents(decrypt, &trusted, &description, &selector);
    printf(" contents %d applications %d\n", (int)s, trusted ? (int)CFArrayGetCount(trusted) : -1);
    CFRelease(one);
    CFRelease(list);
    CFRelease(decrypt);
    CFRelease(access);
}

static void requirements(void)
{
    SecRequirementRef r = NULL, copy = NULL;
    OSStatus s = SecRequirementCreateWithString(CFSTR("identifier \"com.example.game\" and anchor apple"), kSecCSDefaultFlags, &r);
    printf("requirement %d type %d\n", (int)s, r && CFGetTypeID(r) == SecRequirementGetTypeID());
    CFStringRef back = NULL;
    s = SecRequirementCopyString(r, kSecCSDefaultFlags, &back);
    printf("back %d %s\n", (int)s, text(back));
    CFDataRef data = NULL;
    s = SecRequirementCopyData(r, kSecCSDefaultFlags, &data);
    printf("data %d", (int)s);
    for (CFIndex k = 0; data && k < CFDataGetLength(data); ++k) printf("%s%02x", k % 4 ? "" : " ", CFDataGetBytePtr(data)[k]);
    s = SecRequirementCreateWithData(data, kSecCSDefaultFlags, &copy);
    printf("\nfrom data %d", (int)s);
    back = NULL;
    SecRequirementCopyString(copy, kSecCSDefaultFlags, &back);
    printf(" %s\n", text(back));
    SecRequirementRef bad = NULL;
    printf("nonsense %d", (int)SecRequirementCreateWithString(CFSTR("this is not one"), kSecCSDefaultFlags, &bad));
    printf(" none %d", bad == NULL);
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"junk", 4);
    printf(" junk data %d", (int)SecRequirementCreateWithData(junk, kSecCSDefaultFlags, &bad));
    printf(" bad flags %d", (int)SecRequirementCreateWithString(CFSTR("anchor apple"), 0x4000, &bad));
    printf(" null text %d\n", (int)SecRequirementCreateWithString(NULL, kSecCSDefaultFlags, &bad));

    SecCodeRef self = NULL;
    s = SecCodeCopySelf(kSecCSDefaultFlags, &self);
    printf("self %d type %d", (int)s, self && CFGetTypeID(self) == SecCodeGetTypeID());
    printf(" satisfies a game's requirement %d\n", (int)SecCodeCheckValidity(self, kSecCSDefaultFlags, r) == noErr);
    printf("null code %d\n", (int)SecCodeCheckValidity(NULL, kSecCSDefaultFlags, NULL));

    SecStaticCodeRef ls = NULL;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/bin/ls", 7, false);
    s = SecStaticCodeCreateWithPath(url, kSecCSDefaultFlags, &ls);
    printf("ls %d valid %d", (int)s, (int)SecStaticCodeCheckValidity(ls, kSecCSDefaultFlags, NULL));
    SecRequirementRef apple = NULL;
    SecRequirementCreateWithString(CFSTR("anchor apple"), kSecCSDefaultFlags, &apple);
    printf(" from apple %d", (int)SecStaticCodeCheckValidity(ls, kSecCSDefaultFlags, apple));
    printf(" the game %d\n", (int)SecStaticCodeCheckValidity(ls, kSecCSDefaultFlags, r));
    CFRelease(url);
    CFRelease(r);
}

static void trust(SecIdentityRef identity)
{
    CFArrayRef anchors = NULL;
    OSStatus s = SecTrustCopyAnchorCertificates(&anchors);
    printf("anchors %d many %d certificates %d\n", (int)s, anchors && CFArrayGetCount(anchors) > 50,
           anchors && CFArrayGetCount(anchors) && CFGetTypeID(CFArrayGetValueAtIndex(anchors, 0)) == SecCertificateGetTypeID());
    if (anchors) CFRelease(anchors);
    if (!identity) return;
    SecCertificateRef cert = NULL;
    SecIdentityCopyCertificate(identity, &cert);
    SecPolicyRef policy = SecPolicyCreateBasicX509();
    SecTrustRef t = NULL;
    printf("trust %d", (int)SecTrustCreateWithCertificates(cert, policy, &t));
    OSStatus code = 12345;
    printf(" code before %d", (int)SecTrustGetCssmResultCode(t, &code));
    SecTrustResultType result = 99;
    printf(" evaluate %d", (int)SecTrustEvaluate(t, &result));
    printf(" result %d", (int)result);
    code = 12345;
    s = SecTrustGetCssmResultCode(t, &code);
    printf(" code %d %d\n", (int)s, (int)code);
    CSSM_APPLE_TP_ACTION_DATA action = {CSSM_APPLE_TP_ACTION_VERSION, CSSM_TP_ACTION_ALLOW_EXPIRED};
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)&action, sizeof(action));
    printf("parameters %d", (int)SecTrustSetParameters(t, CSSM_TP_ACTION_DEFAULT, data));
    printf(" null %d\n", (int)SecTrustSetParameters(NULL, CSSM_TP_ACTION_DEFAULT, data));
    CFArrayRef own = CFArrayCreate(NULL, (const void **)&cert, 1, &kCFTypeArrayCallBacks);
    printf("own anchor %d", (int)SecTrustSetAnchorCertificates(t, own));
    printf(" evaluate %d", (int)SecTrustEvaluate(t, &result));
    printf(" result %d\n", (int)result);
    CFRelease(t);
    SecTrustCreateWithCertificates(cert, policy, &t);
    SecTrustSetAnchorCertificates(t, own);
    printf("without parameters %d", (int)SecTrustEvaluate(t, &result));
    printf(" result %d\n", (int)result);
    CFRelease(t);
    SecTrustCreateWithCertificates(cert, policy, &t);
    printf("only parameters %d", (int)SecTrustSetParameters(t, CSSM_TP_ACTION_DEFAULT, data));
    printf(" %d", (int)SecTrustEvaluate(t, &result));
    printf(" result %d\n", (int)result);
    CFRelease(own);
    CFRelease(data);
    CFRelease(t);
    CFRelease(policy);
    CFRelease(cert);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s%ss32-identity-%d.keychain", tmp && *tmp ? tmp : "/tmp",
             tmp && *tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/", (int)getpid());
    SecKeychainSetUserInteractionAllowed(false);
    OSStatus s = SecKeychainCreate(path, 6, "s32pwd", false, NULL, &kc);
    printf("create %d\n", (int)s);
    if (s != noErr) return 1;
    atexit(remove_keychain);
    SecIdentityRef identity = identities();
    key_pair();
    items();
    access_lists();
    requirements();
    trust(identity);
    if (identity) CFRelease(identity);
    remove_keychain();
    printf("done\n");
    return 0;
}
