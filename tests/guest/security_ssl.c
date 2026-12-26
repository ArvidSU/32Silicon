// sdk: 10.6
// Secure Transport over in-process I/O callbacks: no socket is opened. The read callback serves a
// fixed TLS alert record, so the client handshake writes its ClientHello through the write
// callback and then fails on the peer's alert. Every value is checked against the same program
// built natively for the host (-DS32_NATIVE), except SSLGetPeerCertificates: the host's is a stub
// that answers unimpErr, so the bridge and the native build follow the 10.6 header instead.
// The host's SSLAddDistinguishedName makes a later release of its context abort, natively too,
// so it runs on a context the test never releases.
#include <Security/Security.h>
#include <Security/SecureTransport.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#ifdef S32_NATIVE
static OSStatus documented_peer_certificates(SSLContextRef context, CFArrayRef *certs)
{
    SecTrustRef trust = NULL;
    OSStatus s = SSLCopyPeerTrust(context, &trust);
    if (s != noErr) return s;
    *certs = NULL;
    if (!trust) return noErr;
    CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex k = 0; k < SecTrustGetCertificateCount(trust); ++k) {
        SecCertificateRef cert = SecTrustGetCertificateAtIndex(trust, k);
        CFArrayAppendValue(list, cert);
        CFRetain(cert);
    }
    CFRelease(trust);
    *certs = list;
    return noErr;
}
#define SSLGetPeerCertificates documented_peer_certificates
#endif

static const unsigned char alert[] = {0x15, 0x03, 0x01, 0x00, 0x02, 0x02, 0x28};
static size_t served;
static int reads, writes, bad_connection;
static size_t written;
static unsigned char first_byte;

static OSStatus my_read(SSLConnectionRef connection, void *data, size_t *length)
{
    ++reads;
    if (connection != (SSLConnectionRef)0x1234) ++bad_connection;
    size_t want = *length, left = sizeof(alert) - served;
    size_t n = want < left ? want : left;
    memcpy(data, alert + served, n);
    served += n;
    *length = n;
    return n < want ? errSSLWouldBlock : noErr;
}

static OSStatus my_write(SSLConnectionRef connection, const void *data, size_t *length)
{
    ++writes;
    if (connection != (SSLConnectionRef)0x1234) ++bad_connection;
    if (!written && *length) first_byte = *(const unsigned char *)data;
    written += *length;
    return noErr;
}

static int has(const SSLCipherSuite *list, size_t n, SSLCipherSuite want)
{
    for (size_t k = 0; k < n; ++k)
        if (list[k] == want) return 1;
    return 0;
}

