// sdk: 10.6
// link: $SDK/usr/lib/libssl.0.9.7.dylib $SDK/usr/lib/libcrypto.0.9.7.dylib
/* The library of Mac OS X 10.4, with 10.5's opened beside it by its short name, and a program's own copy by its own path. */
#include <dlfcn.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void copy(const char *from, const char *to)
{
    char block[4096];
    FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
    for (size_t n; in && out && (n = fread(block, 1, sizeof(block), in)) > 0;) fwrite(block, 1, n, out);
    if (in) fclose(in);
    if (out) fclose(out);
}

static void opened(const char *path)
{
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    unsigned long (*version)(void) = library ? (unsigned long (*)(void))dlsym(library, "SSLeay") : NULL;
    printf("%s: opened %d, version %lx\n", path, library != NULL, version ? version() >> 12 : 0);
}

int main(void)
{
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned n = 0;
    SSL_library_init();
    printf("linked with %lx, own function %d\n", SSLeay() >> 12, SSLeay == (unsigned long (*)(void))dlsym(RTLD_DEFAULT, "SSLeay"));
    EVP_Digest("abc", 3, out, &n, EVP_sha1(), NULL);
    printf("digest %u %02x%02x%02x%02x\n", n, out[0], out[1], out[2], out[3]);
    SSL_CTX *ctx = SSL_CTX_new(SSLv23_client_method());
    printf("context %d ciphers %d\n", ctx != NULL, SSL_CTX_set_cipher_list(ctx, "AES128-SHA"));
    opened("/usr/lib/libcrypto.0.9.7.dylib");
    opened("/usr/lib/libcrypto.0.9.8.dylib");
    opened("/usr/lib/libcrypto.dylib");
    printf("libssl.dylib %d\n", dlopen("/usr/lib/libssl.dylib", RTLD_NOW) != NULL);

    char program[PATH_MAX], folder[] = "/private/tmp/openssl.XXXXXX", path[PATH_MAX], own[PATH_MAX] = "@executable_path";
    uint32_t size = sizeof(program);
    _NSGetExecutablePath(program, &size);
    char real[PATH_MAX];
    realpath(program, real);
    *strrchr(real, '/') = 0;
    mkdtemp(folder);
    snprintf(path, sizeof(path), "%s/libdemo.dylib", real);
    char target[PATH_MAX];
    snprintf(target, sizeof(target), "%s/libcrypto.0.9.8.dylib", folder);
    copy(path, target);
    for (const char *p = real; *p; ++p)
        if (*p == '/') strlcat(own, "/..", sizeof(own));
    strlcat(own, target, sizeof(own));
    void *library = dlopen(own, RTLD_NOW);
    printf("own copy: opened %d, a system library %d\n", library != NULL, library && dlsym(library, "SSLeay") && !dlsym(library, "demo_name"));
    unlink(target);
    rmdir(folder);
    return 0;
}
