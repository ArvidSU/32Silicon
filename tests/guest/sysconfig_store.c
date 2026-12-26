// sdk: 10.6
// The dynamic store and network reachability, for addresses that need no network.
#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>

static const char *text(CFTypeRef s)
{
    static char buffers[4][256];
    static int k;
    char *b = buffers[++k & 3];
    if (!s) return "(null)";
    if (CFGetTypeID(s) != CFStringGetTypeID()) return "(not a string)";
    CFStringGetCString(s, b, 256, kCFStringEncodingUTF8);
    return b;
}

static int changes, retains, releases;
static void changed(SCDynamicStoreRef store, CFArrayRef keys, void *info)
{
    ++changes;
}
static const void *keep(const void *info)
{
    ++retains;
    return info;
}
static void drop(const void *info)
{
    ++releases;
}
static CFStringRef describe(const void *info)
{
    return CFSTR("mine");
}
static int calls;
static void reach(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags, void *info)
{
    ++calls;
}

static void store_part(void)
{
    int mine = 7;
    SCDynamicStoreContext context = {0, &mine, keep, drop, describe};
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("s32 test"), changed, &context);
    printf("store %d type %d info retained %d\n", store != NULL, store && CFGetTypeID(store) == SCDynamicStoreGetTypeID(), retains);
    CFStringRef key = SCDynamicStoreKeyCreateProxies(NULL);
    printf("proxies key %s\n", text(key));
    CFDictionaryRef proxies = SCDynamicStoreCopyProxies(store), without = SCDynamicStoreCopyProxies(NULL);
    printf("proxies %d without a store %d equal %d\n", proxies && CFGetTypeID(proxies) == CFDictionaryGetTypeID(), without != NULL,
           proxies && without && CFEqual(proxies, without));
    if (proxies) CFRelease(proxies);
    if (without) CFRelease(without);

    const void *keys[] = {key}, *patterns[] = {CFSTR("State:/Network/Interface/.*/Link")};
    CFArrayRef watched = CFArrayCreate(NULL, keys, 1, &kCFTypeArrayCallBacks), wide = CFArrayCreate(NULL, patterns, 1, &kCFTypeArrayCallBacks);
    printf("watch keys %d patterns %d nothing %d", SCDynamicStoreSetNotificationKeys(store, watched, NULL),
           SCDynamicStoreSetNotificationKeys(store, NULL, wide), SCDynamicStoreSetNotificationKeys(store, NULL, NULL));
    printf(" no store %d", SCDynamicStoreSetNotificationKeys(NULL, watched, NULL));
    printf(" error %d\n", SCError());

    CFRunLoopSourceRef source = SCDynamicStoreCreateRunLoopSource(NULL, store, 0);
    printf("source %d", source && CFGetTypeID(source) == CFRunLoopSourceGetTypeID());
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    printf(" on the run loop %d", CFRunLoopContainsSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" changes %d", changes);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRunLoopSourceInvalidate(source);
    CFRelease(source);
    source = SCDynamicStoreCreateRunLoopSource(NULL, NULL, 0);
    printf(" without a store %d error %d\n", source != NULL, SCError());

    CFPropertyListRef value = SCDynamicStoreCopyValue(store, CFSTR("State:/No/Such/Key"));
    printf("missing value %d error %d %s\n", value == NULL, SCError(), SCErrorString(SCError()));
    CFArrayRef list = SCDynamicStoreCopyKeyList(store, CFSTR("Setup:/No/Such/.*"));
    printf("empty list %d count %d\n", list != NULL, list ? (int)CFArrayGetCount(list) : -1);
    if (list) CFRelease(list);
    CFStringRef made = SCDynamicStoreKeyCreate(NULL, CFSTR("%@/%s/%d"), CFSTR("State:"), "x", 5);
    printf("made %s", text(made));
    CFRelease(made);
    made = SCDynamicStoreKeyCreateNetworkGlobalEntity(NULL, kSCDynamicStoreDomainState, kSCEntNetIPv4);
    printf(" %s", text(made));
    CFRelease(made);
    made = SCDynamicStoreKeyCreateNetworkInterfaceEntity(NULL, kSCDynamicStoreDomainState, CFSTR("en0"), kSCEntNetLink);
    printf(" %s\n", text(made));
    CFRelease(made);
    made = SCDynamicStoreKeyCreateComputerName(NULL);
    printf("computer name key %s", text(made));
    CFRelease(made);
    made = SCDynamicStoreKeyCreateConsoleUser(NULL);
    printf(" console user key %s\n", text(made));
    CFRelease(made);
    CFRelease(watched);
    CFRelease(wide);
    CFRelease(key);
    CFRelease(store);
    printf("released %d\n", releases);
}

static void reach_part(const char *address)
{
    struct sockaddr_in in = {sizeof(in), AF_INET};
    in.sin_addr.s_addr = inet_addr(address);
    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&in);
    SCNetworkReachabilityFlags flags = 0x55555555;
    int ok = SCNetworkReachabilityGetFlags(r, &flags);
    printf("%s: target %d flags %d %x\n", address, r && CFGetTypeID(r) == SCNetworkReachabilityGetTypeID(), ok, (unsigned)flags);
    int mine = 7;
    retains = releases = calls = 0;
    SCNetworkReachabilityContext context = {0, &mine, keep, drop, describe};
    printf(" callback %d retained %d", SCNetworkReachabilitySetCallback(r, reach, &context), retains);
    printf(" scheduled %d", SCNetworkReachabilityScheduleWithRunLoop(r, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" unscheduled %d", SCNetworkReachabilityUnscheduleFromRunLoop(r, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    printf(" again %d", SCNetworkReachabilityUnscheduleFromRunLoop(r, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    printf(" callback cleared %d released %d\n", SCNetworkReachabilitySetCallback(r, NULL, NULL), releases);
    CFRelease(r);
}

int main(void)
{
    store_part();
    reach_part("127.0.0.1");
    reach_part("0.0.0.0");
    printf("no address %d", SCNetworkReachabilityCreateWithAddress(NULL, NULL) == NULL);
    printf(" error %d", SCError());
    printf(" empty name %d", SCNetworkReachabilityCreateWithName(NULL, "") == NULL);
    printf(" error %d\n", SCError());
    printf("no target: flags %d", SCNetworkReachabilityGetFlags(NULL, NULL));
    printf(" callback %d", SCNetworkReachabilitySetCallback(NULL, reach, NULL));
    printf(" schedule %d", SCNetworkReachabilityScheduleWithRunLoop(NULL, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    printf(" unschedule %d error %d\n", SCNetworkReachabilityUnscheduleFromRunLoop(NULL, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode), SCError());
    static const int errors[] = {0, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 2001, 3001, 12345, 2};
    for (unsigned k = 0; k < sizeof(errors) / sizeof(errors[0]); ++k) printf("%d %s\n", errors[k], SCErrorString(errors[k]));
    return 0;
}
