// sdk: 10.6
// Complete TLS sessions between a client and a server in this process, joined by two buffers.
// 10.7's client only completes a TLS 1.0 handshake once it has been given a certificate of its own, so
// the sessions give it one unless they are about having none. The identity lives in a new keychain
// under $TMPDIR, with interaction off, that the test deletes.
#include <Security/Security.h>
#include <Security/SecureTransport.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "security_identity.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

struct pipe {
    unsigned char bytes[65536];
    size_t start, end;
};
struct side {
    struct pipe *in, *out;
};
static struct pipe up, down;
static struct side client_side = {&down, &up}, server_side = {&up, &down};

static OSStatus my_read(SSLConnectionRef connection, void *data, size_t *length)
{
    struct pipe *p = ((const struct side *)connection)->in;
    size_t want = *length, n = p->end - p->start;
    if (n > want) n = want;
    memcpy(data, p->bytes + p->start, n);
    p->start += n;
    *length = n;
    return n < want ? errSSLWouldBlock : noErr;
}

static OSStatus my_write(SSLConnectionRef connection, const void *data, size_t *length)
{
    struct pipe *p = ((const struct side *)connection)->out;
    if (p->end + *length > sizeof(p->bytes)) return errSSLClosedAbort;
    memcpy(p->bytes + p->end, data, *length);
    p->end += *length;
    return noErr;
}

static SecKeychainRef kc;
static char path[512];
static CFArrayRef certificates;
static SecCertificateRef cert;

static void remove_keychain(void)
{
    if (kc) SecKeychainDelete(kc);
    kc = NULL;
    unlink(path);
}

static int load_identity(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s%ss32-tls-%d.keychain", tmp && *tmp ? tmp : "/tmp", tmp && *tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/",
             (int)getpid());
    SecKeychainSetUserInteractionAllowed(false);
    if (SecKeychainCreate(path, 6, "s32pwd", false, NULL, &kc) != noErr) return 0;
    atexit(remove_keychain);
    CFDataRef data = CFDataCreate(NULL, test_identity, sizeof(test_identity));
    SecExternalFormat format = kSecFormatPKCS12;
    SecExternalItemType type = kSecItemTypeAggregate;
    SecKeyImportExportParameters params;
    memset(&params, 0, sizeof(params));
    params.version = SEC_KEY_IMPORT_EXPORT_PARAMS_VERSION;
    params.passphrase = CFSTR("s32pwd");
    CFArrayRef items = NULL;
    OSStatus s = SecKeychainItemImport(data, CFSTR(".p12"), &format, &type, 0, &params, kc, &items);
    CFRelease(data);
    if (s != noErr || !items || CFArrayGetCount(items) != 1) return 0;
    certificates = items;
    return SecIdentityCopyCertificate((SecIdentityRef)CFArrayGetValueAtIndex(items, 0), &cert) == noErr;
}

static int state(SSLContextRef c)
{
    SSLSessionState s = 99;
    return SSLGetSessionState(c, &s) == noErr ? (int)s : -1;
}

static int client_certificate(SSLContextRef c)
{
    SSLClientCertificateState s = 99;
    return SSLGetClientCertificateState(c, &s) == noErr ? (int)s : -1;
}

enum { NO_VERIFY = 1, ANY_ROOT = 2, OWN_ROOT = 4, ASK_CLIENT = 8, NO_CLIENT = 16, NEED_CLIENT = 32, NO_SERVER_CERT = 64, OTHER_NAME = 128 };

