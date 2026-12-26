#include "security.h"
#include "cf.h"

#include <Security/Security.h>
#include <Security/SecureTransport.h>
#include <pthread.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { MAX_CIPHERS = 4096 };

struct ssl_io {
    SSLContextRef context;
    uint32_t connection, read, write;
    uint32_t peer_id, peer_id_size, dh, dh_size;
    int failed, server, has_certificate, authenticate, ssl2;
    struct ssl_io *next;
};

static struct ssl_io *records;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static struct ssl_io *known(const void *connection)
{
    pthread_mutex_lock(&lock);
    struct ssl_io *r = records;
    while (r && r != connection) r = r->next;
    pthread_mutex_unlock(&lock);
    return r;
}

static struct ssl_io *record_for(SSLContextRef context)
{
    SSLConnectionRef current = NULL;
    if (SSLGetConnection(context, &current) != errSecSuccess) return NULL;
    pthread_mutex_lock(&lock);
    struct ssl_io *r = records;
    while (r && r->context != context) r = r->next;
    if (r && r != current) {
        uint32_t peer_id = r->peer_id, dh = r->dh;
        struct ssl_io *next = r->next;
        memset(r, 0, sizeof(*r));
        r->context = context;
        r->next = next;
        gfree(peer_id);
        gfree(dh);
    }
    if (!r && (r = calloc(1, sizeof(*r)))) {
        r->context = context;
        r->next = records;
        records = r;
    }
    pthread_mutex_unlock(&lock);
    return r;
}

static OSStatus io_call(SSLConnectionRef connection, void *data, size_t *length, int writing)
{
    struct ssl_io *r = known(connection);
    uint32_t fn = r ? (writing ? r->write : r->read) : 0;
    if (!fn || !length) return errSSLInternal;
    size_t want = *length;
    uint32_t buffer = gmalloc(want ? want : 1);
    uint32_t cell = gmalloc(4);
    if (!buffer || !cell || want > UINT32_MAX) {
        gfree(buffer);
        gfree(cell);
        return errSSLInternal;
    }
    if (writing && want) memcpy(g2h(buffer), data, want);
    gw32(cell, (uint32_t)want);
    const uint32_t args[3] = {r->connection, buffer, cell};
    OSStatus s = (OSStatus)(uint32_t)cpu_call(fn, args, 3);
    size_t done = gr32(cell);
    if (done > want) done = want;
    if (!writing && done) memcpy(data, g2h(buffer), done);
    *length = done;
    gfree(buffer);
    gfree(cell);
    return s;
}

static OSStatus read_entry(SSLConnectionRef connection, void *data, size_t *length)
{
    return io_call(connection, data, length, 0);
}

static OSStatus write_entry(SSLConnectionRef connection, const void *data, size_t *length)
{
    return io_call(connection, (void *)data, length, 1);
}

static SSLContextRef context_arg(const struct gcall *c) { return (SSLContextRef)CFA(c, 0); }

