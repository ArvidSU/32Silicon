// sdk: 10.6
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

/* The name OpenSSL had in Mac OS X 10.2. Bone: Out from Boneville takes SHA1 from it. There it was 0.9.6, and the 10.6 SDK has it for
   PowerPC alone; that i386 programs get 0.9.7 is what 32Silicon chose, not what a Mac did. */

int main(void)
{
    void *crypto = dlopen("/usr/lib/libcrypto.0.9.dylib", RTLD_NOW | RTLD_LOCAL), *ssl = dlopen("/usr/lib/libssl.0.9.dylib", RTLD_NOW | RTLD_LOCAL);
    printf("opened %d %d\n", crypto != NULL, ssl != NULL);
    if (!crypto || !ssl) return 1;
    unsigned char *(*sha1)(const unsigned char *, unsigned long, unsigned char *) = (unsigned char *(*)(const unsigned char *, unsigned long, unsigned char *))dlsym(crypto, "SHA1");
    unsigned char digest[20] = {0};
    printf("SHA1 %d\n", sha1 != NULL);
    if (!sha1) return 1;
    printf("into the buffer %d\n", sha1((const unsigned char *)"abc", 3, digest) == digest);
    for (int k = 0; k < 20; ++k) printf("%02x", digest[k]);
    printf("\nthe nearest version %d\n", ((unsigned long (*)(void))dlsym(crypto, "SSLeay"))() >> 12 == 0x907);
    printf("connections %d\n", dlsym(ssl, "SSL_connect") != NULL);
    return 0;
}
