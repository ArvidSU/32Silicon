// sdk: 10.6
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#include <aio.h>
#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSAtomic.h>
#include <malloc/malloc.h>
#include <objc/zone.h>
#include <removefile.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include <uuid/uuid.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void hex(const char *name, const unsigned char *p, size_t n)
{
    printf("%s ", name);
    while (n--) printf("%02x", *p++);
    printf("\n");
}

#define DIGEST(NAME, LENGTH) do { \
    unsigned char once[LENGTH], parts[LENGTH]; CC_##NAME##_CTX x; \
    CC_##NAME("The quick brown fox", 19, once); \
    int a = CC_##NAME##_Init(&x); a += CC_##NAME##_Update(&x, "The quick", 9); a += CC_##NAME##_Update(&x, " brown fox", 10); a += CC_##NAME##_Final(parts, &x); \
    hex(#NAME, once, LENGTH); printf("  same in parts %d results %d\n", !memcmp(once, parts, LENGTH), a); } while (0)
#define CC_SHA224_CTX CC_SHA256_CTX
#define CC_SHA384_CTX CC_SHA512_CTX

static void digests(void)
{
    DIGEST(MD2, 16); DIGEST(MD4, 16); DIGEST(MD5, 16); DIGEST(SHA1, 20); DIGEST(SHA224, 28); DIGEST(SHA256, 32); DIGEST(SHA384, 48); DIGEST(SHA512, 64);
    printf("returns its buffer %d", CC_MD5("x", 1, (unsigned char[16]){0}) != NULL);
    CC_MD5_CTX x;
    unsigned char out[64], long_text[1000];
    memset(long_text, 'a', sizeof(long_text));
    CC_MD5_Init(&x);
    for (int k = 0; k < 10; ++k) CC_MD5_Update(&x, long_text, 1000);
    printf(" sizes %d %d %d\n", (int)sizeof(x), (int)sizeof(CC_SHA1_CTX), (int)sizeof(CC_SHA512_CTX));
    CC_MD5_Final(out, &x);
    hex("long text", out, 16);
    static const struct { const char *name; CCHmacAlgorithm algorithm; int size; } macs[] = {{"hmac sha1", kCCHmacAlgSHA1, 20}, {"hmac md5", kCCHmacAlgMD5, 16}, {"hmac sha224", kCCHmacAlgSHA224, 28}, {"hmac sha256", kCCHmacAlgSHA256, 32}, {"hmac sha384", kCCHmacAlgSHA384, 48}, {"hmac sha512", kCCHmacAlgSHA512, 64}};
    for (int k = 0; k < 6; ++k) {
        CCHmacContext h;
        CCHmacInit(&h, macs[k].algorithm, "key", 3);
        CCHmacUpdate(&h, "some ", 5);
        CCHmacUpdate(&h, "data", 4);
        memset(out, 0, sizeof(out));
        CCHmacFinal(&h, out);
        hex(macs[k].name, out, (size_t)macs[k].size);
    }
}

static void ciphers(void)
{
    CCCryptorRef c = NULL;
    size_t used = 0, moved = 0, total = 0;
    static char room[4096];
    unsigned char out[128];
    int s = CCCryptorCreateFromData(kCCEncrypt, kCCAlgorithmAES128, kCCOptionPKCS7Padding, "0123456789abcdef", 16, "fedcba9876543210", room, sizeof(room), &c, &used);
    printf("from data %d used %d", s, used > 0 && used <= sizeof(room));
    printf(" output for 5 %d %d for 32 %d %d", (int)CCCryptorGetOutputLength(c, 5, false), (int)CCCryptorGetOutputLength(c, 5, true), (int)CCCryptorGetOutputLength(c, 32, false), (int)CCCryptorGetOutputLength(c, 32, true));
    s = CCCryptorUpdate(c, "attack at dawn, or later", 24, out, sizeof(out), &moved);
    total = moved;
    printf(" update %d %d", s, (int)moved);
    s = CCCryptorFinal(c, out + total, sizeof(out) - total, &moved);
    printf(" final %d %d\n", s, (int)moved);
    hex("aes", out, total + moved);
    s = CCCryptorReset(c, "0000000000000000");
    printf("reset %d", s);
    CCCryptorUpdate(c, "attack at dawn, or later", 24, out, sizeof(out), &moved);
    hex("", out, moved);
    for (int k = 0; k < 6; ++k) {
        CCCryptorRef made = NULL;
        CCCryptorCreate(k & 1 ? kCCDecrypt : kCCEncrypt, k < 4 ? kCCAlgorithmAES128 : kCCAlgorithmRC4, k & 2 ? kCCOptionPKCS7Padding : 0, "0123456789abcdef", 16, NULL, &made);
        printf("output length %s%s:", k < 4 ? k & 1 ? "decrypt" : "encrypt" : "rc4", k & 2 ? " padded" : "");
        for (int held = 0; held < 2; ++held) {
            static const int sizes[] = {0, 1, 15, 16, 17, 32, 33};
            for (int j = 0; j < 7; ++j) printf(" %d/%d", (int)CCCryptorGetOutputLength(made, (size_t)sizes[j], false), (int)CCCryptorGetOutputLength(made, (size_t)sizes[j], true));
            if (!held) printf(" holding 5:"), CCCryptorUpdate(made, "12345", 5, out, sizeof(out), &moved);
        }
        printf("\n");
        CCCryptorRelease(made);
    }
    static const struct { const char *name; CCAlgorithm algorithm; int key, block; } all[] = {{"des", kCCAlgorithmDES, 8, 8}, {"3des", kCCAlgorithm3DES, 24, 8}, {"cast", kCCAlgorithmCAST, 16, 8}, {"rc4", kCCAlgorithmRC4, 16, 1}, {"rc2", kCCAlgorithmRC2, 16, 8}};
    for (int k = 0; k < 5; ++k) {
        s = CCCrypt(kCCEncrypt, all[k].algorithm, all[k].block > 1 ? kCCOptionPKCS7Padding | kCCOptionECBMode : 0, "0123456789abcdefghijklmn", (size_t)all[k].key, NULL, "plain text here", 15, out, sizeof(out), &moved);
        printf("%d ", s);
        hex(all[k].name, out, moved);
    }
}

static void atomics(void)
{
    volatile int32_t i = 5;
    volatile int64_t q = 1LL << 33;
    volatile uint32_t u = 0xf0f0;
    volatile long l = 7;
    void *volatile p = NULL;
    printf("add64 %lld", OSAtomicAdd64Barrier(-1, &q));
    printf(" and %x", OSAtomicAnd32Barrier(0xff00, &u));
    printf(" and orig %x %x", OSAtomicAnd32Orig(0x3000, &u), OSAtomicAnd32OrigBarrier(0xffff, &u));
    printf(" or %x %x %x", OSAtomicOr32(1, &u), OSAtomicOr32OrigBarrier(2, &u), u);
    printf(" xor %x %x %x %x\n", OSAtomicXor32Barrier(0xff, &u), OSAtomicXor32Orig(1, &u), OSAtomicXor32OrigBarrier(3, &u), u);
    printf("swap int %d %d", OSAtomicCompareAndSwapIntBarrier(5, 6, &i), OSAtomicCompareAndSwapIntBarrier(5, 6, &i));
    printf(" long %d %d %ld", OSAtomicCompareAndSwapLong(7, 8, &l), OSAtomicCompareAndSwapLongBarrier(8, 9, &l), l);
    printf(" pointer %d %d\n", OSAtomicCompareAndSwapPtr(NULL, (void *)&i, &p), p == &i);
}

static void zones(void)
{
    malloc_zone_t *z = NXCreateZone(4096, 4096, 1);
    NXNameZone(z, "mine");
    char *a = NXZoneMalloc(z, 100), *b = NXZoneCalloc(z, 10, 10);
    printf("zone %s %d of it %d zeroed %d", malloc_get_zone_name(z), z != NXDefaultMallocZone(), NXZoneFromPtr(a) == z, b[0] == 0 && b[99] == 0);
    strcpy(a, "kept");
    a = NXZoneRealloc(z, a, 5000);
    printf(" grown %s %d", a, malloc_size(a) >= 5000);
    NXZoneFree(z, b);
    NXDestroyZone(z);
    z = malloc_create_zone(0, 0);
    int *n = malloc_zone_calloc(z, 4, 4);
    void *page = malloc_zone_valloc(z, 100);
    printf(" calloc %d valloc aligned %d\n", n[3], ((unsigned long)page & 4095) == 0);
    malloc_destroy_zone(z);
    char *text = malloc(10);
    text = reallocf(text, 20);
    printf("reallocf %d too much %d\n", text != NULL, reallocf(text, 0xfffff000) == NULL);
}

static int by_value(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int with_context(void *context, const void *a, const void *b) { ++*(int *)context; return *(const int *)b - *(const int *)a; }

static void sorting(void)
{
    int v[] = {5, 3, 9, 1, 7, 3}, asked = 0;
    printf("heapsort %d", heapsort(v, 6, 4, by_value));
    for (int k = 0; k < 6; ++k) printf(" %d", v[k]);
    printf(" by nothing %d", heapsort(v, 6, 0, by_value));
    qsort_r(v, 6, 4, &asked, with_context);
    printf(" qsort_r");
    for (int k = 0; k < 6; ++k) printf(" %d", v[k]);
    printf(" asked %d\n", asked > 4);
}

static int copied(int what, int stage, copyfile_state_t state, const char *from, const char *to, void *context)
{
    const char *a = strrchr(from ? from : "/none", '/'), *b = strrchr(to ? to : "/none", '/');
    off_t bytes = -1;
    if (what == COPYFILE_COPY_DATA) copyfile_state_get(state, COPYFILE_STATE_COPIED, &bytes);
    printf(" %d.%d %s>%s %s %d;", what, stage, strncmp(a, "/s32", 4) ? a : "/", strncmp(b, "/s32", 4) ? b : "/", (char *)context, (int)bytes);
    return strcmp(a, "/skipped") ? COPYFILE_CONTINUE : COPYFILE_SKIP;
}
static int removing(removefile_state_t state, const char *path, void *context)
{
    const char *name = strrchr(path, '/');
    printf(" %s %s", (char *)context, strncmp(name, "/s32", 4) ? name : "/");
    return strcmp(name, "/kept") ? REMOVEFILE_PROCEED : REMOVEFILE_SKIP;
}

static void trees(void)
{
    char from[] = "/tmp/s32fromXXXXXX", to[64] = "/tmp/s32toXXXXXX", name[128];
    mkdtemp(from), mkdtemp(to);
    snprintf(name, sizeof(name), "%s/file", from);
    FILE *f = fopen(name, "w");
    fputs("contents", f);
    fclose(f);
    copyfile_state_t s = copyfile_state_alloc();
    void *callback = NULL, *context = NULL;
    int r = copyfile_state_set(s, COPYFILE_STATE_STATUS_CB, (void *)copied);
    r += copyfile_state_set(s, COPYFILE_STATE_STATUS_CTX, "mine");
    r += copyfile_state_get(s, COPYFILE_STATE_STATUS_CB, &callback);
    r += copyfile_state_get(s, COPYFILE_STATE_STATUS_CTX, &context);
    printf("callback %d %d %s:", r, callback == (void *)copied, (char *)context);
    strcat(to, "/copy");
    r = copyfile(from, to, s, COPYFILE_ALL | COPYFILE_RECURSIVE);
    printf(" result %d", r);
    snprintf(name, sizeof(name), "%s/file", to);
    printf(" there %d\n", access(name, F_OK));
    copyfile_state_free(s);
    snprintf(name, sizeof(name), "%s/skipped", from);
    fclose(fopen(name, "w"));
    s = copyfile_state_alloc();
    copyfile_state_set(s, COPYFILE_STATE_STATUS_CB, (void *)copied);
    char single[128];
    snprintf(single, sizeof(single), "%s/other", to);
    printf("one file:");
    r = copyfile(name, single, s, COPYFILE_DATA);
    printf(" result %d there %d\n", r, access(single, F_OK));
    copyfile_state_free(s);
    snprintf(name, sizeof(name), "%s/kept", to);
    fclose(fopen(name, "w"));
    removefile_state_t rs = removefile_state_alloc();
    removefile_state_set(rs, REMOVEFILE_STATE_CONFIRM_CALLBACK, (void *)removing);
    removefile_state_set(rs, REMOVEFILE_STATE_CONFIRM_CONTEXT, "asked");
    snprintf(name, sizeof(name), "%s/file", to);
    printf("remove a file:");
    r = removefile(name, rs, 0);
    printf(" result %d there %d\n", r, access(name, F_OK));
    snprintf(name, sizeof(name), "%s/kept", to);
    printf("keep a file:");
    r = removefile(name, rs, 0);
    printf(" result %d there %d\n", r, access(name, F_OK));
    removefile_state_free(rs);
    rs = removefile_state_alloc();
    removefile_state_set(rs, REMOVEFILE_STATE_STATUS_CALLBACK, (void *)removing);
    removefile_state_set(rs, REMOVEFILE_STATE_STATUS_CONTEXT, "done");
    removefile(from, NULL, REMOVEFILE_RECURSIVE);
    *strrchr(to, '/') = 0;
    snprintf(name, sizeof(name), "%s/copy/kept", to);
    unlink(name);
    printf("remove a tree:");
    r = removefile(to, rs, REMOVEFILE_RECURSIVE);
    printf(" result %d there %d\n", r, access(to, F_OK));
    removefile_state_free(rs);
}

static void files(void)
{
    char path[] = "/tmp/s32restXXXXXX.txt", other[] = "/tmp/s32copyXXXXXX", directory[] = "/tmp/s32dirXXXXXX", name[128];
    int fd = mkstemps(path, 4), out = mkstemp(other);
    printf("mkstemps %d %s", fd >= 0, path + strlen(path) - 4);
    struct aiocb block, *list[1] = {&block};
    memset(&block, 0, sizeof(block));
    block.aio_fildes = fd, block.aio_buf = "written later", block.aio_nbytes = 13;
    int r = aio_write(&block);
    while (aio_error(&block) == EINPROGRESS) aio_suspend((const struct aiocb *const *)list, 1, NULL);
    printf(" aio_write %d %d", r, (int)aio_return(&block));
    r = aio_cancel(fd, NULL);
    printf(" cancel %d", r == AIO_ALLDONE);
    char one[8] = "", two[8] = "";
    struct iovec parts[2] = {{one, 7}, {two, 7}};
    lseek(fd, 0, SEEK_SET);
    printf(" readv %d", (int)readv(fd, parts, 2));
    printf(" %s|%s\n", one, two);
    lseek(fd, 0, SEEK_SET);
    copyfile_state_t s = copyfile_state_alloc();
    r = fcopyfile(fd, out, s, COPYFILE_DATA);
    int from = -1, to = -1;
    char *source = "none";
    printf("fcopyfile %d", r);
    r = copyfile_state_get(s, COPYFILE_STATE_SRC_FD, &from);
    r += copyfile_state_get(s, COPYFILE_STATE_DST_FD, &to);
    printf(" fds %d %d %d", r, from == fd || from == -2, to == out || to == -2);
    r = copyfile_state_set(s, COPYFILE_STATE_SRC_FILENAME, path);
    r += copyfile_state_get(s, COPYFILE_STATE_SRC_FILENAME, &source);
    printf(" name %d %d", r, source && !strcmp(source, path));
    errno = 0;
    r = copyfile_state_get(s, 99, &from);
    printf(" unknown %d %d free %d\n", r, errno, copyfile_state_free(s));
    struct stat st;
    fstat(out, &st);
    printf("size %d", (int)st.st_size);
    printf(" fchmod %d", fchmod(out, 0640));
    printf(" fchflags %d %d", fchflags(out, UF_HIDDEN), fchflags(out, 0));
    printf(" lchflags %d chflags %d", lchflags(other, 0), chflags(other, UF_NODUMP));
    stat(other, &st);
    printf(" %o %x lchown %d\n", st.st_mode & 0777, st.st_flags & UF_NODUMP, lchown(other, getuid(), (gid_t)-1));
    mkdtemp(directory);
    snprintf(name, sizeof(name), "%s/inside", directory);
    mkdir(name, 0755);
    int here = open(".", O_RDONLY), there = open(directory, O_RDONLY);
    printf("fchdir %d inside is there %d back %d", fchdir(there), access("inside", F_OK), fchdir(here));
    removefile_state_t rs = removefile_state_alloc();
    int code = 5;
    r = removefile_state_set(rs, REMOVEFILE_STATE_ERROR_CONTEXT, &code);
    void *context = NULL;
    r += removefile_state_get(rs, REMOVEFILE_STATE_ERROR_CONTEXT, &context);
    printf(" removefile state %d %d cancel %d", r, context == &code, removefile_cancel(rs));
    r = removefile(directory, NULL, REMOVEFILE_RECURSIVE);
    printf(" removed %d %d free %d\n", r, access(directory, F_OK), removefile_state_free(rs));
    unlink(path), unlink(other);
}

static void identifiers(void)
{
    uuid_t a, b;
    uuid_generate_random(a);
    uuid_generate_time(b);
    printf("uuid versions %d %d", a[6] >> 4, b[6] >> 4);
    uuid_copy(b, a);
    printf(" copied %d", uuid_compare(a, b));
    uuid_parse("0123abcd-ef01-2345-6789-abcdef012345", a);
    char text[37];
    uuid_unparse_upper(a, text);
    printf(" %s\n", text);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    digests();
    ciphers();
    atomics();
    zones();
    sorting();
    files();
    trees();
    identifiers();
    return 0;
}
