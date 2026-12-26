// sdk: 10.6
// Net services, proxies, transfer properties and the names of the user and the machine.
#include <CoreServices/CoreServices.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int browser_calls;

static void found(CFNetServiceBrowserRef browser, CFOptionFlags flags, CFTypeRef what, CFStreamError *error, void *info)
{
    ++browser_calls;
}

static void resolved(CFNetServiceRef service, CFStreamError *error, void *info) {}

static const char *text(CFTypeRef s)
{
    static char out[8][512];
    static int turn;
    char *p = out[turn++ & 7];
    if (!s)
        return "(null)";
    if (CFGetTypeID(s) != CFStringGetTypeID())
        return "(other)";
    CFStringGetCString(s, p, 512, kCFStringEncodingUTF8);
    return p;
}

static void services(void)
{
    CFNetServiceRef s = CFNetServiceCreate(NULL, CFSTR(""), CFSTR("_s32test._tcp."), CFSTR("The Name"), 1234);
    printf("service %d name %s type %s domain '%s' port %d host %s addresses %d\n", s != NULL,
           text(CFNetServiceGetName(s)), text(CFNetServiceGetType(s)), text(CFNetServiceGetDomain(s)),
           (int)CFNetServiceGetPortNumber(s), text(CFNetServiceGetTargetHost(s)), CFNetServiceGetAddressing(s) != NULL);
    printf("text before %d", CFNetServiceGetTXTData(s) != NULL);
    const void *keys[] = {CFSTR("a"), CFSTR("flag")},
               *values[] = {CFDataCreate(NULL, (const UInt8 *)"one", 3), CFDataCreate(NULL, NULL, 0)};
    CFDictionaryRef d =
        CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef txt = CFNetServiceCreateTXTDataWithDictionary(NULL, d);
    printf(" made %ld", txt ? CFDataGetLength(txt) : -1);
    printf(" set %d", CFNetServiceSetTXTData(s, txt));
    printf(" same %d", CFNetServiceGetTXTData(s) && CFEqual(CFNetServiceGetTXTData(s), txt));
    CFDictionaryRef back = CFNetServiceCreateDictionaryWithTXTData(NULL, txt);
    printf(" back %ld equal %d", back ? CFDictionaryGetCount(back) : -1, back && CFEqual(back, d));
    back = CFNetServiceCreateDictionaryWithTXTData(NULL, CFDataCreate(NULL, (const UInt8 *)"\003a=b\001c\004d=e=", 12));
    printf(" parsed %ld", back ? CFDictionaryGetCount(back) : -1);
    CFDataRef v = back ? CFDictionaryGetValue(back, CFSTR("d")) : NULL;
    printf(" %.*s", v ? (int)CFDataGetLength(v) : 0, v ? (const char *)CFDataGetBytePtr(v) : "");
    CFTypeRef c = back ? CFDictionaryGetValue(back, CFSTR("c")) : NULL;
    printf(" no value %s\n", !c                                    ? "absent"
                             : c == kCFNull                        ? "null"
                             : CFGetTypeID(c) == CFDataGetTypeID() ? "data"
                                                                   : "other");
    CFNetServiceClientContext context = {0, NULL, NULL, NULL, NULL};
    printf("client %d", CFNetServiceSetClient(s, resolved, &context));
    CFNetServiceScheduleWithRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFNetServiceCancel(s);
    CFNetServiceUnscheduleFromRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf(" removed %d\n", CFNetServiceSetClient(s, NULL, NULL));
    CFReadStreamRef r = NULL;
    CFWriteStreamRef w = NULL;
    CFStreamCreatePairWithSocketToNetService(NULL, s, &r, &w);
    printf("streams %d %d\n", r != NULL, w != NULL);
    CFRelease(s);

    CFNetServiceBrowserRef b = CFNetServiceBrowserCreate(NULL, found, &context);
    printf("browser %d", b != NULL);
    CFNetServiceBrowserScheduleWithRunLoop(b, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFStreamError error = {0, 0};
    CFNetServiceBrowserSearchForServices(b, CFSTR("local."), CFSTR("_s32none._tcp."), &error);
    printf(" second search %d", CFNetServiceBrowserSearchForDomains(b, true, &error));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    error.error = 0;
    CFNetServiceBrowserStopSearch(b, &error);
    printf(" stopped %ld", (long)error.error);
    printf(" found %d", browser_calls);
    CFNetServiceBrowserUnscheduleFromRunLoop(b, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFNetServiceBrowserInvalidate(b);
    printf(" invalid %d\n", CFNetServiceBrowserSearchForDomains(b, false, &error));
}

static void show_proxies(const char *label, CFArrayRef list)
{
    printf("%s: %ld", label, list ? CFArrayGetCount(list) : -1);
    for (CFIndex k = 0; list && k < CFArrayGetCount(list); ++k) {
        CFDictionaryRef p = CFArrayGetValueAtIndex(list, k);
        printf(" [%s", text(CFDictionaryGetValue(p, kCFProxyTypeKey)));
        if (CFDictionaryGetValue(p, kCFProxyHostNameKey))
            printf(" %s", text(CFDictionaryGetValue(p, kCFProxyHostNameKey)));
        CFNumberRef n = CFDictionaryGetValue(p, kCFProxyPortNumberKey);
        int port = 0;
        if (n && CFNumberGetValue(n, kCFNumberIntType, &port))
            printf(" %d", port);
        printf("]");
    }
    printf("\n");
}

static void proxies(void)
{
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://www.example.com/x"), NULL);
    CFURLRef secure = CFURLCreateWithString(NULL, CFSTR("https://www.example.com/x"), NULL);
    CFURLRef local = CFURLCreateWithString(NULL, CFSTR("http://skip.example.org/"), NULL);
    CFURLRef ftp = CFURLCreateWithString(NULL, CFSTR("ftp://ftp.example.com/"), NULL);
    CFErrorRef error = NULL;
    static const char *const scripts[] = {
        "function FindProxyForURL(url, host) { return 'DIRECT'; }",
        "function FindProxyForURL(url, host) { return 'PROXY a.example:81; SOCKS b.example:1080; DIRECT'; }",
        "function FindProxyForURL(url, host) { if (shExpMatch(host, '*.example.com')) return 'PROXY c.example:82'; "
        "return 'DIRECT'; }",
        "function FindProxyForURL(url, host) { return dnsDomainIs(host, '.example.com') && isPlainHostName('x') ? "
        "'PROXY d:1' : 'nonsense'; }"};
    for (int k = 0; k < 4; ++k)
        show_proxies("script", CFNetworkCopyProxiesForAutoConfigurationScript(
                                   CFStringCreateWithCString(NULL, scripts[k], kCFStringEncodingUTF8), url, &error));
    int one = 1, http = 8001, https = 8002, socks = 8003;
    CFNumberRef on = CFNumberCreate(NULL, kCFNumberIntType, &one);
    CFMutableDictionaryRef settings =
        CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    show_proxies("no settings", CFNetworkCopyProxiesForURL(url, settings));
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPEnable, on);
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPProxy, CFSTR("web.example"));
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPPort, CFNumberCreate(NULL, kCFNumberIntType, &http));
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPSEnable, on);
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPSProxy, CFSTR("secure.example"));
    CFDictionarySetValue(settings, kSCPropNetProxiesHTTPSPort, CFNumberCreate(NULL, kCFNumberIntType, &https));
    const void *exceptions[] = {CFSTR("*.example.org")};
    CFDictionarySetValue(settings, kSCPropNetProxiesExceptionsList,
                         CFArrayCreate(NULL, exceptions, 1, &kCFTypeArrayCallBacks));
    show_proxies("http", CFNetworkCopyProxiesForURL(url, settings));
    show_proxies("https", CFNetworkCopyProxiesForURL(secure, settings));
    show_proxies("excepted", CFNetworkCopyProxiesForURL(local, settings));
    show_proxies("ftp", CFNetworkCopyProxiesForURL(ftp, settings));
    CFDictionarySetValue(settings, kSCPropNetProxiesSOCKSEnable, on);
    CFDictionarySetValue(settings, kSCPropNetProxiesSOCKSProxy, CFSTR("socks.example"));
    CFDictionarySetValue(settings, kSCPropNetProxiesSOCKSPort, CFNumberCreate(NULL, kCFNumberIntType, &socks));
    show_proxies("with socks", CFNetworkCopyProxiesForURL(url, settings));
    show_proxies("ftp with socks", CFNetworkCopyProxiesForURL(ftp, settings));
    CFDictionaryRef system = CFNetworkCopySystemProxySettings();
    printf("system settings %d\n", system != NULL);
}

