/* Property lists with containers made without callbacks: their values are the objects themselves, as on a 32-bit Mac. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void show(const char *what, CFPropertyListRef p)
{
    CFArrayRef a = p;
    if (!p || CFGetTypeID(p) != CFArrayGetTypeID()) {
        printf("%s: not an array\n", what);
        return;
    }
    printf("%s: %d values", what, (int)CFArrayGetCount(a));
    for (CFIndex k = 0; k < CFArrayGetCount(a); ++k) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, k);
        char text[64] = "?";
        if (CFGetTypeID(v) == CFStringGetTypeID()) CFStringGetCString(v, text, sizeof(text), kCFStringEncodingUTF8);
        else if (CFGetTypeID(v) == CFArrayGetTypeID()) snprintf(text, sizeof(text), "[%d]", (int)CFArrayGetCount(v));
        printf(" %s", text);
    }
    printf("\n");
}

int main(void)
{
    CFStringRef app = CFSTR("local.32silicon.plain-plist");
    CFStringRef one = CFStringCreateWithCString(NULL, "a longer string number one", kCFStringEncodingUTF8);
    CFStringRef two = CFStringCreateWithCString(NULL, "a longer string number two", kCFStringEncodingUTF8);
    const void *strings[] = {one, two};
    CFArrayRef plain = CFArrayCreate(NULL, strings, 2, NULL);
    const void *arrays[] = {plain};
    CFArrayRef nested = CFArrayCreate(NULL, arrays, 1, &kCFTypeArrayCallBacks);

    printf("valid %d\n", CFPropertyListIsValid(plain, kCFPropertyListXMLFormat_v1_0));
    CFPropertyListRef copy = CFPropertyListCreateDeepCopy(NULL, plain, kCFPropertyListImmutable);
    show("copy", copy);
    CFDataRef xml = CFPropertyListCreateXMLData(NULL, nested);
    CFPropertyListRef back = xml ? CFPropertyListCreateFromXMLData(NULL, xml, kCFPropertyListImmutable, NULL) : NULL;
    show("xml", back);
    if (back) show("xml inner", CFArrayGetValueAtIndex(back, 0));

    CFPreferencesSetAppValue(CFSTR("plain"), plain, app);
    CFPropertyListRef stored = CFPreferencesCopyAppValue(CFSTR("plain"), app);
    show("preference", stored);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, NULL, NULL);
    CFDictionarySetValue(d, one, plain);
    CFPreferencesSetAppValue(CFSTR("dictionary"), d, app);
    CFDictionaryRef e = CFPreferencesCopyAppValue(CFSTR("dictionary"), app);
    show("in a dictionary", e ? CFDictionaryGetValue(e, one) : NULL);
    show("the original", plain);
    return 0;
}
