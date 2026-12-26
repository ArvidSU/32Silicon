#include <CFNetwork/CFNetwork.h>
#include <CoreServices/CoreServices.h>

#include "bridge.h"
#include "cf.h"
#include "longtail.h"
#include "../cpu/cpu.h"

#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int is_type(CFTypeRef o, CFTypeID type) { return o && CFGetTypeID(o) == type; }

static CFTypeRef typed(struct gcall *c, unsigned i, CFTypeID type)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return is_type(o, type) ? o : NULL;
}

static void put_error(uint32_t at, CFStreamError e)
{
    if (!at) return;
    gw32(at, (uint32_t)(int32_t)e.domain);
    gw32(at + 4, (uint32_t)e.error);
}

static CFStreamError get_error(uint32_t at)
{
    CFStreamError e = {0, 0};
    if (at) {
        e.domain = (CFIndex)(int32_t)gr32(at);
        e.error = (SInt32)gr32(at + 4);
    }
    return e;
}

static int refuse(uint32_t error_out)
{
    if (!s32_network_disabled()) return 0;
    put_error(error_out, (CFStreamError){kCFStreamErrorDomainPOSIX, EACCES});
    return 1;
}

static int loopback_name(CFStringRef name)
{
    char text[256] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    return s32_host_is_loopback(text);
}

static int loopback_address(CFDataRef a)
{
    return a && s32_sockaddr_is_loopback((const struct sockaddr *)CFDataGetBytePtr(a), (socklen_t)CFDataGetLength(a));
}

static int host_is_local(CFHostRef h)
{
    Boolean known = false;
    CFArrayRef names = CFHostGetNames(h, &known);
    for (CFIndex k = 0; names && k < CFArrayGetCount(names); ++k)
        if (loopback_name(CFArrayGetValueAtIndex(names, k))) return 1;
    CFArrayRef addresses = CFHostGetAddressing(h, &known);
    for (CFIndex k = 0; addresses && k < CFArrayGetCount(addresses); ++k)
        if (loopback_address(CFArrayGetValueAtIndex(addresses, k))) return 1;
    return 0;
}

static void result(struct gcall *c, Boolean ok, CFStreamError e, uint32_t error_out)
{
    put_error(error_out, ok ? (CFStreamError){0, 0} : e);
    R32(c, ok);
}

BRIDGE(b_CFHostStartInfoResolution)
{
    CFHostRef h = (CFHostRef)typed(c, 0, CFHostGetTypeID());
    if (!h) {
        result(c, false, (CFStreamError){kCFStreamErrorDomainNetDB, EAI_FAIL}, A(c, 2));
        return;
    }
    if (!host_is_local(h) && refuse(A(c, 2))) {
        R32(c, 0);
        return;
    }
    CFStreamError e = {0, 0};
    Boolean ok = CFHostStartInfoResolution(h, (CFHostInfoType)A(c, 1), &e);
    result(c, ok, e, A(c, 2));
}

BRIDGE(b_CFHTTPAuthenticationIsValid)
{
    CFHTTPAuthenticationRef a = (CFHTTPAuthenticationRef)typed(c, 0, CFHTTPAuthenticationGetTypeID());
    CFStreamError e = {0, 0};
    Boolean ok = a && CFHTTPAuthenticationIsValid(a, &e);
    result(c, ok, e, A(c, 1));
}

BRIDGE(b_CFHTTPMessageApplyCredentials)
{
    CFHTTPMessageRef m = (CFHTTPMessageRef)typed(c, 0, CFHTTPMessageGetTypeID());
    CFHTTPAuthenticationRef a = (CFHTTPAuthenticationRef)typed(c, 1, CFHTTPAuthenticationGetTypeID());
    CFStringRef user = (CFStringRef)typed(c, 2, CFStringGetTypeID());
    CFStringRef password = (CFStringRef)typed(c, 3, CFStringGetTypeID());
    CFStreamError e = {0, 0};
    Boolean ok = m && a && CFHTTPMessageApplyCredentials(m, a, user, password, &e);
    result(c, ok, e, A(c, 4));
}