BRIDGE(b_SSLSetIOFuncs)
{
    SSLContextRef context = context_arg(c);
    struct ssl_io *r = context ? record_for(context) : NULL;
    if (!r) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    OSStatus s = SSLSetIOFuncs(context, read_entry, write_entry);
    if (s == errSecSuccess) {
        r->read = A(c, 1);
        r->write = A(c, 2);
        SSLSetConnection(context, r);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLSetConnection)
{
    SSLContextRef context = context_arg(c);
    struct ssl_io *r = context ? record_for(context) : NULL;
    if (!r) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    OSStatus s = SSLSetConnection(context, r);
    if (s == errSecSuccess) r->connection = A(c, 1);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLGetConnection)
{
    SSLConnectionRef current = NULL;
    if (!A(c, 1)) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    OSStatus s = SSLGetConnection(context_arg(c), &current);
    if (s == errSecSuccess) {
        struct ssl_io *r = known(current);
        gw32(A(c, 1), r ? r->connection : (uint32_t)(uintptr_t)current);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLNewContext)
{
    SSLContextRef context = NULL;
    Boolean server = (A(c, 0) & 0xff) != 0;
    OSStatus s = A(c, 1) ? SSLNewContext(server, &context) : errSecParam;
    struct ssl_io *r = context ? record_for(context) : NULL;
    if (r) {
        r->server = server;
        SSLSetConnection(context, r);
    }
    if (A(c, 1)) gw32(A(c, 1), context ? cf_give(context) : 0);
    R32(c, (uint32_t)s);
}

static SSLSessionState host_state(SSLContextRef context)
{
    SSLSessionState state = kSSLIdle;
    if (context) SSLGetSessionState(context, &state);
    return state;
}

/* The host has one error for every certificate it refuses; the 10.6 header names the reason. */
static OSStatus certificate_error(SSLContextRef context)
{
    SecTrustRef trust = NULL;
    SecTrustResultType type;
    OSStatus code = 0;
    if (SSLCopyPeerTrust(context, &trust) != errSecSuccess || !trust) return errSSLXCertChainInvalid;
    if (SecTrustEvaluate(trust, &type) == errSecSuccess) code = sec_trust_code(trust);
    CFRelease(trust);
    switch (code) {
    case CSSMERR_APPLETP_HOSTNAME_MISMATCH: return errSSLHostNameMismatch;
    case CSSMERR_TP_CERT_EXPIRED: return errSSLCertExpired;
    case CSSMERR_TP_CERT_NOT_VALID_YET: return errSSLCertNotYetValid;
    case CSSMERR_TP_INVALID_ANCHOR_CERT: return errSSLUnknownRootCert;
    case CSSMERR_TP_NOT_TRUSTED: return errSSLNoRootCert;
    default: return errSSLXCertChainInvalid;
    }
}

BRIDGE(b_SSLHandshake)
{
    SSLContextRef context = context_arg(c);
    OSStatus s = SSLHandshake(context);
    struct ssl_io *r = context ? record_for(context) : NULL;
    if (s == errSSLXCertChainInvalid) s = certificate_error(context);
    if (s == errSSLNegotiation && r && r->server && !r->has_certificate) s = errSSLBadConfiguration;
    if (r) r->failed = s <= errSSLProtocol && s != errSSLWouldBlock && s != errSSLServerAuthCompleted && s != errSSLClientCertRequested;
    R32(c, (uint32_t)s);
}

/* The host keeps answering errSSLWouldBlock on a connection whose handshake failed. */
static OSStatus after_failure(SSLContextRef context, OSStatus s)
{
    struct ssl_io *r = s == errSSLWouldBlock && context ? record_for(context) : NULL;
    return r && r->failed ? errSSLClosedAbort : s;
}

BRIDGE(b_SSLRead)
{
    size_t processed = 0;
    OSStatus s = after_failure(context_arg(c), SSLRead(context_arg(c), AP(c, 1), A(c, 2), &processed));
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)processed);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLWrite)
{
    size_t processed = 0;
    OSStatus s = after_failure(context_arg(c), SSLWrite(context_arg(c), AP(c, 1), A(c, 2), &processed));
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)processed);
    R32(c, (uint32_t)s);
}

static void get_ciphers(struct gcall *c, OSStatus (*get)(SSLContextRef, SSLCipherSuite *, size_t *))
{
    if (!A(c, 2)) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    size_t count = gr32(A(c, 2));
    if (count > MAX_CIPHERS) count = MAX_CIPHERS;
    SSLCipherSuite *list = calloc(count ? count : 1, sizeof(*list));
    OSStatus s = get(context_arg(c), A(c, 1) ? list : NULL, &count);
    if (s == errSecSuccess) {
        for (size_t k = 0; A(c, 1) && k < count; ++k) gw32(A(c, 1) + 4 * (uint32_t)k, list[k]);
        gw32(A(c, 2), (uint32_t)count);
    }
    free(list);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLGetSupportedCiphers) { get_ciphers(c, SSLGetSupportedCiphers); }
BRIDGE(b_SSLGetEnabledCiphers) { get_ciphers(c, SSLGetEnabledCiphers); }

BRIDGE(b_SSLSetEnabledCiphers)
{
    size_t count = A(c, 2);
    if (count > MAX_CIPHERS || (count && !A(c, 1))) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    SSLCipherSuite *list = calloc(count ? count : 1, sizeof(*list));
    for (size_t k = 0; k < count; ++k) list[k] = (SSLCipherSuite)gr32(A(c, 1) + 4 * (uint32_t)k);
    OSStatus s = SSLSetEnabledCiphers(context_arg(c), A(c, 1) ? list : NULL, count);
    free(list);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLGetNegotiatedCipher)
{
    SSLCipherSuite cipher = 0;
    OSStatus s = SSLGetNegotiatedCipher(context_arg(c), A(c, 1) ? &cipher : NULL);
    if (s == errSecSuccess && !cipher) s = errSecBadReq;
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), cipher);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLGetSessionState)
{
    SSLContextRef context = context_arg(c);
    SSLSessionState state = kSSLIdle;
    OSStatus s = SSLGetSessionState(context, &state);
    struct ssl_io *r = s == errSecSuccess ? record_for(context) : NULL;
    if (r && r->failed && state == kSSLHandshake) state = kSSLAborted;
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), (uint32_t)state);
    R32(c, (uint32_t)(A(c, 1) ? s : errSecParam));
}

