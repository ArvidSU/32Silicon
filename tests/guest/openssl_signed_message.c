// sdk: 10.6
/* A message signed with SHA-256 below a SHA-1 root. Mac OS X's OpenSSL 0.9.7 cannot check one; ours can. */
#include "openssl_signed_message.h"

#include <dlfcn.h>
#include <openssl/evp.h>
#include <openssl/pkcs7.h>
#include <openssl/x509.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GET(name) __typeof__(&name) p_##name = (__typeof__(&name))dlsym(library, #name)

static void check(const char *path)
{
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    GET(OpenSSL_add_all_digests);
    GET(EVP_get_digestbyname);
    GET(EVP_Digest);
    GET(d2i_X509);
    GET(d2i_PKCS7);
    GET(X509_STORE_new);
    GET(X509_STORE_add_cert);
    GET(X509_STORE_free);
    GET(PKCS7_verify);
    GET(PKCS7_free);
    GET(BIO_new);
    GET(BIO_s_mem);
    GET(BIO_read);
    GET(BIO_free);
    p_OpenSSL_add_all_digests();
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned size = 0;
    p_EVP_Digest("abc", 3, digest, &size, p_EVP_get_digestbyname("SHA256"), NULL);
    printf("%s: %u bytes %02x%02x%02x%02x\n", strrchr(path, '/') + 1, size, digest[0], digest[1], digest[30], digest[31]);
    const unsigned char *at = root_certificate;
    X509 *root = p_d2i_X509(NULL, &at, sizeof(root_certificate));
    for (int kind = 0; kind < 4; ++kind) {
        unsigned char *copy = malloc(sizeof(message_data));
        memcpy(copy, message_data, sizeof(message_data));
        for (size_t k = 0; kind == 1 && k < sizeof(message_data) - 4; ++k)
            if (!memcmp(copy + k, "shop", 4)) copy[k] = 'S';
        if (kind == 2) copy[sizeof(message_data) - 1] ^= 1;
        at = copy;
        PKCS7 *message = p_d2i_PKCS7(NULL, &at, sizeof(message_data));
        X509_STORE *store = p_X509_STORE_new();
        if (kind != 3) p_X509_STORE_add_cert(store, root);
        BIO *out = p_BIO_new(p_BIO_s_mem());
        int verified = p_PKCS7_verify(message, NULL, store, NULL, out, 0);
        char text[64] = "";
        int length = verified == 1 ? p_BIO_read(out, text, sizeof(text) - 1) : 0;
        static const char *const kinds[] = {"right", "changed content", "changed signature", "unknown root"};
        printf("  %s: %d %.*s\n", kinds[kind], verified, length, text);
        p_BIO_free(out);
        p_X509_STORE_free(store);
        p_PKCS7_free(message);
        free(copy);
    }
}

int main(void)
{
    check("/usr/lib/libcrypto.0.9.8.dylib");
    check("/usr/lib/libcrypto.0.9.7.dylib");
    return 0;
}