BRIDGE(b_CFHTTPMessageApplyCredentialDictionary)
{
    CFHTTPMessageRef m = (CFHTTPMessageRef)typed(c, 0, CFHTTPMessageGetTypeID());
    CFHTTPAuthenticationRef a = (CFHTTPAuthenticationRef)typed(c, 1, CFHTTPAuthenticationGetTypeID());
    CFDictionaryRef d = (CFDictionaryRef)typed(c, 2, CFDictionaryGetTypeID());
    CFStreamError e = {0, 0};
    Boolean ok = m && a && d && CFHTTPMessageApplyCredentialDictionary(m, a, d, &e);
    result(c, ok, e, A(c, 3));
}

#define SERVICE(i) ((CFNetServiceRef)typed(c, i, CFNetServiceGetTypeID()))
#define BROWSER(i) ((CFNetServiceBrowserRef)typed(c, i, CFNetServiceBrowserGetTypeID()))
#define MONITOR(i) ((CFNetServiceMonitorRef)typed(c, i, CFNetServiceMonitorGetTypeID()))

#define bad_argument ((CFStreamError){kCFStreamErrorDomainNetServices, kCFNetServicesErrorBadArgument})

BRIDGE(b_CFNetServiceBrowserSearchForDomains)
{
    CFNetServiceBrowserRef b = BROWSER(0);
    if (!b) {
        result(c, false, bad_argument, A(c, 2));
        return;
    }
    if (refuse(A(c, 2))) {
        R32(c, 0);
        return;
    }
    CFStreamError e = {0, 0};
    result(c, CFNetServiceBrowserSearchForDomains(b, (Boolean)A(c, 1), &e), e, A(c, 2));
}

BRIDGE(b_CFNetServiceBrowserSearchForServices)
{
    CFNetServiceBrowserRef b = BROWSER(0);
    CFStringRef domain = (CFStringRef)typed(c, 1, CFStringGetTypeID());
    CFStringRef type = (CFStringRef)typed(c, 2, CFStringGetTypeID());
    if (!b || !domain || !type) {
        result(c, false, bad_argument, A(c, 3));
        return;
    }
    if (refuse(A(c, 3))) {
        R32(c, 0);
        return;
    }
    CFStreamError e = {0, 0};
    result(c, CFNetServiceBrowserSearchForServices(b, domain, type, &e), e, A(c, 3));
}

BRIDGE(b_CFNetServiceBrowserStopSearch)
{
    CFNetServiceBrowserRef b = BROWSER(0);
    CFStreamError e = get_error(A(c, 1));
    if (b) CFNetServiceBrowserStopSearch(b, A(c, 1) ? &e : NULL);
}

BRIDGE(b_CFNetServiceMonitorStart)
{
    CFNetServiceMonitorRef m = MONITOR(0);
    if (!m) {
        result(c, false, bad_argument, A(c, 2));
        return;
    }
    if (refuse(A(c, 2))) {
        R32(c, 0);
        return;
    }
    CFStreamError e = {0, 0};
    result(c, CFNetServiceMonitorStart(m, (CFNetServiceMonitorType)A(c, 1), &e), e, A(c, 2));
}

BRIDGE(b_CFNetServiceMonitorStop)
{
    CFNetServiceMonitorRef m = MONITOR(0);
    CFStreamError e = get_error(A(c, 1));
    if (m) CFNetServiceMonitorStop(m, A(c, 1) ? &e : NULL);
}

static void service_call(struct gcall *c, int op, uint32_t error_out)
{
    CFNetServiceRef s = SERVICE(0);
    if (!s) {
        result(c, false, bad_argument, error_out);
        return;
    }
    if (refuse(error_out)) {
        R32(c, 0);
        return;
    }
    CFStreamError e = {0, 0};
    Boolean ok;
    if (op == 0) ok = CFNetServiceRegister(s, &e);
    else if (op == 1) ok = CFNetServiceRegisterWithOptions(s, A(c, 1), &e);
    else if (op == 2) ok = CFNetServiceResolve(s, &e);
    else ok = CFNetServiceResolveWithTimeout(s, AD(c, 1), &e);
    result(c, ok, e, error_out);
}