BRIDGE(b_SSLSetCertificate)
{
    SSLContextRef context = context_arg(c);
    if (host_state(context) != kSSLIdle) {
        R32(c, (uint32_t)errSecBadReq);
        return;
    }
    OSStatus s = SSLSetCertificate(context, CFA(c, 1));
    if (s == errSecSuccess) record_for(context)->has_certificate = A(c, 1) != 0;
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLCopyPeerCertificates)
{
    CFArrayRef list = NULL;
    OSStatus s = A(c, 1) ? SSLCopyPeerCertificates(context_arg(c), &list) : errSecParam;
    if (s == errSecBadReq) s = errSecSuccess;
    if (A(c, 1)) gw32(A(c, 1), list ? cf_give(list) : 0);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLSetClientSideAuthenticate)
{
    SSLContextRef context = context_arg(c);
    OSStatus s = SSLSetClientSideAuthenticate(context, (SSLAuthenticate)A(c, 1));
    if (s == errSecSuccess) record_for(context)->authenticate = (int)A(c, 1);
    R32(c, (uint32_t)s);
}

/* The host only keeps this state for clients. */
BRIDGE(b_SSLGetClientCertificateState)
{
    SSLContextRef context = context_arg(c);
    SSLClientCertificateState state = kSSLClientCertNone;
    OSStatus s = SSLGetClientCertificateState(context, &state);
    struct ssl_io *r = s == errSecSuccess ? record_for(context) : NULL;
    if (r && r->authenticate && state == kSSLClientCertNone && host_state(context) != kSSLIdle) {
        CFArrayRef list = NULL;
        SSLCopyPeerCertificates(context, &list);
        state = list && CFArrayGetCount(list) ? kSSLClientCertSent : kSSLClientCertRequested;
        if (list) CFRelease(list);
    }
    if (s == errSecSuccess && A(c, 1)) gw32(A(c, 1), (uint32_t)state);
    R32(c, (uint32_t)(A(c, 1) ? s : errSecParam));
}

/* The host knows SSL 2 only as something to refuse; a program that turns it on also allows newer versions. */
BRIDGE(b_SSLSetProtocolVersionEnabled)
{
    SSLContextRef context = context_arg(c);
    SSLProtocol version = (SSLProtocol)A(c, 1);
    Boolean on = (A(c, 2) & 0xff) != 0;
    if (context && (version == kSSLProtocol2 || version == kSSLProtocolAll)) record_for(context)->ssl2 = on;
    R32(c, (uint32_t)(context && version == kSSLProtocol2 ? errSecSuccess : SSLSetProtocolVersionEnabled(context, version, on)));
}

BRIDGE(b_SSLGetProtocolVersionEnabled)
{
    SSLContextRef context = context_arg(c);
    Boolean on = false;
    OSStatus s = SSLGetProtocolVersionEnabled(context, (SSLProtocol)A(c, 1), &on);
    if (context && A(c, 1) == kSSLProtocol2) {
        s = errSecSuccess;
        on = record_for(context)->ssl2 != 0;
    }
    if (s == errSecSuccess && A(c, 2)) *(uint8_t *)AP(c, 2) = on;
    R32(c, (uint32_t)(A(c, 2) ? s : errSecParam));
}

static uint32_t cached(uint32_t *slot, uint32_t *size, const void *bytes, size_t length)
{
    if (!bytes) return 0;
    if (*slot && *size == length && !memcmp(g2h(*slot), bytes, length)) return *slot;
    gfree(*slot);
    *slot = sec_dup(bytes, length);
    *size = (uint32_t)length;
    return *slot;
}

