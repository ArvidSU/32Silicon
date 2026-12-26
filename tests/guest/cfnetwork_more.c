// sdk: 10.6
// CFNetwork calls that report through a CFStreamError: resolving localhost synchronously,
// HTTP authentication from a made-up 401 response applied to a request, proxy
// auto-configuration from a script and from a file URL, and, under 32Silicon only, a NULL
// service given to the Bonjour calls (kCFNetServicesErrorBadArgument). Bonjour itself is not
// exercised: it would reach the network. The first part's expected output is the host
// running the program natively (clang -arch arm64, which skips the second part, as the host
// crashes on a NULL service); the second part's comes from
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int pac_calls;

static void pac_done(void *client, CFArrayRef proxies, CFErrorRef error)
{
    ++pac_calls;
    printf("pac %s proxies %d error %d", (const char *)client, proxies ? (int)CFArrayGetCount(proxies) : -1, error != NULL);
    if (proxies && CFArrayGetCount(proxies) > 0) {
        CFDictionaryRef p = CFArrayGetValueAtIndex(proxies, 0);
        CFNumberRef port = CFDictionaryGetValue(p, kCFProxyPortNumberKey);
        int n = 0;
        if (port) CFNumberGetValue(port, kCFNumberIntType, &n);
        printf(" port %d", n);
    }
    printf("\n");
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static void run_pac(CFRunLoopSourceRef src)
{
    if (!src) {
        printf("no source\n");
        return;
    }
    CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 10, false);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
    CFRelease(src);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    CFHostRef host = CFHostCreateWithName(NULL, CFSTR("localhost"));
    CFStreamError e = {77, 77};
    Boolean ok = CFHostStartInfoResolution(host, kCFHostAddresses, &e);
    Boolean known = false;
    CFArrayRef addresses = CFHostGetAddressing(host, &known);
    printf("resolve %d error %d %d known %d addresses %d\n", ok, (int)e.domain, (int)e.error, known,
           addresses && CFArrayGetCount(addresses) > 0);
    CFRelease(host);

    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://127.0.0.1/private"), NULL);
    CFHTTPMessageRef response = CFHTTPMessageCreateEmpty(NULL, false);
    const char *raw = "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"test\"\r\nContent-Length: 0\r\n\r\n";
    CFHTTPMessageAppendBytes(response, (const UInt8 *)raw, (CFIndex)strlen(raw));
    CFHTTPAuthenticationRef auth = CFHTTPAuthenticationCreateFromResponse(NULL, response);
    e = (CFStreamError){77, 77};
    printf("auth valid %d error %d %d\n", CFHTTPAuthenticationIsValid(auth, &e), (int)e.domain, (int)e.error);
    CFHTTPMessageRef request = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
    e = (CFStreamError){77, 77};
    ok = CFHTTPMessageApplyCredentials(request, auth, CFSTR("user"), CFSTR("pass"), &e);
    CFStringRef header = CFHTTPMessageCopyHeaderFieldValue(request, CFSTR("Authorization"));
    char text[128] = "";
    if (header) CFStringGetCString(header, text, sizeof(text), kCFStringEncodingUTF8);
    printf("apply %d error %d %d header %s\n", ok, (int)e.domain, (int)e.error, text);
    CFHTTPMessageRef response2 = CFHTTPMessageCreateResponse(NULL, 200, NULL, kCFHTTPVersion1_1);
    CFHTTPAuthenticationRef none = CFHTTPAuthenticationCreateFromResponse(NULL, response2);
    e = (CFStreamError){77, 77};
    printf("auth from 200 %d", none != NULL);
    if (none) printf(" valid %d error %d %d", CFHTTPAuthenticationIsValid(none, &e), (int)e.domain, (int)e.error);
    printf("\n");
    CFDictionaryRef empty = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFHTTPMessageRef request2 = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
    e = (CFStreamError){77, 77};
    printf("apply empty dictionary %d\n", CFHTTPMessageApplyCredentialDictionary(request2, auth, empty, &e));

    CFStreamClientContext ctx = {0, "script", NULL, NULL, NULL};
    CFURLRef target = CFURLCreateWithString(NULL, CFSTR("http://example.com/"), NULL);
    run_pac(CFNetworkExecuteProxyAutoConfigurationScript(
        CFSTR("function FindProxyForURL(url, host) { return \"PROXY 10.1.2.3:8123\"; }"), target, pac_done, &ctx));
    char path[1024];
    snprintf(path, sizeof(path), "%s/cfnet.pac", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    FILE *f = fopen(path, "w");
    fputs("function FindProxyForURL(url, host) { return \"PROXY 10.4.5.6:3128; DIRECT\"; }\n", f);
    fclose(f);
    CFURLRef pac = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFStreamClientContext ctx2 = {0, "file", NULL, NULL, NULL};
    run_pac(CFNetworkExecuteProxyAutoConfigurationURL(pac, target, pac_done, &ctx2));
    unlink(path);
    printf("pac calls %d\n", pac_calls);

    e = (CFStreamError){77, 77};
    printf("null service %d error %d %d\n", CFNetServiceResolve(NULL, &e), (int)e.domain, (int)e.error);
    return 0;
}
