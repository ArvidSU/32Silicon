// sdk: 10.6
// The C bridges of docs/specs/long-tail.md, Phase 1: CFNetwork, Metadata, Keychain and
// Secure Transport. Expected results come from: CFHTTPStream.h
// (CFHTTPReadStreamSetRedirectsAutomatically and CFHTTPReadStreamSetProxy are replaced by
// kCFStreamPropertyHTTPShouldAutoredirect and kCFStreamPropertyHTTPProxy with
// kCFStreamPropertyHTTPProxyHost and kCFStreamPropertyHTTPProxyPort); CFSocketStream.h
// (each CFStreamSocketSecurityProtocol value names the kCFStreamSocketSecurityLevel... it is
// deprecated in favour of, and the call "Returns TRUE if the settings were placed on the
// stream"); MDItem.h (the attribute list becomes a dictionary with "no key-value pair" for
// a missing attribute, NULL on failure); the Keychain Manager Reference (use SecKeychainOpen;
// SecKeychain.h: the keychain "might not currently exist"); SecureTransport.h and the
// Secure Transport Reference. No network connection is made, no keychain file is created
// and only the scratch TMPDIR is written.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <Security/Security.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int is_true(CFTypeRef v) { return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v); }

static int is_false(CFTypeRef v) { return v && CFGetTypeID(v) == CFBooleanGetTypeID() && !CFBooleanGetValue(v); }

int main(void)
{
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://127.0.0.1:9/never-opened"), NULL);
    CFHTTPMessageRef request = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
    CFReadStreamRef http = request ? CFReadStreamCreateForHTTPRequest(NULL, request) : NULL;
    if (http) {
        CFHTTPReadStreamSetRedirectsAutomatically(http, true);
        CFTypeRef on = CFReadStreamCopyProperty(http, kCFStreamPropertyHTTPShouldAutoredirect);
        CFHTTPReadStreamSetRedirectsAutomatically(http, false);
        CFTypeRef off = CFReadStreamCopyProperty(http, kCFStreamPropertyHTTPShouldAutoredirect);
        printf("autoredirect on %d off %d\n", is_true(on), is_false(off));
        CFHTTPReadStreamSetProxy(http, CFSTR("proxy.invalid"), 8080);
        CFDictionaryRef proxy = CFReadStreamCopyProperty(http, kCFStreamPropertyHTTPProxy);
        int entries = proxy && CFGetTypeID(proxy) == CFDictionaryGetTypeID() ? (int)CFDictionaryGetCount(proxy) : -1;
        CFStringRef host = proxy ? CFDictionaryGetValue(proxy, kCFStreamPropertyHTTPProxyHost) : NULL;
        CFNumberRef port = proxy ? CFDictionaryGetValue(proxy, kCFStreamPropertyHTTPProxyPort) : NULL;
        SInt32 port_value = 0;
        if (port && CFGetTypeID(port) == CFNumberGetTypeID()) CFNumberGetValue(port, kCFNumberSInt32Type, &port_value);
        printf("proxy entries %d host %d port %d\n", entries,
               host && CFGetTypeID(host) == CFStringGetTypeID() && CFEqual(host, CFSTR("proxy.invalid")), (int)port_value);
    } else {
        printf("no http stream\n");
    }

    int fds[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
    CFReadStreamRef rs = NULL;
    CFWriteStreamRef ws = NULL;
    CFStreamCreatePairWithSocket(NULL, fds[0], &rs, &ws);
    const struct {
        CFStreamSocketSecurityProtocol protocol;
        CFStringRef level;
        const char *name;
    } levels[] = {{kCFStreamSocketSecurityTLSv1, kCFStreamSocketSecurityLevelTLSv1, "tls1"},
                  {kCFStreamSocketSecuritySSLv23, kCFStreamSocketSecurityLevelNegotiatedSSL, "negotiated"},
                  {kCFStreamSocketSecurityNone, kCFStreamSocketSecurityLevelNone, "none"}};
    for (int k = 0; k < 3; ++k) {
        Boolean placed = rs && ws ? CFSocketStreamPairSetSecurityProtocol(rs, ws, levels[k].protocol) : false;
        CFTypeRef rv = rs ? CFReadStreamCopyProperty(rs, kCFStreamPropertySocketSecurityLevel) : NULL;
        CFTypeRef wv = ws ? CFWriteStreamCopyProperty(ws, kCFStreamPropertySocketSecurityLevel) : NULL;
        printf("security %s placed %d read %d write %d\n", levels[k].name, placed, rv && CFEqual(rv, levels[k].level),
               wv && CFEqual(wv, levels[k].level));
    }
    printf("security unknown %d\n", rs && ws ? CFSocketStreamPairSetSecurityProtocol(rs, ws, (CFStreamSocketSecurityProtocol)9) : -1);

    const char *tmp = getenv("TMPDIR");
    char path[1024];
    snprintf(path, sizeof(path), "%slongtail-system.txt", tmp ? tmp : "/tmp/");
    FILE *f = fopen(path, "w");
    fputs("12345", f);
    fclose(f);
    CFStringRef cfpath = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    MDItemRef item = MDItemCreate(NULL, cfpath);
    CFDictionaryRef attributes = item ? MDItemCopyAttributeList(item, kMDItemFSName, kMDItemFSSize, CFSTR("S32NoSuchAttribute")) : NULL;
    CFTypeRef name = attributes ? CFDictionaryGetValue(attributes, kMDItemFSName) : NULL;
    CFTypeRef fsize = attributes ? CFDictionaryGetValue(attributes, kMDItemFSSize) : NULL;
    SInt32 size_value = 0;
    if (fsize && CFGetTypeID(fsize) == CFNumberGetTypeID()) CFNumberGetValue(fsize, kCFNumberSInt32Type, &size_value);
    printf("md item %d attributes %d name %d\n", item != NULL, attributes != NULL,
           name && CFEqual(name, CFSTR("longtail-system.txt")));
    printf("md size %d\n", (int)size_value);

    FSRef ref;
    FSSpec spec;
    char keychain[1100];
    snprintf(keychain, sizeof(keychain), "%s", tmp ? tmp : "/tmp/");
    FSPathMakeRef((const UInt8 *)keychain, &ref, NULL);
    FSCatalogInfo cat;
    FSGetCatalogInfo(&ref, kFSCatInfoNodeID | kFSCatInfoVolume, &cat, NULL, NULL, NULL);
    FSMakeFSSpec(cat.volume, (SInt32)cat.nodeID, (ConstStr255Param) "\022longtail.keychain", &spec);
    KCRef kc = NULL;
    OSStatus err = KCMakeKCRefFromFSSpec(&spec, &kc);
    printf("keychain from spec %d ref %d type %d\n", (int)err, kc != NULL, kc && CFGetTypeID(kc) == SecKeychainGetTypeID());
    snprintf(keychain, sizeof(keychain), "%slongtail.keychain", tmp ? tmp : "/tmp/");
    printf("no keychain file made %d\n", access(keychain, F_OK) != 0);

    CFArrayRef roots = (CFArrayRef)0x5;
    err = SSLGetTrustedRoots(NULL, &roots);
    printf("trusted roots of no context %d untouched %d\n", (int)err, roots == (CFArrayRef)0x5);
    return 0;
}