static void get_blob(struct gcall *c, OSStatus (*get)(SSLContextRef, const void **, size_t *), int dh)
{
    SSLContextRef context = context_arg(c);
    const void *bytes = NULL;
    size_t length = 0;
    OSStatus s = get(context, &bytes, &length);
    if (s == errSecSuccess) {
        struct ssl_io *r = bytes ? record_for(context) : NULL;
        uint32_t g = 0;
        if (r) {
            pthread_mutex_lock(&lock);
            g = dh ? cached(&r->dh, &r->dh_size, bytes, length) : cached(&r->peer_id, &r->peer_id_size, bytes, length);
            pthread_mutex_unlock(&lock);
        }
        if (A(c, 1)) gw32(A(c, 1), g);
        if (A(c, 2)) gw32(A(c, 2), g ? (uint32_t)length : 0);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_SSLGetPeerID) { get_blob(c, SSLGetPeerID, 0); }
BRIDGE(b_SSLGetDiffieHellmanParams) { get_blob(c, SSLGetDiffieHellmanParams, 1); }
BRIDGE(b_SSLSetPeerID) { R32(c, (uint32_t)SSLSetPeerID(context_arg(c), AP(c, 1), A(c, 2))); }
BRIDGE(b_SSLSetDiffieHellmanParams) { R32(c, (uint32_t)SSLSetDiffieHellmanParams(context_arg(c), AP(c, 1), A(c, 2))); }
BRIDGE(b_SSLAddDistinguishedName) { R32(c, (uint32_t)SSLAddDistinguishedName(context_arg(c), AP(c, 1), A(c, 2))); }

BRIDGE(b_SSLGetPeerCertificates)
{
    if (!A(c, 1)) {
        R32(c, (uint32_t)errSecParam);
        return;
    }
    SecTrustRef trust = NULL;
    OSStatus s = SSLCopyPeerTrust(context_arg(c), &trust);
    if (s != errSecSuccess) {
        R32(c, (uint32_t)s);
        return;
    }
    CFMutableArrayRef list = NULL;
    if (trust) {
        list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (CFIndex k = 0; k < SecTrustGetCertificateCount(trust); ++k) {
            SecCertificateRef cert = SecTrustGetCertificateAtIndex(trust, k);
            CFArrayAppendValue(list, cert);
            CFRetain(cert);
        }
        CFRelease(trust);
    }
    gw32(A(c, 1), list ? cf_give(list) : 0);
    R32(c, errSecSuccess);
}

static const struct bridge_def defs[] = {
    BFN("_SSLNewContext", b_SSLNewContext),
    BFN("_SSLSetIOFuncs", b_SSLSetIOFuncs),
    BFN("_SSLSetConnection", b_SSLSetConnection),
    BFN("_SSLGetConnection", b_SSLGetConnection),
    BFN("_SSLHandshake", b_SSLHandshake),
    BFN("_SSLRead", b_SSLRead),
    BFN("_SSLWrite", b_SSLWrite),
    BFN("_SSLGetSupportedCiphers", b_SSLGetSupportedCiphers),
    BFN("_SSLGetEnabledCiphers", b_SSLGetEnabledCiphers),
    BFN("_SSLSetEnabledCiphers", b_SSLSetEnabledCiphers),
    BFN("_SSLGetNegotiatedCipher", b_SSLGetNegotiatedCipher),
    BFN("_SSLGetSessionState", b_SSLGetSessionState),
    BFN("_SSLSetCertificate", b_SSLSetCertificate),
    BFN("_SSLCopyPeerCertificates", b_SSLCopyPeerCertificates),
    BFN("_SSLSetClientSideAuthenticate", b_SSLSetClientSideAuthenticate),
    BFN("_SSLGetClientCertificateState", b_SSLGetClientCertificateState),
    BFN("_SSLSetProtocolVersionEnabled", b_SSLSetProtocolVersionEnabled),
    BFN("_SSLGetProtocolVersionEnabled", b_SSLGetProtocolVersionEnabled),
    BFN("_SSLGetPeerID", b_SSLGetPeerID),
    BFN("_SSLSetPeerID", b_SSLSetPeerID),
    BFN("_SSLGetDiffieHellmanParams", b_SSLGetDiffieHellmanParams),
    BFN("_SSLSetDiffieHellmanParams", b_SSLSetDiffieHellmanParams),
    BFN("_SSLAddDistinguishedName", b_SSLAddDistinguishedName),
    BFN("_SSLGetPeerCertificates", b_SSLGetPeerCertificates),
};

void sec_ssl_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
