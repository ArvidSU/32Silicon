#include <CoreFoundation/CoreFoundation.h>
#include <CFNetwork/CFNetwork.h>
#include <IOKit/ps/IOPowerSources.h>
#include <stdio.h>

int main(void)
{
    CFTypeRef info = IOPSCopyPowerSourcesInfo();
    CFArrayRef list = info ? IOPSCopyPowerSourcesList(info) : NULL;
    int described = 1;
    for (CFIndex k = 0; list && k < CFArrayGetCount(list); ++k) {
        CFDictionaryRef d = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(list, k));
        described &= d != NULL && CFGetTypeID(d) == CFDictionaryGetTypeID();
    }
    printf("info %d list %d described %d\n", info != NULL, list != NULL, described);
    if (list) CFRelease(list);
    if (info) CFRelease(info);
    printf("interval %.0f\n", kCFAbsoluteTimeIntervalSince1970);
    printf("http domain %d\n", (int)kCFStreamErrorDomainHTTP);
    printf("ssl settings string %d\n", CFGetTypeID(kCFStreamPropertySSLSettings) == CFStringGetTypeID());
    printf("https proxy host string %d\n", CFGetTypeID(kCFStreamPropertyHTTPSProxyHost) == CFStringGetTypeID());
    return 0;
}