BRIDGE(b_CFNetServiceRegister) { service_call(c, 0, A(c, 1)); }
BRIDGE(b_CFNetServiceRegisterWithOptions) { service_call(c, 1, A(c, 2)); }
BRIDGE(b_CFNetServiceResolve) { service_call(c, 2, A(c, 1)); }
BRIDGE(b_CFNetServiceResolveWithTimeout) { service_call(c, 3, A(c, 3)); }

typedef CFStringRef (*get_info_fn)(CFNetServiceRef);
typedef void (*set_info_fn)(CFNetServiceRef, CFStringRef);

BRIDGE(b_CFNetServiceGetProtocolSpecificInformation)
{
    CFNetServiceRef s = SERVICE(0);
    get_info_fn get = (get_info_fn)dlsym(RTLD_DEFAULT, "CFNetServiceGetProtocolSpecificInformation");
    R32(c, s && get ? s32_cf_to_guest(get(s)) : 0);
}

BRIDGE(b_CFNetServiceSetProtocolSpecificInformation)
{
    CFNetServiceRef s = SERVICE(0);
    CFTypeRef info = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    set_info_fn set = (set_info_fn)dlsym(RTLD_DEFAULT, "CFNetServiceSetProtocolSpecificInformation");
    if (s && set && (!info || is_type(info, CFStringGetTypeID()))) set(s, (CFStringRef)info);
}

struct pac {
    uint32_t callback;
    uint32_t context[5];
};

static void pac_done(void *client, CFArrayRef proxies, CFErrorRef error)
{
    struct pac *p = client;
    uint32_t args[3] = {p->context[1], s32_cf_to_guest(proxies), s32_cf_to_guest(error)};
    cpu_call(p->callback, args, 3);
    if (p->context[3]) {
        uint32_t info[1] = {p->context[1]};
        cpu_call(p->context[3], info, 1);
    }
    free(p);
}

static struct pac *pac_new(uint32_t callback, uint32_t context)
{
    struct pac *p = calloc(1, sizeof(*p));
    p->callback = callback;
    for (int k = 0; context && k < 5; ++k) p->context[k] = gr32(context + 4 * (uint32_t)k);
    if (p->context[2]) {
        uint32_t info[1] = {p->context[1]};
        p->context[1] = (uint32_t)cpu_call(p->context[2], info, 1);
    }
    return p;
}

static void pac_cancel(struct pac *p)
{
    if (p->context[3]) {
        uint32_t info[1] = {p->context[1]};
        cpu_call(p->context[3], info, 1);
    }
    free(p);
}

static CFStringRef copy_file_script(CFURLRef url)
{
    CFStringRef scheme = CFURLCopyScheme(url), script = NULL;
    int file = scheme && CFStringCompare(scheme, CFSTR("file"), kCFCompareCaseInsensitive) == kCFCompareEqualTo;
    if (scheme) CFRelease(scheme);
    CFReadStreamRef stream = file ? CFReadStreamCreateWithFile(NULL, url) : NULL;
    if (!stream) return NULL;
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    UInt8 buffer[4096];
    CFIndex n = 0;
    if (CFReadStreamOpen(stream)) {
        while ((n = CFReadStreamRead(stream, buffer, sizeof(buffer))) > 0) CFDataAppendBytes(data, buffer, n);
        if (n == 0) script = CFStringCreateFromExternalRepresentation(NULL, data, kCFStringEncodingUTF8);
        CFReadStreamClose(stream);
    }
    CFRelease(stream);
    CFRelease(data);
    return script;
}

