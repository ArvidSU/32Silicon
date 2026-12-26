// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void text(const char *label, CFStringRef s)
{
    char b[256] = "none";
    if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s %s\n", label, b);
}

static int is(CFTypeRef o, CFTypeID t) { return o && CFGetTypeID(o) == t; }

static void changed(SCDynamicStoreRef store, CFArrayRef keys, void *info) { ++*(int *)info; }

int main(void)
{
    SCDynamicStoreContext context = {0, NULL, NULL, NULL, NULL};
    int calls = 0;
    context.info = &calls;
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("a game"), changed, &context);
    printf("store %d type %d\n", store != NULL, is(store, SCDynamicStoreGetTypeID()));
    CFStringEncoding encoding = 0;
    CFStringRef computer = SCDynamicStoreCopyComputerName(store, &encoding);
    printf("computer name %d\n", is(computer, CFStringGetTypeID()));
    CFStringRef host = SCDynamicStoreCopyLocalHostName(store);
    printf("host name %d without spaces %d\n", is(host, CFStringGetTypeID()), host && CFStringFind(host, CFSTR(" "), 0).location == kCFNotFound);
    uid_t uid = 0;
    gid_t gid = 0;
    CFStringRef user = SCDynamicStoreCopyConsoleUser(store, &uid, &gid);
    printf("console user %d me %d group %d\n", is(user, CFStringGetTypeID()), uid == getuid(), gid == getgid());
    text("location key", SCDynamicStoreKeyCreateLocation(NULL));
    text("host names key", SCDynamicStoreKeyCreateHostNames(NULL));
    text("computer name key", SCDynamicStoreKeyCreateComputerName(NULL));
    text("console user key", SCDynamicStoreKeyCreateConsoleUser(NULL));
    text("proxies key", SCDynamicStoreKeyCreateProxies(NULL));
    text("interface key", SCDynamicStoreKeyCreateNetworkInterface(NULL, kSCDynamicStoreDomainState));
    text("interface entity", SCDynamicStoreKeyCreateNetworkInterfaceEntity(NULL, kSCDynamicStoreDomainState, CFSTR("en0"), kSCEntNetIPv4));
    text("service entity", SCDynamicStoreKeyCreateNetworkServiceEntity(NULL, kSCDynamicStoreDomainSetup, CFSTR("ABC"), kSCEntNetDNS));
    text("global entity", SCDynamicStoreKeyCreateNetworkGlobalEntity(NULL, kSCDynamicStoreDomainState, kSCEntNetIPv6));

    CFStringRef names = SCDynamicStoreKeyCreateHostNames(NULL), interfaces = SCDynamicStoreKeyCreateNetworkInterface(NULL, kSCDynamicStoreDomainState);
    CFDictionaryRef d = SCDynamicStoreCopyValue(store, names);
    printf("value %d local host name %d\n", is(d, CFDictionaryGetTypeID()), d && CFDictionaryGetValue(d, kSCPropNetLocalHostName) != NULL);
    d = SCDynamicStoreCopyValue(store, interfaces);
    CFArrayRef list = d ? CFDictionaryGetValue(d, kSCPropNetInterfaces) : NULL;
    printf("interfaces %d with lo0 %d\n", is(list, CFArrayGetTypeID()), list && CFArrayContainsValue(list, CFRangeMake(0, CFArrayGetCount(list)), CFSTR("lo0")));
    printf("no value %d error %s\n", SCDynamicStoreCopyValue(store, CFSTR("S32:None")) != NULL, SCErrorString(SCError()));
    CFErrorRef e = SCCopyLastError();
    text("error domain", e ? CFErrorGetDomain(e) : NULL);
    printf("error code %ld\n", e ? (long)CFErrorGetCode(e) : -1L);
    const void *two[] = {names, interfaces};
    CFArrayRef keys = CFArrayCreate(NULL, two, 2, &kCFTypeArrayCallBacks);
    CFDictionaryRef several = SCDynamicStoreCopyMultiple(store, keys, NULL);
    printf("several %ld\n", several ? (long)CFDictionaryGetCount(several) : -1L);
    CFStringRef pattern = CFSTR("Setup:/Network/HostNames");
    CFArrayRef patterns = CFArrayCreate(NULL, (const void **)&pattern, 1, &kCFTypeArrayCallBacks);
    several = SCDynamicStoreCopyMultiple(store, NULL, patterns);
    printf("by pattern %ld\n", several ? (long)CFDictionaryGetCount(several) : -1L);
    CFArrayRef found = SCDynamicStoreCopyKeyList(store, pattern);
    printf("key list %ld\n", found ? (long)CFArrayGetCount(found) : -1L);
    printf("watch %d", SCDynamicStoreSetNotificationKeys(store, keys, NULL));
    CFArrayRef told = SCDynamicStoreCopyNotifiedKeys(store);
    printf(" told %ld", told ? (long)CFArrayGetCount(told) : -1L);
    CFRunLoopSourceRef source = SCDynamicStoreCreateRunLoopSource(NULL, store, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" source %d calls %d\n", source != NULL, calls);

    CFArrayRef all = SCNetworkInterfaceCopyAll();
    long n = all ? CFArrayGetCount(all) : 0;
    int types = n > 0, bsd = 1, hardware = 0, shown = 1;
    SCNetworkInterfaceRef ethernet = NULL;
    for (long k = 0; k < n; ++k) {
        SCNetworkInterfaceRef i = CFArrayGetValueAtIndex(all, k);
        types &= is(i, SCNetworkInterfaceGetTypeID());
        CFStringRef type = SCNetworkInterfaceGetInterfaceType(i);
        if (type && CFEqual(type, kSCNetworkInterfaceTypeEthernet) && !ethernet) ethernet = i;
        shown &= is(SCNetworkInterfaceGetLocalizedDisplayName(i), CFStringGetTypeID());
        CFStringRef address = SCNetworkInterfaceGetHardwareAddressString(i);
        if (address && CFStringGetLength(address) == 17) ++hardware;
        if (ethernet == i) bsd = is(SCNetworkInterfaceGetBSDName(i), CFStringGetTypeID());
    }
    printf("interfaces %d of the type %d names %d addresses %d bsd %d\n", n > 0, types, shown, hardware > 0, bsd);
    if (ethernet) {
        printf("under it %d configuration %d extended %d\n", SCNetworkInterfaceGetInterface(ethernet) != NULL,
               SCNetworkInterfaceGetConfiguration(ethernet) != NULL, SCNetworkInterfaceGetExtendedConfiguration(ethernet, CFSTR("S32")) != NULL);
        CFArrayRef protocols = SCNetworkInterfaceGetSupportedProtocolTypes(ethernet);
        printf("protocols: ipv4 %d ipv6 %d dns %d proxies %d\n",
               CFArrayContainsValue(protocols, CFRangeMake(0, CFArrayGetCount(protocols)), kSCNetworkProtocolTypeIPv4),
               CFArrayContainsValue(protocols, CFRangeMake(0, CFArrayGetCount(protocols)), kSCNetworkProtocolTypeIPv6),
               CFArrayContainsValue(protocols, CFRangeMake(0, CFArrayGetCount(protocols)), kSCNetworkProtocolTypeDNS),
               CFArrayContainsValue(protocols, CFRangeMake(0, CFArrayGetCount(protocols)), kSCNetworkProtocolTypeProxies));
        CFArrayRef over = SCNetworkInterfaceGetSupportedInterfaceTypes(ethernet);
        printf("over it: ppp %d\n", over && CFArrayContainsValue(over, CFRangeMake(0, CFArrayGetCount(over)), kSCNetworkInterfaceTypePPP));
        int now = -1, low = -1, high = -1;
        Boolean ok = SCNetworkInterfaceCopyMTU(ethernet, &now, &low, &high);
        printf("mtu %d %d in range %d\n", ok, now >= 576, low <= now && now <= high);
    }
    CFDictionaryRef proxies = SCDynamicStoreCopyProxies(store);
    printf("proxies %d\n", is(proxies, CFDictionaryGetTypeID()));

    SCPreferencesRef prefs = SCPreferencesCreate(NULL, CFSTR("a game"), NULL);
    printf("preferences %d type %d signature %d\n", prefs != NULL, is(prefs, SCPreferencesGetTypeID()), is(SCPreferencesGetSignature(prefs), CFDataGetTypeID()));
    SCNetworkSetRef current = SCNetworkSetCopyCurrent(prefs);
    printf("set %d type %d id %d name %d\n", current != NULL, is(current, SCNetworkSetGetTypeID()), current && SCNetworkSetGetSetID(current) != NULL,
           current && SCNetworkSetGetName(current) != NULL);
    CFArrayRef services = current ? SCNetworkSetCopyServices(current) : NULL;
    printf("services %d order %d all %d\n", services && CFArrayGetCount(services) > 0, current && is(SCNetworkSetGetServiceOrder(current), CFArrayGetTypeID()),
           SCNetworkServiceCopyAll(prefs) != NULL);
    if (services && CFArrayGetCount(services)) {
        SCNetworkServiceRef s = CFArrayGetValueAtIndex(services, 0);
        printf("service: type %d id %d name %d interface %d", is(s, SCNetworkServiceGetTypeID()), SCNetworkServiceGetServiceID(s) != NULL,
               SCNetworkServiceGetName(s) != NULL, SCNetworkServiceGetInterface(s) != NULL);
        SCNetworkProtocolRef p = SCNetworkServiceCopyProtocol(s, kSCNetworkProtocolTypeIPv4);
        printf(" ipv4 %d type %d", p != NULL, is(p, SCNetworkProtocolGetTypeID()));
        printf(" the type's name %d enabled %d\n", p && CFEqual(SCNetworkProtocolGetProtocolType(p), kSCNetworkProtocolTypeIPv4), p && SCNetworkProtocolGetEnabled(p));
        SCNetworkServiceRef same = SCNetworkServiceCopy(prefs, SCNetworkServiceGetServiceID(s));
        printf("by id %d equal %d\n", same != NULL, same && CFEqual(same, s));
    }
    printf("no such service %d no such set %d\n", SCNetworkServiceCopy(prefs, CFSTR("S32")) != NULL, SCNetworkSetCopy(prefs, CFSTR("S32")) != NULL);
    int codes[] = {kSCStatusOK, kSCStatusFailed, kSCStatusInvalidArgument, kSCStatusAccessError, kSCStatusNoKey, kSCStatusKeyExists, kSCStatusLocked, kSCStatusNoStoreSession, kSCStatusNoStoreServer, kSCStatusReachabilityUnknown, 77777};
    for (unsigned k = 0; k < sizeof codes / sizeof *codes; ++k) printf("%d %s\n", codes[k], SCErrorString(codes[k]));
    return 0;
}
