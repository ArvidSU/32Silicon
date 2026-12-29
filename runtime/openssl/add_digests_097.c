/* OpenSSL 0.9.7 knows no SHA-2. SHA-256 joins its digests here;
   the longer ones do not fit EVP_MAX_MD_SIZE. */
#define OpenSSL_add_all_digests add_first_digests
#include "crypto/evp/c_alld.c"
#undef OpenSSL_add_all_digests

#include <CommonCrypto/CommonDigest.h>
#include <openssl/x509.h>

void OpenSSL_add_all_digests(void);

static int start(EVP_MD_CTX *ctx) { return CC_SHA256_Init(ctx->md_data); }
static int more(EVP_MD_CTX *ctx, const void *data, unsigned long count) { return CC_SHA256_Update(ctx->md_data, data, (CC_LONG)count); }
static int end(EVP_MD_CTX *ctx, unsigned char *digest) { return CC_SHA256_Final(digest, ctx->md_data); }

static const EVP_MD sha256 = {
    NID_sha256, NID_sha256WithRSAEncryption, CC_SHA256_DIGEST_LENGTH, 0, start, more, end, NULL, NULL, EVP_PKEY_RSA_method,
    CC_SHA256_BLOCK_BYTES, sizeof(EVP_MD *) + sizeof(CC_SHA256_CTX),
};

void OpenSSL_add_all_digests(void)
{
    add_first_digests();
    EVP_add_digest(&sha256);
}