static int refuse_pac_url(CFURLRef url)
{
    if (!s32_network_disabled() || !url) return 0;
    CFStringRef host = CFURLCopyHostName(url);
    int local = loopback_name(host);
    if (host) CFRelease(host);
    return !local;
}

BRIDGE(b_CFNetworkExecuteProxyAutoConfigurationScript)
{
    CFStringRef script = (CFStringRef)typed(c, 0, CFStringGetTypeID());
    CFURLRef target = (CFURLRef)typed(c, 1, CFURLGetTypeID());
    if (!script || !target || !A(c, 2)) {
        R32(c, 0);
        return;
    }
    struct pac *p = pac_new(A(c, 2), A(c, 3));
    CFStreamClientContext ctx = {0, p, NULL, NULL, NULL};
    CFRunLoopSourceRef src = CFNetworkExecuteProxyAutoConfigurationScript(script, target, pac_done, &ctx);
    if (!src) pac_cancel(p);
    R32(c, src ? cf_give(src) : 0);
}

BRIDGE(b_CFNetworkExecuteProxyAutoConfigurationURL)
{
    CFURLRef pac_url = (CFURLRef)typed(c, 0, CFURLGetTypeID());
    CFURLRef target = (CFURLRef)typed(c, 1, CFURLGetTypeID());
    CFStringRef script = pac_url ? copy_file_script(pac_url) : NULL;
    if (!pac_url || !target || !A(c, 2) || (!script && refuse_pac_url(pac_url))) {
        if (script) CFRelease(script);
        R32(c, 0);
        return;
    }
    struct pac *p = pac_new(A(c, 2), A(c, 3));
    CFStreamClientContext ctx = {0, p, NULL, NULL, NULL};
    CFRunLoopSourceRef src = script ? CFNetworkExecuteProxyAutoConfigurationScript(script, target, pac_done, &ctx) :
                                      CFNetworkExecuteProxyAutoConfigurationURL(pac_url, target, pac_done, &ctx);
    if (script) CFRelease(script);
    if (!src) pac_cancel(p);
    R32(c, src ? cf_give(src) : 0);
}

static const struct bridge_def defs[] = {
    BFN("_CFHostStartInfoResolution", b_CFHostStartInfoResolution),
    BFN("_CFHTTPAuthenticationIsValid", b_CFHTTPAuthenticationIsValid),
    BFN("_CFHTTPMessageApplyCredentials", b_CFHTTPMessageApplyCredentials),
    BFN("_CFHTTPMessageApplyCredentialDictionary", b_CFHTTPMessageApplyCredentialDictionary),
    BFN("_CFNetServiceBrowserSearchForDomains", b_CFNetServiceBrowserSearchForDomains),
    BFN("_CFNetServiceBrowserSearchForServices", b_CFNetServiceBrowserSearchForServices),
    BFN("_CFNetServiceBrowserStopSearch", b_CFNetServiceBrowserStopSearch),
    BFN("_CFNetServiceMonitorStart", b_CFNetServiceMonitorStart),
    BFN("_CFNetServiceMonitorStop", b_CFNetServiceMonitorStop),
    BFN("_CFNetServiceRegister", b_CFNetServiceRegister),
    BFN("_CFNetServiceRegisterWithOptions", b_CFNetServiceRegisterWithOptions),
    BFN("_CFNetServiceResolve", b_CFNetServiceResolve),
    BFN("_CFNetServiceResolveWithTimeout", b_CFNetServiceResolveWithTimeout),
    BFN("_CFNetServiceGetProtocolSpecificInformation", b_CFNetServiceGetProtocolSpecificInformation),
    BFN("_CFNetServiceSetProtocolSpecificInformation", b_CFNetServiceSetProtocolSpecificInformation),
    BFN("_CFNetworkExecuteProxyAutoConfigurationScript", b_CFNetworkExecuteProxyAutoConfigurationScript),
    BFN("_CFNetworkExecuteProxyAutoConfigurationURL", b_CFNetworkExecuteProxyAutoConfigurationURL),
};

void cfnet_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