static void streams(void)
{
    CFReadStreamRef s =
        CFReadStreamCreateWithFTPURL(NULL, CFURLCreateWithString(NULL, CFSTR("ftp://127.0.0.1:1/file"), NULL));
    printf("ftp %d status %ld", s != NULL, CFReadStreamGetStatus(s));
    printf(" passive %d", CFReadStreamSetProperty(s, kCFStreamPropertyFTPUsePassiveMode, kCFBooleanTrue));
    printf(" info %d", CFReadStreamSetProperty(s, kCFStreamPropertyFTPFetchResourceInfo, kCFBooleanTrue));
    long long offset = 10;
    printf(" offset %d", CFReadStreamSetProperty(s, kCFStreamPropertyFTPFileTransferOffset,
                                                 CFNumberCreate(NULL, kCFNumberSInt64Type, &offset)));
    printf(" user %d", CFReadStreamSetProperty(s, kCFStreamPropertyFTPUserName, CFSTR("u")));
    printf(" unknown %d", CFReadStreamSetProperty(s, CFSTR("s32 none"), CFSTR("u")));
    printf(" size before %d\n", CFReadStreamCopyProperty(s, kCFStreamPropertyFTPResourceSize) != NULL);
    printf("names %s|%s|%s|%s|%s|%s\n", text(kCFStreamPropertyFTPUsePassiveMode),
           text(kCFStreamPropertyFTPFetchResourceInfo), text(kCFStreamPropertyFTPFileTransferOffset),
           text(kCFStreamPropertyFTPResourceSize), text(kCFStreamPropertyFTPProxy),
           text(kCFStreamPropertyFTPAttemptPersistentConnection));
    printf("names %s|%s|%s|%s\n", text(kCFStreamPropertyHTTPAttemptPersistentConnection),
           text(kCFStreamPropertyHTTPRequestBytesWrittenCount), text(kCFStreamPropertyHTTPResponseHeader),
           text(kCFStreamPropertyHTTPSProxyPort));
    printf("names %s|%s|%s|%s\n", text(kCFStreamSSLCertificates), text(kCFStreamSSLValidatesCertificateChain),
           text(kCFStreamPropertySSLSettings), text(kCFStreamPropertyHTTPProxy));
    printf("names %s|%s|%s|%s\n", text(kCFHTTPAuthenticationSchemeBasic), text(kCFHTTPAuthenticationSchemeNTLM),
           text(kCFHTTPAuthenticationSchemeDigest), text(kCFHTTPVersion1_0));
}

static void machine(void)
{
    struct passwd *who = getpwuid(getuid());
    CFStringRef name = CSCopyUserName(true);
    printf("short name %d", name && !strcmp(text(name), who->pw_name));
    name = CSCopyUserName(false);
    char full[256];
    strlcpy(full, who->pw_gecos, sizeof(full));
    full[strcspn(full, ",")] = 0;
    printf(" long name %d", name && !strcmp(text(name), full));
    name = CSCopyMachineName();
    CFStringRef computer = SCDynamicStoreCopyComputerName(NULL, NULL);
    printf(" machine %d\n", name && computer && CFEqual(name, computer));
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    services();
    proxies();
    streams();
    machine();
    return 0;
}