static void session(const char *label, int how)
{
    memset(&up, 0, sizeof(up));
    memset(&down, 0, sizeof(down));
    SSLContextRef client = NULL, server = NULL;
    SSLNewContext(false, &client);
    SSLNewContext(true, &server);
    printf("== %s\nstates %d %d\n", label, state(client), state(server));
    SSLSetIOFuncs(client, my_read, my_write);
    SSLSetIOFuncs(server, my_read, my_write);
    SSLSetConnection(client, &client_side);
    SSLSetConnection(server, &server_side);
    SSLContextRef both[] = {client, server};
    for (int k = 0; k < 2; ++k) {
        SSLSetProtocolVersionEnabled(both[k], kSSLProtocolAll, false);
        SSLSetProtocolVersionEnabled(both[k], kTLSProtocol1, true);
    }
    if (!(how & NO_SERVER_CERT)) printf("server certificate %d\n", (int)SSLSetCertificate(server, certificates));
    SSLSetPeerDomainName(client, how & OTHER_NAME ? "example.org" : "example.com", 11);
    if (how & NO_VERIFY) printf("no verify %d\n", (int)SSLSetEnableCertVerify(client, false));
    if (how & ANY_ROOT) printf("any root %d\n", (int)SSLSetAllowsAnyRoot(client, true));
    if (how & OWN_ROOT) {
        CFArrayRef roots = CFArrayCreate(NULL, (const void **)&cert, 1, &kCFTypeArrayCallBacks);
        printf("own root %d\n", (int)SSLSetTrustedRoots(client, roots, true));
        CFRelease(roots);
    }
    if (how & (ASK_CLIENT | NEED_CLIENT)) {
        printf("ask the client %d", (int)SSLSetClientSideAuthenticate(server, how & ASK_CLIENT ? kTryAuthenticate : kAlwaysAuthenticate));
        printf(" no verify %d\n", (int)SSLSetEnableCertVerify(server, false));
    }
    if (!(how & NO_CLIENT)) printf("client certificate %d\n", (int)SSLSetCertificate(client, certificates));

    OSStatus c = errSSLWouldBlock, s = errSSLWouldBlock;
    for (int k = 0; k < 40 && (c == errSSLWouldBlock || s == errSSLWouldBlock); ++k) {
        size_t before = up.end + down.end + up.start + down.start;
        if (c == errSSLWouldBlock) c = SSLHandshake(client);
        if (k == 0) printf("first step %d state %d\n", (int)c, state(client));
        if (s == errSSLWouldBlock) s = SSLHandshake(server);
        if (before == up.end + down.end + up.start + down.start) break;
    }
    printf("handshake client %d server %d states %d %d\n", (int)c, (int)s, state(client), state(server));
    printf("client certificate states %d %d\n", client_certificate(client), client_certificate(server));
    CFArrayRef peers = NULL;
    OSStatus r = SSLCopyPeerCertificates(client, &peers);
    printf("server's certificates %d count %d", (int)r, peers ? (int)CFArrayGetCount(peers) : -1);
    if (peers && CFArrayGetCount(peers)) {
        CFDataRef a = SecCertificateCopyData((SecCertificateRef)CFArrayGetValueAtIndex(peers, 0)), b = SecCertificateCopyData(cert);
        printf(" the same %d", CFEqual(a, b));
        CFRelease(a);
        CFRelease(b);
    }
    if (peers) CFRelease(peers);
    peers = NULL;
    r = SSLCopyPeerCertificates(server, &peers);
    printf(" client's %d count %d\n", (int)r, peers ? (int)CFArrayGetCount(peers) : -1);
    if (peers) CFRelease(peers);
    CFArrayRef names = NULL;
    r = SSLCopyDistinguishedNames(client, &names);
    printf("names asked for %d count %d\n", (int)r, names ? (int)CFArrayGetCount(names) : -1);
    if (names) CFRelease(names);
    if (c == noErr && s == noErr) {
        SSLProtocol version = 99;
        r = SSLGetNegotiatedProtocolVersion(client, &version);
        printf("version %d %d\n", (int)r, (int)version);
        char buffer[64] = "";
        size_t n = 99;
        printf("write %d", (int)SSLWrite(client, "hello server", 12, &n));
        printf(" %u", (unsigned)n);
        r = SSLRead(server, buffer, sizeof(buffer) - 1, &n);
        printf(" read %d %u %.*s\n", (int)r, (unsigned)n, (int)n, buffer);
        n = 99;
        printf("write nothing %d", (int)SSLWrite(client, "", 0, &n));
        printf(" %u\n", (unsigned)n);
        r = SSLRead(server, buffer, sizeof(buffer), &n);
        printf("read with nothing there %d %u\n", (int)r, (unsigned)n);
        SSLWrite(server, "a longer answer", 15, &n);
        n = 99;
        r = SSLRead(client, buffer, 8, &n);
        size_t left = 99;
        printf("read half %d %u %.*s", (int)r, (unsigned)n, (int)n, buffer);
        printf(" waiting %d", (int)SSLGetBufferedReadSize(client, &left));
        printf(" %u\n", (unsigned)left);
        r = SSLRead(client, buffer, 7, &n);
        printf("the rest %d %u %.*s\n", (int)r, (unsigned)n, (int)n, buffer);
        printf("late changes: verify %d version %d certificate %d\n", (int)SSLSetEnableCertVerify(client, true),
               (int)SSLSetProtocolVersionEnabled(client, kTLSProtocol1, false), (int)SSLSetCertificate(server, certificates));
        printf("close %d state %d\n", (int)SSLClose(client), state(client));
        n = 99;
        r = SSLRead(server, buffer, sizeof(buffer), &n);
        printf("server reads %d %u state %d\n", (int)r, (unsigned)n, state(server));
        n = 99;
        r = SSLRead(client, buffer, sizeof(buffer), &n);
        printf("client reads after closing %d %u", (int)r, (unsigned)n);
        n = 99;
        r = SSLWrite(client, "x", 1, &n);
        printf(" writes %d %u\n", (int)r, (unsigned)n);
        printf("server closes %d\n", (int)SSLClose(server));
    }
    SSLDisposeContext(client);
    SSLDisposeContext(server);
}