int main(void)
{
    SSLContextRef ctx = NULL;
    printf("context %d %d\n", (int)SSLNewContext(false, &ctx), ctx != NULL);
    SSLConnectionRef got = NULL;
    printf("connection before %d %p\n", (int)SSLGetConnection(ctx, &got), got);
    printf("io funcs %d\n", (int)SSLSetIOFuncs(ctx, my_read, my_write));
    printf("set connection %d\n", (int)SSLSetConnection(ctx, (SSLConnectionRef)0x1234));
    printf("get connection %d %s\n", (int)SSLGetConnection(ctx, &got), got == (SSLConnectionRef)0x1234 ? "same" : "other");

    size_t count = 0;
    SSLGetNumberSupportedCiphers(ctx, &count);
    SSLCipherSuite supported[512];
    size_t n = count < 512 ? count : 512;
    OSStatus s = SSLGetSupportedCiphers(ctx, supported, &n);
    printf("supported %d same count %d has aes128 %d has aes256 %d\n", (int)s, n == count, has(supported, n, 0x002F),
           has(supported, n, 0x0035));
    size_t small = 1;
    printf("supported too small %d\n", (int)SSLGetSupportedCiphers(ctx, supported, &small));

    SSLCipherSuite want[2] = {TLS_RSA_WITH_AES_128_CBC_SHA, TLS_RSA_WITH_AES_256_CBC_SHA};
    printf("set enabled %d\n", (int)SSLSetEnabledCiphers(ctx, want, 2));
    SSLCipherSuite enabled[16];
    n = 16;
    s = SSLGetEnabledCiphers(ctx, enabled, &n);
    printf("enabled %d count %u", (int)s, (unsigned)n);
    for (size_t k = 0; k < n && k < 16; ++k) printf(" %04x", (unsigned)enabled[k]);
    printf("\n");
    SSLGetNumberEnabledCiphers(ctx, &count);
    printf("number enabled %u\n", (unsigned)count);

    const void *id = NULL;
    size_t id_length = 99;
    printf("peer id before %d %d %u\n", (int)SSLGetPeerID(ctx, &id, &id_length), id != NULL, (unsigned)id_length);
    printf("set peer id %d\n", (int)SSLSetPeerID(ctx, "peer-id-1", 9));
    s = SSLGetPeerID(ctx, &id, &id_length);
    printf("peer id %d %u %.*s\n", (int)s, (unsigned)id_length, id ? (int)id_length : 0, id ? (const char *)id : "");
    const void *again = NULL;
    SSLGetPeerID(ctx, &again, &id_length);
    printf("peer id stable %d\n", again == id);

    static const unsigned char dh[] = {0x30, 0x06, 0x02, 0x01, 0x17, 0x02, 0x01, 0x02};
    printf("set dh %d\n", (int)SSLSetDiffieHellmanParams(ctx, dh, sizeof(dh)));
    const void *dh_out = NULL;
    size_t dh_length = 99;
    s = SSLGetDiffieHellmanParams(ctx, &dh_out, &dh_length);
    printf("get dh %d %u match %d\n", (int)s, (unsigned)dh_length,
           dh_out && dh_length == sizeof(dh) && !memcmp(dh_out, dh, sizeof(dh)));
    static const unsigned char dn[] = {0x30, 0x0d, 0x31, 0x0b, 0x30, 0x09, 0x06, 0x03, 0x55, 0x04, 0x03, 0x0c, 0x02, 0x43, 0x41};
    printf("peer name %d\n", (int)SSLSetPeerDomainName(ctx, "example.com", 11));

    size_t processed = 99;
    printf("write early %d processed %u\n", (int)SSLWrite(ctx, "x", 1, &processed), (unsigned)processed);
    s = SSLHandshake(ctx);
    printf("handshake %d writes %d record %02x enough %d reads %d served %u bad %d\n", (int)s, writes > 0,
           (unsigned)first_byte, written > 40, reads > 0, (unsigned)served, bad_connection);
    SSLCipherSuite cipher = 0x1234;
    printf("negotiated %d %04x\n", (int)SSLGetNegotiatedCipher(ctx, &cipher), (unsigned)cipher);
    char buffer[16];
    processed = 99;
    printf("read after %d processed %u\n", (int)SSLRead(ctx, buffer, sizeof(buffer), &processed), (unsigned)processed);
    processed = 99;
    printf("write after %d processed %u\n", (int)SSLWrite(ctx, "x", 1, &processed), (unsigned)processed);
    CFArrayRef certs = (CFArrayRef)0x1;
    s = SSLGetPeerCertificates(ctx, &certs);
    printf("peer certificates %d %s\n", (int)s, certs == (CFArrayRef)0x1 ? "unchanged" : certs ? "array" : "null");
    if (certs && certs != (CFArrayRef)0x1) CFRelease(certs);

    SSLContextRef second = NULL;
    SSLNewContext(false, &second);
    printf("second connection %d %p\n", (int)SSLGetConnection(second, &got), got);
    printf("add dn %d\n", (int)SSLAddDistinguishedName(second, dn, sizeof(dn)));
    printf("close %d\n", (int)SSLClose(ctx));
    printf("dispose %d\n", (int)SSLDisposeContext(ctx));
    return 0;
}
