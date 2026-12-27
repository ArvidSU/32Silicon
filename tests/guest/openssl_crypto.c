// sdk: 10.6
// link: $SDK/usr/lib/libcrypto.0.9.8.dylib
/* What games use of Mac OS X's libcrypto: digests, ciphers, RSA, certificates and signed messages checked against a root. */
#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/objects.h>
#include <openssl/pem.h>
#include <openssl/pkcs7.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/sha.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void hex(const char *label, const unsigned char *p, unsigned n)
{
    printf("%s ", label);
    for (unsigned k = 0; k < n; ++k) printf("%02x", p[k]);
    printf("\n");
}

static void digests(void)
{
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned n = 0;
    static const char *const names[] = {"MD5", "SHA1", "SHA256", "SHA512", "RIPEMD160"};
    for (unsigned k = 0; k < 5; ++k) {
        EVP_MD_CTX ctx;
        EVP_MD_CTX_init(&ctx);
        EVP_DigestInit_ex(&ctx, EVP_get_digestbyname(names[k]), NULL);
        EVP_DigestUpdate(&ctx, "ab", 2);
        EVP_DigestUpdate(&ctx, "c", 1);
        EVP_DigestFinal_ex(&ctx, out, &n);
        EVP_MD_CTX_cleanup(&ctx);
        hex(names[k], out, n);
    }
    SHA_CTX sha;
    SHA1_Init(&sha);
    SHA1_Update(&sha, "abc", 3);
    SHA1_Final(out, &sha);
    hex("SHA1 by hand", out, 20);
    HMAC(EVP_sha1(), "Jefe", 4, (const unsigned char *)"what do ya want for nothing?", 28, out, &n);
    hex("HMAC", out, n);
}

static void ciphers(void)
{
    static const char *const names[] = {"AES-128-CBC", "AES-256-ECB", "DES-EDE3-CBC", "BF-CBC", "RC4", "CAST5-CBC", "RC2-CBC"};
    static const unsigned char key[32] = "0123456789abcdef0123456789abcde", iv[16] = "fedcba987654321";
    static const char text[] = "a message that is longer than a block";
    for (unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k) {
        const EVP_CIPHER *cipher = EVP_get_cipherbyname(names[k]);
        unsigned char sealed[96], opened[96];
        int n = 0, last = 0, m = 0;
        EVP_CIPHER_CTX ctx;
        EVP_CIPHER_CTX_init(&ctx);
        EVP_EncryptInit_ex(&ctx, cipher, NULL, key, iv);
        EVP_EncryptUpdate(&ctx, sealed, &n, (const unsigned char *)text, sizeof(text));
        EVP_EncryptFinal_ex(&ctx, sealed + n, &last);
        n += last;
        EVP_CIPHER_CTX_cleanup(&ctx);
        EVP_CIPHER_CTX_init(&ctx);
        EVP_DecryptInit_ex(&ctx, cipher, NULL, key, iv);
        EVP_DecryptUpdate(&ctx, opened, &m, sealed, n);
        last = 0;
        int ok = EVP_DecryptFinal_ex(&ctx, opened + m, &last);
        m += last;
        EVP_CIPHER_CTX_cleanup(&ctx);
        hex(names[k], sealed, 16);
        printf("  length %d, back %d %d\n", n, ok, m == sizeof(text) && !memcmp(opened, text, sizeof(text)));
    }
}

static X509 *certificate(EVP_PKEY *key, const char *name, X509 *issuer, EVP_PKEY *issuer_key, int authority)
{
    X509 *x = X509_new();
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), authority ? 1 : 2);
    X509_gmtime_adj(X509_get_notBefore(x), -86400);
    X509_gmtime_adj(X509_get_notAfter(x), 86400);
    X509_set_pubkey(x, key);
    X509_NAME_add_entry_by_txt(X509_get_subject_name(x), "CN", MBSTRING_ASC, (const unsigned char *)name, -1, -1, 0);
    X509_set_issuer_name(x, X509_get_subject_name(issuer ? issuer : x));
    X509V3_CTX ctx;
    X509V3_set_ctx(&ctx, issuer ? issuer : x, x, NULL, NULL, 0);
    X509_EXTENSION *e = X509V3_EXT_conf_nid(NULL, &ctx, NID_basic_constraints, authority ? "critical,CA:TRUE" : "CA:FALSE");
    X509_add_ext(x, e, -1);
    X509_EXTENSION_free(e);
    X509_sign(x, issuer_key ? issuer_key : key, EVP_sha1());
    return x;
}

static EVP_PKEY *make_key(void)
{
    EVP_PKEY *key = EVP_PKEY_new();
    EVP_PKEY_assign_RSA(key, RSA_generate_key(1024, RSA_F4, NULL, NULL));
    return key;
}

static int verify(PKCS7 *signed_data, X509 *root, BIO *out)
{
    X509_STORE *store = X509_STORE_new();
    if (root) X509_STORE_add_cert(store, root);
    X509_STORE_set_purpose(store, X509_PURPOSE_ANY);
    int ok = PKCS7_verify(signed_data, NULL, store, NULL, out, 0);
    if (!ok) printf("  refused: %s\n", ERR_reason_error_string(ERR_peek_last_error()));
    ERR_clear_error();
    X509_STORE_free(store);
    return ok;
}