int main(void)
{
    printf("identity %d\n", load_identity());
    if (!cert) return 1;
    session("no verification", NO_VERIFY);
    session("an unknown root", 0);
    session("any root", ANY_ROOT);
    session("own root", OWN_ROOT);
    session("own root, another name", OWN_ROOT | OTHER_NAME);
    session("client asked, none", NO_VERIFY | ASK_CLIENT | NO_CLIENT);
    session("client asked, has one", NO_VERIFY | ASK_CLIENT);
    session("client required, has one", NO_VERIFY | NEED_CLIENT);
    session("client required, none", NO_VERIFY | NEED_CLIENT | NO_CLIENT);
    session("no server certificate", NO_VERIFY | NO_SERVER_CERT);

    SSLContextRef c = NULL;
    SSLNewContext(false, &c);
    Boolean on = 99;
    printf("== settings\nverify %d", (int)SSLGetEnableCertVerify(c, &on));
    printf(" %d", on);
    SSLSetEnableCertVerify(c, false);
    SSLGetEnableCertVerify(c, &on);
    printf(" %d\n", on);
    static const struct {
        const char *name;
        SSLProtocol version;
    } versions[] = {{"ssl2", kSSLProtocol2}, {"ssl3", kSSLProtocol3}, {"tls1", kTLSProtocol1}};
    for (unsigned k = 0; k < 3; ++k) {
        on = 99;
        printf("%s %d", versions[k].name, (int)SSLGetProtocolVersionEnabled(c, versions[k].version, &on));
        printf(" %d", on);
        printf(" off %d", (int)SSLSetProtocolVersionEnabled(c, versions[k].version, false));
        SSLGetProtocolVersionEnabled(c, versions[k].version, &on);
        printf(" %d", on);
        printf(" on %d", (int)SSLSetProtocolVersionEnabled(c, versions[k].version, true));
        SSLGetProtocolVersionEnabled(c, versions[k].version, &on);
        printf(" %d\n", on);
    }
    printf("nonsense version %d\n", (int)SSLSetProtocolVersionEnabled(c, 77, true));
    printf("no certificates %d empty %d\n", (int)SSLSetCertificate(c, NULL),
           (int)SSLSetCertificate(c, CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks)));
    SSLSessionState st;
    CFArrayRef a;
    SSLClientCertificateState cs;
    printf("null: state %d peer %d names %d client state %d verify %d version %d certificate %d\n", (int)SSLGetSessionState(NULL, &st),
           (int)SSLCopyPeerCertificates(NULL, &a), (int)SSLCopyDistinguishedNames(NULL, &a), (int)SSLGetClientCertificateState(NULL, &cs),
           (int)SSLSetEnableCertVerify(NULL, true), (int)SSLSetProtocolVersionEnabled(NULL, kTLSProtocol1, true),
           (int)SSLSetCertificate(NULL, certificates));
    SSLDisposeContext(c);
    remove_keychain();
    printf("done\n");
    return 0;
}
