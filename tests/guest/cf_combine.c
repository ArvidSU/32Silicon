#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[64] = "(null)";
    if (s) CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s: %s\n", label, buffer);
    if (s) CFRelease(s);
}

int main(void)
{
    const void *values[] = {CFSTR("Mirror"), CFSTR("Sepia"), CFSTR("Aged Film")};
    CFArrayRef raw = CFArrayCreate(NULL, values, 3, NULL);
    show("raw array", CFStringCreateByCombiningStrings(NULL, raw, CFSTR(", ")));
    CFArrayRef typed = CFArrayCreate(NULL, values, 3, &kCFTypeArrayCallBacks);
    show("typed array", CFStringCreateByCombiningStrings(NULL, typed, CFSTR("/")));
    CFMutableArrayRef mutable = CFArrayCreateMutable(NULL, 0, NULL);
    CFArrayAppendValue(mutable, CFSTR("one"));
    CFArrayAppendValue(mutable, CFSTR("two"));
    show("raw mutable", CFStringCreateByCombiningStrings(NULL, mutable, CFSTR("+")));
    CFRelease(raw);
    CFRelease(typed);
    CFRelease(mutable);
    return 0;
}