static void messages(void)
{
    static const char text[] = "bundle identifier and version";
    EVP_PKEY *root_key = make_key(), *key = make_key(), *other_key = make_key();
    X509 *root = certificate(root_key, "Root", NULL, NULL, 1), *leaf = certificate(key, "Leaf", root, root_key, 0);
    X509 *other = certificate(other_key, "Root", NULL, NULL, 1);
    char *line = X509_NAME_oneline(X509_get_issuer_name(leaf), NULL, 0);
    printf("issuer %s\n", line);
    OPENSSL_free(line);
    printf("leaf signed by root %d, by the other %d\n", X509_verify(leaf, root_key), X509_verify(leaf, other_key));
    ERR_clear_error();
    BIO *in = BIO_new_mem_buf((void *)text, sizeof(text));
    PKCS7 *made = PKCS7_sign(leaf, key, NULL, in, PKCS7_BINARY);
    unsigned char *der = NULL;
    int length = i2d_PKCS7(made, &der);
    BIO *file = BIO_new(BIO_s_mem());
    BIO_write(file, der, length);
    PKCS7 *read = d2i_PKCS7_bio(file, NULL);
    printf("signed %d, type %s, data %s\n", PKCS7_type_is_signed(read), OBJ_nid2ln(OBJ_obj2nid(read->type)),
           OBJ_nid2sn(OBJ_obj2nid(read->d.sign->contents->type)));
    ASN1_OCTET_STRING *octets = read->d.sign->contents->d.data;
    printf("contents %d %d\n", octets->length == sizeof(text), !memcmp(octets->data, text, sizeof(text)));
    printf("verify with another root %d\n", verify(read, other, NULL));
    printf("verify without a root %d\n", verify(read, NULL, NULL));
    BIO *out = BIO_new(BIO_s_mem());
    printf("verify with the root %d\n", verify(read, root, out));
    char back[64] = "";
    int n = BIO_read(out, back, sizeof(back));
    printf("read back %d %s\n", n == sizeof(text), back);
    octets->data[0] ^= 1;
    printf("verify a changed message %d\n", verify(read, root, NULL));
    BIO *pem = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(pem, leaf);
    PEM_write_bio_PrivateKey(pem, key, EVP_aes_128_cbc(), (unsigned char *)"secret", 6, NULL, NULL);
    X509 *again = PEM_read_bio_X509(pem, NULL, NULL, NULL);
    EVP_PKEY *key_again = PEM_read_bio_PrivateKey(pem, NULL, NULL, "secret");
    printf("through PEM %d %d\n", !X509_cmp(again, leaf), X509_check_private_key(again, key_again));
}

static void rsa(void)
{
    RSA *key = RSA_generate_key(768, 3, NULL, NULL);
    unsigned char *der = NULL, sealed[96], opened[96] = "", digest[20];
    int length = i2d_RSAPublicKey(key, &der);
    const unsigned char *at = der;
    RSA *public_key = d2i_RSAPublicKey(NULL, &at, length);
    int n = RSA_public_encrypt(6, (const unsigned char *)"hello", sealed, public_key, RSA_PKCS1_OAEP_PADDING);
    printf("key %d %d, encrypted %d, back %d %s\n", RSA_check_key(key), RSA_size(public_key), n,
           RSA_private_decrypt(n, sealed, opened, key, RSA_PKCS1_OAEP_PADDING), opened);
    SHA1((const unsigned char *)"abc", 3, digest);
    unsigned m = 0;
    RSA_sign(NID_sha1, digest, 20, sealed, &m, key);
    printf("signature %u %d", m, RSA_verify(NID_sha1, digest, 20, sealed, m, public_key));
    digest[0] ^= 1;
    printf(" %d\n", RSA_verify(NID_sha1, digest, 20, sealed, m, public_key));
    ERR_clear_error();
    BIGNUM *a = NULL, *b = NULL, *r = BN_new();
    BN_CTX *ctx = BN_CTX_new();
    BN_dec2bn(&a, "123456789012345678901234567890");
    BN_hex2bn(&b, "ffffffffffffffffffffffff");
    BN_mod_exp(r, a, a, b, ctx);
    char *text = BN_bn2dec(r);
    printf("modular power %s\n", text);
}

static pthread_mutex_t locks[64];
static int lock_calls;

static void locking(int mode, int n, const char *file, int line)
{
    (void)file, (void)line;
    if (mode & CRYPTO_LOCK) {
        pthread_mutex_lock(&locks[n]);
        __sync_fetch_and_add(&lock_calls, 1);
    } else {
        pthread_mutex_unlock(&locks[n]);
    }
}

static unsigned long thread_id(void) { return (unsigned long)pthread_self(); }

static void *worker(void *unused)
{
    unsigned char b[16];
    for (int k = 0; k < 50; ++k) RAND_bytes(b, sizeof(b));
    ERR_remove_state(0);
    return unused;
}

int main(void)
{
    printf("version %lx\n", SSLeay() >> 12);
    for (int k = 0; k < 64; ++k) pthread_mutex_init(&locks[k], NULL);
    printf("locks fit %d\n", CRYPTO_num_locks() <= 64);
    CRYPTO_set_id_callback(thread_id);
    CRYPTO_set_locking_callback(locking);
    OpenSSL_add_all_algorithms();
    ERR_load_crypto_strings();
    digests();
    ciphers();
    rsa();
    messages();
    pthread_t threads[4];
    for (int k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, worker, NULL);
    for (int k = 0; k < 4; ++k) pthread_join(threads[k], NULL);
    printf("locks used %d\n", lock_calls > 200);
    EVP_cleanup();
    ERR_free_strings();
    return 0;
}
