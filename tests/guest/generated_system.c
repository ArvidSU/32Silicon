#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <CommonCrypto/CommonCrypto.h>
#include <Security/Security.h>
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <uuid/uuid.h>
#include <wchar.h>

static void hex(const char *label, const unsigned char *bytes, size_t length)
{
    printf("%s ", label);
    for (size_t k = 0; k < length; ++k) printf("%02x", bytes[k]);
    printf("\n");
}

int main(void)
{
    errno = 0;
    int r = mkfifo("/nonexistent-32silicon/fifo", 0600);
    printf("failure sets errno %d %d\n", r, errno == ENOENT);
    errno = EINTR;
    printf("success keeps errno %d %d\n", fls(8), errno == EINTR);

    int exponent = 0, quotient = 0;
    double mantissa = frexp(8.0, &exponent);
    double rest = remquo(10.0, 3.0, &quotient);
    printf("math %.3f %.3f %.0f %.3f %d %ld %lld %.1f %.1f %.1f %d\n", hypot(3, 4), cbrt(27), ldexp(1, 10),
           mantissa, exponent, lround(2.5), llrint(2.5), fmaf(2, 3, 4), tgamma(5), rest, quotient);

    uuid_t id;
    char text[37];
    int parsed = uuid_parse("68753A44-4D6F-1226-9C60-0050E4C00067", id);
    uuid_unparse_lower(id, text);
    int was_null = uuid_is_null(id);
    uuid_clear(id);
    printf("uuid %d %s %d %d\n", parsed, text, was_null, uuid_is_null(id));

    wchar_t wide[8];
    printf("wide %lu %lu\n", (unsigned long)wcslcpy(wide, L"hello", 8), (unsigned long)wcsnlen(wide, 3));
    const char *format = "%d items";
    printf("fmtcheck keeps its argument %d, gai_strerror %d\n", fmtcheck(format, "%d") == format,
           strlen(gai_strerror(EAI_NONAME)) > 0);

    struct statfs fs;
    int got = statfs("/", &fs);
    printf("statfs %d %d %s\n", got, fs.f_bsize > 0, fs.f_mntonname);

    CFURLRef root = CFURLCreateWithFileSystemPath(NULL, CFSTR("/"), kCFURLPOSIXPathStyle, true);
    CFArrayRef keys = CFArrayCreate(NULL, (const void **)&kCFURLIsDirectoryKey, 1, &kCFTypeArrayCallBacks);
    CFErrorRef error = NULL;
    CFDictionaryRef values = CFURLCopyResourcePropertiesForKeys(root, keys, &error);
    printf("resource values %d, directory %d, error %d\n", values != NULL,
           values && CFDictionaryGetValue(values, kCFURLIsDirectoryKey) == kCFBooleanTrue, error != NULL);
    CFURLRef missing = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent-32silicon"), kCFURLPOSIXPathStyle,
                                                     false);
    CFDictionaryRef none = CFURLCopyResourcePropertiesForKeys(missing, keys, &error);
    printf("missing values %d, error %d\n", none != NULL, error != NULL && CFGetTypeID(error) == CFErrorGetTypeID());
    if (error) CFRelease(error);
    if (values) CFRelease(values);
    CFRelease(keys);
    CFRelease(missing);
    CFRelease(root);

    CFArrayRef extensions = UTTypeCopyAllTagsWithClass(CFSTR("public.jpeg"), kUTTagClassFilenameExtension);
    printf("uti declared %d, jpeg extension %d\n", UTTypeIsDeclared(CFSTR("public.png")),
           extensions && CFArrayContainsValue(extensions, CFRangeMake(0, CFArrayGetCount(extensions)), CFSTR("jpeg")));
    if (extensions) CFRelease(extensions);

    unsigned char abc[] = {3, 'a', 'b', 'c'}, abd[] = {3, 'a', 'b', 'd'};
    printf("pascal %d %d\n", PLstrcmp(abc, abd) < 0, PLstrlen(abc));

    const unsigned char key[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    const unsigned char plain[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                     0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    unsigned char cipher[32], back[32];
    size_t moved = 0, first = 0, last = 0;
    CCCryptorStatus status = CCCrypt(kCCEncrypt, kCCAlgorithmAES128, kCCOptionECBMode, key, 16, NULL, plain, 16,
                                     cipher, sizeof(cipher), &moved);
    printf("aes status %d, moved %lu\n", status, (unsigned long)moved);
    hex("aes", cipher, moved);
    CCCryptorRef cryptor = NULL;
    status = CCCryptorCreate(kCCDecrypt, kCCAlgorithmAES128, kCCOptionECBMode, key, 16, NULL, &cryptor);
    CCCryptorStatus update = CCCryptorUpdate(cryptor, cipher, 16, back, sizeof(back), &first);
    CCCryptorStatus final = CCCryptorFinal(cryptor, back + first, sizeof(back) - first, &last);
    printf("cryptor %d %d %d %d, round trip %d\n", status, cryptor != NULL, update, final,
           first + last == 16 && !memcmp(back, plain, 16));
    CCCryptorRelease(cryptor);
    unsigned char mac[CC_SHA256_DIGEST_LENGTH];
    const char *message = "The quick brown fox jumps over the lazy dog";
    CCHmac(kCCHmacAlgSHA256, "key", 3, message, strlen(message), mac);
    hex("hmac", mac, sizeof(mac));

    unsigned char loopback[4] = {127, 0, 0, 1};
    char address[16];
    const char *printed = inet_ntop(AF_INET, loopback, address, sizeof(address));
    printf("inet_ntop %d %s\n", printed == address, address);
    printf("math64 %lld %llu\n", (long long)S64Add(5, -7), (unsigned long long)U64Multiply(1ULL << 33, 3));

    printf("display mode change stays emulated %d\n", CGDisplaySetDisplayMode(CGMainDisplayID(), NULL, NULL));

    SecPolicyRef policy = SecPolicyCreateBasicX509();
    printf("security policy %d\n", policy && CFGetTypeID(policy) == SecPolicyGetTypeID());
    if (policy) CFRelease(policy);
    return 0;
}
