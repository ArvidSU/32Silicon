// sdk: 10.6
// Wrapping keys with the Apple CSP and changing the attributes of a context.
#include <Security/Security.h>
#include <Security/cssmapple.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void *my_malloc(CSSM_SIZE size, void *ref) { return malloc(size); }
static void my_free(void *p, void *ref) { free(p); }
static void *my_realloc(void *p, CSSM_SIZE size, void *ref) { return realloc(p, size); }
static void *my_calloc(uint32 n, CSSM_SIZE size, void *ref) { return calloc(n, size); }
static CSSM_API_MEMORY_FUNCS funcs = {my_malloc, my_free, my_realloc, my_calloc, NULL};
static const CSSM_VERSION version = {2, 0};
static const CSSM_GUID caller = {0xFADE, 0, 0, {1, 2, 3, 4, 5, 6, 7, 0}};

static CSSM_CSP_HANDLE csp;
static CSSM_ACCESS_CREDENTIALS creds;

static void hex(const char *label, const CSSM_DATA *d)
{
    printf("%s %u ", label, (unsigned)d->Length);
    for (CSSM_SIZE k = 0; d->Data && k < d->Length; ++k) printf("%02x", d->Data[k]);
    printf("\n");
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

static void header(const char *label, CSSM_RETURN r, const CSSM_KEY *k)
{
    const CSSM_KEYHEADER *h = &k->KeyHeader;
    printf("%s %d blob %d format %d alg %d class %d bits %d usage %x wrapped by %d mode %d\n", label, (int)r, (int)h->BlobType, (int)h->Format,
           (int)h->AlgorithmId, (int)h->KeyClass, (int)h->LogicalKeySizeInBits, (unsigned)h->KeyUsage, (int)h->WrapAlgorithmId, (int)h->WrapMode);
}

static void encrypt(const char *label, CSSM_CC_HANDLE cc, const char *text)
{
    CSSM_DATA clear = {strlen(text), (uint8 *)text}, cipher = {0, NULL}, rem = {0, NULL};
    CSSM_SIZE done = 0;
    CSSM_RETURN r = CSSM_EncryptData(cc, &clear, 1, &cipher, 1, &done, &rem);
    cipher.Length = r ? 0 : done;
    printf("%d ", (int)r);
    hex(label, &cipher);
    free(cipher.Data);
    free(rem.Data);
}

int main(void)
{
    CSSM_PVC_MODE policy = CSSM_PVC_NONE;
    printf("init %d", (int)CSSM_Init(&version, CSSM_PRIVILEGE_SCOPE_NONE, &caller, CSSM_KEY_HIERARCHY_NONE, &policy, NULL));
    printf(" load %d", (int)CSSM_ModuleLoad(&gGuidAppleCSP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    printf(" attach %d\n", (int)CSSM_ModuleAttach(&gGuidAppleCSP, &version, &funcs, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0,
                                                  NULL, &csp));
    static const uint8 secret[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    static const uint8 outer[16] = {0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};
    static const uint8 iv_a[16] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, iv_b[16] = {2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
    CSSM_KEY inner, wrapper, wrapped, back;
    raw_key(&inner, CSSM_ALGID_AES, secret, 16);
    raw_key(&wrapper, CSSM_ALGID_AES, outer, 16);
    CSSM_CC_HANDLE cc = 0;
    CSSM_DATA iv = {16, (uint8 *)iv_a}, about = {5, (uint8 *)"about"}, label = {5, (uint8 *)"label"}, descriptive = {0, NULL};

    printf("null context %d\n", (int)CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_NONE, CSSM_ALGMODE_NONE, &creds, NULL, NULL,
                                                                      CSSM_PADDING_NONE, NULL, &cc));
    memset(&wrapped, 0, sizeof(wrapped));
    CSSM_RETURN r = CSSM_WrapKey(cc, &creds, &inner, NULL, &wrapped);
    header("in the clear", r, &wrapped);
    hex("bytes", &wrapped.KeyData);
    if (r == CSSM_OK) CSSM_FreeKey(csp, &creds, &wrapped, CSSM_FALSE);
    CSSM_DeleteContext(cc);

    printf("aes context %d\n", (int)CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_AES, CSSM_ALGMODE_CBCPadIV8, &creds, &wrapper, &iv,
                                                                     CSSM_PADDING_PKCS7, NULL, &cc));
    memset(&wrapped, 0, sizeof(wrapped));
    r = CSSM_WrapKey(cc, &creds, &inner, NULL, &wrapped);
    header("wrapped", r, &wrapped);
    hex("bytes", &wrapped.KeyData);
    memset(&back, 0, sizeof(back));
    r = CSSM_UnwrapKey(cc, NULL, &wrapped, CSSM_KEYUSE_ANY, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, NULL, &back,
                       &descriptive);
    header("unwrapped", r, &back);
    hex("bytes", &back.KeyData);
    hex("descriptive", &descriptive);
    if (r == CSSM_OK) CSSM_FreeKey(csp, &creds, &back, CSSM_FALSE);
    wrapped.KeyData.Data[3] ^= 0x40;
    memset(&back, 0, sizeof(back));
    r = CSSM_UnwrapKey(cc, NULL, &wrapped, CSSM_KEYUSE_ANY, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, NULL, &back,
                       &descriptive);
    printf("damaged: the same key %d\n", r == CSSM_OK && back.KeyData.Length == 16 && !memcmp(back.KeyData.Data, secret, 16));
    CSSM_FreeKey(csp, &creds, &wrapped, CSSM_FALSE);

    CSSM_CONTEXT_ATTRIBUTE format;
    memset(&format, 0, sizeof(format));
    format.AttributeType = CSSM_ATTRIBUTE_WRAPPED_KEY_FORMAT;
    format.AttributeLength = sizeof(uint32);
    format.Attribute.Uint32 = CSSM_KEYBLOB_WRAPPED_FORMAT_APPLE_CUSTOM;
    printf("ask for the custom format %d\n", (int)CSSM_UpdateContextAttributes(cc, 1, &format));
    memset(&wrapped, 0, sizeof(wrapped));
    r = CSSM_WrapKey(cc, &creds, &inner, &about, &wrapped);
    header("custom", r, &wrapped);
    memset(&back, 0, sizeof(back));
    descriptive.Length = 0;
    descriptive.Data = NULL;
    r = CSSM_UnwrapKey(cc, NULL, &wrapped, CSSM_KEYUSE_ANY, CSSM_KEYATTR_RETURN_DATA | CSSM_KEYATTR_EXTRACTABLE, &label, NULL, &back,
                       &descriptive);
    header("unwrapped", r, &back);
    hex("bytes", &back.KeyData);
    hex("descriptive", &descriptive);
    CSSM_DeleteContext(cc);

    CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_AES, CSSM_ALGMODE_CBCPadIV8, &creds, &wrapper, &iv, CSSM_PADDING_PKCS7, NULL, &cc);
    encrypt("first vector", cc, "hello");
    CSSM_CONTEXT_ATTRIBUTE changes[2];
    memset(changes, 0, sizeof(changes));
    CSSM_DATA other_iv = {16, (uint8 *)iv_b};
    changes[0].AttributeType = CSSM_ATTRIBUTE_INIT_VECTOR;
    changes[0].AttributeLength = sizeof(CSSM_DATA);
    changes[0].Attribute.Data = &other_iv;
    printf("change the vector %d\n", (int)CSSM_UpdateContextAttributes(cc, 1, changes));
    encrypt("second vector", cc, "hello");
    changes[1].AttributeType = CSSM_ATTRIBUTE_KEY;
    changes[1].AttributeLength = sizeof(CSSM_KEY);
    changes[1].Attribute.Key = &inner;
    printf("change the vector and the key %d\n", (int)CSSM_UpdateContextAttributes(cc, 2, changes));
    encrypt("second key", cc, "hello");
    CSSM_CONTEXT_PTR context = NULL;
    CSSM_GetContext(cc, &context);
    if (context) {
        CSSM_CONTEXT_ATTRIBUTE_PTR attr = NULL;
        CSSM_GetContextAttribute(context, CSSM_ATTRIBUTE_INIT_VECTOR, &attr);
        if (attr) hex("vector now", attr->Attribute.Data);
        CSSM_FreeContext(context);
    }
    CSSM_CSP_CreateSymmetricContext(csp, CSSM_ALGID_AES, CSSM_ALGMODE_CBCPadIV8, &creds, &inner, &other_iv, CSSM_PADDING_PKCS7, NULL, &cc);
    encrypt("a fresh context", cc, "hello");
    printf("no attributes %d\n", (int)CSSM_UpdateContextAttributes(cc, 0, NULL));
    printf("remove the vector %d\n", (int)CSSM_DeleteContextAttributes(cc, 1, changes));
    encrypt("without a vector", cc, "hello");
    CSSM_DeleteContext(cc);
    printf("deleted context %d\n", CSSM_UpdateContextAttributes(cc, 1, changes) != CSSM_OK);
    printf("detach %d unload %d\n", (int)CSSM_ModuleDetach(csp), (int)CSSM_ModuleUnload(&gGuidAppleCSP, NULL, NULL));
    return 0;
}
