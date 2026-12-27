// sdk: 10.6
// link: $SDK/usr/lib/libssl.0.9.8.dylib $SDK/usr/lib/libcrypto.0.9.8.dylib
/* A client and a server in one program, joined by memory instead of a network. */
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <string.h>

static X509 *certificate(EVP_PKEY *key)
{
    X509 *x = X509_new();
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
    X509_gmtime_adj(X509_get_notBefore(x), -86400);
    X509_gmtime_adj(X509_get_notAfter(x), 86400);
    X509_set_pubkey(x, key);
    X509_NAME_add_entry_by_txt(X509_get_subject_name(x), "CN", MBSTRING_ASC, (const unsigned char *)"localhost", -1, -1, 0);
    X509_set_issuer_name(x, X509_get_subject_name(x));
    X509_sign(x, key, EVP_sha1());
    return x;
}

static void session(X509 *x, EVP_PKEY *key, const SSL_METHOD *method, const char *cipher, int trusted)
{
    SSL_CTX *server = SSL_CTX_new((SSL_METHOD *)method), *client = SSL_CTX_new((SSL_METHOD *)method);
    SSL_CTX_use_certificate(server, x);
    SSL_CTX_use_PrivateKey(server, key);
    SSL_CTX_set_cipher_list(client, cipher);
    SSL_CTX_set_verify(client, SSL_VERIFY_PEER, NULL);
    if (trusted) X509_STORE_add_cert(SSL_CTX_get_cert_store(client), x);
    SSL *a = SSL_new(client), *b = SSL_new(server);
    BIO *left, *right;
    BIO_new_bio_pair(&left, 0, &right, 0);
    SSL_set_bio(a, left, left);
    SSL_set_bio(b, right, right);
    SSL_set_connect_state(a);
    SSL_set_accept_state(b);
    int done_a = 0, done_b = 0;
    for (int k = 0; k < 20 && (done_a != 1 || done_b != 1); ++k) {
        done_a = SSL_do_handshake(a);
        if (done_a != 1 && SSL_get_error(a, done_a) == SSL_ERROR_SSL) break;
        done_b = SSL_do_handshake(b);
    }
    printf("%s, trusted %d: joined %d %d, verified %d\n", cipher, trusted, done_a == 1, done_b == 1,
           SSL_get_verify_result(a) == X509_V_OK);
    if (done_a != 1) {
        printf("  %s\n", ERR_reason_error_string(ERR_get_error()));
    } else {
        char text[64] = "";
        printf("  %s %s\n", SSL_get_version(a), SSL_get_cipher(a));
        SSL_write(a, "question", 9);
        printf("  the server read %d %s\n", SSL_read(b, text, sizeof(text)), text);
        SSL_write(b, "an answer", 10);
        printf("  the client read %d", SSL_read(a, text, sizeof(text)));
        printf(" %s\n", text);
    }
    ERR_clear_error();
    SSL_free(a);
    SSL_free(b);
    SSL_CTX_free(client);
    SSL_CTX_free(server);
}

int main(void)
{
    SSL_library_init();
    SSL_load_error_strings();
    EVP_PKEY *key = EVP_PKEY_new();
    EVP_PKEY_assign_RSA(key, RSA_generate_key(1024, RSA_F4, NULL, NULL));
    X509 *x = certificate(key);
    session(x, key, TLSv1_method(), "AES256-SHA", 1);
    session(x, key, SSLv23_method(), "AES128-SHA", 1);
    session(x, key, TLSv1_method(), "DES-CBC3-SHA", 1);
    session(x, key, TLSv1_method(), "AES256-SHA", 0);
    return 0;
}
