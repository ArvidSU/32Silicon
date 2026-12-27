// sdk: 10.6
// link: $SDK/usr/lib/libcrypto.0.9.8.dylib
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    unsigned char seed[16] = "0123456789abcdef", a[32], b[32];
    printf("memory functions: %d %d\n", CRYPTO_set_mem_functions(malloc, realloc, free), CRYPTO_set_mem_functions(malloc, NULL, free));
    RAND_add(seed, sizeof(seed), 8.0);
    RAND_seed(seed, sizeof(seed));
    printf("status: %d\n", RAND_status());
    printf("load missing file: %d\n", RAND_load_file("/nonexistent/.rnd", 1024));
    memset(a, 0, sizeof(a));
    memset(b, 0, sizeof(b));
    printf("bytes: %d %d\n", RAND_bytes(a, sizeof(a)), RAND_pseudo_bytes(b, sizeof(b)));
    int nonzero = 0;
    for (unsigned k = 0; k < sizeof(a); ++k) nonzero += a[k] != 0;
    printf("filled: %d, differ: %d\n", nonzero > 16, memcmp(a, b, sizeof(a)) != 0);
    return 0;
}
