// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/graphics/IOGraphicsLib.h>
#include <stdio.h>

static void describe(const char *label, IOOptionBits options)
{
    CFDictionaryRef info = IODisplayCreateInfoDictionary(CGDisplayIOServicePort(CGMainDisplayID()), options);
    if (!info) {
        printf("%s: no dictionary\n", label);
        return;
    }
    CFDictionaryRef names = CFDictionaryGetValue(info, CFSTR(kDisplayProductName));
    CFIndex count = names && CFGetTypeID(names) == CFDictionaryGetTypeID() ? CFDictionaryGetCount(names) : 0;
    int named = 0;
    if (count) {
        const void *values[8];
        CFDictionaryGetKeysAndValues(names, NULL, values);
        named = CFGetTypeID(values[0]) == CFStringGetTypeID() && CFStringGetLength(values[0]) > 0;
    }
    printf("%s: vendor %d product %d names %ld first named %d\n", label,
           CFDictionaryContainsKey(info, CFSTR(kDisplayVendorID)), CFDictionaryContainsKey(info, CFSTR(kDisplayProductID)),
           (long)count, named);
    CFRelease(info);
}

int main(void)
{
    describe("preferred name", kIODisplayOnlyPreferredName);
    describe("no name", kIODisplayNoProductName);
    return 0;
}
